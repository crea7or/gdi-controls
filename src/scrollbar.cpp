#include "list_control.h"
#include <algorithm>
#include <windowsx.h>

namespace gdi {
namespace {
void fill(HDC dc, RECT r, COLORREF color) {
  SetDCBrushColor(dc, color);
  FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}
POINT mousePoint(LPARAM l) {
  return {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
}
}  // namespace

RowView::Bar RowView::scrollbar() const {
  Bar bar;
  RECT r{};
  if (!GetClientRect(GetWindow(), &r) || r.bottom <= 1)
    return bar;
  const int height = r.bottom;
  const int row = itemTemplate.GetItemHeight();
  if (row <= 0)
    return bar;
  const int content = int((std::min)(size_t(INT_MAX / row), GetItemCount())) * row;
  if (content <= height)
    return bar;
  bar.range = content - height;
  bar.page = height;
  const auto view = controlBuffer.GetViewportRECT();
  // The buffer is out of date between a change of size and the next paint.
  const bool current = controlBuffer.IsInitialized() && view.Width() == r.right && view.Height() == r.bottom;
  const int64_t offset = current ? int64_t(controlBuffer.GetFirstItemInBuffer()) * row + view.top : RestoredOffset();
  bar.offset = static_cast<int>(std::clamp(offset, int64_t(0), int64_t(bar.range)));
  // A narrow list still scrolls, but has no room for the bar.
  const int right = r.right;
  if (right <= Px(GetStyle().scrollWidth))
    return bar;
  bar.track = {right - Px(GetStyle().scrollWidth), 0, right, height};
  int length = (std::min)(height - 1, (std::max)(Px(24), MulDiv(height, height, content)));
  bar.travel = height - length;
  int y = MulDiv(bar.offset, bar.travel, bar.range);
  bar.thumb = {bar.track.left, y, right, y + length};
  return bar;
}

void RowView::PaintViewportOverlay() {
  auto bar = scrollbar();
  if (!bar.travel)
    return;
  auto view = controlBuffer.GetViewportRECT();
  auto dc = controlBuffer.GetBufferDC();
  OffsetRect(&bar.track, 0, view.top);
  OffsetRect(&bar.thumb, 0, view.top);
  fill(dc, {bar.track.right, view.top, view.right, view.bottom}, GetBackgroundColor());
  fill(dc, bar.track, GetStyle().field);
  fill(dc, bar.thumb, grab >= 0 ? GetStyle().accent : GetStyle().muted);
}

void RowView::scrollToPixel(int offset) {
  auto bar = scrollbar();
  if (!bar.range || !controlBuffer.IsInitialized())
    return;
  KillScrollTimer();
  int target = std::clamp(offset, 0, bar.range);
  int row = controlBuffer.GetItemHeight();
  // PaintList reserves a preceding row for scrolling back up.
  PaintList(target / row);
  controlBuffer.SetViewportTop(target - int(controlBuffer.GetFirstItemInBuffer()) * row);
  // Other rows arrive under the pointer.
  RefreshHover();
  InvalidateRect(GetWindow(), nullptr, FALSE);
}

bool RowView::PressBar(LPARAM l) {
  const auto p = mousePoint(l);
  const auto bar = scrollbar();
  if (!PtInRect(&bar.track, p))
    return false;
  KillScrollTimer();
  if (PtInRect(&bar.thumb, p)) {
    grab = p.y - bar.thumb.top;
    RedrawControl();
  } else {
    scrollToPixel(bar.offset + (p.y < bar.thumb.top ? -1 : 1) * bar.page);
  }
  return true;
}
void RowView::DragThumb(LPARAM l) {
  const auto bar = scrollbar();
  if (!bar.travel)
    return;
  const int top = std::clamp(int(mousePoint(l).y) - grab, 0, bar.travel);
  if (top != bar.thumb.top)
    scrollToPixel(MulDiv(top, bar.range, bar.travel));
}
}  // namespace gdi
