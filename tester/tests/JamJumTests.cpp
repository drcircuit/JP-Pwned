// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#include "JamJumProcess.h"


#include "SpectrumAnalyzer.h"
#include "JamJumTester.h"
#include <iostream>
#include <stdexcept>

namespace {
void check(bool condition,const char* what){if(!condition)throw std::runtime_error(what);}
std::vector<uint8_t> load(const juce::File& folder,const char* name){juce::MemoryBlock bytes;check(folder.getChildFile(name).loadFileAsData(bytes),"Fixture missing");auto* start=static_cast<const uint8_t*>(bytes.getData());return {start,start+bytes.getSize()};}
void finished(drc::JamJumProcess& process,int milliseconds){check(process.waitForThreadToExit(milliseconds),"Supervisor did not stop within deadline");check(process.finished,"Worker completion not published");}
}
int main(int argc,char** argv){try{
  check(argc==2,"Fixture directory required");const juce::File folder(argv[1]);using namespace drc;using namespace drc::jp1;
  const auto dump=load(folder,"preset.syx");auto original=preset(dump);check(original.has_value(),"Preset decode failed");
  check(original->colors[0]==0xff6a00&&original->colors[16]==0x00ff00&&original->colors[32]==0x1399ff,"Baseline colors incorrect");
  check(original->pads[0]==9&&original->pads[1]==36&&original->pads[65]==52&&original->pads[129]==68,"Pad map offsets incorrect");
  for(const auto* file:{"color-49.syx","color-266.syx","color-270.syx","color-438.syx","color-441.syx","color-607.syx"}){
    const auto wire=load(folder,file);std::array<uint8_t,54> data{};for(int i=0;i<54;++i)data[i]=unpack(wire,i);std::array<RGB,16> pads{};for(int i=0;i<16;++i)pads[i]=rgb(data,i*3);
    const auto rebuilt=colors(pads,rgb(data,48),rgb(data,51),0);check(std::equal(wire.begin(),wire.end(),rebuilt.begin(),rebuilt.end()),"Captured single-pad packet not reproduced byte for byte");
    const auto all=colors(pads,rgb(data,48),rgb(data,51));const auto raw=rawPacket<62>(all);check(raw[6]==255,"All-pad output still selects Pad 1");unsigned sum=0;for(int i=6;i<62;++i)sum+=raw[i];check((sum&255)==255,"All-pad checksum omits selector");
    const auto captured=rawPacket<62>(wire);for(int i=0;i<61;++i)if(i!=6)check(raw[i]==captured[i],"All-pad output changed another field");
    check(raw[61]==uint8_t(captured[61]+1),"All-pad checksum correction wrong");
  }
  auto state=load(folder,"bank3-724.syx");auto decoded=status(state);check(decoded&&decoded->padBank==2&&decoded->knobBank==2,"Bank selector decode wrong");
  std::array<RGB,16> testPalette{};for(int i=0;i<16;++i)testPalette[i]=RGB(0x102030+i);
  const auto individual=colorUpdates(testPalette,0xabcdef,0x123456,{},true,false);check(individual.size()==16,"Individual output skipped pads");
  for(int i=0;i<16;++i){const auto raw=rawPacket<62>(individual[i]);check(raw[6]==i,"Individual output targets wrong pad");check(raw[7+i*3]==((testPalette[i]>>8)&255)&&raw[8+i*3]==((testPalette[i]>>16)&255)&&raw[9+i*3]==(testPalette[i]&255),"Selected pad RGB is not in its palette slot");unsigned sum=0;for(int n=6;n<62;++n)sum+=raw[n];check((sum&255)==255,"Individual-pad checksum wrong");}
  check(colorUpdates(testPalette,0,0,testPalette,false,false).empty(),"Unchanged individual colors resent");
  auto previousPalette=testPalette;previousPalette[7]=0;auto changes=colorUpdates(testPalette,0,0,previousPalette,false,false);check(changes.size()==1&&rawPacket<62>(changes[0])[6]==7,"Changed-pad update not isolated");
  const auto bulk=colorUpdates(testPalette,0,0,{},true,true);check(bulk.size()==1&&rawPacket<62>(bulk[0])[6]==255,"Bulk trial selector changed");
  const char* bankFiles[]{"bank1-39.syx","bank2-592.syx","bank3-724.syx"};
  for(int bank=0;bank<3;++bank){const auto selected=selectPadBank(*decoded,bank);const auto expected=load(folder,bankFiles[bank]);check(selected&&std::equal(expected.begin(),expected.end(),selected->begin(),selected->end()),"Bank selection differs from independent KuSuite capture");check(status(*selected)->padBank==bank,"Bank decode drift");}
  check(!selectPadBank(*decoded,3)&&!selectPadBank(*decoded,-1),"Out-of-range bank write accepted");
  state[10]=6;check(!status(state),"Corrupt status checksum accepted");state[4]=3;check(!status(state),"Wrong status command accepted");
  for(size_t n=0;n<47;++n)check(!status(std::span(decoded->wire).first(n)),"Truncated status accepted");
  auto badBank=rawPacket<39>(decoded->wire);badBank[8]=3;badBank[38]-=1;check(!status(packPacket(badBank)),"Checksummed invalid bank accepted");
  BankSession session;check(session.next(2,-1,false,0).kind==BankSession::display,"Manual bank unexpectedly changed");session.wroteColors(2);
  check(session.next(2,0,false,10).kind==BankSession::select,"Requested bank not selected");
  check(session.next(2,0,false,100).kind==BankSession::wait,"Color sent before bank confirmation");
  check(session.next(0,0,false,200).kind==BankSession::display,"Confirmed bank did not allow output");session.wroteColors(0);
  check(session.next(0,-1,true,300).kind==BankSession::restore,"Current bank not restored");
  auto next=session.next(0,-1,true,400);check(next.kind==BankSession::select&&next.bank==2,"Hidden touched bank not restored");
  check(session.next(2,-1,true,500).kind==BankSession::restore&&session.next(2,-1,true,600).kind==BankSession::done,"Restore did not finish at original bank");
  BankSession timeoutSession;timeoutSession.next(0,1,false,0);check(timeoutSession.next(0,1,false,901).kind==BankSession::failed,"Unconfirmed bank selection did not time out");
  BankSession returnSession;returnSession.next(0,1,false,0);returnSession.next(1,1,false,100);returnSession.wroteColors(1);returnSession.next(1,-1,true,200);next=returnSession.next(1,-1,true,300);check(next.kind==BankSession::select&&next.bank==0,"Initial bank not restored");
  ColorSweep sweep;sweep.start();sweep.tick(2,0);sweep.tick(2,2000);check(sweep.pad()==0&&sweep.color()==0,"Sweep advanced without confirmed bank");
  double clock=3000;for(int step=0;step<144;++step){check(sweep.bank()==step/48&&sweep.pad()==step/3%16&&sweep.color()==step%3,"Sweep order wrong");const auto frame=sweep.frame();check(std::count_if(frame.begin(),frame.end(),[](auto c){return c!=0;})==1,"Sweep lights more than one pad");sweep.tick(sweep.bank(),clock);sweep.tick(sweep.bank(),clock+601);clock+=700;}check(!sweep.running(),"Sweep did not finish");sweep.start();sweep.stop();check(!sweep.running()&&sweep.frame()==Frame{},"Cancelled sweep retained colors");
  const auto capture=juce::JSON::parse(folder.getChildFile("absolute-knobs.json"));check(capture["events"].size()==726,"Captured knob fixture missing");
  std::array<int,24> previous;previous.fill(-1);int rises=0,falls=0,zeros=0,maxima=0;
  for(const auto& event:*capture["events"].getArray()){const int cc=int(event[0]),value=int(event[1]),index=knobIndex(original->knobs,1,cc,0);check(index>=0&&index<16,"Captured knob not resolved from preset");const auto position=absoluteKnob(value);check(position>=0&&position<=1,"Knob gauge out of range");if(value==0){check(position==0,"Zero position wrong");++zeros;}if(value==127){check(position==1,"Maximum position wrong");++maxima;}if(previous[index]>=0){if(value>previous[index]){check(position>absoluteKnob(previous[index]),"Clockwise knob not increasing");++rises;}if(value<previous[index]){check(position<absoluteKnob(previous[index]),"Anticlockwise knob not decreasing");++falls;}}previous[index]=value;}
  check(rises>100&&falls>100&&zeros>=16&&maxima>=16,"Knob replay lacks full bidirectional sweeps");
  check(knobIndex(original->knobs,1,34,0)==4&&knobIndex(original->knobs,1,45,1)==15&&knobIndex(original->knobs,2,34,0)==-1,"Physical lower knob/channel mapping wrong");
  const auto buttons=juce::JSON::parse(folder.getChildFile("buttons.json"));check(buttons["events"].size()==7,"Button capture missing");
  for(const auto& event:*buttons["events"].getArray())check(int(event[0])==0xb0&&knobIndex(original->knobs,1,int(event[1]),0)==-1,"Transport CC incorrectly drives a knob");
  check(capturedTransport(1,19)==0&&capturedTransport(1,22)==3&&capturedTransport(1,25)==6&&capturedTransport(1,27)==7,"Captured short/long transport labels incorrect");
  check(capturedTransport(2,25)==-1&&capturedTransport(1,26)==-1&&capturedTransport(1,30)==-1,"Unverified channel or CC given a captured transport label");
  for(size_t n=0;n<dump.size();++n)check(!preset(std::span(dump).first(n)),"Truncated preset accepted");
  auto corrupt=dump;corrupt[20]=128;check(!preset(corrupt),"Non-MIDI dump accepted");
  Gate gate;gate.start(0);check(gate.query(0),"Initial query missing");check(!gate.query(1),"Duplicate pending query");check(!gate.take(1),"Frame without reply");
  check(gate.reply({1,2},20)&&gate.take(20),"Valid reply did not authorize frame");check(!gate.take(21),"Reply reused for stale frame");check(!gate.query(99)&&gate.query(100),"Output rate bound failed");
  gate.reset();check(!gate.reply({2,0},110)&&!gate.take(110)&&!gate.query(110),"Disconnected gate accepted stale reply/work");
  gate.start(200);check(gate.query(200)&&!gate.reply({0,0},701),"Late response accepted");check(gate.expired(1701),"Unresponsive device not timed out");
  gate.start(0);gate.query(0);gate.reply({0,0},10);check(!gate.take(161),"Old bank state used for output");
  Shared shared;Frame f{};f.fill(0x123456);Frame read{};check(!receive(shared,read),"Unpublished frame read");publish(shared,f);check(receive(shared,read)&&read==f,"Shared frame transfer failed");shared.frameRevision.fetch_add(1);check(!receive(shared,read),"Torn frame accepted");
  MidiEvent event;event.size=3;event.bytes={0xb0,34,127};for(uint32_t i=0;i<512;++i){event.time=i;check(pushEvent(shared,event),"Event queue filled early");}check(!pushEvent(shared,event)&&shared.eventDropped==1,"Overflow not reported");for(uint32_t i=0;i<512;++i){check(popEvent(shared,event)&&event.time==i&&event.bytes[2]==127,"Event queue reordered/corrupted data");}check(!popEvent(shared,event),"Empty event queue returned data");event.size=100;check(pushEvent(shared,event)&&popEvent(shared,event)&&event.size==100,"Truncated SysEx length lost");
  for(const auto [frequency,expected]:std::array<std::pair<double,int>,4>{{{70,0},{450,1},{2200,2},{10000,3}}}){
    SpectrumAnalyzer analyzer;for(int i=0;i<8192;++i)analyzer.push(float(.5*std::sin(2*std::numbers::pi*frequency*i/48000)),48000);
    const int strongest=int(std::max_element(analyzer.levels.begin(),analyzer.levels.end())-analyzer.levels.begin());check(strongest/16==expected,"Spectrum tone in wrong band");
    for(int i=0;i<8192;++i)analyzer.push(0,48000);check(*std::max_element(analyzer.levels.begin(),analyzer.levels.end())<1e-6,"Spectrum did not settle to silence");
  }
  auto lit=spectrumPads({1,0,.5f,.25f},0,1);check(lit[0]!=0&&lit[12]!=0&&lit[1]==0&&lit[10]==0&&lit[2]!=0&&lit[6]!=0,"Physical bar orientation wrong");
  auto dark=spectrumPads({1,1,1,1},0,0);check(std::all_of(dark.begin(),dark.end(),[](auto n){return n==0;}),"Brightness zero not dark");
  // All subprocess trials use synthetic peers that branch BEFORE device APIs.
  {JamJumProcess process(false,false,1);const auto end=juce::Time::getMillisecondCounter()+2000;while(process.phase()!=ready&&juce::Time::getMillisecondCounter()<end)juce::Thread::sleep(10);check(process.phase()==ready,"Fake peer not ready");process.submit(f);process.cancel();finished(process,2500);check(process.phase()==stopped&&!process.hasPreset(),"Cancellation retained device state");}
  {JamJumProcess process(false,false,2);finished(process,4000);check(process.phase()==timeout&&!process.hasPreset(),"Hung worker not killed/invalidated");}
  {JamJumProcess process(false,false,3);finished(process,2500);check(process.phase()==disconnected&&!process.hasPreset(),"Disconnected peer state retained");}
  {JamJumProcess process(false,false,4);finished(process,2500);check(process.phase()==outputError&&process.outputErrorCode()==21&&!process.hasPreset(),"Driver failure not propagated to host");}
  std::cout<<"JP-1 fixtures, feedback, spectrum, cancellation, timeout and device-loss checks passed. No device APIs used.\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}


