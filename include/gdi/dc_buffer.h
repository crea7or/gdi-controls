#pragma once

#include <cstdint>

#include <windows.h>
#include <algorithm>
#include "windows_utils.h"
#include "resources.h"

namespace gdi {

class DcBuffer {
 public:
  DcBuffer() = default;

  DcBuffer(const DcBuffer&) = delete;
  DcBuffer& operator=(const DcBuffer&) = delete;

  virtual ~DcBuffer() = default;

  // return true if we've created new buffer
  bool BufferCheck(const HDC& deviceContext, const WindowsUtils::RectHolder& coords) {
    if (surface_.DC() != NULL && bufferCoords.Width() == coords.Width() && bufferCoords.Height() == coords.Height()) {
      return false;
    }

    if (!surface_.Create(deviceContext, coords.Width(), coords.Height())) {
      bufferCoords.Reset();
      return false;
    }
    bufferCoords = WindowsUtils::RectHolder(coords.Width(), coords.Height());
    SetBkMode(surface_.DC(), GetBkMode(deviceContext));
    SetBkColor(surface_.DC(), GetBkColor(deviceContext));
    SetTextColor(surface_.DC(), GetTextColor(deviceContext));
    return true;
  }

  bool CopyFrom(const HDC& deviceContext, const WindowsUtils::RectHolder& coords, LONG offset = 0) {
    const LONG width = bufferCoords.Width();
    if (!surface_.DC() || coords.Width() <= 0 || coords.Width() > width || coords.Height() <= 0 ||
        coords.Height() > bufferCoords.Height()) {
      return false;
    }

    LONG bufferOffset = offset % width;
    if (bufferOffset < 0)
      bufferOffset += width;
    const LONG firstWidth = (std::min)(coords.Width(), width - bufferOffset);
    if (!BitBlt(deviceContext,
                coords.left,
                coords.top,
                firstWidth,
                coords.Height(),
                surface_.DC(),
                bufferOffset,
                0,
                SRCCOPY)) {
      return false;
    }
    return firstWidth == coords.Width() || BitBlt(deviceContext,
                                                  coords.left + firstWidth,
                                                  coords.top,
                                                  coords.Width() - firstWidth,
                                                  coords.Height(),
                                                  surface_.DC(),
                                                  0,
                                                  0,
                                                  SRCCOPY);
  }

  HDC GetBufferDC() const { return surface_.DC(); }

  HBITMAP GetBufferBitmap() const { return surface_.Bitmap(); }

  RECT GetBufferRECT() const { return bufferCoords; }

  HBITMAP GetPreviousBitmap() const { return surface_.Previous(); }

  void DestroyBuffer() {
    surface_.Reset();
    bufferCoords.Reset();
  }

 private:
  detail::BitmapSurface surface_;
  WindowsUtils::RectHolder bufferCoords;
};
}  // namespace gdi
