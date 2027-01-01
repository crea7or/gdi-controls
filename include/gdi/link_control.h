#pragma once

#include <cstdint>

#include "static_control.h"

namespace gdi {

class Link : public Label {
  friend class Accessible;

 public:
  Link();
  LRESULT OnKeyDown(WPARAM key, LPARAM flags) override;
  LRESULT OnKeyUp(WPARAM key, LPARAM flags) override;

  virtual LRESULT OnSetCursor(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnLeftButtonDown(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnLeftButtonUp(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnLeftButtonDoubleDown(WPARAM wParam, LPARAM lParam) override;

  virtual HFONT GetFont() override;

 protected:
  void ApplyStyle(const Style& s, const LOGFONTW&) override { SetForegroundColor(s.accent); }
  virtual void SetState(STATE newState) override;
  void OnPressCancelled() override;
  void CancelKeyPress() { pressedKey_ = 0; }
  void UpdateHover(LPARAM point) override;
  void OnFontReplaced(const LOGFONTW& spec) override;
  // What a completed click, key press or accessibility action does.
  virtual void Activate();

  HCURSOR linkCursor;

  // underlined font
  detail::OwnedFont linkFont;

 private:
  // Space or Enter that went down here and has not been released.
  WPARAM pressedKey_{0};
};
}  // namespace gdi
