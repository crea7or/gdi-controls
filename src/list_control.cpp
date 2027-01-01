#include <algorithm>
#include <cstdlib>
#include <unordered_set>
#include <utility>
#include "list_control.h"
#include <windowsx.h>
#include <commctrl.h>

namespace gdi {

#define SCROLL_PIXELS 10
#define SCROLL_TIMER 30

RowView::RowView() {
  subitemClickMode = false;

  displayingItemsPtr = &allItems;
  lastHotItem = NOT_AN_INDEX;
  lastClickItem = NOT_AN_INDEX;
  previousCursor = NULL;

  linkCursor = LoadCursor(NULL, IDC_HAND);
}

RowView::~RowView() {
  // The host may have destroyed the rows already, so forget them before anything can look at one.
  lastHotItem = NOT_AN_INDEX;
  allItems.clear();
  filteredItems.clear();
  displayedIndices.clear();
  Detach();
}

bool RowView::Detach() {
  KillScrollTimer();
  controlBuffer.Destroy();
  ResetLinkCursor();
  return Control::Detach();
}

void RowView::InitControl() {
  itemTemplate.ScaleToDpi(WindowsUtils::GetWindowDpi(windowHandle));
  AdjustWidth();
}

#pragma region mouse

LRESULT RowView::OnMouseWheel(WPARAM wParam, LPARAM) {
  if (grab >= 0)
    return 0;
  const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
  if (delta == 0)
    return 0;
  UINT rows = 3;
  SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &rows, 0);
  // WHEEL_PAGESCROLL is the largest UINT, so it also becomes one page.
  rows = (std::min)(rows, static_cast<UINT>((std::max)(size_t(1), controlBuffer.GetItemsInViewport())));
  if ((wheelRemainder_ < 0) != (delta > 0))
    wheelRemainder_ = 0;
  wheelRemainder_ -= int64_t(delta) * rows * controlBuffer.GetItemHeight();
  const LONG pixels = static_cast<LONG>(wheelRemainder_ / WHEEL_DELTA);
  wheelRemainder_ %= WHEEL_DELTA;
  if (std::abs(delta) >= WHEEL_DELTA || timerId != 0) {
    // A small step joins a scroll that is still running.
    StartScroll(pixels);
  } else if (pixels != 0) {
    // Touchpads and free-spinning wheels send small steps that are already smooth.
    scrollToPixel(scrollbar().offset + pixels);
  }
  return TRUE;
}

void RowView::OnPressCancelled() {
  lastClickItem = NOT_AN_INDEX;
  if (std::exchange(grab, -1) >= 0)
    RedrawControl();
}

LRESULT RowView::OnLeftButtonDoubleDown(WPARAM wParam, LPARAM lParam) {
  return OnLeftButtonDown(wParam, lParam);
}

UINT RowView::HitAction(size_t index, LONG x, LONG y) const {
  if (!subitemClickMode)
    return 0;
  return GetItemByIndex(index)->SubItemHitText(itemTemplate, x, controlBuffer.ConvertToPositionInItem(y));
}

LRESULT RowView::OnLeftButtonDown(WPARAM wParam, LPARAM lParam) {
  if (!BeginPress(wParam, lParam) || PressBar(lParam))
    return 0;
  // Handlers of the focus and capture changes may have changed the rows, so look only now.
  const LONG x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
  const size_t index = timerId == 0 ? GetItemUnderCursor({x, y, 0, 0}) : NOT_AN_INDEX;
  if (index != NOT_AN_INDEX) {
    lastClickItem = index;
    SetFocusedIndex(index);
    pressedAction_ = HitAction(index, x, y);
    RedrawControl();
    AccessibilityEvent(EVENT_OBJECT_FOCUS, FocusChild());
  }
  return (LRESULT)TRUE;
}

LRESULT RowView::OnLeftButtonUp(WPARAM, LPARAM lParam) {
  if (grab >= 0)
    DragThumb(lParam);
  const size_t pressedItem = lastClickItem;
  const auto attachment = AttachmentId();
  const auto registration = Registration(GetItemByIndex(pressedItem));
  OnPressCancelled();
  // The host may handle the capture change by replacing the rows.
  if (!EndPress(lParam) || attachment != AttachmentId() || !registration ||
      Registration(GetItemByIndex(pressedItem)) != registration || timerId != 0)
    return TRUE;
  const LONG x = GET_X_LPARAM(lParam), y = GET_Y_LPARAM(lParam);
  if (GetItemUnderCursor({x, y, 0, 0}) == pressedItem && HitAction(pressedItem, x, y) == pressedAction_)
    ActivateItem(pressedItem, pressedAction_);
  return (LRESULT)TRUE;
}

void List::ApplyItemAction(size_t index) {
  if (!subitemClickMode)
    ToggleChecked(index);
}

void RowView::ActivateItem(size_t index, UINT action) {
  const auto* item = GetItemByIndex(index);
  const auto registration = Registration(item);
  const auto attachment = AttachmentId();
  ApplyItemAction(index);
  if (attachment == AttachmentId() && registration && Registration(item) == registration) {
    const auto current = GetItemIndexByPtr(item);
    if (current != NOT_AN_INDEX)
      NotifyItem(current, action);
  }
}

