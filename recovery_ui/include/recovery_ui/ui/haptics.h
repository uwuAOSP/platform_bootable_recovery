/*
 * SPDX-FileCopyrightText: The uwuAOSP Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

namespace recovery_ui::ui {

enum class HapticEffect {
  kTick,        // Subtle, crisp feedback for virtual keyboard keys and match jumps.
  kClick,       // Standard UI button / card / navigation tap.
  kHeavyClick,  // Deliberate confirmation / warning / destructive action tap.
};

// Zero-config recovery haptic feedback supporting OPlus/Awinic LED waveform drivers and
// Qualcomm EV_FF (qcom-hv-haptics / qti-haptics). Stays silent on raw ERM/unknown motors.
class Haptics {
 public:
  static void Perform(HapticEffect effect);
};

}  // namespace recovery_ui::ui
