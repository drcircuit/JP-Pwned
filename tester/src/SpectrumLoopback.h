// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#pragma once
#include "JamJumShared.h"
#include "SpectrumAnalyzer.h"
#include <bit>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ksmedia.h>
#include <wrl/client.h>
#endif

namespace drc {
inline int runSpectrumLoopback(jp1::Shared& shared){
#if JUCE_WINDOWS
  using Microsoft::WRL::ComPtr;
  struct Apartment {HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);~Apartment(){if(SUCCEEDED(result))CoUninitialize();}} apartment;
  if(FAILED(apartment.result)){shared.phase=jp1::unavailable;return 4;}
  ComPtr<IMMDeviceEnumerator> enumerator;ComPtr<IMMDevice> device;ComPtr<IAudioClient> client;ComPtr<IAudioCaptureClient> capture;
  auto fail=[&]{shared.phase=jp1::unavailable;return 4;};
  if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&enumerator))))return fail();
  if(FAILED(enumerator->GetDefaultAudioEndpoint(eRender,eMultimedia,&device)))return fail();
  if(FAILED(device->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf()))))return fail();
  struct Format {WAVEFORMATEX* value=nullptr;~Format(){CoTaskMemFree(value);}} format;
  if(FAILED(client->GetMixFormat(&format.value)))return fail();const auto& f=*format.value;
  bool floating=f.wFormatTag==WAVE_FORMAT_IEEE_FLOAT,pcm=f.wFormatTag==WAVE_FORMAT_PCM;
  if(f.wFormatTag==WAVE_FORMAT_EXTENSIBLE&&f.cbSize>=22){const auto& ex=*reinterpret_cast<WAVEFORMATEXTENSIBLE*>(format.value);floating=ex.SubFormat==KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;pcm=ex.SubFormat==KSDATAFORMAT_SUBTYPE_PCM;}
  if((!floating&&!pcm)||(floating&&f.wBitsPerSample!=32)||(pcm&&f.wBitsPerSample!=16&&f.wBitsPerSample!=24&&f.wBitsPerSample!=32)||f.nChannels<1||f.nChannels>32||f.nBlockAlign!=f.nChannels*f.wBitsPerSample/8)return fail();
  if(FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED,AUDCLNT_STREAMFLAGS_LOOPBACK,1000000,0,format.value,nullptr)))return fail();
  if(FAILED(client->GetService(IID_PPV_ARGS(&capture)))||FAILED(client->Start()))return fail();
  shared.phase=jp1::ready;SpectrumAnalyzer analyzer;double lastHost=juce::Time::getMillisecondCounterHiRes(),lastAudio=lastHost,lastPublish=0;auto beat=shared.hostBeat.load();
  auto sample=[&](const BYTE* p){
    if(floating){float value;std::memcpy(&value,p,4);return value;}
    if(f.wBitsPerSample==16){int16_t value;std::memcpy(&value,p,2);return value/32768.f;}
    if(f.wBitsPerSample==24){int32_t value=(int32_t(p[0])<<8)|(int32_t(p[1])<<16)|(int32_t(p[2])<<24);return value/2147483648.f;}
    int32_t value;std::memcpy(&value,p,4);return value/2147483648.f;
  };
  bool failed=false;
  while(!shared.stop){
    const auto now=juce::Time::getMillisecondCounterHiRes();++shared.workerBeat;
    if(shared.hostBeat.load()!=beat){beat=shared.hostBeat.load();lastHost=now;}
    if(now-lastHost>2000){shared.phase=jp1::timeout;break;}
    UINT32 available=0;auto result=capture->GetNextPacketSize(&available);if(FAILED(result)){failed=true;break;}
    // Bound work between heartbeats, even with a continuously full loopback buffer.
    for(int packet=0;available&&packet<16;++packet){
      BYTE* bytes=nullptr;UINT32 frames=0;DWORD flags=0;
      if(FAILED(capture->GetBuffer(&bytes,&frames,&flags,nullptr,nullptr))){failed=true;break;}
      if(flags&AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)analyzer=SpectrumAnalyzer{};
      for(UINT32 frame=0;frame<frames;++frame){float mono=0;if(!(flags&AUDCLNT_BUFFERFLAGS_SILENT))for(int channel=0;channel<f.nChannels;++channel)mono+=sample(bytes+frame*f.nBlockAlign+channel*f.wBitsPerSample/8);analyzer.push(mono/f.nChannels,f.nSamplesPerSec);}
      capture->ReleaseBuffer(frames);lastAudio=now;
      if(FAILED(capture->GetNextPacketSize(&available))){failed=true;break;}
    }
    if(failed)break;
    if(now-lastAudio>200)analyzer.levels.fill(0);
    if(now-lastPublish>=30){for(int i=0;i<64;++i)shared.spectrum[i]=std::bit_cast<uint32_t>(analyzer.levels[i]);++shared.audioRevision;lastPublish=now;}
    juce::Thread::sleep(10);
  }
  client->Stop();shared.phase=failed?jp1::disconnected:jp1::stopped;return failed?5:0;
#else
  shared.phase=jp1::unavailable;return 4;
#endif
}
}

