// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <span>
#include <optional>
#include <vector>

namespace drc::jp1 {
using RGB=uint32_t; // 0xRRGGBB; wire order is G,R,B.
using Frame=std::array<RGB,48>;
inline constexpr std::array<int,16> sectionLayout{9,11,13,15,10,12,14,4,5,6,7,8,0,1,2,3};
inline constexpr std::array<uint8_t,10> statusQuery{0xf0,0x78,0x32,0x19,3,0,0,0x40,0x7f,0xf7};
inline constexpr std::array<uint8_t,12> presetQuery{0xf0,0x78,0x32,0x1d,0x0b,0,0,0,0,0x7f,1,0xf7};
// Only captured queries, RGB frames and validated pad-bank changes. No flash saves.
inline bool framed(std::span<const uint8_t> wire,size_t size,std::array<uint8_t,3> command){
  return wire.size()==size&&wire[0]==0xf0&&wire[1]==0x78&&wire[2]==0x32&&wire.back()==0xf7
    &&std::equal(command.begin(),command.end(),wire.begin()+3)
    &&std::all_of(wire.begin()+1,wire.end()-1,[](auto n){return n<128;});
}
inline uint8_t unpack(std::span<const uint8_t> wire,int byte){
  uint8_t value=0;for(int k=0;k<8;++k){int bit=42+byte*8+k;value|=((wire[3+bit/7]>>(bit%7))&1)<<k;}return value;
}
template<size_t N> inline std::array<uint8_t,N> rawPacket(std::span<const uint8_t> wire){
  std::array<uint8_t,N> result{};for(size_t j=0;j<N;++j)for(int k=0;k<8;++k){const auto bit=j*8+k;result[j]|=((wire[1+bit/7]>>(bit%7))&1)<<k;}return result;
}
template<size_t N> inline auto packPacket(const std::array<uint8_t,N>& raw){
  std::array<uint8_t,(N*8+6)/7+2> wire{};wire.front()=0xf0;wire.back()=0xf7;
  for(size_t j=0;j<N;++j)for(int k=0;k<8;++k){const auto bit=j*8+k;wire[1+bit/7]|=((raw[j]>>k)&1)<<(bit%7);}return wire;
}
struct Status {int padBank=0,knobBank=0;std::array<uint8_t,47> wire{};};
inline std::optional<Status> status(std::span<const uint8_t> wire){
  if(!framed(wire,47,{0x41,2,2}))return {};
  const auto raw=rawPacket<39>(wire);unsigned sum=0;for(int i=6;i<39;++i)sum+=raw[i];
  if(raw[0]!=0x78||raw[1]!=0x59||raw[2]!=0x50||raw[3]!=32||raw[4]!=0||raw[5]!=0||(sum&255)!=255)return {};
  const int pad=unpack(wire,1),knob=unpack(wire,2);if(pad>2||knob>2)return {};
  Status result{pad,knob};std::copy(wire.begin(),wire.end(),result.wire.begin());return result;
}
inline std::optional<std::array<uint8_t,47>> selectPadBank(const Status& current,int bank){
  if(bank<0||bank>2||!status(current.wire))return {};
  auto raw=rawPacket<39>(current.wire);raw[8]=uint8_t(bank);unsigned sum=0;for(int i=6;i<38;++i)sum+=raw[i];raw[38]=uint8_t(255-sum);return packPacket(raw);
}
struct Preset {
  std::array<uint8_t,120> knobs{};
  std::array<uint8_t,192> pads{};
  Frame colors{};
  std::array<RGB,3> knobColors{},bankColors{};
};
inline RGB rgb(std::span<const uint8_t> data,int offset){return (RGB(data[offset+1])<<16)|(RGB(data[offset])<<8)|data[offset+2];}
inline std::optional<Preset> preset(std::span<const uint8_t> wire){
  if(!framed(wire,952,{0x1d,0x43,0x33}))return {};
  // Bounds/layout match all 822 bytes of the user's independent .jpp export.
  // The dump's trailing checksum is not yet decoded, unlike the color checksum.
  std::array<uint8_t,822> data{};for(int i=0;i<822;++i)data[i]=unpack(wire,i);
  Preset result;std::copy_n(data.begin(),120,result.knobs.begin());std::copy_n(data.begin()+120,192,result.pads.begin());
  for(int i=0;i<48;++i)result.colors[i]=rgb(data,312+i*3);
  for(int i=0;i<3;++i){result.knobColors[i]=rgb(data,504+i*3);result.bankColors[i]=rgb(data,513+i*3);}
  return result;
}
inline std::array<uint8_t,73> colors(const std::array<RGB,16>& pads,RGB knob,RGB bank,uint8_t selector=0xff){
  std::array<uint8_t,55> data{};
  auto set=[&](int i,RGB c){data[i]=(c>>8)&255;data[i+1]=(c>>16)&255;data[i+2]=c&255;};
  for(int i=0;i<16;++i)set(i*3,pads[i]);set(48,knob);set(51,bank);
  unsigned sum=selector;for(int i=0;i<54;++i)sum+=data[i];data[54]=uint8_t(255-sum);
  std::array<uint8_t,73> wire{};wire[0]=0xf0;wire[1]=0x78;wire[2]=0x32;wire[3]=0x45;wire[4]=0x3a;wire[5]=3;wire.back()=0xf7;
  // Raw byte 6 is the pad selector, NOT a bank. KuSuite's all-color branch
  // writes FF; 0 selects only Pad 1 even though the whole palette is present.
  wire[7]=uint8_t((selector&1)<<6);wire[8]=selector>>1;
  for(int j=0;j<55;++j)for(int k=0;k<8;++k){int bit=42+j*8+k;wire[3+bit/7]|=((data[j]>>k)&1)<<(bit%7);}return wire;
}
inline RGB dim(RGB c,double amount){amount=std::clamp(amount,0.,1.);return (RGB(((c>>16)&255)*amount)<<16)|(RGB(((c>>8)&255)*amount)<<8)|RGB((c&255)*amount);}
inline std::vector<std::array<uint8_t,73>> colorUpdates(const std::array<RGB,16>& pads,RGB knob,RGB bank,const std::array<RGB,16>& previous,bool force,bool bulk){
  std::vector<std::array<uint8_t,73>> result;
  if(bulk){if(force||pads!=previous)result.push_back(colors(pads,knob,bank));return result;}
  for(int i=0;i<16;++i)if(force||pads[i]!=previous[i])result.push_back(colors(pads,knob,bank,uint8_t(i)));
  return result;
}
// Resolve against the saved assignment, not a hard-coded CC range. A duplicated
// assignment in different banks needs the currently confirmed knob bank.
inline int knobIndex(const std::array<uint8_t,120>& map,int channel,int cc,int bank){
  int match=-1,count=0;for(int i=0;i<24;++i)if(map[i*5]+1==channel&&map[i*5+1]==cc){match=i;++count;}
  if(count==1)return match;
  match=-1;count=0;if(bank>=0&&bank<3)for(int i=bank*8;i<bank*8+8;++i)if(map[i*5]+1==channel&&map[i*5+1]==cc){match=i;++count;}
  return count==1?match:-1;
}
inline float absoluteKnob(int value){return float(std::clamp(value,0,127))/127.f;}
// One reply authorizes one frame; late replies/frames cannot accumulate.
class Gate {
public:
  void reset(){connected=false;waiting=false;valid=false;lastBank=-1;lastSend=-1000;}
  void start(double now){reset();connected=true;lastReply=now;}
  bool query(double now){if(!connected||waiting||now-lastSend<100)return false;waiting=true;lastSend=now;return true;}
  bool reply(Status s,double now){if(!connected||!waiting||now-lastSend>500)return false;waiting=false;current=s;lastReply=now;valid=true;return true;}
  bool take(double now){if(!connected||!valid||now-lastReply>150)return false;valid=false;lastBank=current.padBank;return true;}
  bool expired(double now)const{return connected&&now-lastReply>1500;}
  Status current{};int lastBank=-1;
private:
  bool connected=false,waiting=false,valid=false;double lastSend=-1000,lastReply=0;
};
}

