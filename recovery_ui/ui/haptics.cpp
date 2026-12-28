/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include "recovery_ui/ui/haptics.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include <android-base/properties.h>

namespace recovery_ui::ui {
namespace {

constexpr const char* kLedWaveformIndex = "/sys/class/leds/vibrator/waveform_index";
constexpr const char* kLedVmax = "/sys/class/leds/vibrator/vmax";
constexpr const char* kLedBrightness = "/sys/class/leds/vibrator/brightness";
constexpr const char* kLedRtp = "/sys/class/leds/vibrator/rtp";

void WriteSysfs(const char* path, const char* value) {
  const int fd = open(path, O_WRONLY | O_CLOEXEC);
  if (fd < 0) return;
  (void)write(fd, value, std::strlen(value));
  close(fd);
}

bool TestBit(int bit, const uint8_t* array) {
  return (array[bit / 8] & (1u << (bit % 8))) != 0;
}

class HapticsEngine {
 public:
  static HapticsEngine& Instance() {
    static HapticsEngine engine;
    return engine;
  }

  void Perform(HapticEffect effect) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!initialized_) {
      InitLocked();
      initialized_ = true;
    }
    if (!enabled_ || backend_ == Backend::kNone) return;

    if (backend_ == Backend::kOplusLed) {
      PerformOplusLedLocked(effect);
    } else if (backend_ == Backend::kInputFF) {
      PerformInputFFLocked(effect);
    }
  }

 private:
  enum class Backend {
    kNone,
    kOplusLed,
    kInputFF,
  };

  ~HapticsEngine() {
    if (ff_fd_ >= 0) {
      if (ff_effect_id_ >= 0) {
        ioctl(ff_fd_, EVIOCRMFF, ff_effect_id_);
      }
      close(ff_fd_);
      ff_fd_ = -1;
    }
  }

