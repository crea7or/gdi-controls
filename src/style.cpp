#include "controls.h"
#include <utility>
namespace gdi {
Style Style::Dark() {
  Style s;
  s.surface = RGB(32, 39, 52);
  s.text = RGB(239, 244, 255);
  s.muted = RGB(167, 184, 204);
  s.field = RGB(19, 26, 39);
  s.border = RGB(73, 87, 110);
  s.rowHover = RGB(47, 63, 86);
  s.accent = RGB(118, 177, 255);
  s.onAccent = RGB(12, 30, 52);
  s.hover = RGB(155, 201, 255);
  s.pressed = RGB(89, 149, 239);
  s.disabled = RGB(54, 65, 83);
  s.disabledText = RGB(157, 171, 190);
  return s;
}
Style Style::System() {
  Style s;
  s.surface = s.field = GetSysColor(COLOR_WINDOW);
  s.text = s.muted = GetSysColor(COLOR_WINDOWTEXT);
  s.accent = s.hover = s.pressed = GetSysColor(COLOR_HIGHLIGHT);
  s.onAccent = GetSysColor(COLOR_HIGHLIGHTTEXT);
  s.disabled = s.rowHover = GetSysColor(COLOR_BTNFACE);
  s.border = GetSysColor(COLOR_WINDOWFRAME);
  s.disabledText = GetSysColor(COLOR_GRAYTEXT);
  return s;
}
int Control::Px(int units) const {
  return MulDiv(units, GetDpi(), 96);
}
LOGFONTW Control::DirectFont::At(UINT newDpi) const {
  auto scaled = spec;
  if (!dpi)
    return scaled;
  for (LONG LOGFONTW::* size : {&LOGFONTW::lfHeight, &LOGFONTW::lfWidth}) {
    const LONG value = MulDiv(spec.*size, newDpi, dpi);
    // Zero would select a default size.
    scaled.*size = value || !(spec.*size) ? value : spec.*size < 0 ? -1 : 1;
  }
  return scaled;
}
UINT Control::FontDpi() const {
  // While the window changes monitors, the host may set fonts for the new scale before this control
  // hears about it.
  const UINT current = windowHandle ? WindowsUtils::GetWindowDpi(windowHandle) : windowDpi_;
  return windowHandle && current != windowDpi_ ? current : dpi_;
}
void Control::UpdateDpi(UINT dpi) {
  if (windowHandle)
    windowDpi_ = WindowsUtils::GetWindowDpi(windowHandle);
  if (!dpi || dpi > 960 || dpi == dpi_)
    return;
  auto previous = dpi_;
  dpi_ = dpi;
  // Attachment applies the style again, so there is nothing to keep before it.
  if (!windowHandle) {
    SetStyle(style_);
    return;
  }
  ApplyAll(Applying::Scale);
  OnUserDpiChanged(previous, dpi);
}
void Control::SetLogicalBounds(int x, int y, int width, int height) {
  // Scale edges, so adjoining controls share a pixel boundary at fractional scale.
  SetBounds(Px(x), Px(y), Px(x + width) - Px(x), Px(y + height) - Px(y));
}
void Control::SetStyle(const Style& value) {
  style_ = value;
  style_.face.resize((std::min)(style_.face.size(), size_t(LF_FACESIZE - 1)));
  style_.scrollWidth = std::clamp(style_.scrollWidth, 3, 48);
  style_.pointSize = std::clamp(style_.pointSize, 1, 256);
  style_.rowHeight = std::clamp(style_.rowHeight, 1, 4096);
  style_.checkSize = std::clamp(style_.checkSize, 6, 128);
  style_.padding = std::clamp(style_.padding, 0, 512);
  style_.radius = std::clamp(style_.radius, 0, 512);
  style_.borderWidth = std::clamp(style_.borderWidth, 1, 64);
  directFont_ = {};
  ApplyAll(Applying::Style);
}
void Control::ApplyAll(Applying reason) {
  // ApplyStyle is an application override. If it throws, later settings must still work.
  struct Scope {
    Applying& current;
    const Applying outer;
    ~Scope() { current = outer; }
  };
  const Scope scope{applying_, std::exchange(applying_, reason)};
  LOGFONTW spec{};
  if (HasDirectFont()) {
    spec = directFont_.At(GetDpi());
  } else {
    WindowsUtils::FillLogFont(spec, style_.pointSize, windowHandle, style_.face.c_str());
    spec.lfHeight = -MulDiv(style_.pointSize, GetDpi(), 72);
    spec.lfWeight = style_.weight;
  }
  SetFont(&spec);
  if (!IsRescaling()) {
    SetForegroundColor(style_.text);
    SetBackgroundColor(style_.surface);
    SetHoverColor(style_.hover);
    SetPressedColor(style_.pressed);
    SetDisabledForegroundColor(style_.disabledText);
  }
  ApplyStyle(style_, spec);
  RedrawControl(true);
}
void Control::SetBounds(int x, int y, int width, int height) {
  if (windowHandle)
    SetWindowPos(windowHandle, nullptr, x, y, width, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}
void RowView::SetRowFonts(const LOGFONTW& spec, LONG secondaryHeight) {
  for (int i = 0; i < TOTAL_FONTS; ++i) {
    if (directFonts_[i].dpi) {
      const auto own = directFonts_[i].At(GetDpi());
      paintInfo.SetFont(static_cast<LIST_FONT>(i), &own);
      continue;
    }
    auto f = spec;
    if (i == BOLD_FONT)
      f.lfWeight = FW_BOLD;
    if (i == SECONDARY_FONT || i == SECONDARY_UNDERLINE_FONT) {
      f.lfHeight = secondaryHeight;
      f.lfWeight = FW_NORMAL;
    }
    if (i == SECONDARY_UNDERLINE_FONT)
      f.lfUnderline = TRUE;
    paintInfo.SetFont(static_cast<LIST_FONT>(i), &f);
  }
}
void RowView::OnFontReplaced(const LOGFONTW& spec) {
  // A new font for the whole list replaces the fonts of single roles. A new scale keeps them.
  if (!IsRescaling())
    directFonts_ = {};
  // The second line is one point smaller. A positive height measures the cell instead of the character.
  const LONG point = MulDiv(1, GetDpi(), 72);
  LONG secondary = spec.lfHeight;
  if (secondary < 0)
    secondary = (std::min)(-1L, secondary + point);
  else if (secondary > 0)
    secondary = (std::max)(1L, secondary - point);
  // A style specifies points. Convert once to avoid rounding the second line twice.
  if (!HasDirectFont())
    secondary = -MulDiv((std::max)(1, GetStyle().pointSize - 1), GetDpi(), 72);
  SetRowFonts(spec, secondary);
  if (ApplyingStyle())
    return;
  // Refresh the cached rows only. WM_SETFONT says whether the window should repaint.
  RepaintItems(false);
}
void RowView::ApplyStyle(const Style& s, const LOGFONTW&) {
  paintInfo.padding = Px(s.padding);
  // OnUserDpiChanged scales the current template and resets the viewport once.
  if (IsRescaling())
    return;
  // Preserve system contrast when the palette uses the same ink for both lines.
  auto dim = [](int ink, int background) {
    return (7 * ink + background) / 8;
  };
  const COLORREF selectedDetail = s.muted == s.text ? s.onAccent
                                                    : RGB(dim(GetRValue(s.onAccent), GetRValue(s.accent)),
                                                          dim(GetGValue(s.onAccent), GetGValue(s.accent)),
                                                          dim(GetBValue(s.onAccent), GetBValue(s.accent)));
  const COLORREF colors[TOTAL_COLORS] = {s.surface,
                                         s.accent,
                                         s.text,
                                         selectedDetail,
                                         s.onAccent,
                                         s.rowHover,
                                         s.muted,
                                         s.text,
                                         s.onAccent,
                                         s.surface,
                                         s.accent,
                                         s.hover,
                                         s.field,
                                         s.accent};
  for (int i = 0; i < TOTAL_COLORS; ++i)
    paintInfo.SetColor(static_cast<LIST_COLOR>(i), colors[i]);
  if (IsAttached()) {
    if (itemTemplate.GetTemplateId() == 0)
      SetRowHeight(s.rowHeight);
    else {
      ResetViewport();
      RedrawControl();
    }
  }
}
}  // namespace gdi
