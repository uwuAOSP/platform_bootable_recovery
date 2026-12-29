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

#include "recovery_ui/screen_ui.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <aidl/android/hardware/health/BatteryStatus.h>

#include <android-base/chrono_utils.h>
#include <android-base/logging.h>
#include <android-base/properties.h>
#include <android-base/stringprintf.h>
#include <android-base/strings.h>

#include <health/utils.h>
#include <healthd/BatteryMonitor.h>

#include "minui/minui.h"
#include "otautil/paths.h"
#include "recovery_ui/device.h"
#include "recovery_ui/font.h"
#include "recovery_ui/ui.h"
#include "recovery_ui/ui/back_panel.h"
#include "recovery_ui/ui/device_info_page.h"
#include "recovery_ui/ui/fastbootd_page.h"
#include "recovery_ui/ui/haptics.h"
#include "recovery_ui/ui/home_page.h"
#include "recovery_ui/ui/install_confirm_page.h"
#include "recovery_ui/ui/log_viewer_page.h"
#include "recovery_ui/ui/progress_page.h"
#include "recovery_ui/ui/pty_session.h"
#include "recovery_ui/ui/terminal_page.h"
#include "recovery_ui/ui/transition.h"
#include "recovery_ui/ui/virtual_keyboard.h"
#include "recovery_ui/ui/warning_page.h"

enum DirectRenderManager {
    DRM_INNER,
    DRM_OUTER,
};

// Return the current time as a double (including fractions of a second).
static double now() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return tv.tv_sec + tv.tv_usec / 1000000.0;
}

Menu::Menu(size_t initial_selection, const DrawInterface& draw_func)
    : selection_(initial_selection), draw_funcs_(draw_func) {}

int Menu::selection() const {
  return selection_;
}

TextMenu::TextMenu(bool wrappable, size_t max_length,
                   const std::vector<std::string>& headers, const std::vector<std::string>& items,
                   size_t initial_selection, int char_height, const DrawInterface& draw_funcs)
    : Menu(initial_selection, draw_funcs),
      wrappable_(wrappable),
      calibrated_height_(false),
      max_item_length_(max_length),
      text_headers_(headers),
      char_height_(char_height) {

  size_t items_count = items.size();
  for (size_t i = 0; i < items_count; ++i) {
    text_items_.emplace_back(items[i].substr(0, max_item_length_));
  }

  CHECK(!text_items_.empty());
}

const std::vector<std::string>& TextMenu::text_headers() const {
  return text_headers_;
}

std::string TextMenu::TextItem(size_t index) const {
  CHECK_LT(index, text_items_.size());

  return text_items_[index];
}

size_t TextMenu::MenuStart() const {
  return menu_start_;
}

size_t TextMenu::MenuEnd() const {
  return std::min(ItemsCount(), menu_start_ + max_display_items_);
}

size_t TextMenu::ItemsCount() const {
  return text_items_.size();
}

bool TextMenu::ItemsOverflow(std::string* cur_selection_str) const {
  if (ItemsCount() <= max_display_items_) {
    return false;
  }

  *cur_selection_str =
      android::base::StringPrintf("Current item: %d/%zu", selection_ + 1, ItemsCount());
  return true;
}

// TODO(xunchang) modify the function parameters to button up & down.
int TextMenu::Select(int sel) {
  CHECK_LE(ItemsCount(), static_cast<size_t>(std::numeric_limits<int>::max()));
  int count = ItemsCount();

  int min = IsMain() ? 0 : -1; // -1 is back arrow

  if (sel < min) {
    selection_ = wrappable() ? count - 1 : min;
  } else if (sel >= count) {
    selection_ = wrappable() ? min : count - 1;
  } else {
    selection_ = sel;
  }

  if (selection_ >= 0) {
    if (selection_ < menu_start_) {
      menu_start_ = selection_;
    } else if (static_cast<size_t>(selection_) >= MenuEnd()) {
      menu_start_ = selection_ - max_display_items_ + 1;
    }
  }

  return selection_;
}

int TextMenu::SelectVisible(int relative_sel) {
  int sel = relative_sel;
  if (menu_start_ > 0) {
    sel += menu_start_;
  }

  return Select(sel);
}

int TextMenu::Scroll(int updown) {
  if ((updown > 0 && menu_start_ + max_display_items_ < ItemsCount()) ||
      (updown < 0 && menu_start_ > 0)) {
    menu_start_ += updown;

    /* We can receive a kInvokeItem event from a different source than touch,
       like from Power button. For this reason, selection should not get out of
       the screen. Constrain it to the first or last visible item of the list */
    if (selection_ < menu_start_) {
      selection_ = menu_start_;
    } else if (selection_ >= menu_start_ + max_display_items_) {
      selection_ = menu_start_ + max_display_items_ - 1;
    }
  }
  return selection_;
}

int TextMenu::DrawHeader(int x, int y) const {
  int offset = 0;

  draw_funcs_.SetColor(UIElement::HEADER);
  offset += draw_funcs_.DrawWrappedTextLines(x, y + offset, text_headers());

  return offset;
}

int TextMenu::DrawItems(int x, int y, int screen_width, bool long_press) const {
  int horizontal_rule_height = 8;
  int offset = 0;
  int padding = draw_funcs_.MenuItemPadding();
  int spacing = draw_funcs_.MenuItemSpacing();

  draw_funcs_.SetColor(UIElement::MENU);
  offset += horizontal_rule_height + 4;

  int item_container_offset = offset; // store it for drawing scrollbar on most top

  for (size_t i = MenuStart(); i < MenuEnd(); ++i) {
    const auto selected = i == selection();

    // Draw the highlight bar.
    draw_funcs_.SetColor(long_press ? UIElement::MENU_SEL_BG_ACTIVE
                         : selected ? UIElement::MENU_SEL_BG
                                    : UIElement::MENU_BG);

    int bar_height = padding + char_height_ + padding;
    draw_funcs_.DrawHighlightBar(padding + x, y + offset, screen_width - (padding + x) * 2, bar_height);

    draw_funcs_.SetColor(selected ? UIElement::MENU_SEL_FG : UIElement::MENU);
    offset += draw_funcs_.DrawTextLine(padding * 2 + x, y + offset, TextItem(i), false /* bold */);
    offset += spacing;
  }
  offset += horizontal_rule_height;

  std::string unused;
  if (ItemsOverflow(&unused)) {
    int container_height = max_display_items_ * (2 * padding + char_height_ + spacing);
    int bar_height = container_height / (text_items_.size() - max_display_items_ + 1);
    int start_y = y + item_container_offset + bar_height * menu_start_;
    draw_funcs_.SetColor(UIElement::SCROLLBAR);
    draw_funcs_.DrawScrollBar(start_y, bar_height);
  }

  return offset;
}

GraphicMenu::GraphicMenu(const GRSurface* graphic_headers,
                         const std::vector<const GRSurface*>& graphic_items,
                         size_t initial_selection, const DrawInterface& draw_funcs)
    : Menu(initial_selection, draw_funcs) {
  graphic_headers_ = graphic_headers->Clone();
  graphic_items_.reserve(graphic_items.size());
  for (const auto& item : graphic_items) {
    graphic_items_.emplace_back(item->Clone());
  }
}

// Define destructor out-of-line so that GRSurface is defined for unique_ptr.
GraphicMenu::~GraphicMenu() = default;

int GraphicMenu::Select(int sel) {
  CHECK_LE(graphic_items_.size(), static_cast<size_t>(std::numeric_limits<int>::max()));
  int count = graphic_items_.size();

  // Wraps the selection at boundary if the menu is not scrollable.
  if (sel < 0) {
    selection_ = count - 1;
  } else if (sel >= count) {
    selection_ = 0;
  } else {
    selection_ = sel;
  }

  return selection_;
}

int GraphicMenu::DrawHeader(int x, int y) const {
  draw_funcs_.SetColor(UIElement::HEADER);
  draw_funcs_.DrawTextIcon(x, y, graphic_headers_.get());
  return graphic_headers_->height;
}

int GraphicMenu::DrawItems(int x, int y, int screen_width, bool long_press) const {
  int offset = 0;

  draw_funcs_.SetColor(UIElement::MENU);
  offset += draw_funcs_.DrawHorizontalRule(y + offset) + 4;

  for (size_t i = 0; i < graphic_items_.size(); i++) {
    auto& item = graphic_items_[i];
    if (i == selection_) {
      draw_funcs_.SetColor(long_press ? UIElement::MENU_SEL_BG_ACTIVE : UIElement::MENU_SEL_BG);

      int bar_height = item->height + 4;
      draw_funcs_.DrawHighlightBar(0, y + offset - 2, screen_width, bar_height);

      // Bold white text for the selected item.
      draw_funcs_.SetColor(UIElement::MENU_SEL_FG);
    }
    draw_funcs_.DrawTextIcon(x, y + offset, item.get());
    offset += item->height;

    draw_funcs_.SetColor(UIElement::MENU);
  }
  offset += draw_funcs_.DrawHorizontalRule(y + offset);

  return offset;
}

size_t GraphicMenu::ItemsCount() const {
  return graphic_items_.size();
}

bool GraphicMenu::Validate(size_t max_width, size_t max_height, const GRSurface* graphic_headers,
                           const std::vector<const GRSurface*>& graphic_items) {
  int offset = 0;
  if (!ValidateGraphicSurface(max_width, max_height, offset, graphic_headers)) {
    return false;
  }
  offset += graphic_headers->height;

  for (const auto& item : graphic_items) {
    if (!ValidateGraphicSurface(max_width, max_height, offset, item)) {
      return false;
    }
    offset += item->height;
  }

  return true;
}

bool GraphicMenu::ValidateGraphicSurface(size_t max_width, size_t max_height, int y,
                                         const GRSurface* surface) {
  if (!surface) {
    fprintf(stderr, "Graphic surface can not be null\n");
    return false;
  }

  if (surface->pixel_bytes != 1 || surface->width != surface->row_bytes) {
    fprintf(stderr, "Invalid graphic surface, pixel bytes: %zu, width: %zu row_bytes: %zu\n",
            surface->pixel_bytes, surface->width, surface->row_bytes);
    return false;
  }

  if (surface->width > max_width || surface->height > max_height - y) {
    fprintf(stderr,
            "Graphic surface doesn't fit into the screen. width: %zu, height: %zu, max_width: %zu,"
            " max_height: %zu, vertical offset: %d\n",
            surface->width, surface->height, max_width, max_height, y);
    return false;
  }

  return true;
}

MenuDrawFunctions::MenuDrawFunctions(const DrawInterface& wrappee)
    : wrappee_(wrappee) {
}

int MenuDrawFunctions::DrawTextLine(int x, int y, const std::string& line, bool bold) const {
  gr_text(gr_menu_font(), x, y + MenuItemPadding(), line.c_str(), bold);
  return 2 * MenuItemPadding() + MenuCharHeight();
}

int MenuDrawFunctions::DrawTextLines(int x, int y, const std::vector<std::string>& lines) const {
  int offset = 0;
  for (const auto& line : lines) {
    offset += DrawTextLine(x, y + offset, line, false);
  }
  return offset;
}

int MenuDrawFunctions::DrawWrappedTextLines(int x, int y, const std::vector<std::string>& lines) const {
  const int padding = MenuItemPadding() / 2;

  // Keep symmetrical margins based on the given offset (i.e. x).
  size_t text_cols = (gr_fb_width() - x * 2) / MenuCharWidth();
  int offset = 0;
  for (const auto& line : lines) {
    size_t next_start = 0;
    while (next_start < line.size()) {
      std::string sub = line.substr(next_start, text_cols + 1);
      if (sub.size() <= text_cols) {
        next_start += sub.size();
      } else {
        // Line too long and must be wrapped to text_cols columns.
        size_t last_space = sub.find_last_of(" \t\n");
        if (last_space == std::string::npos) {
          // No space found, just draw as much as we can.
          sub.resize(text_cols);
          next_start += text_cols;
        } else {
          sub.resize(last_space);
          next_start += last_space + 1;
        }
      }
      offset += DrawTextLine(x, y + offset, sub, false) - (2 * MenuItemPadding() - padding);
    }
  }
  if (!lines.empty()) {
    offset += 2 * MenuItemPadding() - padding;
  }
  return offset;
}

constexpr int kDefaultMarginHeight = 0;
constexpr int kDefaultMarginWidth = 0;
constexpr int kDefaultAnimationFps = 30;

ScreenRecoveryUI::ScreenRecoveryUI()
    : margin_width_(
          android::base::GetIntProperty("ro.recovery.ui.margin_width", kDefaultMarginWidth)),
      margin_height_(
          android::base::GetIntProperty("ro.recovery.ui.margin_height", kDefaultMarginHeight)),
      animation_fps_(
          android::base::GetIntProperty("ro.recovery.ui.animation_fps", kDefaultAnimationFps)),
      density_(static_cast<float>(android::base::GetIntProperty("ro.sf.lcd_density", 160)) / 160.f),
      blank_unblank_on_init_(
          android::base::GetBoolProperty("ro.recovery.ui.blank_unblank_on_init", false)),
      current_icon_(NONE),
      current_frame_(0),
      intro_done_(false),
      progressBarType(EMPTY),
      progressScopeStart(0),
      progressScopeSize(0),
      progress(0),
      pagesIdentical(false),
      text_cols_(0),
      text_rows_(0),
      text_(nullptr),
      text_col_(0),
      text_row_(0),
      show_text(false),
      show_text_ever(false),
      file_viewer_text_(nullptr),
      stage(-1),
      max_stage(-1),
      locale_(""),
      rtl_locale_(false),
      batt_capacity_(0),
      charging_(false),
      is_graphics_available(false) {}

ScreenRecoveryUI::~ScreenRecoveryUI() {
  batt_monitor_thread_stopped_ = true;
  if (batt_monitor_thread_.joinable()) {
    batt_monitor_thread_.join();
  }

  progress_thread_stopped_ = true;
  if (progress_thread_.joinable()) {
    progress_thread_.join();
  }
  // No-op if gr_init() (via Init()) was not called or had failed.
  gr_exit();
}

const GRSurface* ScreenRecoveryUI::GetCurrentFrame() const {
  if (current_icon_ == INSTALLING_UPDATE || current_icon_ == ERASING) {
    return intro_done_ ? loop_frames_[current_frame_].get() : intro_frames_[current_frame_].get();
  }
  return error_icon_.get();
}