bool RowView::InvokeItem(size_t index) {
  const auto registration = Registration(GetItemByIndex(index));
  if (!registration)
    return false;
  const auto attachment = AttachmentId();
  ApplyItemAction(index);
  return attachment == AttachmentId() && PostInvoked(registration);
}

UINT_PTR RowView::Registration(const ListItem* item) const {
  const auto found = registrations_.find(item);
  return found == registrations_.end() ? 0 : found->second;
}

void RowView::OnItemInvoked(UINT_PTR registration) {
  for (const auto& [item, id] : registrations_) {
    if (id == registration) {
      const auto index = GetItemIndexByPtr(item);
      if (index != NOT_AN_INDEX)
        NotifyItem(index, 0);
      return;
    }
  }
}

#pragma endregion

#pragma region keyboard

RECT RowView::ItemBounds(size_t i) const {
  RECT r{};
  if (!windowHandle || i >= GetItemCount())
    return r;
  GetClientRect(windowHandle, &r);
  int height = itemTemplate.GetItemHeight();
  auto bar = scrollbar();
  if (bar.travel)
    r.right = bar.track.left;
  r.top = LONG(i * height) - bar.offset;
  r.bottom = r.top + height;
  return r;
}
int RowView::HiddenFocusPixels() const {
  if (!GetItemCount() || !controlBuffer.IsInitialized())
    return -1;
  const auto view = controlBuffer.GetViewportRECT();
  const int64_t height = controlBuffer.GetItemHeight();
  const int64_t top = (int64_t(GetFocusedIndex()) - int64_t(controlBuffer.GetFirstItemInBuffer())) * height;
  const int64_t bottom = top + height;
  if (bottom <= view.top || top >= view.bottom)
    return -1;
  return int((std::max)(int64_t(0), view.top - top) + (std::max)(int64_t(0), bottom - view.bottom));
}
int64_t RowView::RestoredOffset(size_t requestedRow) const {
  RECT area{};
  const int64_t height = itemTemplate.GetItemHeight();
  const size_t count = GetItemCount();
  if (!GetClientRect(windowHandle, &area) || height <= 0 || !count)
    return 0;
  const bool live = controlBuffer.IsInitialized();
  const bool restore = requestedRow == NOT_AN_INDEX;
  const int64_t client = area.bottom;
  const int64_t range = (std::max)(int64_t(0), int64_t(count) * height - client);
  const size_t page = (std::max)(size_t(1), size_t(client / height));
  const size_t last = count > page ? count - page : 0;
  const size_t top = (std::min)(last,
                                !restore ? requestedRow
                                : live   ? controlBuffer.GetFirstVisibleItem()
                                         : restoreTop_);
  int64_t offset = int64_t(top) * height;
  if (restore && restoreOffset_ >= 0)
    offset = (std::min)(int64_t(restoreOffset_), range);
  else if (top == last && last)
    offset = range;
  // Keep the keyboard cursor visible when fewer rows fit after a DPI or size change,
  // but stay in place when the user had scrolled away from it.
  const int hidden = live ? HiddenFocusPixels() : focusHidden_;
  if (restore && hidden >= 0 && GetFocus() == windowHandle) {
    const int64_t row = int64_t(GetFocusedIndex()) * height;
    const int64_t above = (std::max)(int64_t(0), offset - row);
    const int64_t below = (std::max)(int64_t(0), row + height - offset - client);
    // Rows may have become smaller than the part that was hidden before.
    if (above + below > (std::min)(int64_t(hidden), height - 1))
      offset = above || client <= height ? row : row + height - client;
  }
  return offset;
}
bool RowView::FocusItem(size_t index) {
  if (index >= GetItemCount() || !IsEnabled() || !windowHandle)
    return false;
  SetFocusedIndex(index);
  focusHidden_ = 0;
  if (!controlBuffer.IsInitialized())
    UpdateWindow(windowHandle);
  if (timerId != 0) {
    // The scroll cleared the hover when it started.
    KillScrollTimer();
    RefreshHover();
  }
  RECT client{};
  GetClientRect(windowHandle, &client);
  auto row = ItemBounds(index);
  if (row.top < 0 || row.bottom > client.bottom) {
    if (controlBuffer.IsInitialized()) {
      scrollToPixel(scrollbar().offset + (row.top < 0 ? row.top : row.bottom - client.bottom));
    } else {
      restoreTop_ = index;
      restoreOffset_ = -1;
    }
  }
  RedrawControl();
  if (GetFocus() == windowHandle)
    AccessibilityEvent(EVENT_OBJECT_FOCUS, FocusChild());
  return true;
}
LRESULT RowView::OnKeyDown(WPARAM key, LPARAM flags) {
  if (!IsEnabled() || !GetItemCount())
    return 0;
  size_t i = GetFocusedIndex(), last = GetItemCount() - 1;
  auto page = (std::max)(size_t(1), controlBuffer.GetItemsInViewport());
  switch (key) {
    case VK_UP:
      if (i)
        --i;
      break;
    case VK_DOWN:
      if (i < last)
        ++i;
      break;
    case VK_HOME:
      i = 0;
      break;
    case VK_END:
      i = last;
      break;
    case VK_PRIOR:
      i = i > page ? i - page : 0;
      break;
    case VK_NEXT:
      i = (std::min)(last, i + page);
      break;
    case VK_SPACE:
    case VK_RETURN:
      if (!(flags & (1LL << 30))) {
        FocusItem(i);
        ActivateItem(i, 0);
      }
      return 0;
    default:
      return Control::OnKeyDown(key, flags);
  }
  FocusItem(i);
  return 0;
}

