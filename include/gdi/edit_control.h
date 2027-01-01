#pragma once
#include "base_control.h"
namespace gdi {
// The native EDIT owns its value and undo stack. Hints never enter the text.
class Edit : public Control {
 public:
  Edit() { defaultFontProcedure = TRUE; }
  ~Edit() override { Detach(); }
  void InitControl() override;
  bool Detach() override;
  LRESULT OnMouseMove(WPARAM, LPARAM) override;
  void SetBackgroundColor(COLORREF color) override;
  void SetFont(LOGFONT* fontStruct) override;
  void SetHintText(const std::wstring& text);
  const std::wstring& GetHintText() const { return hint_; }
  void ClearText() { SetText(L""); }

 protected:
  LRESULT ProcessUnhandled(UINT, WPARAM, LPARAM) override;
  void ApplyStyle(const Style&, const LOGFONTW&) override;
  void OnParentChanged(HWND previous) override;

 private:
  static LRESULT CALLBACK Parent(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR) noexcept;
  void HookParent();
  void PaintPadding(HDC dc);
  void UpdateNativeFont();
  LONG top_ = 0, bottom_ = 0;
  HFONT original_ = nullptr;
  LPARAM originalMargins_ = 0;
  std::wstring originalHint_;
  std::wstring hint_;
  // False when the parent cannot be subclassed, for example because it belongs to another thread.
  bool hooked_ = false;
  // From attachment until Detach, the native edit draws with textFont, whatever its parent is.
  bool ownsFont_ = false;
};
}  // namespace gdi