const GRSurface* ScreenRecoveryUI::GetCurrentText() const {
  switch (current_icon_) {
    case ERASING:
      return erasing_text_.get();
    case ERROR:
      return error_text_.get();
    case INSTALLING_UPDATE:
      return installing_text_.get();
    case NO_COMMAND:
      return no_command_text_.get();
    case NONE:
      abort();
  }
}

int ScreenRecoveryUI::PixelsFromDp(int dp) const {
  return dp * density_;
}

// Here's the intended layout:

//          | portrait    large        landscape      large
// ---------+-------------------------------------------------
//      gap |
// icon     |                   (200dp)
//      gap |    68dp      68dp             56dp      112dp
// text     |                    (14sp)
//      gap |    32dp      32dp             26dp       52dp
// progress |                     (2dp)
//      gap |

// Note that "baseline" is actually the *top* of each icon (because that's how our drawing routines
// work), so that's the more useful measurement for calling code. We use even top and bottom gaps.

enum Layout { PORTRAIT = 0, PORTRAIT_LARGE = 1, LANDSCAPE = 2, LANDSCAPE_LARGE = 3, LAYOUT_MAX };
enum Dimension { TEXT = 0, ICON = 1, DIMENSION_MAX };
static constexpr int kLayouts[LAYOUT_MAX][DIMENSION_MAX] = {
  { 32, 68 },   // PORTRAIT
  { 32, 68 },   // PORTRAIT_LARGE
  { 26, 56 },   // LANDSCAPE
  { 52, 112 },  // LANDSCAPE_LARGE
};

int ScreenRecoveryUI::GetAnimationBaseline() const {
  return GetTextBaseline() - PixelsFromDp(kLayouts[layout_][ICON]) -
         gr_get_height(loop_frames_[0].get());
}

int ScreenRecoveryUI::GetTextBaseline() const {
  return GetProgressBaseline() - PixelsFromDp(kLayouts[layout_][TEXT]) -
         gr_get_height(installing_text_.get());
}

int ScreenRecoveryUI::GetProgressBaseline() const {
  int elements_sum = gr_get_height(loop_frames_[0].get()) + PixelsFromDp(kLayouts[layout_][ICON]) +
                     gr_get_height(installing_text_.get()) + PixelsFromDp(kLayouts[layout_][TEXT]) +
                     gr_get_height(progress_bar_fill_.get());
  int bottom_gap = (ScreenHeight() - elements_sum) / 2;
  return ScreenHeight() - bottom_gap - gr_get_height(progress_bar_fill_.get());
}

// Clear the screen and draw the currently selected background icon (if any).
// Should only be called with updateMutex locked.
void ScreenRecoveryUI::draw_background_locked() {
  pagesIdentical = false;
  gr_color(0, 0, 0, 255);
  gr_clear();
  if (current_icon_ != NONE) {
    if (max_stage != -1) {
      int stage_height = gr_get_height(stage_marker_empty_.get());
      int stage_width = gr_get_width(stage_marker_empty_.get());
      int x = (ScreenWidth() - max_stage * gr_get_width(stage_marker_empty_.get())) / 2;
      int y = ScreenHeight() - stage_height - margin_height_;
      for (int i = 0; i < max_stage; ++i) {
        const auto& stage_surface = (i < stage) ? stage_marker_fill_ : stage_marker_empty_;
        DrawSurface(stage_surface.get(), 0, 0, stage_width, stage_height, x, y);
        x += stage_width;
      }
    }

    const auto& text_surface = GetCurrentText();
    int text_x = (ScreenWidth() - gr_get_width(text_surface)) / 2;
    int text_y = GetTextBaseline();
    gr_color(255, 255, 255, 255);
    DrawTextIcon(text_x, text_y, text_surface);
  }
}

// Draws the animation and progress bar (if any) on the screen. Does not flip pages. Should only be
// called with updateMutex locked.
void ScreenRecoveryUI::draw_foreground_locked() {
  if (current_icon_ != NONE) {
    const auto& frame = GetCurrentFrame();
    int frame_width = gr_get_width(frame);
    int frame_height = gr_get_height(frame);
    int frame_x = (ScreenWidth() - frame_width) / 2;
    int frame_y = GetAnimationBaseline();
    if (frame_x >= 0 && frame_y >= 0 && (frame_x + frame_width) < ScreenWidth() &&
        (frame_y + frame_height) < ScreenHeight())
      DrawSurface(frame, 0, 0, frame_width, frame_height, frame_x, frame_y);
  }

  if (progressBarType != EMPTY) {
    int width = gr_get_width(progress_bar_empty_.get());
    int height = gr_get_height(progress_bar_empty_.get());

    int progress_x = (ScreenWidth() - width) / 2;
    int progress_y = GetProgressBaseline();

    // Erase behind the progress bar (in case this was a progress-only update)
    gr_color(0, 0, 0, 255);
    DrawFill(progress_x, progress_y, width, height);

    if (progressBarType == DETERMINATE) {
      float p = progressScopeStart + progress * progressScopeSize;
      int pos = static_cast<int>(p * width);

      if (rtl_locale_) {
        // Fill the progress bar from right to left.
        if (pos > 0) {
          DrawSurface(progress_bar_fill_.get(), width - pos, 0, pos, height,
                      progress_x + width - pos, progress_y);
        }
        if (pos < width - 1) {
          DrawSurface(progress_bar_empty_.get(), 0, 0, width - pos, height, progress_x, progress_y);
        }
      } else {
        // Fill the progress bar from left to right.
        if (pos > 0) {
          DrawSurface(progress_bar_fill_.get(), 0, 0, pos, height, progress_x, progress_y);
        }
        if (pos < width - 1) {
          DrawSurface(progress_bar_empty_.get(), pos, 0, width - pos, height, progress_x + pos,
                      progress_y);
        }
      }
    }
  }
}

/* recovery dark:  #7C4DFF
   recovery light: #F890FF
   fastbootd dark: #E65100
   fastboot light: #FDD835 */
void ScreenRecoveryUI::SetColor(UIElement e) const {
  switch (e) {
    case UIElement::BATTERY_LOW:
      if (fastbootd_logo_enabled_)
        gr_color(0xfd, 0x35, 0x35, 255);
      else
        gr_color(0xc7, 0x15, 0x85, 255);
      break;
    case UIElement::INFO:
      if (fastbootd_logo_enabled_)
        gr_color(0xfd, 0xd8, 0x35, 255);
      else
        gr_color(0xf8, 0x90, 0xff, 255);
      break;
    case UIElement::HEADER:
      if (fastbootd_logo_enabled_)
        gr_color(0xfd, 0xd8,0x35, 255);
      else
        gr_color(0xf8, 0x90, 0xff, 255);
      break;
    case UIElement::MENU:
      gr_color(0xd8, 0xd8, 0xd8, 255);
      break;
    case UIElement::MENU_BG:
      if (fastbootd_logo_enabled_)
        gr_color(0xe6 * 0.20, 0x51 * 0.20, 0x00 * 0.20, 255);
      else
        gr_color(0x7c * 0.20, 0x4d * 0.20, 0xff * 0.20, 255);
      break;
    case UIElement::MENU_SEL_BG:
    case UIElement::SCROLLBAR:
      if (fastbootd_logo_enabled_)
        gr_color(0xe6, 0x51, 0x00, 255);
      else
        gr_color(0x7c, 0x4d, 0xff, 255);
      break;
    case UIElement::MENU_SEL_BG_ACTIVE:
      gr_color(0, 156, 100, 255);
      break;
    case UIElement::MENU_SEL_FG:
      if (fastbootd_logo_enabled_)
        gr_color(0, 0, 0, 255);
      else
        gr_color(0xd8, 0xd8, 0xd8, 255);
      break;
    case UIElement::LOG:
      gr_color(196, 196, 196, 255);
      break;
    case UIElement::TEXT_FILL:
      gr_color(0, 0, 0, 160);
      break;
    default:
      gr_color(255, 255, 255, 255);
      break;
  }
}

void ScreenRecoveryUI::SelectAndShowBackgroundText(const std::vector<std::string>& locales_entries,
                                                   size_t sel) {
  SetLocale(locales_entries[sel]);
  std::vector<std::string> text_name = { "erasing_text", "error_text", "installing_text",
                                         "installing_security_text", "no_command_text" };
  std::unordered_map<std::string, std::unique_ptr<GRSurface>> surfaces;
  for (const auto& name : text_name) {
    auto text_image = LoadLocalizedBitmap(name);
    if (!text_image) {
      Print("Failed to load %s\n", name.c_str());
      return;
    }
    surfaces.emplace(name, std::move(text_image));
  }

  std::lock_guard<std::mutex> lg(updateMutex);
  gr_color(0, 0, 0, 255);
  gr_clear();

  int text_y = margin_height_;
  int text_x = margin_width_;
  int line_spacing = gr_sys_font()->char_height;  // Put some extra space between images.
  // Write the header and descriptive texts.
  SetColor(UIElement::INFO);
  std::string header = "Show background text image";
  text_y += DrawTextLine(text_x, text_y, header, true);
  std::string locale_selection = android::base::StringPrintf(
      "Current locale: %s, %zu/%zu", locales_entries[sel].c_str(), sel + 1, locales_entries.size());
  // clang-format off
  std::vector<std::string> instruction = {
    locale_selection,
    "Use volume up/down to switch locales and power to exit."
  };
  // clang-format on
  text_y += DrawWrappedTextLines(text_x, text_y, instruction);

  // Iterate through the text images and display them in order for the current locale.
  for (const auto& p : surfaces) {
    text_y += line_spacing;
    SetColor(UIElement::LOG);
    text_y += DrawTextLine(text_x, text_y, p.first, false);
    gr_color(255, 255, 255, 255);
    gr_texticon(text_x, text_y, p.second.get());
    text_y += gr_get_height(p.second.get());
  }
  // Update the whole screen.
  gr_flip();
}

void ScreenRecoveryUI::CheckBackgroundTextImages() {
  // Load a list of locales embedded in one of the resource files.
  std::vector<std::string> locales_entries = get_locales_in_png("installing_text");
  if (locales_entries.empty()) {
    Print("Failed to load locales from the resource files\n");
    return;
  }
  std::string saved_locale = locale_;
  size_t selected = 0;
  SelectAndShowBackgroundText(locales_entries, selected);

  FlushKeys();
  while (true) {
    InputEvent evt = WaitInputEvent();
    if (evt.type() == EventType::EXTRA) {
      if (evt.key() == static_cast<int>(KeyError::INTERRUPTED)) break;
    }
    if (evt.type() == EventType::KEY) {
      if (evt.key() == KEY_POWER || evt.key() == KEY_ENTER) {
        break;
      } else if (evt.key() == KEY_UP || evt.key() == KEY_VOLUMEUP) {
        selected = (selected == 0) ? locales_entries.size() - 1 : selected - 1;
        SelectAndShowBackgroundText(locales_entries, selected);
      } else if (evt.key() == KEY_DOWN || evt.key() == KEY_VOLUMEDOWN) {
        selected = (selected == locales_entries.size() - 1) ? 0 : selected + 1;
        SelectAndShowBackgroundText(locales_entries, selected);
      }
    }
  }

  SetLocale(saved_locale);
}

void ScreenRecoveryUI::CheckFontsAndIcons() {
  using recovery_ui::text::Bitmap;
  using recovery_ui::text::Icon;
  using recovery_ui::text::IconVariant;
  using recovery_ui::text::Typeface;
  using recovery_ui::text::Weight;

  constexpr std::array<Icon, 26> icons = {
      Icon::kBack,          Icon::kChevron,       Icon::kAndroid,
      Icon::kChip,          Icon::kRefresh,       Icon::kSettings,
      Icon::kTerminal,      Icon::kStorage,       Icon::kWarning,
      Icon::kInstall,       Icon::kTrash,         Icon::kPower,
      Icon::kBatteryEmpty,  Icon::kBattery1,      Icon::kBattery2,
      Icon::kBattery3,      Icon::kBattery4,     Icon::kBattery5,
      Icon::kBattery6,      Icon::kBatteryFull,  Icon::kBatteryCharging20,
      Icon::kBatteryCharging30, Icon::kBatteryCharging50,
      Icon::kBatteryCharging60, Icon::kBatteryCharging80,
      Icon::kBatteryChargingFull,
  };
  constexpr std::array<const char*, 26> labels = {
      "Back", "Chevron", "Android", "Chip", "Refresh", "Settings", "Terminal",
      "Storage", "Warning", "Install", "Trash", "Power", "BatteryEmpty", "Battery1",
      "Battery2", "Battery3", "Battery4", "Battery5", "Battery6", "BatteryFull",
      "Charging20", "Charging30", "Charging50", "Charging60", "Charging80", "ChargingFull",
  };

  auto draw_bitmap = [](const Bitmap& bitmap, int x, int y) {
    auto surface = GRSurface::Create(bitmap.width, bitmap.height, bitmap.width, 1);
    if (!surface) return;
    std::copy(bitmap.alpha.begin(), bitmap.alpha.end(), surface->data());
    gr_texticon(x, y, surface.get());
  };

  FlushKeys();
  int page = 0;
  while (true) {
    {
      std::lock_guard<std::mutex> lock(updateMutex);
      gr_color(12, 14, 20, 255);
      gr_clear();
      const int x = margin_width_;
      int y = margin_height_;
      SetColor(UIElement::INFO);
      y += DrawTextLine(x, y, "Typography and icon preview", true);
      y += DrawTextLine(x, y, "Volume up/down: page   Power: exit", false);

      if (page == 0) {
        y += DrawTextLine(x, y, "Outfit / Google Sans Flex — Regular and Bold", true);
        constexpr const char* sample = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        constexpr const char* sample2 = "abcdefghijklmnopqrstuvwxyz 0123456789";
        constexpr const char* sample3 = "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
        const int size = std::clamp(ScreenWidth() / 24, 22, 44);
        const std::array<std::pair<Typeface, Weight>, 4> variants = {{
            {Typeface::kOutfit, Weight::kRegular}, {Typeface::kOutfit, Weight::kBold},
            {Typeface::kGoogleSansFlex, Weight::kRegular},
            {Typeface::kGoogleSansFlex, Weight::kBold},
        }};
        const std::array<const char*, 4> names = {
            "Outfit Regular", "Outfit Bold", "Google Sans Flex Regular", "Google Sans Flex Bold"};
        for (size_t i = 0; i < variants.size(); ++i) {
          y += 8;
          SetColor(UIElement::LOG);
          y += DrawTextLine(x, y, names[i], false);
          gr_color(245, 247, 255, 255);
          const auto [typeface, weight] = variants[i];
          draw_bitmap(recovery_ui::text::Rasterize(sample, size, typeface, weight), x, y);
          y += recovery_ui::text::LineHeight(size, typeface, weight);
          draw_bitmap(recovery_ui::text::Rasterize(sample2, size, typeface, weight), x, y);
          y += recovery_ui::text::LineHeight(size, typeface, weight);
          draw_bitmap(recovery_ui::text::Rasterize(sample3, size, typeface, weight), x, y);
          y += recovery_ui::text::LineHeight(size, typeface, weight);
        }
      } else {
        const IconVariant variant = page == 1 ? IconVariant::kOutlined : IconVariant::kFilled;
        y += DrawTextLine(x, y, page == 1 ? "Material Symbols Rounded — Outlined"
                                         : "Material Symbols Rounded — Filled", true);
        const int columns = std::clamp(ScreenWidth() / 110, 2, 8);
        const int cell_width = (ScreenWidth() - 2 * margin_width_) / columns;
        const int icon_size = std::clamp(cell_width / 2, 30, 64);
        const int row_height = std::max(icon_size + gr_sys_font()->char_height + 12, 72);
        gr_color(245, 247, 255, 255);
        for (size_t i = 0; i < icons.size(); ++i) {
          const int column = i % columns;
          const int row = i / columns;
          const int cell_x = x + column * cell_width;
          const int cell_y = y + row * row_height;
          draw_bitmap(recovery_ui::text::RasterizeIcon(icons[i], icon_size, variant),
                      cell_x + (cell_width - icon_size) / 2, cell_y);
          SetColor(UIElement::LOG);
          DrawTextLine(cell_x, cell_y + icon_size + 4, labels[i], false);
        }
      }
      gr_flip();
    }

    const InputEvent evt = WaitInputEvent();
    if (evt.type() == EventType::EXTRA && evt.key() == static_cast<int>(KeyError::INTERRUPTED)) {
      break;
    }
    if (evt.type() == EventType::KEY) {
      const int key = evt.key();
      if (key == KEY_POWER || key == KEY_ENTER) {
        break;
      }
      if (key == KEY_UP || key == KEY_VOLUMEUP) {
        page = (page + 2) % 3;
      } else if (key == KEY_DOWN || key == KEY_VOLUMEDOWN) {
        page = (page + 1) % 3;
      }
    }
  }
}

