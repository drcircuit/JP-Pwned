// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#pragma once
#include "JamJumProtocol.h"

namespace drc::jp1 {
// Reference labels from the performer's captured preset, not universal MIDI
// meanings. Unrecognized channels/CCs remain visible in the raw event log.
inline int capturedTransport(int channel,int cc){
  if(channel!=1)return -1;if(cc>=19&&cc<=24)return cc-19;
  return cc==25?6:cc==27?7:-1;
}
inline constexpr std::array<const char*,8> transportNames{"PREV","BT","NEXT","PLAY","STOP","RECORD","PREV HOLD","PLAY HOLD"};
inline constexpr std::array<int,8> transportCC{19,20,21,22,23,24,25,27};
// Device I/O stays outside this deterministic state machine. Every step needs a
// fresh validated status response; changing banks never authorizes a color write.
class BankSession {
public:
  enum Kind {wait,display,select,restore,done,failed};
  struct Action {Kind kind;int bank=-1;};
  Action next(int bank,int requested,bool stopping,double now){
    if(bank<0||bank>2)return {failed};if(initial<0)initial=bank;
    if(pending>=0){if(bank!=pending)return {now-deadline>=0?failed:wait};pending=-1;}
    if(stopping){
      if(touched&(1<<bank)){touched&=~(1<<bank);return {restore,bank};}
      for(int b=0;b<3;++b)if(touched&(1<<b))return change(b,now);
      if(switched&&bank!=initial)return change(initial,now);
      return {done};
    }
    if(requested>=0&&requested<3&&requested!=bank)return change(requested,now);
    return {display,bank};
  }
  void wroteColors(int bank){if(bank>=0&&bank<3)touched|=1<<bank;}
private:
  int initial=-1,pending=-1,touched=0;double deadline=0;bool switched=false;
  Action change(int bank,double now){pending=bank;deadline=now+900;switched=true;return {select,bank};}
};

class ColorSweep {
public:
  void start(){step=0;since=-1;active=true;}
  void stop(){active=false;}
  bool running()const{return active;}
  int bank()const{return step/48;}
  int pad()const{return step/3%16;}
  int color()const{return step%3;}
  void tick(int confirmedBank,double now){
    if(!active)return;if(confirmedBank!=bank()){since=-1;return;}
    if(since<0){since=now;return;}
    if(now-since<600)return;
    if(++step==144){active=false;step=143;}since=-1;
  }
  Frame frame(double brightness=1)const{
    Frame out{};if(active){constexpr RGB colors[]{0xff0000,0x00ff00,0x0000ff};out[bank()*16+pad()]=dim(colors[color()],brightness);}return out;
  }
private:
  int step=0;double since=-1;bool active=false;
};
}