LRESULT RowView::OnKeyUp(WPARAM wParam, LPARAM lParam) {
  return Control::OnKeyUp(wParam, lParam);
}

#pragma endregion

#pragma region hover

void RowView::OnMouseEnter(WPARAM, LPARAM) {
  previousCursor = NULL;
  ResetHoverState(NOT_AN_INDEX);
}

void RowView::ClearHover() {
  ResetLinkCursor();
  ResetHoverState(NOT_AN_INDEX);
}

void RowView::RedrawListerControl() {
  RedrawControl();
}

LRESULT RowView::OnMouseMove(WPARAM wParam, LPARAM lParam) {
  const LRESULT result = Control::OnMouseMove(wParam, lParam);
  if (grab >= 0)
    DragThumb(lParam);
  return result;
}

void RowView::UpdateHover(LPARAM point) {
  // Rows light up again when the scroll ends. No row is hot while the thumb is held.
  if (timerId != 0 || grab >= 0) {
    ClearHover();
    return;
  }
  const LONG x = GET_X_LPARAM(point), y = GET_Y_LPARAM(point);
  const size_t index = GetItemUnderCursor({x, y, 0, 0});
  bool link = false;
  if (index != NOT_AN_INDEX) {
    auto* item = MutableItem(index);
    const UINT action = HitAction(index, x, y);
    link = !subitemClickMode || action != 0;
    // Zero clears the hover when the pointer is between subitems.
    if (subitemClickMode ? item->SetSubItemState(action, Control::STATE::HOVER) : item->SetHoverState(true))
      RepaintItem(index, true);
  }
  if (link)
    SetLinkCursor();
  else
    ResetLinkCursor();
  ResetHoverState(index);
}

void RowView::ResetHoverState(size_t newHotItemIndex) {
  if (lastHotItem != newHotItemIndex && lastHotItem != NOT_AN_INDEX) {
    if (lastHotItem < displayingItemsPtr->size()) {
      const bool row = displayingItemsPtr->at(lastHotItem)->SetHoverState(false);
      const bool subitem = displayingItemsPtr->at(lastHotItem)->SetSubItemState(0, Control::STATE::NORMAL);
      if (row || subitem)
        RepaintItem(lastHotItem, true);
    }
  }
  lastHotItem = newHotItemIndex;
}

// get item under cursor in client coordinates
// NOT_AN_INDEX if no item
// item is checked to be in range of displayingItemsPtr array
size_t RowView::GetItemUnderCursor(const WindowsUtils::RectHolder& coords) const {
  size_t index = NOT_AN_INDEX;

  WindowsUtils::RectHolder clientRect;
  GetClientRect(windowHandle, &clientRect);

  const RECT track = scrollbar().track;
  if (controlBuffer.IsInitialized() && IsValidCoords(clientRect, coords) &&
      !PtInRect(&track, POINT{coords.left, coords.top})) {
    // get virtual index (there can be no item, just empty space if there less items that buffer can hold
    size_t virtualIndex = controlBuffer.GetItemFromPosition(coords.top);
    // check if valid
    if (virtualIndex < displayingItemsPtr->size()) {
      index = virtualIndex;
    }
  }

  return index;
}

bool RowView::IsValidCoords(const WindowsUtils::RectHolder& clientRect, const WindowsUtils::RectHolder& coords) const {
  return coords.top < clientRect.Height() && coords.left < clientRect.Width() && coords.top >= 0 && coords.left >= 0;
}

#pragma endregion

#pragma region cursor

LRESULT RowView::OnSetCursor(WPARAM wParam, LPARAM lParam) {
  if (LOWORD(lParam) == HTCLIENT && previousCursor != NULL && linkCursor != NULL) {
    SetCursor(linkCursor);
    return TRUE;
  }
  return Control::OnSetCursor(wParam, lParam);
}

void RowView::SetLinkCursor() {
  if (previousCursor == NULL) {
    previousCursor = SetCursor(linkCursor);
  }
}

void RowView::ResetLinkCursor() {
  if (previousCursor != NULL) {
    SetCursor(previousCursor);
    previousCursor = NULL;
  }
}

#pragma endregion

#pragma region painting

LRESULT RowView::OnPaint(WPARAM, LPARAM) {
  return PaintViewport(NOT_AN_INDEX);
}

