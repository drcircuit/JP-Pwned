// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#include "OwnedChildProcess.h"
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace drc {
#if JUCE_WINDOWS
struct OwnedChildProcess::Impl {
  HANDLE job=nullptr,process=nullptr;
  ~Impl(){if(job)CloseHandle(job);if(process)CloseHandle(process);}
};
namespace {
std::wstring argument(const juce::String& text){
  // Windows CRT argv quoting. Every argument is quoted, including empty strings
  // and trailing backslashes; shell metacharacters have no special meaning.
  std::wstring result=L"\"";size_t slashes=0;
  for(wchar_t c:std::wstring(text.toWideCharPointer())){
    if(c==L'\\'){++slashes;continue;}
    result.append(c==L'"'?slashes*2+1:slashes,L'\\');slashes=0;result+=c;
  }
  result.append(slashes*2,L'\\');result+=L'"';return result;
}
struct Attributes {
  std::vector<unsigned char> bytes;
  LPPROC_THREAD_ATTRIBUTE_LIST list=nullptr;
  ~Attributes(){if(list)DeleteProcThreadAttributeList(list);}
};
}
OwnedChildProcess::OwnedChildProcess()=default;
OwnedChildProcess::~OwnedChildProcess()=default;
bool OwnedChildProcess::start(const juce::StringArray& args){
  if(isRunning()){lastError="An owned worker is already running.";return false;}
  impl.reset();lastError={};
  if(args.isEmpty()||!juce::File::isAbsolutePath(args[0])||!juce::File(args[0]).existsAsFile()){lastError="Worker executable must be an existing absolute path.";return false;}
  std::wstring command;for(const auto& a:args){if(!command.empty())command+=L' ';command+=argument(a);}
  if(command.size()>=32767){lastError="Worker command line exceeds the Windows length limit.";return false;}
  impl=std::make_unique<Impl>();
  const auto fail=[&](const char* operation){const auto code=GetLastError();lastError=juce::String(operation)+" (Windows error "+juce::String(code)+"). Worker was not allowed to run without lifetime protection.";impl.reset();return false;};
  impl->job=CreateJobObjectW(nullptr,nullptr);if(!impl->job)return fail("Cannot create worker job");
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if(!SetInformationJobObject(impl->job,JobObjectExtendedLimitInformation,&limits,sizeof(limits)))return fail("Cannot configure worker lifetime");
  // JOB_LIST avoids the orphan gap between creating a process and assigning it
  // to a job. Windows establishes membership before any child code can run.
  HANDLE job=impl->job;Attributes attributes;SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);
  if(size==0)return fail("Cannot size worker process attributes");
  attributes.bytes.resize(size);auto* list=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.bytes.data());
  if(!InitializeProcThreadAttributeList(list,1,0,&size))return fail("Cannot initialize worker process attributes");attributes.list=list;
  if(!UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_JOB_LIST,&job,sizeof(HANDLE),nullptr,nullptr))return fail("Cannot attach worker lifetime protection");
  STARTUPINFOEXW startup{};startup.StartupInfo.cb=sizeof(startup);startup.lpAttributeList=list;PROCESS_INFORMATION process{};
  if(!CreateProcessW(args[0].toWideCharPointer(),command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_SUSPENDED|EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&startup.StartupInfo,&process))return fail("Cannot create protected worker");
  impl->process=process.hProcess;
  const auto resumed=ResumeThread(process.hThread);const auto resumeError=GetLastError();CloseHandle(process.hThread);
  if(resumed==DWORD(-1)){SetLastError(resumeError);return fail("Cannot resume protected worker");}
  return true;
}
bool OwnedChildProcess::isRunning()const{return impl&&impl->process&&WaitForSingleObject(impl->process,0)==WAIT_TIMEOUT;}
bool OwnedChildProcess::waitForProcessToFinish(int timeoutMs)const{return !impl||!impl->process||WaitForSingleObject(impl->process,timeoutMs<0?INFINITE:DWORD(timeoutMs))==WAIT_OBJECT_0;}
bool OwnedChildProcess::kill(){return impl&&impl->job&&TerminateJobObject(impl->job,1)!=FALSE;}
juce::uint32 OwnedChildProcess::getExitCode()const{DWORD code=0;if(impl&&impl->process)GetExitCodeProcess(impl->process,&code);return code;}
#else
struct OwnedChildProcess::Impl {juce::ChildProcess child;~Impl(){if(child.isRunning()){child.kill();child.waitForProcessToFinish(2000);}}};
OwnedChildProcess::OwnedChildProcess()=default;
OwnedChildProcess::~OwnedChildProcess()=default;
bool OwnedChildProcess::start(const juce::StringArray& args){if(isRunning()){lastError="Worker already running.";return false;}impl=std::make_unique<Impl>();if(!impl->child.start(args,0)){lastError="Could not start worker.";return false;}lastError={};return true;}
bool OwnedChildProcess::isRunning()const{return impl&&impl->child.isRunning();}
bool OwnedChildProcess::waitForProcessToFinish(int ms)const{return !impl||impl->child.waitForProcessToFinish(ms);}
bool OwnedChildProcess::kill(){return impl&&impl->child.kill();}
juce::uint32 OwnedChildProcess::getExitCode()const{return impl?impl->child.getExitCode():0;}
#endif
}

