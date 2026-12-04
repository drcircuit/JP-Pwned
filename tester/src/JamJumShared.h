// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#pragma once
#include "JamJumProtocol.h"
#include <juce_core/juce_core.h>
#include <atomic>

namespace drc::jp1 {
enum Phase:uint32_t {starting,reading,ready,disconnected,unavailable,timeout,stopped,invalidPreset,outputError};
inline const char* phaseText(uint32_t phase){switch(phase){
  case starting:return "Starting isolated JP-1 connection";case reading:return "Reading controller colors and bank state";
  case ready:return "Connected";case disconnected:return "Controller disconnected. Reconnect manually when ready.";
  case unavailable:return "Expected JP-1 ports are missing, ambiguous or busy.";case timeout:return "Controller stopped responding. Helper stopped; reconnect manually.";
  case stopped:return "Disconnected";case outputError:return "MIDI output failed; see driver error below.";default:return "Could not read the current JP-1 preset. No colors sent.";
}}
// Windows x64, same-version host and helper. Every shared field is atomic;
// seqlocks only provide consistent snapshots, never permit non-atomic races.
struct MidiEvent {uint32_t time=0,size=0;std::array<uint8_t,32> bytes{};};
struct SharedEvent {std::atomic<uint32_t> time{0},size{0};std::array<std::atomic<uint32_t>,32> bytes{};};
struct Shared {
  std::atomic<uint32_t> magic{0x4a503103},hostBeat{0},workerBeat{0},stop{0},phase{starting},bank{0},knobBank{0},presetReady{0};
  std::atomic<int32_t> requestedBank{-1};
  std::atomic<uint32_t> frameRevision{0},frameReady{0};
  std::array<std::atomic<uint32_t>,48> frame{};
  std::array<std::atomic<uint32_t>,192> pads{};
  std::array<std::atomic<uint32_t>,120> knobs{};
  // Last CC per number, including channel and sequence; demo reads only primary input.
  std::array<std::atomic<uint32_t>,128> cc{};
  std::array<std::atomic<uint32_t>,64> spectrum{};
  std::atomic<uint32_t> audioRevision{0};
  // Single primary-input producer, single supervisor consumer. Full queues drop
  // the new event and report it; never overwrite a slot while it is being read.
  std::array<SharedEvent,512> events{};
  std::atomic<uint32_t> eventWrite{0},eventRead{0},eventDropped{0};
  // 0: individual pad selectors, 1: KuSuite all-pad selector FF.
  std::atomic<uint32_t> rgbMode{0},rgbPackets{0},rgbFrames{0},sendError{0},desiredLit{0};
};
static_assert(std::atomic<uint32_t>::is_always_lock_free);
inline bool pushEvent(Shared& s,const MidiEvent& event){
  const auto write=s.eventWrite.load();if(write-s.eventRead.load()>=s.events.size()){++s.eventDropped;return false;}
  auto& slot=s.events[write%s.events.size()];slot.time=event.time;slot.size=event.size;
  for(size_t i=0;i<std::min<size_t>(event.size,event.bytes.size());++i)slot.bytes[i]=event.bytes[i];s.eventWrite=write+1;return true;
}
inline bool popEvent(Shared& s,MidiEvent& event){
  const auto read=s.eventRead.load();if(read==s.eventWrite.load())return false;
  const auto& slot=s.events[read%s.events.size()];event.time=slot.time;event.size=slot.size;
  for(size_t i=0;i<std::min<size_t>(event.size,event.bytes.size());++i)event.bytes[i]=uint8_t(slot.bytes[i].load());s.eventRead=read+1;return true;
}
inline void publish(Shared& s,const Frame& frame){s.frameRevision.fetch_add(1);for(int i=0;i<48;++i)s.frame[i]=frame[i];s.frameRevision.fetch_add(1);s.frameReady=1;}
inline bool receive(Shared& s,Frame& frame){if(!s.frameReady)return false;const auto before=s.frameRevision.load();if(before&1)return false;for(int i=0;i<48;++i)frame[i]=s.frame[i];return before==s.frameRevision.load();}
class Mapping {
public:
  Shared* data=nullptr;
  bool open(const juce::String& name,bool owner);
  ~Mapping();
private:
  void* handle=nullptr;
};
}

