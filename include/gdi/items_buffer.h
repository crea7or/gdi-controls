#pragma once

#include <cstdint>

#include <windows.h>
#include "windows_utils.h"
#include "resources.h"

namespace gdi {

class ItemsBuffer {
 public:
  enum {
    BUFFER_ERROR = 0,
    BUFFER_OK = 1,
    BUFFER_UPDATED = 2,
  };

  ItemsBuffer() { Destroy(); }

  ItemsBuffer(const ItemsBuffer&) = delete;
  ItemsBuffer& operator=(const ItemsBuffer&) = delete;

  virtual ~ItemsBuffer() = default;

  uint32_t Create(HDC context, const WindowsUtils::RectHolder& clientRect, LONG oneItemHeight) {
    if (!context || clientRect.Width() <= 0 || clientRect.Height() <= 0 || oneItemHeight <= 0 ||
        (int64_t(clientRect.Height() / oneItemHeight) + 3) * oneItemHeight > MAXLONG) {
      Destroy();
      return BUFFER_ERROR;
    }
    if (surface_.DC() && clientRect.Width() == viewportCoords.Width() &&
        clientRect.Height() == viewportCoords.Height() && itemHeight == oneItemHeight)
      return BUFFER_OK;

    // Keep spare bitmap capacity during live resizing. Layout uses exact dimensions.
    viewportCoords = clientRect;
    bufferCoords = CalculateBufferSize(clientRect, oneItemHeight);
    firstItemInBuffer = 0;
    const LONG width = bufferCoords.Width(), height = bufferCoords.Height();
    if (surface_.DC() && width <= capacity.cx && height <= capacity.cy)
      return BUFFER_UPDATED;

    auto rounded = [](LONG n) {
      return n <= MAXLONG - 127 ? (n + 127) & ~127L : n;
    };
    capacity = {rounded(width), rounded(height)};
    if (!surface_.Create(context, capacity.cx, capacity.cy)) {
      Destroy();
      return BUFFER_ERROR;
    }
    SetBkMode(surface_.DC(), TRANSPARENT);
    SetBkColor(surface_.DC(), GetBkColor(context));
    SetTextColor(surface_.DC(), GetTextColor(context));
    return BUFFER_UPDATED;
  }

  void Destroy() {
    surface_.Reset();
    bufferCoords.Reset();
    viewportCoords.Reset();
    firstItemInBuffer = 0;
    itemsInBuffer = 0;
    itemHeight = 0;
  }

  bool CopyToBuffer(HDC context, const WindowsUtils::RectHolder& rect) {
    bool result = false;
    if (surface_.DC() != NULL && bufferCoords.Width() == rect.Width() && bufferCoords.Height() == rect.Height()) {
      // copy to buffer from outer context
      result = BitBlt(surface_.DC(), rect.left, rect.top, rect.Width(), rect.Height(), context, 0, 0, SRCCOPY) == TRUE;
    }
    return result;
  }

  bool CopyFromBuffer(HDC context,
                      const WindowsUtils::RectHolder& targetRect,
                      const WindowsUtils::RectHolder& sourceRect) {
    bool result = false;
    if (surface_.DC() != NULL) {
      // copy from buffer to outer context
      result = BitBlt(context,
                      targetRect.left,
                      targetRect.top,
                      targetRect.Width(),
                      targetRect.Height(),
                      surface_.DC(),
                      sourceRect.left,
                      sourceRect.top,
                      SRCCOPY) == TRUE;
    }
    return result;
  }

  HDC GetBufferDC() const { return surface_.DC(); }

  HBITMAP GetBufferBITMAP() const { return surface_.Bitmap(); }

  WindowsUtils::RectHolder GetBufferRECT() const {
    if (surface_.DC() != NULL) {
      return bufferCoords;
    } else {
      return WindowsUtils::RectHolder(0, 0);
    }
  }

  WindowsUtils::RectHolder GetViewportRECT() const {
    if (surface_.DC() != NULL) {
      return viewportCoords;
    } else {
      return WindowsUtils::RectHolder(0, 0);
    }
  }

  WindowsUtils::RectHolder GetItemRectInBuffer(size_t item) const {
    if (surface_.DC() != NULL && IsItemInBuffer(item)) {
      return WindowsUtils::RectHolder(
          0, static_cast<LONG>((item - firstItemInBuffer) * itemHeight), bufferCoords.Width(), itemHeight);
    } else {
      return WindowsUtils::RectHolder(0, 0);
    }
  }

  bool IsInitialized() const { return surface_.DC() != NULL; }

  bool DisplayViewport(HDC context, const RECT& dirty) {
    if (surface_.DC() == NULL) {
      return false;
    }
    if (IsRectEmpty(&dirty)) {
      return true;
    }
    return BitBlt(context,
                  dirty.left,
                  dirty.top,
                  dirty.right - dirty.left,
                  dirty.bottom - dirty.top,
                  surface_.DC(),
                  viewportCoords.left + dirty.left,
                  viewportCoords.top + dirty.top,
                  SRCCOPY) == TRUE;
  }

