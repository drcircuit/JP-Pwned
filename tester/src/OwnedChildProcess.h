// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (c) 2026 JP-Pwned contributors
#pragma once
#include <juce_core/juce_core.h>

namespace drc {
// A worker belongs to its host. On Windows 10+, a non-inherited, unnamed job
// is attached at process creation and kills the process tree when its owner dies.
// No shell, inherited application handles, output pipes or visible console.
class OwnedChildProcess {
public:
  OwnedChildProcess();
  ~OwnedChildProcess();
  bool start(const juce::StringArray& arguments);
  bool isRunning() const;
  bool waitForProcessToFinish(int timeoutMs) const;
  bool kill();
  juce::uint32 getExitCode() const;
  juce::String error() const{return lastError;}
private:
  struct Impl;
  std::unique_ptr<Impl> impl;
  juce::String lastError;
  JUCE_DECLARE_NON_COPYABLE(OwnedChildProcess)
};
}