void ScreenRecoveryUI::RunTerminal() {
  recovery_ui::ui::TerminalBuffer buffer;
  recovery_ui::ui::VirtualKeyboard keyboard;
  recovery_ui::ui::TerminalLayout layout{};
  int scroll_offset = 0;

  auto redraw_terminal = [&]() {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::TerminalPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                        margin_height_, buffer, keyboard, scroll_offset, &layout);
    gr_flip();
  };

  recovery_ui::ui::TerminalDeviceInfo dev_info;
  dev_info.device = android::base::GetProperty("ro.product.device", "");
  if (dev_info.device.empty()) {
    dev_info.device = android::base::GetProperty("ro.build.product", "unknown");
  }
  dev_info.slot = android::base::GetProperty("ro.boot.slot_suffix", "");
  struct utsname uts {};
  if (uname(&uts) == 0) {
    dev_info.arch = uts.machine;
    dev_info.kernel = uts.release;
  }
  const std::string motd = recovery_ui::ui::TerminalPage::BuildWelcomeMotd(dev_info);
  buffer.Feed(motd.data(), motd.size());
  {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::TerminalPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                        margin_height_, buffer, keyboard, scroll_offset, &layout);
    auto to_frame = gr_capture_frame();
    if (last_page_frame_ && to_frame) {
      recovery_ui::ui::PageTransition::Play(last_page_frame_.get(), to_frame.get(),
                                            recovery_ui::ui::TransitionType::kSlideUp);
    } else {
      gr_flip();
    }
    underlying_page_frame_ = std::move(last_page_frame_);
  }

  recovery_ui::ui::PtySession pty;
  if (!pty.Start(&buffer, layout.visible_rows, layout.visible_cols, [&]() {
        redraw_terminal();
      })) {
    buffer.Feed("Failed to start shell PTY.\r\n", 28);
    redraw_terminal();
  }

  FlushKeys();
  EdgeBackSession edge_back;
  while (true) {
    const InputEvent evt = WaitInputEvent();
    if (evt.type() == EventType::EXTRA && evt.key() == static_cast<int>(KeyError::INTERRUPTED)) {
      break;
    }
    if (evt.type() == EventType::EDGE_BACK) {
      if (evt.pos().y() < layout.keyboard_bounds.y) {
        edge_back.OnDrag(
            evt.pos().x(), evt.pos().y(), underlying_page_frame_.get(),
            [&]() {
              recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
              recovery_ui::ui::TerminalPage::Draw(canvas, recovery_ui::ui::DefaultTheme(),
                                                  margin_width_, margin_height_, buffer, keyboard,
                                                  scroll_offset, &layout);
            },
            updateMutex);
      }
      continue;
    } else if (evt.type() == EventType::EDGE_BACK_END) {
      if (edge_back.OnEnd(evt.pos().x(), underlying_page_frame_.get(), updateMutex)) {
        break;
      }
      continue;
    }
    if (evt.type() == EventType::KEY) {
      const int key = evt.key();
      if (key == KEY_ESC || key == KEY_BACK) {
        break;
      }
      if (key == KEY_VOLUMEUP || key == KEY_UP || key == KEY_SCROLLUP) {
        scroll_offset = std::min(layout.max_scroll, scroll_offset + 3);
        redraw_terminal();
      } else if (key == KEY_VOLUMEDOWN || key == KEY_DOWN || key == KEY_SCROLLDOWN) {
        scroll_offset = std::max(0, scroll_offset - 3);
        redraw_terminal();
      } else if (key == KEY_POWER) {
        break;
      }
    } else if (evt.type() == EventType::TOUCH_DRAG) {
      const int dlines = evt.pos().y() / 24;
      if (dlines != 0) {
        scroll_offset = std::clamp(scroll_offset + dlines, 0, layout.max_scroll);
        redraw_terminal();
      }
    } else if (evt.type() == EventType::TOUCH) {
      Point p = evt.pos();
      Point point;
      const auto scaleX = static_cast<double>(p.x()) / ScreenWidth();
      const auto scaleY = static_cast<double>(p.y()) / ScreenHeight();
      switch (gr_touch_rotation()) {
        case GRRotation::NONE:
          point.x(ScreenWidth() * scaleX);
          point.y(ScreenHeight() * scaleY);
          break;
        case GRRotation::RIGHT:
          point.x(ScreenWidth() * scaleY);
          point.y(ScreenHeight() - (ScreenHeight() * scaleX));
          break;
        case GRRotation::DOWN:
          point.x(ScreenWidth() - (ScreenWidth() * scaleX));
          point.y(ScreenHeight() - (ScreenHeight() * scaleY));
          break;
        case GRRotation::LEFT:
          point.x(ScreenWidth() - (ScreenWidth() * scaleY));
          point.y(ScreenHeight() * scaleX);
          break;
      }
      point.x(point.x() - gr_overscan_offset_x());
      point.y(point.y() - gr_overscan_offset_y());

      if (layout.back_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
        break;
      }
      if (!layout.scroll_bottom_bounds.Empty() &&
          layout.scroll_bottom_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
        scroll_offset = 0;
        redraw_terminal();
        continue;
      }

      const auto hit = keyboard.HandleTap(point.x(), point.y());
      if (hit.consumed) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kTick);
        if (!hit.bytes.empty()) {
          scroll_offset = 0;
          pty.Write(hit.bytes);
        }
        if (hit.needs_redraw) {
          redraw_terminal();
        }
      }
    }
    if (!pty.IsRunning()) {
      break;
    }
  }

  pty.Stop();
  {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::TerminalPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                        margin_height_, buffer, keyboard, scroll_offset, &layout);
    last_page_frame_ = gr_capture_frame();
    next_transition_pop_ = true;
  }
}

void ScreenRecoveryUI::DrawHomePageLocked(int selection) {
  recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
  recovery_ui::ui::HomePage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                  margin_height_, selection, &home_card_bounds_);
}

void ScreenRecoveryUI::DrawFastbootdPageLocked(TextMenu* text_menu) {
  std::vector<std::string> items;
  items.reserve(text_menu->ItemsCount());
  for (size_t i = 0; i < text_menu->ItemsCount(); ++i) {
    items.push_back(text_menu->TextItem(i));
  }
  recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
  fastbootd_progress_.anim_time_sec = SteadyAnimSeconds();
  recovery_ui::ui::FastbootdPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                       margin_height_, title_lines_, items, text_menu->selection(),
                                       &menu_page_layout_, &fastbootd_progress_);
  text_menu->SetMaxDisplayItems(items.size());
}

std::vector<std::string> ScreenRecoveryUI::CollectTextLogLinesLocked() const {
  std::vector<std::string> lines;
  if (!text_ || text_rows_ == 0) return lines;
  lines.reserve(text_rows_);
  for (size_t i = 0; i < text_rows_; ++i) {
    const size_t row = (text_row_ + 1 + i) % text_rows_;
    if (text_[row] && text_[row][0] != '\0') {
      lines.emplace_back(text_[row]);
    }
  }
  return lines;
}

static float SteadyAnimSeconds() {
  static const auto kStart = std::chrono::steady_clock::now();
  return std::chrono::duration<float>(std::chrono::steady_clock::now() - kStart).count();
}

namespace {

// Reusable AOSP Predictive Back + spring-physics BackPanel overlay controller for subpages.
struct EdgeBackSession {
  std::unique_ptr<GRSurface> base_frame;
  recovery_ui::ui::BackPanelState state{};
  recovery_ui::ui::BackPanelAnimator animator{};
  std::chrono::steady_clock::time_point last_step_time{};

  void OnDrag(int packed, int touch_y, const GRSurface* underlying,
              const std::function<void()>& render_base_locked, std::mutex& mtx) {
    const int pull = packed & 0xFFFF;
    const bool from_left = ((packed >> 16) & 1) != 0;
    const bool triggered = ((packed >> 17) & 1) != 0;
    if (triggered && !state.triggered) {
      recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kTick);
    }
    const auto now_tp = std::chrono::steady_clock::now();
    float dt = 0.016f;
    if (state.active) {
      dt = std::chrono::duration<float>(now_tp - last_step_time).count();
    } else {
      animator.Reset();
    }
    last_step_time = now_tp;

    state.active = true;
    state.from_left = from_left;
    state.touch_y = touch_y;
    state.pull_px = static_cast<float>(pull);
    state.triggered = triggered;
    state.committed_t = 0.0f;

    const float scale = static_cast<float>(std::min(gr_fb_width(), gr_fb_height())) / 380.0f;
    animator.Step(state, scale, dt);

    std::lock_guard<std::mutex> lg(mtx);
    if (!base_frame) {
      render_base_locked();
      base_frame = gr_capture_frame();
    }
    if (!base_frame) return;
    recovery_ui::ui::BackPanel::CompositePredictiveBack(
        underlying, base_frame.get(), state, recovery_ui::ui::DefaultTheme(), &animator);
    gr_flip();
  }

  // Returns true if the gesture committed a Back navigation.
  bool OnEnd(int triggered_flag, const GRSurface* underlying, std::mutex& mtx) {
    const bool committed = (triggered_flag != 0) && state.active;
    const float scale = static_cast<float>(std::min(gr_fb_width(), gr_fb_height())) / 380.0f;
    if (base_frame && state.active) {
      if (committed) {
        for (int f = 1; f <= 10; ++f) {
          state.committed_t = static_cast<float>(f) / 10.0f;
          animator.Step(state, scale, 0.016f);
          std::lock_guard<std::mutex> lg(mtx);
          recovery_ui::ui::BackPanel::CompositePredictiveBack(
              underlying, base_frame.get(), state, recovery_ui::ui::DefaultTheme(), &animator);
          gr_flip();
          usleep(12000);
        }
      } else {
        const float start_pull = state.pull_px;
        for (int f = 1; f <= 8; ++f) {
          const float u = static_cast<float>(f) / 8.0f;
          const float ease = 1.0f - (1.0f - u) * (1.0f - u);
          state.pull_px = start_pull * (1.0f - ease);
          state.triggered = false;
          animator.Step(state, scale, 0.016f);
          std::lock_guard<std::mutex> lg(mtx);
          recovery_ui::ui::BackPanel::CompositePredictiveBack(
              underlying, base_frame.get(), state, recovery_ui::ui::DefaultTheme(), &animator);
          gr_flip();
          usleep(12000);
        }
        std::lock_guard<std::mutex> lg(mtx);
        gr_blit(base_frame.get(), 0, 0, gr_fb_width(), gr_fb_height(), 0, 0);
        gr_flip();
      }
    }
    base_frame.reset();
    state = {};
    animator.Reset();
    return committed;
  }
};

}  // namespace

void ScreenRecoveryUI::DrawProgressPageLocked() {
  recovery_ui::ui::ProgressState state;
  if (current_icon_ == ERASING) {
    state.kind = recovery_ui::ui::ProgressKind::kErasing;
  } else if (current_icon_ == ERROR) {
    state.kind = recovery_ui::ui::ProgressKind::kError;
  } else if (current_icon_ == INSTALLING_UPDATE || progressBarType != EMPTY) {
    state.kind = recovery_ui::ui::ProgressKind::kInstalling;
  } else {
    state.kind = recovery_ui::ui::ProgressKind::kIdle;
  }
  state.determinate = (progressBarType == DETERMINATE);
  state.fraction = progressScopeStart + progress * progressScopeSize;
  state.anim_time_sec = SteadyAnimSeconds();
  state.stage = stage;
  state.max_stage = max_stage;
  state.log_lines = CollectTextLogLinesLocked();

  recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
  recovery_ui::ui::ProgressPage::DrawProgress(canvas, recovery_ui::ui::DefaultTheme(),
                                              margin_width_, margin_height_, state);
}