  // return how much we moved viewport
  LONG MoveViewport(LONG y) {
    y = CanMoveViewport(y);
    viewportCoords.AddOffset(0, y);
    return y;
  }

  LONG CanMoveViewport(LONG y) const {
    if (y > 0) {
      LONG ableToMove = bufferCoords.Height() - (viewportCoords.top + viewportCoords.Height());
      if (ableToMove > 0) {
        if (y > ableToMove) {
          y = ableToMove;
        }
      } else {
        y = 0;
      }
    } else if (y < 0) {
      if (viewportCoords.top > 0) {
        if (y < -viewportCoords.top) {
          y = -viewportCoords.top;
        }
      } else {
        y = 0;
      }
    }
    return y;
  }

  // no checks inside
  void SetViewportTop(LONG y) {
    LONG vh = viewportCoords.Height();
    viewportCoords.top = y;
    viewportCoords.bottom = y + vh;
  }

  size_t GetItemsInBuffer() const { return itemsInBuffer; }

  size_t GetItemsInViewport() const { return itemHeight > 0 ? (viewportCoords.Height() / itemHeight) : 0; }

  // this functions will work correctly only if firstItemInBuffer is set correctly and itemHeight also correct
  size_t GetFirstVisibleItem() const {
    if (itemHeight > 0) {
      return firstItemInBuffer + (viewportCoords.top / itemHeight);
    } else {
      return 0;
    }
  }

  // return value is calculated, there can be no item at all!
  // size and position of viewport is used
  size_t GetLastVisibleItem() const {
    if (itemHeight > 0) {
      return firstItemInBuffer + ((viewportCoords.top + viewportCoords.Height() - itemHeight) / itemHeight);
    } else {
      return 0;
    }
  }

  size_t GetItemFromPosition(LONG y) const {
    if (itemHeight > 0) {
      return firstItemInBuffer + ((viewportCoords.top + y) / itemHeight);
    } else {
      return 0;
    }
  }

  // item Y position in viewport
  LONG ConvertToPositionInItem(LONG y) const {
    if (itemHeight > 0) {
      LONG realPosition = (viewportCoords.top + y);
      return realPosition - ((realPosition / itemHeight) * itemHeight);
    } else {
      return 0;
    }
  }

  size_t GetFirstItemInBuffer() const { return firstItemInBuffer; }

  size_t GetLastItemInBuffer() const {
    return itemsInBuffer > 0 ? firstItemInBuffer + itemsInBuffer - 1 : firstItemInBuffer;
  }

  void SetFirstItemInBuffer(size_t item) { firstItemInBuffer = item; }

  LONG GetItemHeight() const { return itemHeight; }

  bool IsItemInBuffer(size_t item) const {
    return item >= firstItemInBuffer && item - firstItemInBuffer < itemsInBuffer;
  }

  size_t MoveBufferAndViewport(size_t itemsToMove, LONG direction) {
    if (surface_.DC() == NULL || itemsToMove == 0 || itemsToMove >= itemsInBuffer || direction == 0 ||
        (direction < 0 && itemsToMove > firstItemInBuffer)) {
      return 0;
    }
    size_t stepInItems = itemsToMove;
    {
      LONG moveOffset = static_cast<LONG>(stepInItems * itemHeight);
      LONG howMuchToMove = static_cast<LONG>((itemsInBuffer - stepInItems) * itemHeight);
      // copy to buffer from outer context
      if (BitBlt(surface_.DC(),
                 0,
                 direction < 0 ? moveOffset : 0,
                 bufferCoords.Width(),
                 howMuchToMove,
                 surface_.DC(),
                 0,
                 direction < 0 ? 0 : moveOffset,
                 SRCCOPY)) {
        // adjust indexes
        if (direction > 0) {
          viewportCoords.AddOffset(0, -moveOffset);
          firstItemInBuffer += stepInItems;
        } else {
          viewportCoords.AddOffset(0, moveOffset);
          firstItemInBuffer -= stepInItems;
        }
      } else {
        stepInItems = 0;
      }
    }
    return stepInItems;
  }

 private:  // methods
  WindowsUtils::RectHolder CalculateBufferSize(const WindowsUtils::RectHolder& clientCoords, LONG oneItemHeight) {
    WindowsUtils::RectHolder bufferSize;
    if (oneItemHeight > 0) {
      itemHeight = oneItemHeight;
      // + 3 items in buffer to place viewport where more freely, can't be less than 3
      itemsInBuffer = (size_t)((clientCoords.Height() / oneItemHeight) + 3);
      bufferSize.bottom = static_cast<LONG>(itemsInBuffer * oneItemHeight);
      bufferSize.right = clientCoords.Width();
    }
    return bufferSize;
  }

 private:  // data
  // should be set from control
  size_t firstItemInBuffer;
  size_t itemsInBuffer;
  LONG itemHeight;
  detail::BitmapSurface surface_;
  SIZE capacity{};
  // the buffer itself always 0,0 -> bw,bh
  WindowsUtils::RectHolder bufferCoords;
  // viewport of the buffer x,y -> sw,sh
  // size of the screen client area, but with free
  WindowsUtils::RectHolder viewportCoords;
};
}  // namespace gdi
