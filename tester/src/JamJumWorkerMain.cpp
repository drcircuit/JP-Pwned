// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#include "JamJumShared.h"
#include "JamJumTester.h"
#include "JamJumMidiOutput.h"
#include "SpectrumLoopback.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace {
using namespace drc::jp1;
struct Capture:juce::MidiInputCallback {
  Shared& shared;juce::CriticalSection mutex;
  std::optional<Status> state;std::optional<Preset> configuration;
  uint32_t ccSequence=0;
  explicit Capture(Shared& s):shared(s){}
  void handleIncomingMidiMessage(juce::MidiInput* input,const juce::MidiMessage& m)override{
    if(input->getName()=="JP-1 Pad"){
      const juce::ScopedLock lock(mutex);
      if(m.isController())shared.cc[m.getControllerNumber()]=((++ccSequence&65535)<<16)|(uint32_t(m.getChannel())<<8)|uint32_t(m.getControllerValue());
      MidiEvent event;event.time=juce::Time::getMillisecondCounter();event.size=uint32_t(m.getRawDataSize());
      std::copy_n(m.getRawData(),std::min<size_t>(event.size,event.bytes.size()),event.bytes.begin());pushEvent(shared,event);
      return;
    }
    if(!m.isSysEx())return;
    const std::span<const uint8_t> bytes(m.getRawData(),size_t(m.getRawDataSize()));
    if(auto s=status(bytes)){const juce::ScopedLock lock(mutex);state=s;}
    if(auto p=preset(bytes)){const juce::ScopedLock lock(mutex);configuration=p;}
  }
};
std::optional<juce::MidiDeviceInfo> unique(const juce::Array<juce::MidiDeviceInfo>& ports,const juce::String& name){
  std::optional<juce::MidiDeviceInfo> found;for(const auto& p:ports)if(p.name==name){if(found)return {};found=p;}return found;
}
bool present(const juce::Array<juce::MidiDeviceInfo>& ports,const juce::MidiDeviceInfo& selected){
  const auto match=unique(ports,selected.name);return match&&match->identifier==selected.identifier;
}
}
int main(int argc,char** argv){
  using namespace drc::jp1;
  if(argc!=3&&argc!=4)return 2;
  if(juce::String(argv[1])!="--jp1-shared"&&juce::String(argv[1])!="--spectrum-shared"&&juce::String(argv[1])!="--offline-peer")return 2;
  Mapping mapping;if(!mapping.open(juce::String(argv[2]),false))return 3;auto& s=*mapping.data;
  // Synthetic lifetime tests: this branch precedes all MIDI/audio APIs.
  if(juce::String(argv[1])=="--offline-peer"){
    if(argc!=4)return 2;const int mode=juce::String(argv[3]).getIntValue();if(mode<1||mode>4)return 2;
    if(mode==4){s.sendError=21;s.phase=outputError;return 0;}
    s.phase=ready;s.presetReady=1;
    for(int ticks=0;;++ticks){if(mode!=2)++s.workerBeat;if(mode==3&&ticks==10){s.phase=disconnected;return 0;}if(mode!=2&&s.stop){s.phase=stopped;return 0;}juce::Thread::sleep(10);}
  }
  if(juce::String(argv[1])=="--spectrum-shared")return drc::runSpectrumLoopback(s);
  // JUCE's Windows endpoint cache receives device changes on the message thread.
  // This creates no visible window; pump only inside the isolated worker.
  juce::ScopedJuceInitialiser_GUI initialiseEvents;
  const bool controls=argc==4&&juce::String(argv[3])=="--controls";
#if JUCE_WINDOWS
  struct Ownership {HANDLE h=CreateMutexW(nullptr,FALSE,L"Local\\DRC-JP1-FeedbackOwner");bool owned=false;~Ownership(){if(owned)ReleaseMutex(h);if(h)CloseHandle(h);}} ownership;
  if(ownership.h){const auto result=WaitForSingleObject(ownership.h,0);ownership.owned=result==WAIT_OBJECT_0||result==WAIT_ABANDONED;}
  if(!ownership.owned){s.phase=unavailable;return 4;}
#endif
  const auto in=unique(juce::MidiInput::getAvailableDevices(),"MIDIIN3 (JP-1 Pad)");
  const auto out=unique(juce::MidiOutput::getAvailableDevices(),"MIDIOUT3 (JP-1 Pad)");
  if(!in||!out){s.phase=unavailable;return 4;}
  Capture capture(s);
  auto input=juce::MidiInput::openDevice(in->identifier,&capture);
  CheckedMidiOutput output;const bool outputOpened=output.open(out->name);
  std::optional<juce::MidiDeviceInfo> performance;
  std::unique_ptr<juce::MidiInput> controlInput;
  if(controls){performance=unique(juce::MidiInput::getAvailableDevices(),"JP-1 Pad");if(performance)controlInput=juce::MidiInput::openDevice(performance->identifier,&capture);}
  if(!input||!outputOpened||(controls&&!controlInput)){s.sendError=output.error;s.phase=output.error?outputError:unavailable;return 4;}
  auto send=[&](const auto& bytes){++s.workerBeat;if(output.send(bytes))return true;s.sendError=output.error;s.phase=outputError;return false;};
  input->start();if(controlInput)controlInput->start();
  // Captured editor-session handshake. No preset mutation or flash save.
  constexpr std::array<uint8_t,10> hello{0xf0,0x78,0x32,0x45,0,0,0,0x40,0x7f,0xf7};if(!send(hello))return 5;
  s.phase=reading;Gate gate;const auto now=[] {return juce::Time::getMillisecondCounterHiRes();};
  const auto started=now();gate.start(started);
  double lastHost=started,lastInventory=started,lastPreset=started-1000,stoppingAt=0;
  auto hostBeat=s.hostBeat.load();std::optional<Preset> original;Frame desired{};
  std::array<RGB,16> lastPads{};int lastBank=-1,lastKnob=-1,lastMode=-1;bool clean=false;BankSession banks;
  while(true){
#if JUCE_WINDOWS
    MSG message{};for(int i=0;i<32&&PeekMessageW(&message,nullptr,0,0,PM_REMOVE);++i){TranslateMessage(&message);DispatchMessageW(&message);}
#endif
    const auto time=now();++s.workerBeat;
    if(s.sendError)break;
    if(s.hostBeat.load()!=hostBeat){hostBeat=s.hostBeat.load();lastHost=time;}
    if(time-lastHost>2000){s.phase=timeout;break;}
    if(s.stop&&stoppingAt==0)stoppingAt=time;
    if(stoppingAt&&time-stoppingAt>1800){s.phase=timeout;break;}
    if(time-lastInventory>=250){
      lastInventory=time;const auto inputs=juce::MidiInput::getAvailableDevices();
      if(!present(inputs,*in)||!present(juce::MidiOutput::getAvailableDevices(),*out)||(performance&&!present(inputs,*performance))){s.phase=disconnected;gate.reset();break;}
    }
    std::optional<Status> statusReply;
    {const juce::ScopedLock lock(capture.mutex);statusReply=capture.state;capture.state.reset();
      if(!original&&capture.configuration){original=capture.configuration;capture.configuration.reset();for(int i=0;i<192;++i)s.pads[i]=original->pads[i];for(int i=0;i<120;++i)s.knobs[i]=original->knobs[i];s.presetReady=1;}}
    if(statusReply&&gate.reply(*statusReply,time)){s.bank=statusReply->padBank;s.knobBank=statusReply->knobBank;}
    if(gate.expired(time)){s.phase=timeout;gate.reset();break;}
    if(!original&&time-started>3000){s.phase=invalidPreset;break;}
    if(!original&&time-lastPreset>=700){send(presetQuery);lastPreset=time;}
    if(original&&gate.take(time)){
      const auto state=gate.current;s.phase=ready;
      std::array<RGB,16> pads{};
      const auto action=banks.next(state.padBank,s.requestedBank.load(),stoppingAt!=0,time);
      if(action.kind==BankSession::failed){s.phase=timeout;break;}
      if(action.kind==BankSession::done){clean=true;break;}
      if(action.kind==BankSession::select){
        if(const auto packet=selectPadBank(state,action.bank))send(*packet);else{s.phase=invalidPreset;break;}
      }else if(action.kind==BankSession::restore){
        std::copy_n(original->colors.begin()+state.padBank*16,16,pads.begin());
        for(const auto& packet:colorUpdates(pads,original->knobColors[state.knobBank],original->bankColors[state.padBank],{},true,s.rgbMode==1)){if(!send(packet))break;++s.rgbPackets;}
      }else if(action.kind==BankSession::display&&receive(s,desired)){
        std::copy_n(desired.begin()+state.padBank*16,16,pads.begin());
        const int mode=int(s.rgbMode.load());s.desiredLit=uint32_t(std::count_if(pads.begin(),pads.end(),[](auto c){return c!=0;}));
        const auto updates=colorUpdates(pads,original->knobColors[state.knobBank],original->bankColors[state.padBank],lastPads,lastBank!=state.padBank||lastKnob!=state.knobBank||lastMode!=mode,mode==1);
        for(const auto& packet:updates){if(!send(packet))break;++s.rgbPackets;banks.wroteColors(state.padBank);}
        if(!s.sendError){if(!updates.empty())++s.rgbFrames;lastPads=pads;lastBank=state.padBank;lastKnob=state.knobBank;lastMode=mode;}
      }
    }
    if(gate.query(time))send(statusQuery);
    juce::Thread::sleep(10);
  }
  s.frameReady=0;s.presetReady=0;
  // Do not send to missing or unresponsive endpoints during teardown.
  if(clean){constexpr std::array<uint8_t,10> end{0xf0,0x78,0x32,0x55,3,0,0,0x40,0x7f,0xf7};if(send(end))s.phase=stopped;}
  if(controlInput)controlInput->stop();input->stop();return 0;
}

