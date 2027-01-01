#pragma once

#include <cstdint>

#include "composite_link_control.h"

namespace gdi {

class CheckBox : public RichLink {
 public:
  static constexpr WORD CheckChanged = 0x100;

  enum CHECK_SYMBOL : size_t {
    CHECK_UNCHECKED = 0,
    CHECK_CHECKED,
    CHECK_BACKGROUND,
    CHECK_TOTAL,
  };

  CheckBox();


  virtual bool Attach(const HWND ownerWindow, const UINT windowId) override;
  virtual bool Attach(const HWND window) override;

  virtual LONG CheckboxSize() const override { return checkboxSize; }

  virtual LONG CalculateCheckboxSize(const HDC deviceContext) override;
  virtual LONG DrawCheckbox(const HDC deviceContext, RECT& drawRectangle, const UINT outerStyle) override;
  virtual void CheckboxClick() override;

  void SetCheckboxMargin(LONG x, LONG y);

  virtual void SetChecked(const bool state);
  virtual bool IsChecked() const { return checkState; }

  // Colors of custom symbols. They follow the style until set here.
  void SetCheckBackColor(const COLORREF color);

  void SetCheckFrontColor(const COLORREF color);

  void SetCheckFrontSelectedColor(const COLORREF color);

  void SetCheckSymbol(CHECK_SYMBOL index, wchar_t symbol);

  void SetCheckFont(LOGFONT* fontStruct);
  void DestroyCheckFont();

 protected:
  void Activate() override;
  void ApplyStyle(const Style& s, const LOGFONTW& spec) override;
  void OnFontReplaced(const LOGFONTW& spec) override;


  // font for checkbox
  detail::OwnedFont checkFont;
  // what the application passed for it, with a zero DPI until the control is attached
  DirectFont checkFontSpec_;
  UINT checkFontDpi_ = 0;

  // checkbox margins
  LONG checkboxMarginX;
  LONG checkboxMarginY;

  // font for checkbox - symbols {|} are checkbox states
  // { - empty checkbox frame
  // | - filled checkbox frame
  // } - check with checkbox frame
  detail::OwnedFont checkboxFont;

  // size of checkbox
  LONG checkboxSize;

  // checkbox state
  bool checkState;

  // checkbox background color
  COLORREF checkBackColor;
  // checkbox foreground color
  COLORREF checkFrontColor;
  // foreground color of selected checkbox
  COLORREF checkFrontSelectedColor;
  bool ownBackColor_{false};
  bool ownFrontColor_{false};
  bool ownFrontSelectedColor_{false};
  // checkbox symbols
  bool customSymbols{false};
  wchar_t checkSymbols[CHECK_TOTAL];
};
}  // namespace gdi
