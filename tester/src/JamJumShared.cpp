// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#include "JamJumShared.h"
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace drc::jp1 {
bool Mapping::open(const juce::String& name,bool owner){
#if JUCE_WINDOWS
  if(handle||!name.startsWith("Local\\DRC-JP1-")||name.length()>100)return false;
  handle=owner?CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),name.toWideCharPointer()):OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name.toWideCharPointer());
  if(!handle)return false;
  if(owner&&GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(handle);handle=nullptr;return false;}
  data=static_cast<Shared*>(MapViewOfFile(handle,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared)));
  if(!data)return false;if(owner)new(data) Shared;return data->magic==0x4a503103;
#else
  return false;
#endif
}
Mapping::~Mapping(){
#if JUCE_WINDOWS
  if(data)UnmapViewOfFile(data);if(handle)CloseHandle(handle);
#endif
}
}