void ScreenRecoveryUI::DrawMenuPageLocked(TextMenu* text_menu) {
  std::vector<std::string> items;
  items.reserve(text_menu->ItemsCount());
  for (size_t i = 0; i < text_menu->ItemsCount(); ++i) {
    items.push_back(text_menu->TextItem(i));
  }

  recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
  if (recovery_ui::ui::InstallConfirmPage::ShouldUseInstallConfirmPage(text_menu->text_headers(),
                                                                       items)) {
    recovery_ui::ui::InstallConfirmPage::Draw(
        canvas, recovery_ui::ui::DefaultTheme(), margin_width_, margin_height_,
        text_menu->text_headers(), items, text_menu->selection(), !text_menu->IsMain(),
        &menu_page_layout_);
    text_menu->SetMaxDisplayItems(items.size());
    return;
  }
  if (recovery_ui::ui::ProgressPage::ShouldUseSideloadWaitingPage(text_menu->text_headers(),
                                                                  items)) {
    recovery_ui::ui::ProgressPage::DrawSideloadWaiting(
        canvas, recovery_ui::ui::DefaultTheme(), margin_width_, margin_height_,
        text_menu->text_headers(), items, text_menu->selection(), CollectTextLogLinesLocked(),
        &menu_page_layout_, SteadyAnimSeconds());
    text_menu->SetMaxDisplayItems(items.size());
    return;
  }
  if (recovery_ui::ui::WarningPage::ShouldUseWarningPage(text_menu->text_headers(), items)) {
    recovery_ui::ui::WarningPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                       margin_height_, text_menu->text_headers(), items,
                                       text_menu->selection(), !text_menu->IsMain(),
                                       &menu_page_layout_);
    text_menu->SetMaxDisplayItems(items.size());
    return;
  }

  const size_t prev_start = text_menu->MenuStart();
  recovery_ui::ui::MenuPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                  margin_height_, text_menu->text_headers(), items, prev_start,
                                  text_menu->selection(), !text_menu->IsMain(),
                                  &menu_page_layout_, &menu_toggle_state_, menu_scroll_y_);
  if (menu_page_layout_.max_visible_items > 0) {
    text_menu->SetMaxDisplayItems(menu_page_layout_.max_visible_items);
  }
}

void ScreenRecoveryUI::SetMenuToggleState(bool system_mounted, bool adb_enabled, bool animate) {
  std::lock_guard<std::mutex> lg(updateMutex);
  menu_toggle_target_.system_mounted = system_mounted ? 1.0f : 0.0f;
  menu_toggle_target_.adb_enabled = adb_enabled ? 1.0f : 0.0f;
  if (animate) {
    menu_toggle_anim_pending_ = true;
    last_page_frame_.reset();
    next_transition_pop_ = false;
  } else {
    menu_toggle_state_ = menu_toggle_target_;
    menu_toggle_anim_pending_ = false;
  }
}

int ScreenRecoveryUI::ScreenWidth() const {
  return gr_fb_width();
}

int ScreenRecoveryUI::ScreenHeight() const {
  return gr_fb_height();
}

void ScreenRecoveryUI::DrawSurface(const GRSurface* surface, int sx, int sy, int w, int h, int dx,
                                   int dy) const {
  gr_blit(surface, sx, sy, w, h, dx, dy);
}

int ScreenRecoveryUI::DrawHorizontalRule(int y) const {
  gr_fill(0, y + 4, ScreenWidth(), y + 6);
  return 8;
}

void ScreenRecoveryUI::DrawHighlightBar(int x, int y, int width, int height) const {
  if (y + height > ScreenHeight())
    height = ScreenHeight() - y;
  gr_fill(x, y, x + width, y + height);
}

void ScreenRecoveryUI::DrawScrollBar(int y, int height) const {
  int x = ScreenWidth() - margin_width_;
  int width = 8;
  gr_fill(x - width, y, x, y + height);
}

void ScreenRecoveryUI::DrawFill(int x, int y, int w, int h) const {
  gr_fill(x, y, w, h);
}

void ScreenRecoveryUI::DrawTextIcon(int x, int y, const GRSurface* surface) const {
  gr_texticon(x, y, surface);
}

int ScreenRecoveryUI::DrawTextLine(int x, int y, const std::string& line, bool bold) const {
  gr_text(gr_sys_font(), x, y, line.c_str(), bold);
  return char_height_ + 4;
}

int ScreenRecoveryUI::DrawTextLines(int x, int y, const std::vector<std::string>& lines) const {
  int offset = 0;
  for (const auto& line : lines) {
    offset += DrawTextLine(x, y + offset, line, false);
  }
  return offset;
}

int ScreenRecoveryUI::DrawWrappedTextLines(int x, int y,
                                           const std::vector<std::string>& lines) const {
  // Keep symmetrical margins based on the given offset (i.e. x).
  size_t text_cols = (ScreenWidth() - x * 2) / char_width_;
  int offset = 0;
  for (const auto& line : lines) {
    size_t next_start = 0;
    while (next_start < line.size()) {
      std::string sub = line.substr(next_start, text_cols + 1);
      if (sub.size() <= text_cols) {
        next_start += sub.size();
      } else {
        // Line too long and must be wrapped to text_cols columns.
        size_t last_space = sub.find_last_of(" \t\n");
        if (last_space == std::string::npos) {
          // No space found, just draw as much as we can.
          sub.resize(text_cols);
          next_start += text_cols;
        } else {
          sub.resize(last_space);
          next_start += last_space + 1;
        }
      }
      offset += DrawTextLine(x, y + offset, sub, false);
    }
  }
  return offset;
}

void ScreenRecoveryUI::SetTitle(const std::vector<std::string>& lines) {
  title_lines_ = lines;
}

std::vector<std::string> ScreenRecoveryUI::GetMenuHelpMessage() const {
  // clang-format off
  static std::vector<std::string> REGULAR_HELP{
    "Use the volume up/down keys to navigate.",
    "Use the power key to select.",
  };
  static std::vector<std::string> LONG_PRESS_HELP{
    "Any button cycles highlight.",
    "Long-press activates.",
  };
  static const std::vector<std::string> NO_HELP = {};
  // clang-format on
  return HasTouchScreen() ? NO_HELP : HasThreeButtons() ? REGULAR_HELP : LONG_PRESS_HELP;
}

// Redraws everything on the screen. Does not flip pages. Should only be called with updateMutex
// locked.
void ScreenRecoveryUI::draw_screen_locked() {
  if (!show_text) {
    if (!fastbootd_logo_enabled_ &&
        (current_icon_ == INSTALLING_UPDATE || current_icon_ == ERASING ||
         current_icon_ == ERROR || progressBarType != EMPTY)) {
      DrawProgressPageLocked();
      return;
    }
    draw_background_locked();
    draw_foreground_locked();
    return;
  }

  if (menu_ && menu_->IsMain() && menu_->ItemsCount() == recovery_ui::ui::HomePage::kCardCount &&
      !fastbootd_logo_enabled_) {
    DrawHomePageLocked(menu_->selection());
    return;
  }

  if (menu_ && menu_->AsTextMenu() != nullptr && fastbootd_logo_enabled_) {
    DrawFastbootdPageLocked(menu_->AsTextMenu());
    return;
  }

  if (menu_ && menu_->AsTextMenu() != nullptr && !fastbootd_logo_enabled_) {
    DrawMenuPageLocked(menu_->AsTextMenu());
    return;
  }

  if (!menu_ && !fastbootd_logo_enabled_) {
    if (current_icon_ == INSTALLING_UPDATE || current_icon_ == ERASING ||
        current_icon_ == ERROR || progressBarType != EMPTY) {
      DrawProgressPageLocked();
    }
    return;
  }

  gr_color(0, 0, 0, 255);
  gr_clear();

  draw_menu_and_text_buffer_locked(GetMenuHelpMessage());
  draw_battery_capacity_locked();
}

// Draws the menu and text buffer on the screen. Should only be called with updateMutex locked.
void ScreenRecoveryUI::draw_menu_and_text_buffer_locked(
    const std::vector<std::string>& help_message) {
  int y = margin_height_;

  if (menu_) {
    auto& logo = fastbootd_logo_enabled_ ? fastbootd_logo_ : lineage_logo_;
    auto logo_width = gr_get_width(logo.get());
    auto logo_height = gr_get_height(logo.get());
    auto centered_x = ScreenWidth() / 2 - logo_width / 2;
    DrawSurface(logo.get(), 0, 0, logo_width, logo_height, centered_x, y);
    y += logo_height;

    if (!menu_->IsMain()) {
      auto icon_w = gr_get_width(back_icon_.get());
      auto icon_h = gr_get_height(back_icon_.get());
      auto icon_x = (centered_x - margin_width_) / 2 - icon_w / 2 + margin_width_;
      auto icon_y = y - logo_height / 2 - icon_h / 2;
      gr_blit(back_icon_sel_ && menu_->selection() == -1 ? back_icon_sel_.get() : back_icon_.get(),
              0, 0, icon_w, icon_h, icon_x, icon_y);
    }

    int x = margin_width_ + kMenuIndent;
    if (!title_lines_.empty()) {
      SetColor(UIElement::INFO);
      y += DrawTextLines(x, y, title_lines_);
    }
    y += menu_->DrawHeader(x, y);
    menu_start_y_ = y + 12; // Skip horizontal rule and some margin
    menu_->SetMenuHeight(std::max(0, ScreenHeight() - menu_start_y_));
    y += menu_->DrawItems(x, y, ScreenWidth(), IsLongPress());
    if (!help_message.empty()) {
      y -= MenuItemSpacing();
      y += 12; // Skip horizontal rule and some margin
      SetColor(UIElement::INFO);
      y += DrawTextLines(x, y, help_message);
    }
  }

  // Display from the bottom up, until we hit the top of the screen, the bottom of the menu, or
  // we've displayed the entire text buffer.
  SetColor(UIElement::LOG);
  int row = text_row_;
  size_t count = 0;
  for (int ty = ScreenHeight() - margin_height_ - char_height_; ty >= y && count < text_rows_;
       ty -= char_height_, ++count) {
    DrawTextLine(margin_width_, ty, text_[row], false);
    --row;
    if (row < 0) row = text_rows_ - 1;
  }
}

// Draws the battery capacity on the screen. Should only be called with updateMutex locked.
void ScreenRecoveryUI::draw_battery_capacity_locked() {
  int x;
  int y = margin_height_ + gr_get_height(lineage_logo_.get());
  int icon_x, icon_y, icon_h, icon_w;

  if (is_battery_less) return;

  // Battery status
  std::string batt_capacity = std::to_string(batt_capacity_) + '%';

  if (charging_)
    batt_capacity.push_back('+');
  else if (batt_capacity.back() == '+')
    batt_capacity.pop_back();

  if (menu_) {
    // Battery icon
    x = (ScreenWidth() - margin_width_ * 2 - kMenuIndent) - char_width_;

    SetColor(UIElement::INFO);

    // Top
    icon_x = x + char_width_ / 3;
    icon_y = y;
    icon_w = char_width_ / 3;
    icon_h = char_height_ / 12;
    gr_fill(icon_x, icon_y, icon_x + icon_w, icon_y + icon_h);

    // Main rect
    icon_x = x;
    icon_y = y + icon_h;
    icon_w = char_width_;
    icon_h = char_height_ - (char_height_ / 12);
    gr_fill(icon_x, icon_y, icon_x + icon_w, icon_y + icon_h);

    // Capacity
    if (batt_capacity_ <= 15) SetColor(UIElement::BATTERY_LOW);
    icon_x = x + char_width_ / 6;
    icon_y = y + char_height_ / 12;
    icon_w = char_width_ - (2 * char_width_ / 6);
    icon_h = char_height_ - (3 * char_height_ / 12);
    int cap_h = icon_h * batt_capacity_ / 100;
    gr_fill(icon_x, icon_y + icon_h - cap_h, icon_x + icon_w, icon_y + icon_h);
    gr_color(0, 0, 0, 255);
    gr_fill(icon_x, icon_y, icon_x + icon_w, icon_y + icon_h - cap_h);

    x -= char_width_;  // Separator

    // Battery text
    SetColor(UIElement::INFO);
    x -= batt_capacity.size() * char_width_;
    DrawTextLine(x, icon_y, batt_capacity.c_str(), false);
  }
}

// Redraw everything on the screen and flip the screen (make it visible).
// Should only be called with updateMutex locked.
void ScreenRecoveryUI::update_screen_locked() {
  if (show_text && !menu_ && !fastbootd_logo_enabled_ &&
      current_icon_ != INSTALLING_UPDATE && current_icon_ != ERASING &&
      current_icon_ != ERROR && progressBarType == EMPTY) {
    return;
  }
  draw_screen_locked();
  gr_flip();
}

// Updates only the progress bar, if possible, otherwise redraws the screen.
// Should only be called with updateMutex locked.
void ScreenRecoveryUI::update_progress_locked() {
  if (show_text || !pagesIdentical) {
    draw_screen_locked();  // Must redraw the whole screen
    pagesIdentical = true;
  } else {
    draw_foreground_locked();  // Draw only the progress bar and overlays
  }
  gr_flip();
}

void ScreenRecoveryUI::BattMonitorThreadLoop() {
  using aidl::android::hardware::health::BatteryStatus;
  using android::hardware::health::InitHealthdConfig;

  auto config = std::make_unique<healthd_config>();
  InitHealthdConfig(config.get());

  auto batt_monitor = std::make_unique<android::BatteryMonitor>();
  batt_monitor->init(config.get());

  bool is_first_call = true;

  while (!batt_monitor_thread_stopped_) {
    bool redraw = false;
    {
      std::lock_guard<std::mutex> lg(updateMutex);

      auto charge_status = static_cast<BatteryStatus>(batt_monitor->getChargeStatus());
      // Treat unknown status as on charger.
      bool charging = (charge_status != BatteryStatus::DISCHARGING &&
                       charge_status != BatteryStatus::NOT_CHARGING &&
                       charge_status != BatteryStatus::FULL);
      if (charging_ != charging) {
        charging_ = charging;
        redraw = true;
      }

      android::BatteryProperty prop;
      android::base::Timer t;
      android::status_t status;
      while (t.duration() < 5s) {
        status = batt_monitor->getProperty(android::BATTERY_PROP_CAPACITY, &prop);
        if (status == android::OK || !is_first_call) {
          break;
        }

        LOG(WARNING) << "Trying again for reinitializing battery info";
        if (redraw) update_screen_locked();
        batt_monitor->init(config.get());
        std::this_thread::sleep_for(100ms);
      }
      is_first_call = false;

      // If we can't read battery percentage, it may be a device without battery. In this
      // situation, use 100 as a fake battery percentage.
      if (status != android::OK) {
        prop.valueInt64 = 100;
      }

      int32_t batt_capacity = static_cast<int32_t>(prop.valueInt64);
      if (batt_capacity_ != batt_capacity) {
        batt_capacity_ = batt_capacity;
        redraw = true;
      }

      if (redraw) update_screen_locked();
    }
    std::this_thread::sleep_for(5s);
  }
}