LRESULT RowView::PaintViewport(size_t requestedRow) {
  PaintScope paintStruct(*this);
  if (paintStruct.hdc) {
    WindowsUtils::RectHolder clientRect;
    GetClientRect(windowHandle, &clientRect);
    const int64_t offset = RestoredOffset(requestedRow);
    const int64_t painted = int64_t(controlBuffer.GetFirstItemInBuffer()) * controlBuffer.GetItemHeight() +
                            controlBuffer.GetViewportRECT().top;
    // The buffer outlives a print request, so it always matches the screen.
    const HDC screen = IsPrinting() ? GetDC(windowHandle) : nullptr;
    const auto status =
        controlBuffer.Create(screen ? screen : paintStruct.hdc, clientRect, itemTemplate.GetItemHeight());
    if (screen)
      ReleaseDC(windowHandle, screen);
    // The scrollbar comes and goes with the number of rows.
    const bool relayout = itemTemplate.GetItemWidth() != static_cast<UINT>(ContentWidth());
    if (relayout)
      AdjustWidth();
    // Restore the visible rows before the first blit after a resize.
    if (status == ItemsBuffer::BUFFER_UPDATED || (status == ItemsBuffer::BUFFER_OK && requestedRow != NOT_AN_INDEX)) {
      const int64_t height = controlBuffer.GetItemHeight();
      restoreOffset_ = -1;
      // Other rows arrive under the pointer.
      if (offset != painted)
        ResetHoverState(NOT_AN_INDEX);
      PaintList(static_cast<size_t>(offset / height));
      controlBuffer.SetViewportTop(static_cast<LONG>(offset - int64_t(controlBuffer.GetFirstItemInBuffer()) * height));
      RedrawControl();
      RefreshHover();
    } else if (relayout && status == ItemsBuffer::BUFFER_OK) {
      PaintList(controlBuffer.GetFirstItemInBuffer(), false);
      RedrawControl();
    }
    if (status != ItemsBuffer::BUFFER_ERROR) {
      PaintViewportOverlay();
      controlBuffer.DisplayViewport(paintStruct.hdc, paintStruct.rcPaint);
    } else {
      FillRect(
          paintStruct.hdc, &clientRect, windowBackgroundBrush ? windowBackgroundBrush : GetSysColorBrush(COLOR_WINDOW));
    }
  }

  return 0;
}

bool RowView::PaintList(size_t itemIndex, bool checkViewport) {
  bool result = false;
  if (controlBuffer.IsInitialized()) {
    ITEM_DRAW_STRUCT drawStruct(controlBuffer.GetBufferDC(), controlBuffer.GetBufferRECT(), paintInfo, itemTemplate);
    drawStruct.paintCoords.right = (std::min)(drawStruct.paintCoords.right, LONG(itemTemplate.GetItemWidth()));
    // should we move viewport if necessary?
    if (checkViewport) {
      // direct buffer modification
      // starting index and position
      if (itemIndex == 0) {
        // special case, because we should put viewport exactly at start in this case
        controlBuffer.SetViewportTop(0);
      } else {
        controlBuffer.SetViewportTop(controlBuffer.GetItemHeight());
        // now decrease item index, to put the index at top of the buffer for scroll
        --itemIndex;
      }
      controlBuffer.SetFirstItemInBuffer(itemIndex);
      // direct buffer modification
    }
    drawStruct.paintCoords.bottom = controlBuffer.GetItemHeight();

    // buffer created or refreshed - paint all items before copying to window context
    // to paint clear background in the place of missed items
    size_t afterPaintItems = 0;
    // items we able to paint now
    size_t itemsToPaint = itemIndex < displayingItemsPtr->size() ? displayingItemsPtr->size() - itemIndex : 0;
    if (itemsToPaint < controlBuffer.GetItemsInBuffer()) {
      afterPaintItems = controlBuffer.GetItemsInBuffer() - itemsToPaint;
    } else {
      itemsToPaint = controlBuffer.GetItemsInBuffer();
    }

    // paint items
    for (size_t index = 0; index < itemsToPaint; ++index) {
      (*displayingItemsPtr)[index + itemIndex]->Draw(&drawStruct);
      drawStruct.paintCoords.AddOffset(0, controlBuffer.GetItemHeight());
    }

    // paint background in the place of missed items
    while (afterPaintItems-- > 0) {
      FillRect(drawStruct.deviceContext,
               &drawStruct.paintCoords,
               windowBackgroundBrush ? windowBackgroundBrush : GetSysColorBrush(COLOR_WINDOW));
      drawStruct.paintCoords.AddOffset(0, controlBuffer.GetItemHeight());
    }

    result = true;
  }
  return result;
}

bool RowView::PaintItem(size_t itemIndex) {
  bool successPaint = false;
  // paint only if we have valid data
  if (controlBuffer.IsInitialized() && itemIndex < displayingItemsPtr->size()) {
    ITEM_DRAW_STRUCT drawStruct(controlBuffer.GetBufferDC(), controlBuffer.GetBufferRECT(), paintInfo, itemTemplate);
    drawStruct.paintCoords = controlBuffer.GetItemRectInBuffer(itemIndex);
    drawStruct.paintCoords.right = (std::min)(drawStruct.paintCoords.right, LONG(itemTemplate.GetItemWidth()));
    if (drawStruct.paintCoords.Height() > 0) {
      (*displayingItemsPtr)[itemIndex]->Draw(&drawStruct);
      successPaint = true;
    }
  }
  return successPaint;
}

