#pragma once

#include <cstdint>

#include <windows.h>

namespace gdi {

class ColorBrush {
 public:
  ColorBrush() = default;
  ColorBrush(COLORREF brushColor) : color(brushColor) { brush = CreateSolidBrush(color); }

  ColorBrush(const ColorBrush&) = delete;
  ColorBrush& operator=(const ColorBrush&) = delete;

  virtual ~ColorBrush() { Destroy(); }

  void Create(COLORREF brushColor) {
    HBRUSH newBrush = CreateSolidBrush(brushColor);
    if (newBrush != NULL) {
      Destroy();
      brush = newBrush;
      color = brushColor;
    }
  }

  HBRUSH GetBrush() const { return brush; }

  COLORREF GetColor() const { return color; }

  operator HBRUSH() const { return brush; }

  operator COLORREF() const { return color; }

 protected:
  void Destroy() {
    if (brush != NULL) {
      DeleteObject(brush);
      brush = NULL;
    }
  }

  COLORREF color{NULL};
  HBRUSH brush{NULL};
};
}  // namespace gdi
