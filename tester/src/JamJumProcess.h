// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#pragma once
#include "JamJumShared.h"
#include "OwnedChildProcess.h"
#include <bit>

namespace drc {
class JamJumProcess final:public juce::Thread {
public:
  explicit JamJumProcess(bool controls=false,bool spectrum=false,int offlinePeer=0):Thread("Controller/capture supervisor"),captureControls(controls),captureSpectrum(spectrum),testPeer(offlinePeer){startThread();}
  ~JamJumProcess()override{cancel();stopThread(-1);}
  void cancel(){cancelled=true;notify();}
  void submit(const jp1::Frame& value){const juce::ScopedLock lock(mutex);frame=value;hasFrame=true;frameUpdated=juce::Time::getMillisecondCounterHiRes();}
  void clearFrame(){const juce::ScopedLock lock(mutex);hasFrame=false;}
  void requestBank(int bank){desiredBank=bank>=0&&bank<3?bank:-1;}
  void setRgbMode(int mode){rgbMode=mode==1?1:0;}
  uint32_t colorPackets()const{return sentPackets.load();}
  uint32_t colorFrames()const{return sentFrames.load();}
  uint32_t outputErrorCode()const{return outputError.load();}
  uint32_t litPads()const{return desiredLit.load();}
  uint32_t phase()const{return state.load();}
  int bank()const{return selectedBank.load();}
  int knobBank()const{return selectedKnobBank.load();}
  uint32_t droppedEvents()const{return dropped.load();}
  bool hasPreset()const{return presetKnown.load()&&state.load()==jp1::ready&&!cancelled;}
  std::array<uint8_t,192> padMap(){const juce::ScopedLock lock(mutex);return pads;}
  std::array<uint8_t,120> knobMap(){const juce::ScopedLock lock(mutex);return knobs;}
  std::vector<jp1::MidiEvent> takeEvents(){const juce::ScopedLock lock(mutex);std::vector<jp1::MidiEvent> out;out.swap(events);return out;}
  std::array<uint32_t,128> controls(){const juce::ScopedLock lock(mutex);return cc;}
  std::array<float,64> spectrum(){const juce::ScopedLock lock(mutex);return levels;}
  std::atomic<bool> finished{false};
  void run()override{
    jp1::Mapping memory;const auto name="Local\\DRC-JP1-"+juce::Uuid().toString().removeCharacters("-");
    if(!memory.open(name,true)){state=jp1::unavailable;finished=true;return;}
    auto& shared=*memory.data;OwnedChildProcess child;
    const auto executable=juce::File::getSpecialLocation(juce::File::currentExecutableFile).getSiblingFile("jp_pwned_worker.exe");
    juce::StringArray args{executable.getFullPathName(),testPeer?"--offline-peer":captureSpectrum?"--spectrum-shared":"--jp1-shared",name};if(testPeer)args.add(juce::String(testPeer));else if(captureControls)args.add("--controls");
    if(cancelled){state=jp1::stopped;finished=true;return;}
    if(!child.start(args)){state=jp1::unavailable;finished=true;return;}
    double lastPulse=juce::Time::getMillisecondCounterHiRes(),stopAt=0;uint32_t pulse=0;
    while(child.isRunning()){
      const auto now=juce::Time::getMillisecondCounterHiRes();++shared.hostBeat;
      if(cancelled&&stopAt==0){shared.stop=1;shared.frameReady=0;stopAt=now;}
      if(shared.workerBeat!=pulse){pulse=shared.workerBeat;lastPulse=now;}
      if(now-lastPulse>2000||(stopAt&&now-stopAt>2200)){
        child.kill();child.waitForProcessToFinish(500);state=cancelled?jp1::stopped:jp1::timeout;break;
      }
      state=shared.phase.load();selectedBank=int(shared.bank.load());selectedKnobBank=int(shared.knobBank.load());
      sentPackets=shared.rgbPackets.load();sentFrames=shared.rgbFrames.load();outputError=shared.sendError.load();desiredLit=shared.desiredLit.load();
      if(!cancelled){
        const juce::ScopedLock lock(mutex);
        if(shared.presetReady){for(int i=0;i<192;++i)pads[i]=uint8_t(shared.pads[i].load());for(int i=0;i<120;++i)knobs[i]=uint8_t(shared.knobs[i].load());presetKnown=true;}
        shared.requestedBank=desiredBank.load();
        shared.rgbMode=rgbMode.load();
        jp1::MidiEvent event;while(jp1::popEvent(shared,event)){if(events.size()<1024)events.push_back(event);else ++localDropped;}
        dropped=shared.eventDropped.load()+localDropped;
        for(int i=0;i<128;++i)cc[i]=shared.cc[i];
        for(int i=0;i<64;++i)levels[i]=std::bit_cast<float>(shared.spectrum[i].load());
        if(hasFrame&&now-frameUpdated<500)jp1::publish(shared,frame);else shared.frameReady=0;
      }
      wait(20);
    }
    outputError=shared.sendError.load();sentPackets=shared.rgbPackets.load();sentFrames=shared.rgbFrames.load();
    if(state==jp1::ready||state==jp1::reading||state==jp1::starting)state=cancelled?jp1::stopped:(shared.phase.load()>=jp1::disconnected?shared.phase.load():jp1::disconnected);
    presetKnown=false;{const juce::ScopedLock lock(mutex);hasFrame=false;frame={};cc={};pads={};}
    finished=true;
  }
private:
  bool captureControls=false,captureSpectrum=false,hasFrame=false;std::atomic<bool> cancelled{false},presetKnown{false};
  int testPeer=0;
  uint32_t localDropped=0;std::atomic<uint32_t> dropped{0};
  std::atomic<uint32_t> rgbMode{0},sentPackets{0},sentFrames{0},outputError{0},desiredLit{0};
  double frameUpdated=0;
  std::atomic<uint32_t> state{jp1::starting};std::atomic<int> selectedBank{0},selectedKnobBank{0},desiredBank{-1};
  juce::CriticalSection mutex;jp1::Frame frame{};std::array<uint8_t,192> pads{};std::array<uint32_t,128> cc{};
  std::array<float,64> levels{};
  std::array<uint8_t,120> knobs{};std::vector<jp1::MidiEvent> events;
};
}


