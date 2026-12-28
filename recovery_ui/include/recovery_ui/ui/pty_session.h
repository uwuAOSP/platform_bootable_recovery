/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <sys/types.h>

#include <atomic>
#include <functional>
#include <string_view>
#include <thread>

#include "recovery_ui/ui/terminal_page.h"

namespace recovery_ui::ui {

class PtySession {
 public:
  PtySession() = default;
  ~PtySession();

  PtySession(const PtySession&) = delete;
  PtySession& operator=(const PtySession&) = delete;

  bool Start(TerminalBuffer* buffer, int rows, int cols, std::function<void()> on_output);
  void Write(std::string_view bytes);
  void Resize(int rows, int cols);
  void Stop();
  bool IsRunning() const {
    return running_.load();
  }

 private:
  int master_fd_ = -1;
  pid_t child_pid_ = -1;
  std::atomic<bool> running_{false};
  std::thread reader_thread_;
};

}  // namespace recovery_ui::ui