void ScreenRecoveryUI::ProgressThreadLoop() {
  double interval = 1.0 / animation_fps_;
  while (!progress_thread_stopped_) {
    double start = now();
    bool redraw = false;
    bool wavy_active = false;
    {
      std::lock_guard<std::mutex> lg(updateMutex);

      // update the installation animation, if active
      // skip this if we have a text overlay (too expensive to update)
      if ((current_icon_ == INSTALLING_UPDATE || current_icon_ == ERASING) && !show_text) {
        if (!intro_done_) {
          if (current_frame_ == intro_frames_.size() - 1) {
            intro_done_ = true;
            current_frame_ = 0;
          } else {
            ++current_frame_;
          }
        } else {
          current_frame_ = (current_frame_ + 1) % loop_frames_.size();
        }

        redraw = true;
      }

      // move the progress bar forward on timed intervals, if configured
      int duration = progressScopeDuration;
      if (progressBarType == DETERMINATE && duration > 0) {
        double elapsed = now() - progressScopeTime;
        float p = 1.0 * elapsed / duration;
        if (p > 1.0) p = 1.0;
        if (p > progress) {
          progress = p;
          redraw = true;
        }
      }

      // Poll live fastbootd [FBD] telemetry from /dev/kmsg while in fastbootD mode.
      if (fastbootd_logo_enabled_) {
        if (fastbootd_kmsg_fd_ < 0) {
          fastbootd_progress_ = {};
          fastbootd_kmsg_fd_ = open("/dev/kmsg", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
          if (fastbootd_kmsg_fd_ >= 0) {
            lseek(fastbootd_kmsg_fd_, 0, SEEK_END);
          }
        }
        bool fbd_changed = false;
        if (fastbootd_kmsg_fd_ >= 0) {
          char kbuf[512];
          for (int i = 0; i < 64; ++i) {
            ssize_t r = read(fastbootd_kmsg_fd_, kbuf, sizeof(kbuf) - 1);
            if (r <= 0) {
              if (r < 0 && errno == EPIPE) continue;
              break;
            }
            kbuf[r] = '\0';
            if (recovery_ui::ui::FastbootdPage::ParseKmsgLine(
                    std::string_view(kbuf, static_cast<size_t>(r)), &fastbootd_progress_)) {
              fbd_changed = true;
            }
          }
        }
        if (fbd_changed || fastbootd_progress_.IsAnimating()) {
          wavy_active = true;
        }
      } else if (fastbootd_kmsg_fd_ >= 0) {
        close(fastbootd_kmsg_fd_);
        fastbootd_kmsg_fd_ = -1;
        fastbootd_progress_ = {};
      }

      // Animate wavy progress bar on Glif installing / erasing / sideload screens
      // (both interactive and unattended BCB flows).
      if (!fastbootd_logo_enabled_) {
        if (!menu_ && (current_icon_ == INSTALLING_UPDATE || current_icon_ == ERASING ||
                       progressBarType != EMPTY)) {
          wavy_active = true;
        } else if (show_text && menu_ && menu_->AsTextMenu() != nullptr &&
                   menu_->ItemsCount() == 1) {
          const auto& hdrs = menu_->AsTextMenu()->text_headers();
          if (!hdrs.empty() && (hdrs[0] == "ADB Sideload" || hdrs[0] == "Rescue mode")) {
            wavy_active = true;
          }
        }
      }

      if (wavy_active) {
        update_screen_locked();
      } else if (redraw) {
        update_progress_locked();
      }
    }

    double end = now();
    if (wavy_active) {
      double delay = (1.0 / 60.0) - (end - start);
      if (delay < 0.004) delay = 0.004;
      usleep(static_cast<useconds_t>(delay * 1000000));
    } else {
      // minimum of 20ms delay between frames
      double delay = interval - (end - start);
      if (delay < 0.02) delay = 0.02;
      usleep(static_cast<useconds_t>(delay * 1000000));
    }
  }
}

std::unique_ptr<GRSurface> ScreenRecoveryUI::LoadBitmap(const std::string& filename) {
  GRSurface* surface;
  if (auto result = res_create_display_surface(filename.c_str(), &surface); result < 0) {
    LOG(ERROR) << "Failed to load bitmap " << filename << " (error " << result << ")";
    return nullptr;
  }
  return std::unique_ptr<GRSurface>(surface);
}

std::unique_ptr<GRSurface> ScreenRecoveryUI::LoadLocalizedBitmap(const std::string& filename) {
  GRSurface* surface;
  auto result = res_create_localized_alpha_surface(filename.c_str(), locale_.c_str(), &surface);
  if (result == 0) {
    return std::unique_ptr<GRSurface>(surface);
  }

  result = res_create_localized_alpha_surface(filename.c_str(), DEFAULT_LOCALE, &surface);
  if (result == 0) {
    return std::unique_ptr<GRSurface>(surface);
  }

  return nullptr;
}

static char** Alloc2d(size_t rows, size_t cols) {
  char** result = new char*[rows];
  for (size_t i = 0; i < rows; ++i) {
    result[i] = new char[cols];
    memset(result[i], 0, cols);
  }
  return result;
}

// Choose the right background string to display during update.
void ScreenRecoveryUI::SetSystemUpdateText(bool security_update) {
  if (security_update) {
    installing_text_ = LoadLocalizedBitmap("installing_security_text");
  } else {
    installing_text_ = LoadLocalizedBitmap("installing_text");
  }
  Redraw();
}

bool ScreenRecoveryUI::InitTextParams() {
  // gr_init() would return successfully on font initialization failure.
  if (gr_sys_font() == nullptr) {
    return false;
  }
  gr_font_size(gr_sys_font(), &char_width_, &char_height_);
  gr_font_size(gr_menu_font(), &menu_char_width_, &menu_char_height_);
  text_rows_ = (ScreenHeight() - margin_height_ * 2) / char_height_;
  text_cols_ = (ScreenWidth() - margin_width_ * 2) / char_width_;
  return true;
}

bool ScreenRecoveryUI::LoadWipeDataMenuText() {
  // Ignores the errors since the member variables will stay as nullptr.
  cancel_wipe_data_text_ = LoadLocalizedBitmap("cancel_wipe_data_text");
  factory_data_reset_text_ = LoadLocalizedBitmap("factory_data_reset_text");
  try_again_text_ = LoadLocalizedBitmap("try_again_text");
  wipe_data_confirmation_text_ = LoadLocalizedBitmap("wipe_data_confirmation_text");
  wipe_data_menu_header_text_ = LoadLocalizedBitmap("wipe_data_menu_header_text");
  return true;
}

static bool InitGraphics() {
  // Default timeout is 5 seconds, same as init wait for file
  // 10ms increments
  const unsigned timeout =
      android::base::GetIntProperty("ro.recovery.ui.graphics_timeout_ms", 5000) / 10;
  for (auto retry = timeout; retry > 0; --retry) {
    if (gr_init() == 0) {
      if (retry < timeout) {
        // Log message like init wait for file completion log for consistency.
        LOG(WARNING) << "wait for 'graphics' took " << ((timeout - retry) * 10) << "ms";
      }
      return true;
    }
    std::this_thread::sleep_for(10ms);
  }
  // Log message like init wait for file timeout log for consistency.
  LOG(ERROR) << "timeout wait for 'graphics' took " << (timeout * 10) << "ms";
  return false;
}

bool ScreenRecoveryUI::Init(const std::string& locale) {
  RecoveryUI::Init(locale);

  if (!InitGraphics()) {
    return false;
  }
  is_graphics_available = true;

  if (!InitTextParams()) {
    return false;
  }
  menu_draw_funcs_ = std::make_unique<MenuDrawFunctions>(*this);

  if (blank_unblank_on_init_) {
    gr_fb_blank(true);
    gr_fb_blank(false);
  }

  // Are we portrait or landscape?
  layout_ = (gr_fb_width() > gr_fb_height()) ? LANDSCAPE : PORTRAIT;
  // Are we the large variant of our base layout?
  if (gr_fb_height() > PixelsFromDp(800)) ++layout_;

  text_ = Alloc2d(text_rows_, text_cols_ + 1);
  file_viewer_text_ = Alloc2d(text_rows_, text_cols_ + 1);

  text_col_ = text_row_ = 0;

  // Set up the locale info.
  SetLocale(locale);

  error_icon_ = LoadBitmap("icon_error");

  progress_bar_empty_ = LoadBitmap("progress_empty");
  progress_bar_fill_ = LoadBitmap("progress_fill");
  stage_marker_empty_ = LoadBitmap("stage_empty");
  stage_marker_fill_ = LoadBitmap("stage_fill");

  erasing_text_ = LoadLocalizedBitmap("erasing_text");
  no_command_text_ = LoadLocalizedBitmap("no_command_text");
  error_text_ = LoadLocalizedBitmap("error_text");

  back_icon_ = LoadBitmap("ic_back");
  back_icon_sel_ = LoadBitmap("ic_back_sel");
  if (android::base::GetBoolProperty("ro.boot.dynamic_partitions", false) ||
      android::base::GetBoolProperty("ro.fastbootd.available", true)) {
    lineage_logo_ = LoadBitmap("logo_image_switch");
    fastbootd_logo_ = LoadBitmap("fastbootd");
  } else {
    lineage_logo_ = LoadBitmap("logo_image");
  }

  // Background text for "installing_update" could be "installing update" or
  // "installing security update". It will be set after Init() according to the commands in BCB.
  installing_text_.reset();

  LoadWipeDataMenuText();

  LoadAnimation();

  is_battery_less = android::base::GetBoolProperty("ro.recovery.batteryless", false);
  if (!is_battery_less)
    // Keep the battery capacity updated.
    batt_monitor_thread_ = std::thread(&ScreenRecoveryUI::BattMonitorThreadLoop, this);

  // Keep the progress bar updated, even when the process is otherwise busy.
  progress_thread_ = std::thread(&ScreenRecoveryUI::ProgressThreadLoop, this);

  // set the callback for hall sensor event
  (void)ev_sync_sw_state([this](auto&& a, auto&& b) { return this->SetSwCallback(a, b);});

  return true;
}

std::string ScreenRecoveryUI::GetLocale() const {
  return locale_;
}

void ScreenRecoveryUI::LoadAnimation() {
  std::unique_ptr<DIR, decltype(&closedir)> dir(opendir(Paths::Get().resource_dir().c_str()),
                                                closedir);
  dirent* de;
  std::vector<std::string> intro_frame_names;
  std::vector<std::string> loop_frame_names;

  while ((de = readdir(dir.get())) != nullptr) {
    int value, num_chars;
    if (sscanf(de->d_name, "intro%d%n.png", &value, &num_chars) == 1) {
      intro_frame_names.emplace_back(de->d_name, num_chars);
    } else if (sscanf(de->d_name, "loop%d%n.png", &value, &num_chars) == 1) {
      loop_frame_names.emplace_back(de->d_name, num_chars);
    }
  }

  size_t intro_frames = intro_frame_names.size();
  size_t loop_frames = loop_frame_names.size();

  // It's okay to not have an intro.
  if (intro_frames == 0) intro_done_ = true;
  // But you must have an animation.
  if (loop_frames == 0) abort();

  std::sort(intro_frame_names.begin(), intro_frame_names.end());
  std::sort(loop_frame_names.begin(), loop_frame_names.end());

  intro_frames_.clear();
  intro_frames_.reserve(intro_frames);
  for (const auto& frame_name : intro_frame_names) {
    intro_frames_.emplace_back(LoadBitmap(frame_name));
  }

  loop_frames_.clear();
  loop_frames_.reserve(loop_frames);
  for (const auto& frame_name : loop_frame_names) {
    loop_frames_.emplace_back(LoadBitmap(frame_name));
  }
}

void ScreenRecoveryUI::SetBackground(Icon icon) {
  std::lock_guard<std::mutex> lg(updateMutex);

  current_icon_ = icon;
  update_screen_locked();
}

void ScreenRecoveryUI::SetProgressType(ProgressType type) {
  std::lock_guard<std::mutex> lg(updateMutex);
  if (progressBarType != type) {
    progressBarType = type;
  }
  progressScopeStart = 0;
  progressScopeSize = 0;
  progress = 0;
  update_progress_locked();
}

void ScreenRecoveryUI::ShowProgress(float portion, float seconds) {
  std::lock_guard<std::mutex> lg(updateMutex);
  progressBarType = DETERMINATE;
  progressScopeStart += progressScopeSize;
  progressScopeSize = portion;
  progressScopeTime = now();
  progressScopeDuration = seconds;
  progress = 0;
  update_progress_locked();
}

void ScreenRecoveryUI::SetProgress(float fraction) {
  std::lock_guard<std::mutex> lg(updateMutex);
  if (fraction < 0.0) fraction = 0.0;
  if (fraction > 1.0) fraction = 1.0;
  if (progressBarType == DETERMINATE && fraction > progress) {
    // Skip updates that aren't visibly different.
    int width = gr_get_width(progress_bar_empty_.get());
    float scale = width * progressScopeSize;
    if ((int)(progress * scale) != (int)(fraction * scale)) {
      progress = fraction;
      update_progress_locked();
    }
  }
}

void ScreenRecoveryUI::SetStage(int current, int max) {
  std::lock_guard<std::mutex> lg(updateMutex);
  stage = current;
  max_stage = max;
}

void ScreenRecoveryUI::PrintV(const char* fmt, bool copy_to_stdout, va_list ap) {
  std::string str;
  android::base::StringAppendV(&str, fmt, ap);

  if (copy_to_stdout) {
    fputs(str.c_str(), stdout);
  }

  std::lock_guard<std::mutex> lg(updateMutex);
  if (text_rows_ > 0 && text_cols_ > 0) {
    for (const char* ptr = str.c_str(); *ptr != '\0'; ++ptr) {
      if (*ptr == '\n' || text_col_ >= text_cols_) {
        text_[text_row_][text_col_] = '\0';
        text_col_ = 0;
        text_row_ = (text_row_ + 1) % text_rows_;
      }
      if (*ptr != '\n') text_[text_row_][text_col_++] = *ptr;
    }
    text_[text_row_][text_col_] = '\0';
    update_screen_locked();
  }
}

void ScreenRecoveryUI::Print(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  PrintV(fmt, true, ap);
  va_end(ap);
}

void ScreenRecoveryUI::PrintOnScreenOnly(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  PrintV(fmt, false, ap);
  va_end(ap);
}

void ScreenRecoveryUI::PutChar(char ch) {
  std::lock_guard<std::mutex> lg(updateMutex);
  if (ch != '\n') text_[text_row_][text_col_++] = ch;
  if (ch == '\n' || text_col_ >= text_cols_) {
    text_col_ = 0;
    ++text_row_;
  }
}

void ScreenRecoveryUI::ClearText() {
  std::lock_guard<std::mutex> lg(updateMutex);
  text_col_ = 0;
  text_row_ = 0;
  for (size_t i = 0; i < text_rows_; ++i) {
    memset(text_[i], 0, text_cols_ + 1);
  }
}

void ScreenRecoveryUI::ShowFile(FILE* fp) {
  std::vector<off_t> offsets;
  offsets.push_back(ftello(fp));
  ClearText();

  struct stat sb;
  fstat(fileno(fp), &sb);

  bool show_prompt = false;
  while (true) {
    if (show_prompt) {
      PrintOnScreenOnly("--(%d%% of %d bytes)--",
                        static_cast<int>(100 * (double(ftello(fp)) / double(sb.st_size))),
                        static_cast<int>(sb.st_size));
      Redraw();
      while (show_prompt) {
        show_prompt = false;
        InputEvent evt = WaitInputEvent();
        if (evt.type() == EventType::EXTRA) {
          if (evt.key() == static_cast<int>(KeyError::INTERRUPTED)) {
            return;
          }
        }
        if (evt.type() != EventType::KEY) {
          show_prompt = true;
          continue;
        }
        if (evt.key() == KEY_POWER || evt.key() == KEY_ENTER || evt.key() == KEY_BACKSPACE ||
            evt.key() == KEY_BACK || evt.key() == KEY_HOMEPAGE ||
            evt.key() == KEY_ESC || evt.key() == KEY_LEFTMETA || evt.key() == KEY_RIGHTMETA) {
          return;
        } else if (evt.key() == KEY_UP || evt.key() == KEY_VOLUMEUP || evt.key() == KEY_SCROLLUP ||
                   evt.key() == KEY_PAGEUP) {
          if (offsets.size() <= 1) {
            show_prompt = true;
          } else {
            offsets.pop_back();
            fseek(fp, offsets.back(), SEEK_SET);
          }
        } else {
          if (feof(fp)) {
            return;
          }
          offsets.push_back(ftello(fp));
        }
      }
      ClearText();
    }

    int ch = getc(fp);
    if (ch == EOF) {
      while (text_row_ < text_rows_ - 1) PutChar('\n');
      show_prompt = true;
    } else {
      PutChar(ch);
      if (text_col_ == 0 && text_row_ >= text_rows_ - 1) {
        show_prompt = true;
      }
    }
  }
}

void ScreenRecoveryUI::ShowFile(const std::string& filename) {
  std::unique_ptr<FILE, decltype(&fclose)> fp(fopen(filename.c_str(), "re"), fclose);
  if (!fp) {
    Print("  Unable to open %s: %s\n", filename.c_str(), strerror(errno));
    return;
  }

  const size_t slash = filename.find_last_of('/');
  const std::string title = (slash != std::string::npos) ? filename.substr(slash + 1) : filename;

  // Read up to the last 2 MB of the log file so huge logs open instantaneously.
  struct stat sb {};
  if (fstat(fileno(fp.get()), &sb) == 0 && sb.st_size > 2 * 1024 * 1024) {
    fseeko(fp.get(), sb.st_size - 2 * 1024 * 1024, SEEK_SET);
    int ch;
    while ((ch = getc(fp.get())) != EOF && ch != '\n') {}
  }

  std::vector<std::string> lines;
  std::string line;
  int ch;
  while ((ch = getc(fp.get())) != EOF) {
    if (ch == '\r') continue;
    if (ch == '\n') {
      lines.push_back(std::move(line));
      line.clear();
    } else if (ch >= 32 && ch <= 126) {
      line.push_back(static_cast<char>(ch));
    } else if (ch == '\t') {
      line.append(4, ' ');
    }
  }
  if (!line.empty()) {
    lines.push_back(std::move(line));
  }
  ShowLogLines(title, std::move(lines));
}

void ScreenRecoveryUI::ShowLogLines(const std::string& title, std::vector<std::string> lines) {
  recovery_ui::ui::LogViewerState state;
  state.title = title;
  state.lines = std::move(lines);

  recovery_ui::ui::VirtualKeyboard keyboard;
  recovery_ui::ui::LogViewerLayout layout{};

  auto redraw_viewer = [&]() {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::LogViewerPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                         margin_height_, state, keyboard, &layout);
    gr_flip();
  };

  auto jump_to_active_match = [&]() {
    if (layout.match_count <= 0) return;
    state.active_match = (state.active_match % layout.match_count + layout.match_count) %
                         layout.match_count;
    const int target = layout.match_visual_lines[static_cast<size_t>(state.active_match)];
    state.top_visual_line =
        std::clamp(target - layout.visible_rows / 3, 0, layout.max_top_line);
  };

  {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::LogViewerPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                         margin_height_, state, keyboard, &layout);
    auto to_frame = gr_capture_frame();
    if (last_page_frame_ && to_frame) {
      recovery_ui::ui::PageTransition::Play(last_page_frame_.get(), to_frame.get(),
                                            recovery_ui::ui::TransitionType::kPush);
    } else {
      gr_flip();
    }
    underlying_page_frame_ = std::move(last_page_frame_);
  }
  FlushKeys();

  EdgeBackSession edge_back;
  while (true) {
    const InputEvent evt = WaitInputEvent();
    if (evt.type() == EventType::EXTRA && evt.key() == static_cast<int>(KeyError::INTERRUPTED)) {
      break;
    }
    if (evt.type() == EventType::EDGE_BACK) {
      if (!state.keyboard_open || evt.pos().y() < layout.keyboard_bounds.y) {
        edge_back.OnDrag(
            evt.pos().x(), evt.pos().y(), underlying_page_frame_.get(),
            [&]() {
              recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
              recovery_ui::ui::LogViewerPage::Draw(canvas, recovery_ui::ui::DefaultTheme(),
                                                   margin_width_, margin_height_, state, keyboard,
                                                   &layout);
            },
            updateMutex);
      }
      continue;
    } else if (evt.type() == EventType::EDGE_BACK_END) {
      if (edge_back.OnEnd(evt.pos().x(), underlying_page_frame_.get(), updateMutex)) {
        if (state.keyboard_open) {
          state.keyboard_open = false;
          redraw_viewer();
          continue;
        }
        break;
      }
      continue;
    }
    if (evt.type() == EventType::KEY) {
      const int key = evt.key();
      if (key == KEY_BACK || key == KEY_ESC || key == KEY_POWER) {
        if (state.keyboard_open && key != KEY_POWER) {
          state.keyboard_open = false;
          redraw_viewer();
          continue;
        }
        break;
      }
      if (key == KEY_VOLUMEUP || key == KEY_UP || key == KEY_PAGEUP) {
        const int step = std::max(1, layout.visible_rows - 2);
        state.top_visual_line = std::max(0, state.top_visual_line - step);
        redraw_viewer();
      } else if (key == KEY_VOLUMEDOWN || key == KEY_DOWN || key == KEY_PAGEDOWN) {
        const int step = std::max(1, layout.visible_rows - 2);
        state.top_visual_line = std::min(layout.max_top_line, state.top_visual_line + step);
        redraw_viewer();
      } else if (key == KEY_SCROLLUP) {
        state.top_visual_line = std::max(0, state.top_visual_line - 4);
        redraw_viewer();
      } else if (key == KEY_SCROLLDOWN) {
        state.top_visual_line = std::min(layout.max_top_line, state.top_visual_line + 4);
        redraw_viewer();
      }
    } else if (evt.type() == EventType::TOUCH_HOLD) {
      if (!state.keyboard_open) {
        Point p = evt.pos();
        Point point;
        const auto scaleX = static_cast<double>(p.x()) / ScreenWidth();
        const auto scaleY = static_cast<double>(p.y()) / ScreenHeight();
        switch (gr_touch_rotation()) {
          case GRRotation::NONE:
            point.x(ScreenWidth() * scaleX);
            point.y(ScreenHeight() * scaleY);
            break;
          case GRRotation::RIGHT:
            point.x(ScreenWidth() * scaleY);
            point.y(ScreenHeight() - (ScreenHeight() * scaleX));
            break;
          case GRRotation::DOWN:
            point.x(ScreenWidth() - (ScreenWidth() * scaleX));
            point.y(ScreenHeight() - (ScreenHeight() * scaleY));
            break;
          case GRRotation::LEFT:
            point.x(ScreenWidth() - (ScreenWidth() * scaleY));
            point.y(ScreenHeight() * scaleX);
            break;
        }
        point.x(point.x() - gr_overscan_offset_x());
        point.y(point.y() - gr_overscan_offset_y());
        const int step = std::max(1, layout.visible_rows - 2);
        if (layout.page_up_bounds.Contains(point.x(), point.y()) && state.top_visual_line > 0) {
          recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kTick);
          state.top_visual_line = std::max(0, state.top_visual_line - step);
          redraw_viewer();
        } else if (layout.page_down_bounds.Contains(point.x(), point.y()) &&
                   state.top_visual_line < layout.max_top_line) {
          recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kTick);
          state.top_visual_line = std::min(layout.max_top_line, state.top_visual_line + step);
          redraw_viewer();
        }
      }
    } else if (evt.type() == EventType::TOUCH_DRAG) {
      const int row_px = std::max(12, layout.content_bounds.h / std::max(1, layout.visible_rows));
      const int dlines = -evt.pos().y() / std::max(1, row_px / 2);
      if (dlines != 0) {
        state.top_visual_line =
            std::clamp(state.top_visual_line + dlines, 0, layout.max_top_line);
        redraw_viewer();
      }
    } else if (evt.type() == EventType::TOUCH) {
      Point p = evt.pos();
      Point point;
      const auto scaleX = static_cast<double>(p.x()) / ScreenWidth();
      const auto scaleY = static_cast<double>(p.y()) / ScreenHeight();
      switch (gr_touch_rotation()) {
        case GRRotation::NONE:
          point.x(ScreenWidth() * scaleX);
          point.y(ScreenHeight() * scaleY);
          break;
        case GRRotation::RIGHT:
          point.x(ScreenWidth() * scaleY);
          point.y(ScreenHeight() - (ScreenHeight() * scaleX));
          break;
        case GRRotation::DOWN:
          point.x(ScreenWidth() - (ScreenWidth() * scaleX));
          point.y(ScreenHeight() - (ScreenHeight() * scaleY));
          break;
        case GRRotation::LEFT:
          point.x(ScreenWidth() - (ScreenWidth() * scaleY));
          point.y(ScreenHeight() * scaleX);
          break;
      }
      point.x(point.x() - gr_overscan_offset_x());
      point.y(point.y() - gr_overscan_offset_y());

      if (layout.back_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
        break;
      }
      if (!layout.clear_query_bounds.Empty() &&
          layout.clear_query_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kTick);
        state.query.clear();
        state.active_match = 0;
        redraw_viewer();
        continue;
      }
      if (!layout.prev_match_bounds.Empty() &&
          layout.prev_match_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kTick);
        --state.active_match;
        jump_to_active_match();
        redraw_viewer();
        continue;
      }
      if (!layout.next_match_bounds.Empty() &&
          layout.next_match_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kTick);
        ++state.active_match;
        jump_to_active_match();
        redraw_viewer();
        continue;
      }
      if (layout.search_bar_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
        state.keyboard_open = !state.keyboard_open;
        redraw_viewer();
        continue;
      }
      if (state.keyboard_open) {
        const auto hit = keyboard.HandleTap(point.x(), point.y());
        if (hit.consumed) {
          recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kTick);
          if (!hit.bytes.empty()) {
            if (hit.bytes == "\r" || hit.bytes == "\n") {
              state.keyboard_open = false;
              redraw_viewer();
              if (layout.match_count > 0) {
                state.active_match = 0;
                jump_to_active_match();
                redraw_viewer();
              }
            } else if (hit.bytes == "\x7f" || hit.bytes == "\b") {
              if (!state.query.empty()) {
                state.query.pop_back();
                state.active_match = 0;
              }
              redraw_viewer();
            } else if (hit.bytes.size() == 1 && hit.bytes[0] >= 32 && hit.bytes[0] <= 126) {
              if (state.query.size() < 48) {
                state.query.push_back(hit.bytes[0]);
                state.active_match = 0;
              }
              redraw_viewer();
              if (layout.match_count > 0) {
                jump_to_active_match();
                redraw_viewer();
              }
            }
          } else if (hit.needs_redraw) {
            redraw_viewer();
          }
          continue;
        }
        // Tapping outside the keyboard dismisses it.
        if (layout.content_bounds.Contains(point.x(), point.y())) {
          state.keyboard_open = false;
          redraw_viewer();
          continue;
        }
      } else {
        const int step = std::max(1, layout.visible_rows - 2);
        if (layout.page_up_bounds.Contains(point.x(), point.y())) {
          recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
          state.top_visual_line = std::max(0, state.top_visual_line - step);
          redraw_viewer();
        } else if (layout.page_down_bounds.Contains(point.x(), point.y())) {
          recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
          state.top_visual_line = std::min(layout.max_top_line, state.top_visual_line + step);
          redraw_viewer();
        }
      }
    }
  }

  {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::LogViewerPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                         margin_height_, state, keyboard, &layout);
    last_page_frame_ = gr_capture_frame();
    next_transition_pop_ = true;
  }
}

