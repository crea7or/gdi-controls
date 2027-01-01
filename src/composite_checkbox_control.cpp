#include "composite_checkbox_control.h"
#include <windowsx.h>

namespace gdi {

CheckBox::CheckBox() {
  checkboxSize = 0;
  checkboxMarginX = 0;
  checkboxMarginY = 0;

  checkState = false;
  checkBackColor = GetBackgroundColor();
  checkFrontColor = GetForegroundColor();
  checkFrontSelectedColor = GetForegroundColor();

  checkSymbols[CHECK_UNCHECKED] = L'\u2610';
  checkSymbols[CHECK_CHECKED] = L'\u2611';
  checkSymbols[CHECK_BACKGROUND] = L' ';
}

bool CheckBox::Attach(const HWND ownerWindow, const UINT windowId) {
  return Control::Attach(ownerWindow, windowId);
}

bool CheckBox::Attach(const HWND window) {
  if (!Control::Attach(window))
    return false;
  // Only replace the implicit caption. Explicit pieces belong to the caller.
  if (pieces.empty()) {
    AddPiece(GetText());
    windowCaption_ = followsCaption_ = true;
  } else if (windowCaption_) {
    OnCaptionChanged();
  }
  return true;
}

void CheckBox::OnFontReplaced(const LOGFONTW& spec) {
  LOGFONTW checkboxFontSpec = spec;
  // The mark is larger than the text. Cell heights are positive, and zero asks for the default size.
  if (spec.lfHeight != 0)
    checkboxFontSpec.lfHeight += spec.lfHeight > 0 ? Px(4) : -Px(4);
  checkboxFont.Replace(&checkboxFontSpec);
  RichLink::OnFontReplaced(spec);
}

void CheckBox::SetCheckFont(LOGFONT* fontStruct) {
  if (checkFont.Replace(fontStruct)) {
    checkFontDpi_ = windowHandle ? FontDpi() : 0;
    checkFontSpec_ = {*fontStruct, checkFontDpi_};
    InvalidateTextMetrics();
    RedrawControl();
  }
}

void CheckBox::DestroyCheckFont() {
  if (checkFont != NULL) {
    checkFont.Reset();
    InvalidateTextMetrics();
    RedrawControl();
  }
}

LONG CheckBox::CalculateCheckboxSize(const HDC deviceContext) {
  // The margin moves the mark, so the caption has to make room for it.
  const LONG margin = (std::max)(0, Px(checkboxMarginX));
  if (!customSymbols) {
    checkboxSize = Px(GetStyle().checkSize + 6) + margin;
    return checkboxSize;
  }
  checkboxSize = 0;
  HFONT oldFont = (HFONT)SelectObject(deviceContext, checkFont ? checkFont : checkboxFont);
  // Reserve the widest layer plus a space, so the caption stays put when toggled.
  for (auto symbol : checkSymbols) {
    wchar_t glyph[] = {symbol, L' '};
    RECT textRect{};
    if (DrawTextW(deviceContext, glyph, 2, &textRect, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX) > 0)
      checkboxSize = (std::max)(checkboxSize, textRect.right - textRect.left);
  }
  SelectObject(deviceContext, oldFont);
  checkboxSize += margin;
  return checkboxSize;
}

LONG CheckBox::DrawCheckbox(const HDC deviceContext, RECT& drawRectangle, const UINT outerStyle) {
  if (!customSymbols && checkboxSize > 0) {
    const LONG side = Px(GetStyle().checkSize);
    const LONG x = drawRectangle.left + Px(checkboxMarginX);
    const LONG y = drawRectangle.top + (drawRectangle.bottom - drawRectangle.top - side) / 2 + Px(checkboxMarginY);
    RECT box = {x, y, x + side, y + side};
    const auto& s = GetStyle();
    const auto color = IsEnabled() ? (IsChecked() ? s.accent : s.border) : s.disabledText;
    auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    SetDCBrushColor(deviceContext, color);
    if (IsChecked()) {
      FillRect(deviceContext, &box, brush);
      auto pen = CreatePen(PS_SOLID, Px(2), s.onAccent);
      auto old = SelectObject(deviceContext, pen);
      MoveToEx(deviceContext, x + side / 5, y + side / 2, nullptr);
      LineTo(deviceContext, x + side * 2 / 5, y + side * 3 / 4);
      LineTo(deviceContext, x + side * 4 / 5, y + side / 4);
      SelectObject(deviceContext, old);
      DeleteObject(pen);
    } else
      FrameRect(deviceContext, &box, brush);
    drawRectangle.left += checkboxSize;
    return checkboxSize;
  }
  if (checkboxSize > 0) {
    WindowsUtils::RectHolder drawRect(drawRectangle);
    drawRect.left += Px(checkboxMarginX);
    drawRect.AddOffset(0, Px(checkboxMarginY));
    // draw checkbox background
    HFONT fontForCheckbox = checkboxFont;
    if (checkFont != NULL) {
      fontForCheckbox = checkFont;
    }
    HFONT oldFont = (HFONT)SelectObject(deviceContext, fontForCheckbox);
    if (IsEnabled()) {
      SetTextColor(deviceContext, checkBackColor);
    } else {
      SetTextColor(deviceContext, disabledForegroundColor);
    }
    std::wstring checkboxBackground(1, checkSymbols[CHECK_BACKGROUND]);
    DrawText(deviceContext, checkboxBackground.c_str(), int(checkboxBackground.size()), &drawRect, outerStyle);

    if (!IsEnabled() && checkSymbols[CHECK_BACKGROUND] == L' ') {
      // A background symbol already shows the disabled color. The mark has to stand out against it.
      SetTextColor(deviceContext, disabledForegroundColor);
    } else if (IsChecked()) {
      SetTextColor(deviceContext, checkFrontSelectedColor);
    } else {
      SetTextColor(deviceContext, checkFrontColor);
    }

    std::wstring checkboxUnchecked(1, checkSymbols[CHECK_UNCHECKED]);
    DrawText(deviceContext, checkboxUnchecked.c_str(), int(checkboxUnchecked.size()), &drawRect, outerStyle);
    if (checkState) {
      std::wstring checkboxChecked(1, checkSymbols[CHECK_CHECKED]);
      DrawText(deviceContext, checkboxChecked.c_str(), int(checkboxChecked.size()), &drawRect, outerStyle);
    }

    // restore fornt in context
    SelectObject(deviceContext, oldFont);
    // increate indent for further drawing
    drawRectangle.left += checkboxSize;
  }
  return checkboxSize;
}

void CheckBox::CheckboxClick() {
  if (IsEnabled() && IsWindowEnabled(windowHandle)) {
    SetChecked(!IsChecked());
    SetFocus(windowHandle);
  }
}

void CheckBox::Activate() {
  if (FocusChild() == 0)
    CheckboxClick();
  else
    RichLink::Activate();
}

void CheckBox::SetChecked(const bool state) {
  if (checkState == state)
    return;
  checkState = state;
  AccessibilityEvent(EVENT_OBJECT_STATECHANGE);
  if (windowHandle != nullptr) {
    RedrawControl();
    PostCommand(CheckChanged);
  }
}

void CheckBox::SetCheckSymbol(CHECK_SYMBOL index, wchar_t symbol) {
  if (index >= CHECK_TOTAL)
    return;
  checkSymbols[index] = symbol;
  customSymbols = true;
  InvalidateTextMetrics();
  RedrawControl();
}

void CheckBox::SetCheckboxMargin(LONG x, LONG y) {
  checkboxMarginX = x;
  checkboxMarginY = y;
  InvalidateTextMetrics();
  RedrawControl();
}

void CheckBox::ApplyStyle(const Style& s, const LOGFONTW& spec) {
  RichLink::ApplyStyle(s, spec);
  // This font outlives styles, so it only follows the scale.
  if (checkFont && windowHandle) {
    if (!checkFontSpec_.dpi) {
      checkFontDpi_ = checkFontSpec_.dpi = GetDpi();
    } else if (checkFontDpi_ != GetDpi()) {
      const auto scaled = checkFontSpec_.At(GetDpi());
      if (checkFont.Replace(&scaled)) {
        checkFontDpi_ = GetDpi();
        InvalidateTextMetrics();
      }
    }
  }
  if (!ownBackColor_)
    checkBackColor = s.surface;
  if (!ownFrontColor_)
    checkFrontColor = s.text;
  if (!ownFrontSelectedColor_)
    checkFrontSelectedColor = s.text;
}

void CheckBox::SetCheckBackColor(const COLORREF color) {
  checkBackColor = color;
  ownBackColor_ = true;
  RedrawControl();
}

void CheckBox::SetCheckFrontColor(const COLORREF color) {
  checkFrontColor = color;
  ownFrontColor_ = true;
  RedrawControl();
}

void CheckBox::SetCheckFrontSelectedColor(const COLORREF color) {
  checkFrontSelectedColor = color;
  ownFrontSelectedColor_ = true;
  RedrawControl();
}
}  // namespace gdi