bool RowView::RepaintItem(size_t itemIndex, bool immediateRepaint) {
  bool result = PaintItem(itemIndex);
  if (result && immediateRepaint) {
    const auto viewport = controlBuffer.GetViewportRECT();
    auto row = controlBuffer.GetItemRectInBuffer(itemIndex);
    row.AddOffset(-viewport.left, -viewport.top);
    RECT dirty = {};
    const WindowsUtils::RectHolder client(viewport.Width(), viewport.Height());
    if (IntersectRect(&dirty, &row, &client)) {
      InvalidateRect(windowHandle, &dirty, FALSE);
    }
  }
  return result;
}

void RowView::RepaintItems(bool immediateRepaint) {
  PaintList(controlBuffer.GetFirstItemInBuffer(), false);
  if (immediateRepaint) {
    RedrawListerControl();
  }
}

#pragma endregion

#pragma region scroll

LONG RowView::CanMoveViewport(LONG scrollTo) const {
  if (!controlBuffer.IsInitialized() || displayingItemsPtr->empty()) {
    return 0;
  }
  LONG moveResult = controlBuffer.CanMoveViewport(scrollTo);
  if (moveResult > 0) {
    const int64_t contentBottom =
        int64_t(displayingItemsPtr->size() - controlBuffer.GetFirstItemInBuffer()) * controlBuffer.GetItemHeight();
    const int64_t available = contentBottom - controlBuffer.GetViewportRECT().bottom;
    if (available < moveResult) {
      moveResult = available > 0 ? static_cast<LONG>(available) : 0;
    }
  }
  return moveResult;
}

bool RowView::StartScroll(LONG scrollTo) {
  if (scrollTo == 0 || !IsAttached() || !controlBuffer.IsInitialized()) {
    return false;
  }
  // A change of direction replaces the pending distance.
  if ((scrollValue < 0) != (scrollTo < 0))
    scrollValue = 0;
  const auto bar = scrollbar();
  const int64_t target = std::clamp(int64_t(bar.offset) + scrollValue + scrollTo, int64_t(0), int64_t(bar.range));
  scrollValue = static_cast<LONG>(target - bar.offset);
  if (scrollValue == 0) {
    if (timerId != 0) {
      KillScrollTimer();
      RefreshHover();
    }
    return false;
  }
  if (timerId == 0) {
    ResetHoverState(NOT_AN_INDEX);
    timerId = SetTimer(windowHandle, reinterpret_cast<UINT_PTR>(this), SCROLL_TIMER, NULL);
  }
  return timerId != 0;
}

void RowView::KillScrollTimer() {
  if (timerId != 0) {
    KillTimer(windowHandle, timerId);
    timerId = 0;
  }
  scrollValue = 0;
}

void RowView::ScrollTick() {
  // Ease out over a long distance. The buffer shifts by one row per tick, which limits the step.
  const LONG distance = std::abs(scrollValue);
  const LONG step = (std::min)(LONG(controlBuffer.GetItemHeight()), (std::max)(LONG(Px(SCROLL_PIXELS)), distance / 4));
  const LONG magnitude = (std::min)(distance, step);
  const LONG requested = scrollValue < 0 ? -magnitude : magnitude;
  const LONG moved = controlBuffer.MoveViewport(CanMoveViewport(requested));

  if (moved != 0) {
    const auto viewport = controlBuffer.GetViewportRECT();
    const LONG itemHeight = controlBuffer.GetItemHeight();
    const bool shiftBuffer = moved > 0 ? controlBuffer.GetLastItemInBuffer() + 1 < displayingItemsPtr->size() &&
                                             controlBuffer.GetBufferRECT().bottom - viewport.bottom < itemHeight
                                       : controlBuffer.GetFirstItemInBuffer() > 0 && viewport.top < itemHeight;
    if (shiftBuffer && controlBuffer.MoveBufferAndViewport(1, moved) != 0) {
      PaintItem(moved < 0 ? controlBuffer.GetFirstItemInBuffer() : controlBuffer.GetLastItemInBuffer());
    }
    scrollValue -= moved;
    RedrawListerControl();
    RedrawControl();
  }
  if (moved == 0 || scrollValue == 0) {
    KillScrollTimer();
    RefreshHover();
  }
}

void RowView::PageUp() {
  if (timerId == 0) {
    const auto bar = scrollbar();
    scrollToPixel(bar.offset - bar.page);
  }
}

void RowView::PageDown() {
  if (timerId == 0) {
    const auto bar = scrollbar();
    scrollToPixel(bar.offset + (std::min)(bar.range - bar.offset, bar.page));
  }
}

#pragma endregion

LRESULT RowView::ProcessUnhandled(UINT message, WPARAM wParam, LPARAM lParam) {
  // The thumb no longer matches the pointer.
  if (message == WM_SIZE && grab >= 0) {
    const HWND window = windowHandle;
    if (!CancelPress())
      return DefSubclassProc(window, message, wParam, lParam);
  }
  if (message == WM_SIZE)
    AdjustWidth();
  if (message == WM_TIMER && timerId != 0 && wParam == timerId) {
    ScrollTick();
    return 0;
  }
  if (message == LVM_SCROLL) {
    LONG itemHeight = (LONG)controlBuffer.GetItemHeight();
    if (lParam > 0) {
      StartScroll(itemHeight);
      return TRUE;
    } else if (lParam < 0) {
      StartScroll(-itemHeight);
      return TRUE;
    } else {
      return FALSE;
    }
  } else {
    return Control::ProcessUnhandled(message, wParam, lParam);
  }
}

