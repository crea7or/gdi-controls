#include "rect_button_control.h"
namespace gdi {
LRESULT Button::OnPaint(WPARAM, LPARAM) {
  BufferedPaint p(*this);
  if (!p.memoryContext)
    return 0;
  auto dc = p.memoryContext;
  auto r = p.windowRectangle;
  const auto& s = GetStyle();
  const bool active = IsEnabled();
  const auto color = InteractionColor(currentState, s.accent, s.disabled);
  const int diameter = 2 * Px(s.radius);
  SelectObject(dc, GetStockObject(NULL_PEN));
  SelectObject(dc, GetStockObject(DC_BRUSH));
  auto paint = [&](COLORREF c) {
    SetDCBrushColor(dc, c);
    RoundRect(dc, r.left, r.top, r.right + 1, r.bottom + 1, diameter, diameter);
  };
  paint(color);
  if (active && progress_ < 100) {
    int save = SaveDC(dc);
    IntersectClipRect(dc, MulDiv(r.right, progress_, 100), 0, r.right, r.bottom);
    paint(s.disabled);
    RestoreDC(dc, save);
  }
  SelectObject(dc, Control::GetFont());
  SetTextColor(dc, active ? foregroundColor : disabledForegroundColor);
  InflateRect(&r, -Px(s.padding), 0);
  DrawTextW(dc, windowText.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
  return 0;
}
}  // namespace gdi
