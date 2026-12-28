/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/pty_session.h"

#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

#include <cstring>

namespace recovery_ui::ui {
namespace {

const char* FindShellPath() {
  static constexpr const char* kCandidates[] = {
      "/system/bin/sh",
      "/sbin/sh",
      "/bin/sh",
  };
  for (const char* path : kCandidates) {
    if (access(path, X_OK) == 0) return path;
  }
  return "/bin/sh";
}

}  // namespace

PtySession::~PtySession() {
  Stop();
}

bool PtySession::Start(TerminalBuffer* buffer, int rows, int cols,
                       std::function<void()> on_output) {
  Stop();
  if (!buffer) return false;

  int master = posix_openpt(O_RDWR | O_NOCTTY);
  if (master < 0) return false;
  if (grantpt(master) != 0 || unlockpt(master) != 0) {
    close(master);
    return false;
  }

  const char* slave_name = ptsname(master);
  if (!slave_name) {
    close(master);
    return false;
  }

  // Keep master fd closed in child.
  fcntl(master, F_SETFD, FD_CLOEXEC);

  winsize ws{};
  ws.ws_row = static_cast<unsigned short>(rows > 0 ? rows : 24);
  ws.ws_col = static_cast<unsigned short>(cols > 0 ? cols : 48);
  ioctl(master, TIOCSWINSZ, &ws);

  const pid_t pid = fork();
  if (pid < 0) {
    close(master);
    return false;
  }

  if (pid == 0) {
    setsid();
    int slave = open(slave_name, O_RDWR);
    if (slave < 0) _exit(127);
    ioctl(slave, TIOCSCTTY, 0);
    ioctl(slave, TIOCSWINSZ, &ws);

    dup2(slave, STDIN_FILENO);
    dup2(slave, STDOUT_FILENO);
    dup2(slave, STDERR_FILENO);
    if (slave > STDERR_FILENO) close(slave);

    setenv("TERM", "xterm-256color", 1);
    // Prevent Android /system/etc/mkshrc from overriding PS1 or injecting stock prompts on TAB.
    setenv("ENV", "/dev/null", 1);
#ifdef __ANDROID__
    // mksh requires \x01\r prefix + \x01 delimiters around non-printing ANSI escapes so line
    // editing (Backspace, arrows, TAB completion) computes exact visible prompt width.
    setenv("PS1",
           "\x01\r\x01\x1b[38;2;105;0;5m\x01\xee\x82\xb6"
           "\x01\x1b[48;2;105;0;5;38;2;255;218;214m\x01#"
           "\x01\x1b[38;2;105;0;5;48;2;141;227;253m\x01\xee\x82\xb4"
           "\x01\x1b[48;2;141;227;253;38;2;0;50;88m\x01 $PWD"
           "\x01\x1b[0;38;2;141;227;253m\x01\xee\x82\xb4"
           "\x01\x1b[0m\x01 ",
           1);
#else
    // uwuTerminal-synced rounded pill root prompt (no Android icon, no trailing arrow).
    setenv("PS1",
           "\x1b[38;2;105;0;5m\xee\x82\xb6"
           "\x1b[48;2;105;0;5;38;2;255;218;214m#"
           "\x1b[38;2;105;0;5;48;2;141;227;253m\xee\x82\xb4"
           "\x1b[48;2;141;227;253;38;2;0;50;88m $PWD"
           "\x1b[0;38;2;141;227;253m\xee\x82\xb4"
           "\x1b[0m ",
           1);
#endif
    const char* shell = FindShellPath();
    execl(shell, shell, "-i", nullptr);
    _exit(127);
  }

  master_fd_ = master;
  child_pid_ = pid;
  running_.store(true);

  reader_thread_ = std::thread([this, buffer, cb = std::move(on_output)]() {
    char buf[1024];
    while (running_.load()) {
      const ssize_t n = read(master_fd_, buf, sizeof(buf));
      if (n <= 0) break;
      buffer->Feed(buf, static_cast<size_t>(n));
      if (cb) cb();
    }
    running_.store(false);
    if (cb) cb();
  });

  return true;
}

void PtySession::Write(std::string_view bytes) {
  if (master_fd_ < 0 || bytes.empty()) return;
  const char* p = bytes.data();
  size_t remaining = bytes.size();
  while (remaining > 0) {
    const ssize_t n = write(master_fd_, p, remaining);
    if (n <= 0) break;
    p += n;
    remaining -= static_cast<size_t>(n);
  }
}

void PtySession::Resize(int rows, int cols) {
  if (master_fd_ < 0 || rows <= 0 || cols <= 0) return;
  winsize ws{};
  ws.ws_row = static_cast<unsigned short>(rows);
  ws.ws_col = static_cast<unsigned short>(cols);
  ioctl(master_fd_, TIOCSWINSZ, &ws);
}

void PtySession::Stop() {
  running_.store(false);
  if (child_pid_ > 0) {
    kill(child_pid_, SIGHUP);
  }
  if (master_fd_ >= 0) {
    close(master_fd_);
    master_fd_ = -1;
  }
  if (reader_thread_.joinable()) {
    reader_thread_.join();
  }
  if (child_pid_ > 0) {
    int status = 0;
    if (waitpid(child_pid_, &status, WNOHANG) == 0) {
      kill(child_pid_, SIGKILL);
      waitpid(child_pid_, &status, 0);
    }
    child_pid_ = -1;
  }
}

}  // namespace recovery_ui::ui