#pragma region scrollbar

LRESULT RowView::OnVScroll(WPARAM wParam, LPARAM) {
  LONG itemHeight = (LONG)controlBuffer.GetItemHeight();
  switch (LOWORD(wParam)) {
    case SB_LINEDOWN:
      StartScroll(itemHeight);
      break;
    case SB_LINEUP:
      StartScroll(-itemHeight);
      break;
    case SB_PAGEDOWN:
      PageDown();
      break;
    case SB_PAGEUP:
      PageUp();
      break;

    case SB_THUMBPOSITION:
    case SB_THUMBTRACK:
      bool redraw = false;
      SCROLLINFO info = {};
      info.cbSize = sizeof(info);
      info.fMask = SIF_TRACKPOS;
      if (!controlBuffer.IsInitialized() || !GetScrollInfo(windowHandle, SB_VERT, &info)) {
        break;
      }
      KillScrollTimer();
      size_t scrollPos = static_cast<size_t>(info.nTrackPos);
      if (controlBuffer.GetFirstVisibleItem() != scrollPos) {
        if (displayingItemsPtr->size() >= controlBuffer.GetItemsInViewport()) {
          if ((displayingItemsPtr->size() - controlBuffer.GetItemsInViewport()) < scrollPos) {
            scrollPos = displayingItemsPtr->size() - controlBuffer.GetItemsInViewport();
          }
        }
        if (displayingItemsPtr->size() > scrollPos) {
          ResetHoverState(NOT_AN_INDEX);
          PaintList(scrollPos, true);
          redraw = true;
        }
        if (redraw) {
          RedrawListerControl();
        }
      }
      RefreshHover();
      break;
  }
  return (LRESULT)TRUE;
}

#pragma endregion

#pragma region checking

bool RowView::IsChecked(size_t index) const {
  auto* itemPtr = MutableItem(index);
  if (itemPtr != NULL) {
    return itemPtr->IsChecked();
  }
  return false;
}

void List::ToggleChecked(size_t index) {
  auto* itemPtr = MutableItem(index);
  if (itemPtr != NULL) {
    SetChecked(index, !itemPtr->IsChecked());
  }
}

void List::SetChecked(size_t index, bool checked) {
  auto* itemPtr = MutableItem(index);
  if (itemPtr != NULL) {
    if (itemPtr->IsChecked() == checked)
      return;
    itemPtr->SetChecked(checked);
    AccessibilityEvent(EVENT_OBJECT_STATECHANGE, LONG(index + 1));
    RepaintItem(index, false);
    RedrawControl();
  }
}

void List::SetCheckForAll(bool checked) {
  for (PLIST_ITEM listItemPtr : allItems) {
    listItemPtr->SetChecked(checked);
  }
  RepaintItems(false);
  RedrawControl();
  AccessibilityEvent(EVENT_OBJECT_REORDER);
}

size_t RowView::GetCheckedItemsCount(bool checked) const {
  size_t result = 0;
  for (const PLIST_ITEM& itemPtr : allItems) {
    if (itemPtr->IsChecked() == checked) {
      ++result;
    }
  }
  return result;
}

void List::RemoveUncheckedItems() {
  RemoveItems([](const ListItem& item) {
    return !item.IsChecked();
  });
}

#pragma endregion

LONG RowView::ContentWidth() const {
  RECT client{};
  GetClientRect(windowHandle, &client);
  const auto bar = scrollbar();
  return bar.travel ? bar.track.left : client.right;
}

// adjust one column width
void RowView::AdjustWidth() {
  if (const LONG width = ContentWidth(); width > 0)
    itemTemplate.ScaleToWidth(width);
}

void List::FilterResults(const std::wstring& filter) {
  if (filter != lastUsedFilter) {
    // Ask every row first, so that a Match that throws leaves the list as it was.
    std::wstring used = filter;
    ITEMS_ARRAY matches;
    if (!used.empty()) {
      // check from total always
      matches.reserve(allItems.size());
      for (const PLIST_ITEM itemPtr : allItems) {
        if (itemPtr->Match(used)) {
          matches.push_back(itemPtr);
        }
      }
    }
    // The hot row is an index into the rows displayed before filtering.
    ResetHoverState(NOT_AN_INDEX);
    lastUsedFilter = std::move(used);
    filteredItems = std::move(matches);
    displayingItemsPtr = lastUsedFilter.empty() ? &allItems : &filteredItems;

    ReindexDisplayedItems();
    ResetViewport();
    RedrawListerControl();
  }
}

// subitem click mode or item click mode
void List::SetSubitemClickMode(bool subitemMode) {
  if (subitemClickMode == subitemMode)
    return;
  if (!CancelPress())
    return;
  // The two modes highlight different parts of a row.
  ResetHoverState(NOT_AN_INDEX);
  ResetLinkCursor();
  subitemClickMode = subitemMode;
  AccessibilityEvent(EVENT_OBJECT_REORDER);
  RefreshHover();
}

