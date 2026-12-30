/*
 * Copyright (C) 2011 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef RECOVERY_SCREEN_UI_H
#define RECOVERY_SCREEN_UI_H

#include <stdio.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "recovery_ui/ui/fastbootd_page.h"
#include "recovery_ui/ui/menu_page.h"
#include "recovery_ui/ui/theme.h"
#include "ui.h"

// From minui/minui.h.
class GRSurface;

class TextMenu;

// Interface for classes that maintain the menu selection and display.
class Menu {
 public:
  virtual ~Menu() = default;
  // Returns the current menu selection.
  int selection() const;
  virtual TextMenu* AsTextMenu() {
    return nullptr;
  }
  // Sets the current selection to |sel|. Handle the overflow cases depending on if the menu is
  // scrollable.
  virtual int Select(int sel) = 0;
  // Select by index within the currently visible items.
  // Matches Select() if not scrollable
  virtual int SelectVisible(int relative_sel) = 0;
  // Scroll the menu by updown, if scrollable
  virtual int Scroll(int updown) = 0;
  virtual size_t ItemsCount() const = 0;
  virtual bool IsMain() const = 0;

 protected:
  explicit Menu(size_t initial_selection);
  // Current menu selection.
  int selection_;
};

// This class uses strings as the menu header and items.
class TextMenu : public Menu {
 public:
  // Constructs a Menu instance with the given |headers|, |items| and initial selection.
  TextMenu(bool wrappable, const std::vector<std::string>& headers,
           const std::vector<std::string>& items, size_t initial_selection);

  int Select(int sel) override;
  int SelectVisible(int relative_sel) override;
  int Scroll(int updown) override;
  size_t ItemsCount() const override;

  bool IsMain() const override {
    // Main menus have no headers
    return text_headers_.empty();
  }

  bool wrappable() const {
    return wrappable_;
  }

  // Returns the index of the first menu item.
  size_t MenuStart() const;

  // Returns the index of the last menu item + 1.
  size_t MenuEnd() const;

  const std::vector<std::string>& text_headers() const;
  std::string TextItem(size_t index) const;

  // Checks if the menu items fit vertically on the screen. Returns true and set the
  // |cur_selection_str| if the items exceed the screen limit.
  bool ItemsOverflow(std::string* cur_selection_str) const;

  TextMenu* AsTextMenu() override {
    return this;
  }

  void SetMaxDisplayItems(size_t count) {
    if (count == 0) count = 1;
    max_display_items_ = count;
    if (selection_ >= 0) {
      const size_t sel = static_cast<size_t>(selection_);
      if (sel < menu_start_) {
        menu_start_ = sel;
      } else if (sel >= menu_start_ + max_display_items_) {
        menu_start_ = sel - max_display_items_ + 1;
      }
    }
  }

 private:
  const bool wrappable_;
  // The max number of menu items to fit vertically on a screen.
  size_t max_display_items_;
  // The menu headers.
  std::vector<std::string> text_headers_;
  // The menu items.
  std::vector<std::string> text_items_;
  // The first item to display on the screen.
  size_t menu_start_;
};

// Implementation of RecoveryUI appropriate for devices with a screen.
class ScreenRecoveryUI : public RecoveryUI {
 public:
  ScreenRecoveryUI();
  ~ScreenRecoveryUI() override;

  bool Init(const std::string& locale) override;
  std::string GetLocale() const override;

  // overall recovery state ("background image")
  void SetBackground(Icon icon) override;
  void SetSystemUpdateText(bool security_update) override;
  void SetMenuToggleState(bool system_mounted, bool adb_enabled,
                          bool animate = true) override;

  // progress indicator
  void SetProgressType(ProgressType type) override;
  void ShowProgress(float portion, float seconds) override;
  void SetProgress(float fraction) override;

  void SetStage(int current, int max) override;

  // text log
  void ShowText(bool visible) override;
  bool IsTextVisible() override;
  bool WasTextEverVisible() override;

  // printing messages
  void Print(const char* fmt, ...) override __printflike(2, 3);
  void PrintOnScreenOnly(const char* fmt, ...) override __printflike(2, 3);
  void ShowFile(const std::string& filename) override;

  // menu display
  size_t ShowMenu(const std::vector<std::string>& headers, const std::vector<std::string>& items,
                  size_t initial_selection, bool menu_only,
                  const std::function<int(int, bool)>& key_handler,
                  bool refreshable = false) override;
  void SetTitle(const std::vector<std::string>& lines) override;

  void KeyLongPress(int) override;
  void TakeScreenshot() override;

  void Redraw();

  void CheckFontsAndIcons();
  void RunTerminal();
  void ShowDeviceInfo();
  void ShowLogLines(const std::string& title, std::vector<std::string> lines);
  void DrawHomePageLocked(int selection);
  void DrawMenuPageLocked(TextMenu* text_menu);
  void DrawFastbootdPageLocked(TextMenu* text_menu);

  // Displays the localized wipe data menu.
  size_t ShowPromptWipeDataMenu(const std::vector<std::string>& backup_headers,
                                const std::vector<std::string>& backup_items,
                                const std::function<int(int, bool)>& key_handler) override;

  // Displays the localized wipe data confirmation menu.
  size_t ShowPromptWipeDataConfirmationMenu(
      const std::vector<std::string>& backup_headers, const std::vector<std::string>& backup_items,
      const std::function<int(int, bool)>& key_handler) override;

  // For Lid switch handle
  int SetSwCallback(int code, int value) override;

 protected:
  // The margin that we don't want to use for showing texts (e.g. round screen, or screen with
  // rounded corners).
  const int margin_width_;
  const int margin_height_;

  // Number of frames per sec (default: 30) for both parts of the animation.
  const int animation_fps_;

  // The scale factor from dp to pixels. 1.0 for mdpi, 4.0 for xxxhdpi.
  const float density_;

  // Whether we should blank and unblank screen on init to workaround device specific issues
  bool blank_unblank_on_init_;

  virtual bool InitTextParams();

  // Creates a TextMenu with |text_headers| and |text_items|; and sets the menu selection to
  // |initial_selection|.
  virtual std::unique_ptr<Menu> CreateMenu(const std::vector<std::string>& text_headers,
                                           const std::vector<std::string>& text_items,
                                           size_t initial_selection) const;

  // Takes the ownership of |menu| and displays it.
  virtual size_t ShowMenu(std::unique_ptr<Menu>&& menu, bool menu_only,
                          const std::function<int(int, bool)>& key_handler,
                          bool refreshable = false);

  // Sets the menu highlight to the given index, wrapping if necessary. Returns the actual item
  // selected.
  virtual int SelectMenu(int sel);
  virtual int SelectMenu(const Point& point);
  virtual int ScrollMenu(int updown);

  virtual void draw_screen_locked();
  virtual void update_screen_locked();
  virtual void update_progress_locked();

  void BattMonitorThreadLoop();
  void ProgressThreadLoop();

  virtual void PrintV(const char*, bool, va_list);

  int PixelsFromDp(int dp) const;

  // Returns pixel width of draw buffer.
  virtual int ScreenWidth() const;
  // Returns pixel height of draw buffer.
  virtual int ScreenHeight() const;

  std::array<recovery_ui::ui::Rect, 7> home_card_bounds_{};
  recovery_ui::ui::MenuPageLayout menu_page_layout_{};
  recovery_ui::ui::MenuToggleState menu_toggle_state_{};
  recovery_ui::ui::MenuToggleState menu_toggle_target_{};
  bool menu_toggle_anim_pending_ = false;
  float menu_scroll_y_ = 0.0f;

  Icon current_icon_;

  ProgressType progressBarType;

  float progressScopeStart, progressScopeSize, progress;
  double progressScopeTime, progressScopeDuration;

  size_t text_cols_, text_rows_;

  // Log text overlay, displayed when a magic key is pressed.
  char** text_;
  size_t text_col_, text_row_;

  bool show_text;
  bool show_text_ever;  // has show_text ever been true?

  std::vector<std::string> title_lines_;

  std::unique_ptr<Menu> menu_;

  std::thread progress_thread_;
  std::atomic<bool> progress_thread_stopped_{ false };

  int stage, max_stage;

  int char_width_;
  int char_height_;

  // The locale that's used to show the rendered texts.
  std::string locale_;

  std::mutex updateMutex;

  std::thread batt_monitor_thread_;
  std::atomic<bool> batt_monitor_thread_stopped_{ false };
  int32_t batt_capacity_;
  bool charging_;

  // Switch the display to active one after graphics is ready
  bool is_graphics_available;

  bool is_battery_less;

 private:
  std::vector<std::string> CollectTextLogLinesLocked() const;
  void DrawProgressPageLocked();
  void SetLocale(const std::string&);

  std::unique_ptr<GRSurface> last_page_frame_;
  std::unique_ptr<GRSurface> underlying_page_frame_;
  bool next_transition_pop_ = false;
  recovery_ui::ui::FastbootdProgress fastbootd_progress_{};
  int fastbootd_kmsg_fd_ = -1;
  int two_pane_active_home_ = -1;
  int pending_home_switch_ = -1;
};

#endif  // RECOVERY_UI_H