  void InitLocked() {
    const std::string enabled_prop =
        android::base::GetProperty("ro.recovery.haptics.enabled", "1");
    if (enabled_prop == "0" || enabled_prop == "false") {
      enabled_ = false;
      return;
    }

    // 1. OPlus / Awinic LED waveform driver (e.g. aw8697 / oplus_haptic).
    if (access(kLedWaveformIndex, W_OK) == 0 && access(kLedBrightness, W_OK) == 0) {
      has_led_vmax_ = (access(kLedVmax, W_OK) == 0);
      has_led_rtp_ = (access(kLedRtp, W_OK) == 0);
      backend_ = Backend::kOplusLed;
      return;
    }

    // 2. Qualcomm / Linux EV_FF haptics driver (qcom-hv-haptics / qti-haptics).
    DIR* dp = opendir("/dev/input");
    if (!dp) return;
    while (dirent* entry = readdir(dp)) {
      if (std::strncmp(entry->d_name, "event", 5) != 0) continue;
      const std::string path = std::string("/dev/input/") + entry->d_name;
      const int fd = open(path.c_str(), O_RDWR | O_CLOEXEC);
      if (fd < 0) continue;

      char name[128] = {};
      if (ioctl(fd, EVIOCGNAME(sizeof(name)), name) < 0) {
        close(fd);
        continue;
      }
      if (std::strcmp(name, "qcom-hv-haptics") != 0 && std::strcmp(name, "qti-haptics") != 0) {
        close(fd);
        continue;
      }

      uint8_t ff_bits[FF_CNT / 8 + 1] = {};
      if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof(ff_bits)), ff_bits) >= 0 &&
          (TestBit(FF_CONSTANT, ff_bits) || TestBit(FF_PERIODIC, ff_bits))) {
        ff_fd_ = fd;
        ff_supports_custom_ = TestBit(FF_CUSTOM, ff_bits) && TestBit(FF_PERIODIC, ff_bits);
        ff_supports_gain_ = TestBit(FF_GAIN, ff_bits);
        backend_ = Backend::kInputFF;
        break;
      }
      close(fd);
    }
    closedir(dp);
    // 3. Unknown raw vibrators without waveform or gain control remain intentionally silent.
  }

  void PerformOplusLedLocked(HapticEffect effect) {
    const char* vmax = "2500";
    const char* index = "1";
    switch (effect) {
      case HapticEffect::kTick:
        vmax = "1400";
        index = "1";
        break;
      case HapticEffect::kClick:
        vmax = "2500";
        index = "1";
        break;
      case HapticEffect::kHeavyClick:
        vmax = "2500";
        index = "4";
        break;
    }

    if (has_led_rtp_) WriteSysfs(kLedRtp, "0");
    if (has_led_vmax_) WriteSysfs(kLedVmax, vmax);
    WriteSysfs(kLedWaveformIndex, index);
    WriteSysfs(kLedBrightness, "1");
    if (has_led_rtp_) WriteSysfs(kLedRtp, "0");
  }

  void PerformInputFFLocked(HapticEffect effect) {
    if (ff_fd_ < 0) return;

    int16_t custom_effect_id = 0;
    uint16_t gain = 0x4800;
    int16_t level = 0x3200;
    uint16_t duration_ms = 14;
    switch (effect) {
      case HapticEffect::kTick:
        custom_effect_id = 2;
        gain = 0x3400;
        level = 0x2600;
        duration_ms = 10;
        break;
      case HapticEffect::kClick:
        custom_effect_id = 0;
        gain = 0x4c00;
        level = 0x3400;
        duration_ms = 15;
        break;
      case HapticEffect::kHeavyClick:
        custom_effect_id = 5;
        gain = 0x6800;
        level = 0x4800;
        duration_ms = 22;
        break;
    }

    if (ff_supports_gain_) {
      struct input_event ie {};
      ie.type = EV_FF;
      ie.code = FF_GAIN;
      ie.value = gain;
      (void)write(ff_fd_, &ie, sizeof(ie));
    }

    struct ff_effect ff {};
    ff.id = ff_effect_id_;
    ff.replay.delay = 0;

    bool uploaded = false;
    if (ff_supports_custom_) {
      int16_t custom_data[3] = {custom_effect_id, 0, 0};
      ff.type = FF_PERIODIC;
      ff.u.periodic.waveform = FF_CUSTOM;
      ff.u.periodic.magnitude = level;
      ff.u.periodic.custom_data = custom_data;
      ff.u.periodic.custom_len = 3;
      if (ioctl(ff_fd_, EVIOCSFF, &ff) == 0) {
        uploaded = true;
      } else {
        // Driver expects custom PCM effect_stream; fall back permanently to gentle short constant.
        ff_supports_custom_ = false;
      }
    }

    if (!uploaded) {
      ff = {};
      ff.id = ff_effect_id_;
      ff.type = FF_CONSTANT;
      ff.u.constant.level = level;
      ff.replay.length = duration_ms;
      ff.replay.delay = 0;
      if (ioctl(ff_fd_, EVIOCSFF, &ff) != 0) {
        ff_effect_id_ = -1;
        return;
      }
    }

    ff_effect_id_ = ff.id;
    struct input_event play {};
    play.type = EV_FF;
    play.code = static_cast<uint16_t>(ff_effect_id_);
    play.value = 1;
    (void)write(ff_fd_, &play, sizeof(play));
  }

  std::mutex mutex_;
  bool initialized_ = false;
  bool enabled_ = true;
  Backend backend_ = Backend::kNone;

  bool has_led_vmax_ = false;
  bool has_led_rtp_ = false;

  int ff_fd_ = -1;
  int ff_effect_id_ = -1;
  bool ff_supports_custom_ = false;
  bool ff_supports_gain_ = false;
};

}  // namespace

void Haptics::Perform(HapticEffect effect) {
  HapticsEngine::Instance().Perform(effect);
}

}  // namespace recovery_ui::ui