bool RowView::IsSubitemClickMode() const {
  return subitemClickMode;
}

// paind data
void RowView::SetColor(const LIST_COLOR colorIndex, const COLORREF color) {
  if (!paintInfo.SetColor(colorIndex, color))
    return;
  RepaintItems();  // Painted rows are cached.
}

void RowView::SetFont(const LIST_FONT fontIndex, const LOGFONT* fontStruct) {
  if (!paintInfo.SetFont(fontIndex, fontStruct))
    return;
  directFonts_[fontIndex] = {*fontStruct, FontDpi()};
  RepaintItems();
}

void RowView::ResetViewport() {
  KillScrollTimer();
  ResetHoverState(NOT_AN_INDEX);
  restoreOffset_ = -1;
  lastClickItem = NOT_AN_INDEX;
  ResetLinkCursor();
  if (controlBuffer.IsInitialized()) {
    restoreTop_ = controlBuffer.GetFirstVisibleItem();
    focusHidden_ = HiddenFocusPixels();
  }
  controlBuffer.Destroy();
  AdjustWidth();
}

void RowView::ResetItemTemplates() {
  for (auto* item : allItems)
    item->itemStatePtr.reset();
}

// Create the state up front, so that a row can hide its subitems before it is first painted.
void RowView::CreateItemState(PLIST_ITEM item) {
  item->itemStatePtr = itemTemplate.GetSubItems().empty() ? nullptr : std::make_unique<ListItemState>(itemTemplate);
}

bool List::SetTemplate(UINT templateId, HINSTANCE module) {
  if (!itemTemplate.SetTemplate(templateId, module))
    return false;
  ResetItemTemplates();
  for (auto* item : allItems)
    CreateItemState(item);
  ResetViewport();
  RedrawListerControl();
  return true;
}

void RowView::SetRowHeight(LONG heightAt96Dpi) {
  itemTemplate.SetRowHeight(heightAt96Dpi);
  ResetItemTemplates();
  ResetViewport();
  RedrawListerControl();
}

LRESULT RowView::OnUserDpiChanged(WPARAM, LPARAM newDpi) {
  // Row states hold no geometry, so what the application has hidden stays hidden.
  itemTemplate.ScaleToDpi(static_cast<uint32_t>(newDpi));
  ResetViewport();
  RedrawListerControl();
  return 0;
}

#pragma region add / remove / get item

// index on success or NOT_AN_INDEX if fail
size_t List::AddItem(PLIST_ITEM listItemPtr, bool immediateRepaint) {
  const size_t index = allItems.size();
  if (listItemPtr && !Registration(listItemPtr)) {
    const bool filtered = displayingItemsPtr == &filteredItems;
    const bool shown = !filtered || listItemPtr->Match(lastUsedFilter);
    const size_t visibleIndex = GetItemCount();
    std::unique_ptr<ListItemState> state;
    if (!itemTemplate.GetSubItems().empty())
      state = std::make_unique<ListItemState>(itemTemplate);

    // Roll back the registration if any of the allocations for the visible view fail.
    registrations_.emplace(listItemPtr, ++lastRegistration_);
    const auto oldFilteredSize = filteredItems.size();
    try {
      allItems.push_back(listItemPtr);
      if (filtered && shown)
        filteredItems.push_back(listItemPtr);
      if (shown)
        displayedIndices.emplace(listItemPtr, visibleIndex);
    } catch (...) {
      allItems.resize(index);
      filteredItems.resize(oldFilteredSize);
      registrations_.erase(listItemPtr);
      throw;
    }
    listItemPtr->itemStatePtr = std::move(state);
    // Another list may have been destroyed while it highlighted this row.
    listItemPtr->SetHoverState(false);
    if (shown) {
      AccessibilityEvent(EVENT_OBJECT_REORDER);
      RepaintItem(visibleIndex, false);
      // Repaint even when the row is out of view, because the scrollbar changes.
      if (immediateRepaint)
        RedrawListerControl();
    }
    return index;
  }
  return NOT_AN_INDEX;
}

// total items or NOT_AN_INDEX if fail
size_t List::DeleteItem(PLIST_ITEM listItemPtr, bool immediateRepaint) {
  auto item = std::find(allItems.begin(), allItems.end(), listItemPtr);
  if (item == allItems.end()) {
    return NOT_AN_INDEX;
  }
  ResetHoverState(NOT_AN_INDEX);
  const size_t removed = GetItemIndexByPtr(listItemPtr);
  const int rowHeight = itemTemplate.GetItemHeight();
  auto place = CapturePlace();
  if (removed != NOT_AN_INDEX) {
    // Keep the same rows in view and the same row focused.
    if (removed < place.focus)
      --place.focus;
    if (int64_t(removed + 1) * rowHeight <= place.offset)
      place.offset -= rowHeight;
    if (removed < place.top)
      --place.top;
  }
  listItemPtr->itemStatePtr.reset();
  registrations_.erase(listItemPtr);
  allItems.erase(item);
  auto filtered = std::find(filteredItems.begin(), filteredItems.end(), listItemPtr);
  if (filtered != filteredItems.end())
    filteredItems.erase(filtered);
  const size_t remaining = displayingItemsPtr->size();
  if (removed != NOT_AN_INDEX) {
    displayedIndices.erase(listItemPtr);
    for (size_t i = removed; i < remaining; ++i)
      displayedIndices[(*displayingItemsPtr)[i]] = i;
  }
  RestorePlace(place);
  AccessibilityEvent(EVENT_OBJECT_REORDER);
  if (immediateRepaint)
    RedrawListerControl();
  return displayingItemsPtr->size();
}

