#pragma once

#include <cstdint>

#include "static_control.h"


namespace gdi {

class Image : public Label {
 public:
  Image();
  ~Image();
  bool Detach() override;

  virtual LRESULT OnPaint(WPARAM wParam, LPARAM lParam) override;

  bool SetImage(const uint8_t* dataPtr, size_t size);
  bool SetImage(Gdiplus::Image* newImagePtr);
  void DestroyImage();

 private:
  bool CacheScaledImage(HDC context, LONG width, LONG height);
  void DestroyScaledImage();

  Gdiplus::Image* imagePtr;
  HDC scaledContext{NULL};
  HBITMAP scaledBitmap{NULL};
  SIZE scaledSize{};
};
}  // namespace gdi