void ScreenRecoveryUI::ShowDeviceInfo() {
  const auto data = recovery_ui::ui::DeviceInfoPage::Collect(ScreenWidth(), ScreenHeight());
  float scroll_y = 0.0f;
  recovery_ui::ui::MenuPageLayout layout{};

  auto redraw_info = [&]() {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::DeviceInfoPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                          margin_height_, data, scroll_y, &layout);
    gr_flip();
  };

  {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::DeviceInfoPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                          margin_height_, data, scroll_y, &layout);
    auto to_frame = gr_capture_frame();
    if (last_page_frame_ && to_frame) {
      recovery_ui::ui::PageTransition::Play(last_page_frame_.get(), to_frame.get(),
                                            recovery_ui::ui::TransitionType::kPush);
    } else {
      gr_flip();
    }
    underlying_page_frame_ = std::move(last_page_frame_);
  }
  FlushKeys();

  EdgeBackSession edge_back;
  while (true) {
    const InputEvent evt = WaitInputEvent();
    if (evt.type() == EventType::EXTRA && evt.key() == static_cast<int>(KeyError::INTERRUPTED)) {
      break;
    }
    if (evt.type() == EventType::EDGE_BACK) {
      edge_back.OnDrag(
          evt.pos().x(), evt.pos().y(), underlying_page_frame_.get(),
          [&]() {
            recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
            recovery_ui::ui::DeviceInfoPage::Draw(canvas, recovery_ui::ui::DefaultTheme(),
                                                  margin_width_, margin_height_, data, scroll_y,
                                                  &layout);
          },
          updateMutex);
      continue;
    } else if (evt.type() == EventType::EDGE_BACK_END) {
      if (edge_back.OnEnd(evt.pos().x(), underlying_page_frame_.get(), updateMutex)) {
        break;
      }
      continue;
    }
    if (evt.type() == EventType::KEY) {
      const int key = evt.key();
      if (key == KEY_BACK || key == KEY_ESC || key == KEY_POWER) {
        break;
      }
      if (key == KEY_VOLUMEUP || key == KEY_UP || key == KEY_PAGEUP) {
        scroll_y = std::max(0.0f, scroll_y - 240.0f);
        redraw_info();
      } else if (key == KEY_VOLUMEDOWN || key == KEY_DOWN || key == KEY_PAGEDOWN) {
        scroll_y = std::min(static_cast<float>(layout.max_scroll_px), scroll_y + 240.0f);
        redraw_info();
      }
    } else if (evt.type() == EventType::TOUCH_DRAG) {
      const float next =
          std::clamp(scroll_y - static_cast<float>(evt.pos().y()), 0.0f,
                     static_cast<float>(layout.max_scroll_px));
      if (std::fabs(next - scroll_y) >= 0.5f) {
        scroll_y = next;
        redraw_info();
      }
    } else if (evt.type() == EventType::TOUCH_DRAG_END) {
      float vel = -static_cast<float>(evt.pos().y());
      for (int f = 0; f < 24 && std::fabs(vel) > 80.0f; ++f) {
        const float next = std::clamp(scroll_y + vel * 0.016f, 0.0f,
                                      static_cast<float>(layout.max_scroll_px));
        if (std::fabs(next - scroll_y) < 0.5f) break;
        scroll_y = next;
        redraw_info();
        vel *= 0.85f;
        usleep(14000);
      }
      const float collapse = static_cast<float>(layout.collapse_range_px);
      if (collapse > 1.0f && scroll_y > 1.0f && scroll_y < collapse - 1.0f) {
        const float target = (scroll_y < collapse * 0.5f) ? 0.0f : collapse;
        const float start = scroll_y;
        for (int f = 1; f <= 8; ++f) {
          const float u = static_cast<float>(f) / 8.0f;
          const float ease = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
          scroll_y = start + (target - start) * ease;
          redraw_info();
          usleep(14000);
        }
      }
    } else if (evt.type() == EventType::TOUCH) {
      Point p = evt.pos();
      Point point;
      const auto scaleX = static_cast<double>(p.x()) / ScreenWidth();
      const auto scaleY = static_cast<double>(p.y()) / ScreenHeight();
      switch (gr_touch_rotation()) {
        case GRRotation::NONE:
          point.x(ScreenWidth() * scaleX);
          point.y(ScreenHeight() * scaleY);
          break;
        case GRRotation::RIGHT:
          point.x(ScreenWidth() * scaleY);
          point.y(ScreenHeight() - (ScreenHeight() * scaleX));
          break;
        case GRRotation::DOWN:
          point.x(ScreenWidth() - (ScreenWidth() * scaleX));
          point.y(ScreenHeight() - (ScreenHeight() * scaleY));
          break;
        case GRRotation::LEFT:
          point.x(ScreenWidth() - (ScreenWidth() * scaleY));
          point.y(ScreenHeight() * scaleX);
          break;
      }
      point.x(point.x() - gr_overscan_offset_x());
      point.y(point.y() - gr_overscan_offset_y());
      if (layout.back_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
        break;
      }
      for (const auto& hit : layout.items) {
        if (hit.index == recovery_ui::ui::DeviceInfoPage::kPropsItemIndex &&
            hit.bounds.Contains(point.x(), point.y())) {
          recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
          std::unique_ptr<GRSurface> saved_parent;
          {
            std::lock_guard<std::mutex> lg(updateMutex);
            saved_parent = std::move(underlying_page_frame_);
            recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
            recovery_ui::ui::DeviceInfoPage::Draw(canvas, recovery_ui::ui::DefaultTheme(),
                                                  margin_width_, margin_height_, data, scroll_y,
                                                  &layout);
            last_page_frame_ = gr_capture_frame();
            next_transition_pop_ = false;
          }
          ShowLogLines("System properties",
                       recovery_ui::ui::DeviceInfoPage::CollectAllProperties());
          {
            std::lock_guard<std::mutex> lg(updateMutex);
            recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
            recovery_ui::ui::DeviceInfoPage::Draw(canvas, recovery_ui::ui::DefaultTheme(),
                                                  margin_width_, margin_height_, data, scroll_y,
                                                  &layout);
            auto to_frame = gr_capture_frame();
            if (last_page_frame_ && to_frame) {
              recovery_ui::ui::PageTransition::Play(last_page_frame_.get(), to_frame.get(),
                                                    recovery_ui::ui::TransitionType::kPop);
            } else {
              gr_flip();
            }
            last_page_frame_.reset();
            next_transition_pop_ = false;
            underlying_page_frame_ = std::move(saved_parent);
          }
          break;
        }
      }
    }
  }

  {
    std::lock_guard<std::mutex> lg(updateMutex);
    recovery_ui::ui::Canvas canvas(ScreenWidth(), ScreenHeight());
    recovery_ui::ui::DeviceInfoPage::Draw(canvas, recovery_ui::ui::DefaultTheme(), margin_width_,
                                          margin_height_, data, scroll_y, &layout);
    last_page_frame_ = gr_capture_frame();
    next_transition_pop_ = true;
  }
}

