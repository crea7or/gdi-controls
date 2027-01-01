#include "frame_control.h"
namespace gdi {
LRESULT Frame::OnPaint(WPARAM, LPARAM) {
  PaintScope p(*this);
  auto dc = p.hdc;
  if (dc) {
    RECT r{};
    GetClientRect(windowHandle, &r);
    auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc, GetStyle().border);
    for (int i = 0; i < Px(GetStyle().borderWidth) && !IsRectEmpty(&r); ++i) {
      FrameRect(dc, &r, brush);
      InflateRect(&r, -1, -1);
    }
    if (windowBackgroundBrush)
      FillRect(dc, &r, windowBackgroundBrush);
  }
  return 0;
}
LRESULT Frame::OnEraseBackground(HDC) {
  return 1;
}
}  // namespace gdi
