#include "gdi_utils.h"

#include <algorithm>
#include <new>
#include <vector>

namespace gdi::GdiUtils {
void BlurBitmap(HDC context, HBITMAP bitmap, HBITMAP previousBitmap, LONG width, LONG height, DWORD passes) {
  if (!bitmap || !previousBitmap || width <= 0 || height <= 0 || passes == 0) {
    return;
  }

  std::vector<DWORD> source, destination;
  if (size_t(height) > source.max_size() / width) {
    return;
  }
  try {
    source.resize(size_t(width) * height);
    destination.resize(source.size());
  } catch (const std::bad_alloc&) {
    return;
  }

  BITMAPINFO info = {};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = width;
  info.bmiHeader.biHeight = -height;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;

  // GetDIBits and SetDIBits require the target bitmap to be deselected.
  if (!SelectObject(context, previousBitmap)) {
    return;
  }
  if (GetDIBits(context, bitmap, 0, height, source.data(), &info, DIB_RGB_COLORS) == height) {
    for (DWORD pass = 0; pass < passes; ++pass) {
      for (LONG y = 0; y < height; ++y) {
        for (LONG x = 0; x < width; ++x) {
          const size_t index = size_t(y) * width + x;
          DWORD neighbors[5] = {source[index]};
          unsigned count = 1;
          if (x > 0)
            neighbors[count++] = source[index - 1];
          if (x + 1 < width)
            neighbors[count++] = source[index + 1];
          if (y > 0)
            neighbors[count++] = source[index - width];
          if (y + 1 < height)
            neighbors[count++] = source[index + width];

          unsigned blue = 0, green = 0, red = 0;
          for (unsigned i = 0; i < count; ++i) {
            blue += GetRValue(neighbors[i]);
            green += GetGValue(neighbors[i]);
            red += GetBValue(neighbors[i]);
          }
          destination[index] = RGB(blue / count, green / count, red / count);
        }
      }
      source.swap(destination);
    }
    SetDIBits(context, bitmap, 0, height, source.data(), &info, DIB_RGB_COLORS);
  }
  SelectObject(context, bitmap);
}
}  // namespace gdi::GdiUtils