std::unique_ptr<Menu> ScreenRecoveryUI::CreateMenu(
    const GRSurface* graphic_header, const std::vector<const GRSurface*>& graphic_items,
    const std::vector<std::string>& text_headers, const std::vector<std::string>& text_items,
    size_t initial_selection) const {
  // horizontal unusable area: margin width + menu indent
  size_t max_width = ScreenWidth() - margin_width_ - kMenuIndent;
  // vertical unusable area: margin height + title lines + helper message + high light bar.
  // It is safe to reserve more space.
  size_t max_height = ScreenHeight() - margin_height_ - char_height_ * (title_lines_.size() + 3);
  if (GraphicMenu::Validate(max_width, max_height, graphic_header, graphic_items)) {
    return std::make_unique<GraphicMenu>(graphic_header, graphic_items, initial_selection, *this);
  }

  fprintf(stderr, "Failed to initialize graphic menu, falling back to use the text menu.\n");

  return CreateMenu(text_headers, text_items, initial_selection);
}

std::unique_ptr<Menu> ScreenRecoveryUI::CreateMenu(const std::vector<std::string>& text_headers,
                                                   const std::vector<std::string>& text_items,
                                                   size_t initial_selection) const {
  int menu_char_width = MenuCharWidth();
  int menu_char_height = MenuCharHeight();
  int menu_cols = (ScreenWidth() - margin_width_*2 - kMenuIndent) / menu_char_width;
  bool wrap_selection = !HasThreeButtons() && !HasTouchScreen();
  return std::make_unique<TextMenu>(wrap_selection, menu_cols, text_headers, text_items,
                                    initial_selection, menu_char_height, *menu_draw_funcs_);
}

int ScreenRecoveryUI::SelectMenu(int sel) {
  std::lock_guard<std::mutex> lg(updateMutex);
  if (menu_) {
    int old_sel = menu_->selection();
    sel = menu_->Select(sel);

    if (sel != old_sel) {
      update_screen_locked();
    }
  }
  return sel;
}

int ScreenRecoveryUI::SelectMenu(const Point& p) {
  Point point;

  const auto scaleX = static_cast<double>(p.x()) / ScreenWidth();
  const auto scaleY = static_cast<double>(p.y()) / ScreenHeight();

  // Correct position for touch rotation
  switch (gr_touch_rotation()) {
    case GRRotation::NONE:
      point.x(ScreenWidth() * scaleX);
      point.y(ScreenHeight() * scaleY);
      break;
    case GRRotation::RIGHT:
      point.x(ScreenWidth() * scaleY);
      point.y(ScreenHeight() - (ScreenHeight() * scaleX));
      break;
    case GRRotation::DOWN:
      point.x(ScreenWidth() - (ScreenWidth() * scaleX));
      point.y(ScreenHeight() - (ScreenHeight() * scaleY));
      break;
    case GRRotation::LEFT:
      point.x(ScreenWidth() - (ScreenWidth() * scaleY));
      point.y(ScreenHeight() * scaleX);
      break;
  }

  // Correct position for overscan
  point.x(point.x() - gr_overscan_offset_x());
  point.y(point.y() - gr_overscan_offset_y());

  int new_sel = Device::kNoAction;
  std::lock_guard<std::mutex> lg(updateMutex);
  if (menu_) {
    if (menu_->IsMain() && menu_->ItemsCount() == recovery_ui::ui::HomePage::kCardCount &&
        !fastbootd_logo_enabled_) {
      LOG(INFO) << "Home touch: point=(" << point.x() << "," << point.y()
                << ") screen=" << ScreenWidth() << "x" << ScreenHeight()
                << " rot=" << static_cast<int>(gr_touch_rotation());
      for (size_t i = 0; i < home_card_bounds_.size(); ++i) {
        if (home_card_bounds_[i].Contains(point.x(), point.y())) {
          LOG(INFO) << "Home touch hit card " << i;
          recovery_ui::ui::Haptics::Perform(i == 5 ? recovery_ui::ui::HapticEffect::kHeavyClick
                                                   : recovery_ui::ui::HapticEffect::kClick);
          int old_sel = menu_->selection();
          new_sel = menu_->Select(static_cast<int>(i));
          draw_screen_locked();
          if (auto base = gr_capture_frame()) {
            const float scale = static_cast<float>(std::min(ScreenWidth(), ScreenHeight())) / 380.0f;
            const int card_r = (i >= 1 && i <= 3)
                                   ? (home_card_bounds_[i].h / 2)
                                   : static_cast<int>(std::lround(24.0f * scale));
            recovery_ui::ui::PageTransition::PlayRipple(base.get(), home_card_bounds_[i], card_r,
                                                        point.x(), point.y(), scale);
          } else if (new_sel != -1 && new_sel != old_sel) {
            gr_flip();
          }
          return new_sel;
        }
      }
      return Device::kNoAction;
    }

    if (menu_->AsTextMenu() != nullptr) {
      if (!fastbootd_logo_enabled_ && !menu_->IsMain() &&
          menu_page_layout_.back_bounds.Contains(point.x(), point.y())) {
        recovery_ui::ui::Haptics::Perform(recovery_ui::ui::HapticEffect::kClick);
        draw_screen_locked();
        if (auto base = gr_capture_frame()) {
          const float scale = static_cast<float>(std::min(ScreenWidth(), ScreenHeight())) / 380.0f;
          recovery_ui::ui::PageTransition::PlayRipple(base.get(), menu_page_layout_.back_bounds,
                                                      menu_page_layout_.back_bounds.h / 2,
                                                      point.x(), point.y(), scale);
        }
        return Device::kGoBack;
      }
      for (const auto& hit : menu_page_layout_.items) {
        if (hit.bounds.Contains(point.x(), point.y())) {
          const auto* text_menu = menu_->AsTextMenu();
          const std::string item_text =
              (hit.index >= 0 && static_cast<size_t>(hit.index) < text_menu->ItemsCount())
                  ? text_menu->TextItem(static_cast<size_t>(hit.index))
                  : "";
          const bool heavy = (item_text == "Install" || item_text == "Format data" ||
                              item_text == "Factory data reset" || item_text == "Factory reset" ||
                              item_text == "Power off");
          recovery_ui::ui::Haptics::Perform(heavy ? recovery_ui::ui::HapticEffect::kHeavyClick
                                                  : recovery_ui::ui::HapticEffect::kClick);
          int old_sel = menu_->selection();
          new_sel = menu_->Select(hit.index);
          draw_screen_locked();
          if (auto base = gr_capture_frame()) {
            const float scale = static_cast<float>(std::min(ScreenWidth(), ScreenHeight())) / 380.0f;
            const int r = std::min(hit.bounds.h / 2, static_cast<int>(std::lround(18.0f * scale)));
            recovery_ui::ui::PageTransition::PlayRipple(base.get(), hit.bounds, r, point.x(),
                                                        point.y(), scale);
          } else if (new_sel != -1 && new_sel != old_sel) {
            gr_flip();
          }
          return new_sel;
        }
      }
      return Device::kNoAction;
    }

    if (!menu_->IsMain()) {
      // Back arrow hitbox
      const static int logo_width = gr_get_width(lineage_logo_.get());
      const static int logo_height = gr_get_height(lineage_logo_.get());
      const static int icon_w = gr_get_width(back_icon_.get());
      const static int icon_h = gr_get_height(back_icon_.get());
      const static int centered_x = ScreenWidth() / 2 - logo_width / 2;
      const static int icon_x = centered_x / 2 - icon_w / 2;
      const static int icon_y = margin_height_ + logo_height / 2 - icon_h / 2;

      if (point.x() >= icon_x && point.x() <= icon_x + icon_w &&
          point.y() >= icon_y && point.y() <= icon_y + icon_h) {
        return Device::kGoBack;
      }
    }

    const int menu_item_height = MenuItemHeight();
    const int menu_item_height_with_spacing = menu_item_height + MenuItemSpacing();

    if (point.y() >= menu_start_y_ &&
        point.y() < menu_start_y_ + menu_->ItemsCount() * menu_item_height_with_spacing) {
      int old_sel = menu_->selection();
      int relative_sel = (point.y() - menu_start_y_) / menu_item_height_with_spacing;
      int menu_item_start_y = menu_start_y_ + (relative_sel * menu_item_height_with_spacing);
      if (point.y() > menu_item_start_y + menu_item_height) {
        // The touch is in the spacing area between two menu items.
        return Device::kNoAction;
      }
      new_sel = menu_->SelectVisible(relative_sel);
      if (new_sel != -1 && new_sel != old_sel) {
        update_screen_locked();
      }
    }
  }
  return new_sel;
}

