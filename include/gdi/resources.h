#pragma once
#include <windows.h>

namespace gdi::detail {
class BitmapSurface {
 public:
  BitmapSurface() = default;
  BitmapSurface(const BitmapSurface&) = delete;
  BitmapSurface& operator=(const BitmapSurface&) = delete;
  ~BitmapSurface() { Reset(); }

  bool Create(HDC source, LONG width, LONG height) {
    Reset();
    if (!source || width <= 0 || height <= 0)
      return false;
    dc_ = CreateCompatibleDC(source);
    if (dc_)
      bitmap_ = CreateCompatibleBitmap(source, width, height);
    if (bitmap_)
      previous_ = static_cast<HBITMAP>(SelectObject(dc_, bitmap_));
    if (!previous_) {
      Reset();
      return false;
    }
    return true;
  }
  void Reset() {
    if (previous_)
      SelectObject(dc_, previous_);
    if (dc_)
      DeleteDC(dc_);
    if (bitmap_)
      DeleteObject(bitmap_);
    dc_ = nullptr;
    bitmap_ = previous_ = nullptr;
  }
  HDC DC() const { return dc_; }
  HBITMAP Bitmap() const { return bitmap_; }
  HBITMAP Previous() const { return previous_; }

 private:
  HDC dc_{};
  HBITMAP bitmap_{}, previous_{};
};

class OwnedFont {
 public:
  OwnedFont() = default;
  OwnedFont(const OwnedFont&) = delete;
  OwnedFont& operator=(const OwnedFont&) = delete;
  ~OwnedFont() { Reset(); }
  operator HFONT() const { return font_; }
  bool Replace(const LOGFONTW* spec) {
    HFONT next = spec ? CreateFontIndirectW(spec) : nullptr;
    if (!next)
      return false;
    Reset();
    font_ = next;
    return true;
  }
  void Reset() {
    if (font_)
      DeleteObject(font_);
    font_ = nullptr;
  }

 private:
  HFONT font_{};
};
}  // namespace gdi::detail
