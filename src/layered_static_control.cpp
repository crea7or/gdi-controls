#include "layered_static_control.h"

namespace gdi {

LRESULT LayeredLabel::OnPaint(WPARAM, LPARAM) {
  PaintScope ps(*this);
  if (!ps.hdc) {
    return 0;
  }
  RECT windowRectangle;
  GetClientRect(windowHandle, &windowRectangle);
  if (windowBackgroundBrush)
    FillRect(ps.hdc, &windowRectangle, windowBackgroundBrush);
  int oldMode = SetBkMode(ps.hdc, TRANSPARENT);
  HFONT oldFont = (HFONT)SelectObject(ps.hdc, GetFont());

  for (const StaticLayer& layer : layers) {
    SetTextColor(ps.hdc, layer.color);
    DrawText(
        ps.hdc, layer.text.c_str(), -1, &windowRectangle, GetControlStyles(DT_EDITCONTROL | DT_WORDBREAK | DT_TOP));
  }

  SelectObject(ps.hdc, oldFont);
  SetBkMode(ps.hdc, oldMode);

  return 0;
}

void LayeredLabel::AddLayer(const std::wstring& text, const COLORREF color) {
  layers.push_back(StaticLayer({text, color}));
  AccessibilityEvent(EVENT_OBJECT_NAMECHANGE);
  RedrawControl();
}
}  // namespace gdi