int ScreenRecoveryUI::ScrollMenu(int updown) {
  std::lock_guard<std::mutex> lg(updateMutex);
  int sel = Device::kNoAction;
  if (menu_) {
    sel = menu_->Scroll(updown);
    update_screen_locked();
  }
  return sel;
}

size_t ScreenRecoveryUI::ShowMenu(std::unique_ptr<Menu>&& menu, bool menu_only,
                                  const std::function<int(int, bool)>& key_handler,
                                  bool refreshable) {
  // Throw away keys pressed previously, so user doesn't accidentally trigger menu items.
  FlushKeys();

  // If there is a key interrupt in progress, return KeyError::INTERRUPTED without starting the
  // menu.
  if (IsKeyInterrupted()) return static_cast<size_t>(KeyError::INTERRUPTED);

  CHECK(menu != nullptr);

  // Starts and displays the menu with M3 page transition (or in-place switch animation).
  {
    std::lock_guard<std::mutex> lg(updateMutex);
    menu_ = std::move(menu);
    const bool is_main = menu_->IsMain();
    if (!menu_toggle_anim_pending_) {
      menu_scroll_y_ = 0.0f;
    }
    if (menu_toggle_anim_pending_ && show_text) {
      menu_toggle_anim_pending_ = false;
      const auto from = menu_toggle_state_;
      const auto to = menu_toggle_target_;
      constexpr int kSteps = 12;
      for (int step = 1; step <= kSteps; ++step) {
        const float u = static_cast<float>(step) / static_cast<float>(kSteps);
        // Smooth M3 ease-out cubic for crisp switch slide.
        const float ease = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
        menu_toggle_state_.system_mounted =
            from.system_mounted + (to.system_mounted - from.system_mounted) * ease;
        menu_toggle_state_.adb_enabled =
            from.adb_enabled + (to.adb_enabled - from.adb_enabled) * ease;
        draw_screen_locked();
        gr_flip();
        usleep(14000);
      }
      menu_toggle_state_ = to;
    } else if (last_page_frame_ && show_text) {
      draw_screen_locked();
      auto to_frame = gr_capture_frame();
      if (to_frame) {
        const auto type =
            (next_transition_pop_ || is_main) ? recovery_ui::ui::TransitionType::kPop
                                              : recovery_ui::ui::TransitionType::kPush;
        recovery_ui::ui::PageTransition::Play(last_page_frame_.get(), to_frame.get(), type);
      } else {
        gr_flip();
      }
      if (!is_main && !next_transition_pop_) {
        underlying_page_frame_ = std::move(last_page_frame_);
      } else {
        last_page_frame_.reset();
        if (is_main) underlying_page_frame_.reset();
      }
      next_transition_pop_ = false;
    } else {
      update_screen_locked();
    }
  }

  int selected = menu_->selection();
  int chosen_item = -1;
  EdgeBackSession edge_back;
  while (chosen_item < 0) {
    InputEvent evt = WaitInputEvent();
    if (evt.type() == EventType::EDGE_BACK) {
      if (menu_ && !menu_->IsMain() && !fastbootd_logo_enabled_) {
        edge_back.OnDrag(evt.pos().x(), evt.pos().y(), underlying_page_frame_.get(),
                         [&]() { draw_screen_locked(); }, updateMutex);
      }
      continue;
    } else if (evt.type() == EventType::EDGE_BACK_END) {
      if (menu_ && !menu_->IsMain() && !fastbootd_logo_enabled_ &&
          edge_back.OnEnd(evt.pos().x(), underlying_page_frame_.get(), updateMutex)) {
        chosen_item = Device::kGoBack;
        break;
      }
      continue;
    }
    if (evt.type() == EventType::EXTRA) {
      if (evt.key() == static_cast<int>(KeyError::INTERRUPTED)) {
        // WaitKey() was interrupted.
        return static_cast<size_t>(KeyError::INTERRUPTED);
      }
      if (evt.key() == static_cast<int>(KeyError::TIMED_OUT)) {  // WaitKey() timed out.
        if (WasTextEverVisible()) {
          continue;
        } else {
          LOG(INFO) << "Timed out waiting for key input; rebooting.";
          menu_.reset();
          Redraw();
          return static_cast<size_t>(KeyError::TIMED_OUT);
        }
      }
    }

    int action = Device::kNoAction;
    if (evt.type() == EventType::TOUCH_DRAG) {
      std::lock_guard<std::mutex> lg(updateMutex);
      if (menu_ && !menu_->IsMain() && menu_page_layout_.max_scroll_px > 0) {
        const float next_scroll = std::clamp(
            menu_scroll_y_ - static_cast<float>(evt.pos().y()), 0.0f,
            static_cast<float>(menu_page_layout_.max_scroll_px));
        if (std::fabs(next_scroll - menu_scroll_y_) >= 0.5f) {
          menu_scroll_y_ = next_scroll;
          update_screen_locked();
        }
      }
      continue;
    } else if (evt.type() == EventType::TOUCH_DRAG_END) {
      float vel = -static_cast<float>(evt.pos().y());  // positive = scroll down
      if (menu_ && !menu_->IsMain() && menu_page_layout_.max_scroll_px > 0) {
        // 1. Inertial fling deceleration.
        for (int f = 0; f < 24 && std::fabs(vel) > 80.0f; ++f) {
          std::lock_guard<std::mutex> lg(updateMutex);
          const float next = std::clamp(menu_scroll_y_ + vel * 0.016f, 0.0f,
                                        static_cast<float>(menu_page_layout_.max_scroll_px));
          if (std::fabs(next - menu_scroll_y_) < 0.5f) break;
          menu_scroll_y_ = next;
          update_screen_locked();
          vel *= 0.85f;
          usleep(14000);
        }
        // 2. SettingsLib/Spa settleAppBar(): snap half-collapsed TopAppBar cleanly.
        const float collapse = static_cast<float>(menu_page_layout_.collapse_range_px);
        if (collapse > 1.0f && menu_scroll_y_ > 1.0f && menu_scroll_y_ < collapse - 1.0f) {
          const float target = (menu_scroll_y_ < collapse * 0.5f) ? 0.0f : collapse;
          const float start = menu_scroll_y_;
          constexpr int kSnapFrames = 8;
          for (int f = 1; f <= kSnapFrames; ++f) {
            const float u = static_cast<float>(f) / static_cast<float>(kSnapFrames);
            const float ease = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
            std::lock_guard<std::mutex> lg(updateMutex);
            menu_scroll_y_ = start + (target - start) * ease;
            update_screen_locked();
            usleep(14000);
          }
        }
      }
      continue;
    } else if (evt.type() == EventType::TOUCH) {
      int touch_sel = SelectMenu(evt.pos());
      if (touch_sel < 0) {
        action = touch_sel;
      } else {
        action = Device::kInvokeItem;
        selected = touch_sel;
      }
    } else {
      bool visible = IsTextVisible();
      action = key_handler(evt.key(), visible);
    }

    if (action < 0) {
      switch (action) {
        case Device::kHighlightUp:
          selected = SelectMenu(--selected);
          break;
        case Device::kHighlightDown:
          selected = SelectMenu(++selected);
          break;
        case Device::kHighlightFirst:
          selected = SelectMenu(0);
          break;
        case Device::kHighlightLast:
          selected = SelectMenu(menu_->ItemsCount() - 1);
          break;
        case Device::kScrollUp:
          selected = ScrollMenu(-1);
          break;
        case Device::kScrollDown:
          selected = ScrollMenu(1);
          break;
        case Device::kInvokeItem:
          if (selected < 0) {
            chosen_item = Device::kGoBack;
          } else {
            chosen_item = selected;
          }
          break;
        case Device::kNoAction:
          break;
        case Device::kGoBack:
          chosen_item = Device::kGoBack;
          break;
        case Device::kGoHome:
          chosen_item = Device::kGoHome;
          break;
        case Device::kDoSideload:
          chosen_item = Device::kDoSideload;
          break;
        case Device::kRefresh:
          if (refreshable) {
            chosen_item = Device::kRefresh;
          }
          break;
      }
    } else if (!menu_only) {
      chosen_item = action;
    }

    if (chosen_item == Device::kGoBack || chosen_item == Device::kGoHome ||
        chosen_item == Device::kDoSideload || chosen_item == Device::kRefresh) {
      break;
    }
  }

  {
    std::lock_guard<std::mutex> lg(updateMutex);
    if (show_text) {
      draw_screen_locked();
      last_page_frame_ = gr_capture_frame();
      next_transition_pop_ =
          (chosen_item == Device::kGoBack || chosen_item == Device::kGoHome);
    }
    menu_.reset();
  }

  return chosen_item;
}

size_t ScreenRecoveryUI::ShowMenu(const std::vector<std::string>& headers,
                                  const std::vector<std::string>& items, size_t initial_selection,
                                  bool menu_only,
                                  const std::function<int(int, bool)>& key_handler,
                                  bool refreshable) {
  auto menu = CreateMenu(headers, items, initial_selection);
  if (menu == nullptr) {
    return initial_selection;
  }

  return ShowMenu(std::move(menu), menu_only, key_handler, refreshable);
}

size_t ScreenRecoveryUI::ShowPromptWipeDataMenu(const std::vector<std::string>& backup_headers,
                                                const std::vector<std::string>& backup_items,
                                                const std::function<int(int, bool)>& key_handler) {
  auto wipe_data_menu = CreateMenu(backup_headers, backup_items, 0);
  if (wipe_data_menu == nullptr) {
    return 0;
  }

  return ShowMenu(std::move(wipe_data_menu), true, key_handler);
}

size_t ScreenRecoveryUI::ShowPromptWipeDataConfirmationMenu(
    const std::vector<std::string>& backup_headers, const std::vector<std::string>& backup_items,
    const std::function<int(int, bool)>& key_handler) {
  auto confirmation_menu = CreateMenu(backup_headers, backup_items, 0);
  if (confirmation_menu == nullptr) {
    return 0;
  }

  return ShowMenu(std::move(confirmation_menu), true, key_handler);
}

bool ScreenRecoveryUI::IsTextVisible() {
  std::lock_guard<std::mutex> lg(updateMutex);
  int visible = show_text;
  return visible;
}

bool ScreenRecoveryUI::WasTextEverVisible() {
  std::lock_guard<std::mutex> lg(updateMutex);
  int ever_visible = show_text_ever;
  return ever_visible;
}

void ScreenRecoveryUI::ShowText(bool visible) {
  std::lock_guard<std::mutex> lg(updateMutex);
  show_text = visible;
  if (show_text) show_text_ever = true;
  update_screen_locked();
}

void ScreenRecoveryUI::Redraw() {
  std::lock_guard<std::mutex> lg(updateMutex);
  update_screen_locked();
}

void ScreenRecoveryUI::KeyLongPress(int) {
  // Redraw so that if we're in the menu, the highlight
  // will change color to indicate a successful long press.
  Redraw();
}

void ScreenRecoveryUI::TakeScreenshot() {
  if (!is_graphics_available) return;
  char path[64];
  const time_t now = time(nullptr);
  struct tm local {};
  strftime(path, sizeof(path), "/tmp/Screenshot_%Y-%m-%d-%H-%M-%S.png", localtime_r(&now, &local));

  bool saved = false;
  {
    std::lock_guard<std::mutex> lg(updateMutex);
    // Flip() hands back the stale buffer on double-buffered backends, so render the visible
    // frame again before saving it.
    draw_screen_locked();
    saved = gr_save_screenshot(path) == 0;
    if (saved) {
      // Recovery runs as root, but adb in user builds may run as shell. Keep the
      // screenshot readable so it can be pulled without root access.
      if (chmod(path, 0644) != 0) {
        PLOG(WARNING) << "Failed to make screenshot readable by adb: " << path;
      }
      // Blink to notify that the screenshot was taken.
      gr_color(255, 255, 255, 255);
      gr_fill(0, 0, gr_fb_width(), gr_fb_height());
      gr_flip();
    }
    update_screen_locked();
  }
  // Print() takes updateMutex itself.
  if (saved) {
    Print("Screenshot was saved to %s\n", path);
  } else {
    Print("Failed to take a screenshot!\n");
  }
}

void ScreenRecoveryUI::SetLocale(const std::string& new_locale) {
  locale_ = new_locale;
  rtl_locale_ = false;

  if (!new_locale.empty()) {
    size_t separator = new_locale.find('-');
    // lang has the language prefix prior to the separator, or full string if none exists.
    std::string lang = new_locale.substr(0, separator);

    // A bit cheesy: keep an explicit list of supported RTL languages.
    if (lang == "ar" ||  // Arabic
        lang == "fa" ||  // Persian (Farsi)
        lang == "he" ||  // Hebrew (new language code)
        lang == "iw" ||  // Hebrew (old language code)
        lang == "ur") {  // Urdu
      rtl_locale_ = true;
    }
  }
}

int ScreenRecoveryUI::SetSwCallback(int code, int value) {
  if (!is_graphics_available) { return -1; }
  if (code > SW_MAX) { return -1; }
  if (code != SW_LID) { return 0; }

  /* detect dual display */
  if (!gr_has_multiple_connectors()) { return -1; }

  /* turn off all screen */
  gr_fb_blank(true, DirectRenderManager::DRM_INNER);
  gr_fb_blank(true, DirectRenderManager::DRM_OUTER);
  gr_color(0, 0, 0, 255);
  gr_clear();

  /* turn on the screen */
  gr_fb_blank(false, value);
  gr_flip();

  /* set the retation */
  std::string rotation_str;
  if (value == DirectRenderManager::DRM_OUTER) {
    rotation_str =
      android::base::GetProperty("ro.minui.second_rotation", "ROTATION_NONE");
  } else {
    rotation_str =
      android::base::GetProperty("ro.minui.default_rotation", "ROTATION_NONE");
  }

  if (rotation_str == "ROTATION_RIGHT") {
    gr_rotate(GRRotation::RIGHT);
  } else if (rotation_str == "ROTATION_DOWN") {
    gr_rotate(GRRotation::DOWN);
  } else if (rotation_str == "ROTATION_LEFT") {
    gr_rotate(GRRotation::LEFT);
  } else {  // "ROTATION_NONE" or unknown string
    gr_rotate(GRRotation::NONE);
  }
  Redraw();

  return 0;
}
