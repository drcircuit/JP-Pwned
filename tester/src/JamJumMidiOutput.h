// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#pragma once
#include <juce_core/juce_core.h>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <array>
#include <span>

namespace drc::jp1 {
// Used only inside the disposable worker. Unlike JUCE's void sendMessageNow,
// this reports WinMM rejection/completion. Completion is not an LED acknowledgement.
class CheckedMidiOutput {
public:
  static constexpr uint32_t completionTimeout=0x10000;
  bool open(const juce::String& name){
    int selected=-1;
    for(UINT i=0;i<midiOutGetNumDevs();++i){MIDIOUTCAPSW caps{};if(midiOutGetDevCapsW(i,&caps,sizeof(caps))==MMSYSERR_NOERROR&&name==juce::String(caps.szPname)){if(selected>=0){error=MMSYSERR_BADDEVICEID;return false;}selected=int(i);}}
    if(selected<0){error=MMSYSERR_BADDEVICEID;return false;}
    error=midiOutOpen(&handle,UINT(selected),0,0,CALLBACK_NULL);return error==MMSYSERR_NOERROR;
  }
  bool send(std::span<const uint8_t> bytes){
    if(error||!handle)return false;
    if(bytes.empty()||bytes.size()>packet->bytes.size()){error=MMSYSERR_INVALPARAM;return false;}
    std::copy(bytes.begin(),bytes.end(),packet->bytes.begin());packet->header={};
    auto& h=packet->header;h.lpData=reinterpret_cast<LPSTR>(packet->bytes.data());h.dwBufferLength=h.dwBytesRecorded=DWORD(bytes.size());
    error=midiOutPrepareHeader(handle,&h,sizeof(h));if(error)return false;prepared=true;
    error=midiOutLongMsg(handle,&h,sizeof(h));
    if(!error){const auto began=juce::Time::getMillisecondCounter();while((h.dwFlags&MHDR_DONE)==0){if(juce::Time::getMillisecondCounter()-began>400){error=completionTimeout;break;}Sleep(1);}}
    if(!error){error=midiOutUnprepareHeader(handle,&h,sizeof(h));if(!error)prepared=false;}
    return error==0;
  }
  ~CheckedMidiOutput(){
    if(!handle)return;
    if(prepared){
      // Never free a buffer still owned by the driver. A stalled teardown is
      // bounded by the host's worker watchdog, and process exit releases it.
      if((packet->header.dwFlags&MHDR_DONE)==0)midiOutReset(handle);
      if(midiOutUnprepareHeader(handle,&packet->header,sizeof(MIDIHDR))!=MMSYSERR_NOERROR)packet.release();
    }
    midiOutClose(handle);
  }
  uint32_t error=0;
private:
  struct Packet {std::array<uint8_t,1024> bytes{};MIDIHDR header{};};
  HMIDIOUT handle=nullptr;std::unique_ptr<Packet> packet=std::make_unique<Packet>();bool prepared=false;
};
}
#endif