RowView::Place RowView::CapturePlace() const {
  Place place;
  place.focus = focused_;
  place.top = restoreTop_;
  place.offset = scrollbar().offset;
  place.hidden = controlBuffer.IsInitialized() ? HiddenFocusPixels() : focusHidden_;
  // Between a reset and the next paint, only the first visible row may be known.
  place.exact = controlBuffer.IsInitialized() || restoreOffset_ >= 0;
  return place;
}

void RowView::RestorePlace(const Place& place) {
  // Store a valid index. A stale one would point at the next row added.
  const size_t remaining = displayingItemsPtr->size();
  focused_ = remaining ? (std::min)(place.focus, remaining - 1) : 0;
  ResetViewport();
  // The reset paired the new focus index with the old rows.
  focusHidden_ = remaining ? place.hidden : 0;
  const int rowHeight = itemTemplate.GetItemHeight();
  const int offset = remaining ? place.offset : 0;
  if (place.exact) {
    restoreOffset_ = offset;
    restoreTop_ = rowHeight > 0 ? offset / rowHeight : 0;
  } else {
    restoreTop_ = remaining ? place.top : 0;
  }
}

size_t List::DeleteItem(size_t index, bool immediateRepaint) {
  return DeleteItem(GetItemByIndex(index), immediateRepaint);
}

void List::ClearItems() {
  RemoveItems([](const ListItem&) {
    return true;
  });
}

size_t List::RemoveItems(const std::function<bool(const ListItem&)>& remove) {
  // Ask about every row first, so that a predicate that throws leaves the list as it was.
  std::unordered_set<PLIST_ITEM> removed;
  for (auto* item : allItems) {
    if (remove(*item))
      removed.insert(item);
  }
  if (removed.empty())
    return 0;
  ResetHoverState(NOT_AN_INDEX);
  auto place = CapturePlace();
  // Keep the same rows in view and the same row focused.
  const int64_t rowHeight = itemTemplate.GetItemHeight();
  const auto before = place;
  for (size_t index = 0; index < displayingItemsPtr->size(); ++index) {
    if (!removed.count((*displayingItemsPtr)[index]))
      continue;
    if (index < before.focus)
      --place.focus;
    if (int64_t(index + 1) * rowHeight <= before.offset)
      place.offset -= int(rowHeight);
    if (index < before.top)
      --place.top;
  }
  for (auto* item : removed) {
    registrations_.erase(item);
    item->itemStatePtr.reset();
  }
  const auto gone = [&](PLIST_ITEM item) {
    return removed.count(item) != 0;
  };
  allItems.erase(std::remove_if(allItems.begin(), allItems.end(), gone), allItems.end());
  filteredItems.erase(std::remove_if(filteredItems.begin(), filteredItems.end(), gone), filteredItems.end());
  RestorePlace(place);
  RebuildDisplayedIndices();
  RedrawListerControl();
  return removed.size();
}

// NULL if no item
PLIST_ITEM RowView::MutableItem(size_t index) const {
  if (index < displayingItemsPtr->size()) {
    return (*displayingItemsPtr)[index];
  }
  return NULL;
}

// NOT_AN_INDEX if no item
size_t RowView::GetItemIndexByPtr(const ListItem* itemPtr) const {
  const auto found = displayedIndices.find(itemPtr);
  return found == displayedIndices.end() ? NOT_AN_INDEX : found->second;
}

void RowView::ReindexDisplayedItems() {
  focused_ = 0;
  restoreTop_ = 0;
  restoreOffset_ = -1;
  focusHidden_ = 0;
  controlBuffer.Destroy();
  RebuildDisplayedIndices();
}

void RowView::RebuildDisplayedIndices() {
  displayedIndices.clear();
  displayedIndices.reserve(displayingItemsPtr->size());
  for (size_t index = 0; index < displayingItemsPtr->size(); ++index) {
    displayedIndices.emplace((*displayingItemsPtr)[index], index);
  }
  AccessibilityEvent(EVENT_OBJECT_REORDER);
}

void List::ReserveItems(size_t items) {
  allItems.reserve(items);
  registrations_.reserve(items);
  displayedIndices.reserve(items);
}

void List::SetTemplateSubitemVisibility(UINT id, bool visibility) {
  ResetHoverState(NOT_AN_INDEX);
  ResetLinkCursor();
  itemTemplate.SetSubItemStyle(id, SS_SUNKEN, visibility);
  for (PLIST_ITEM item : allItems) {
    item->SetSubItemStyle(id, SS_SUNKEN, visibility);
  }
  RepaintItems();
  RefreshHover();
}

#pragma endregion

LRESULT RowView::OnEraseBackground(HDC) {
  return (LRESULT)TRUE;
}
}  // namespace gdi
