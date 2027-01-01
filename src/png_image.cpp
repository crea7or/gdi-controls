#include "png_image.h"
#include <objidl.h>
#include <gdiplus.h>
#include "windows_utils.h"

namespace gdi {

Image::Image() {
  imagePtr = NULL;
}

Image::~Image() {
  DestroyImage();
}

bool Image::Detach() {
  DestroyScaledImage();
  return Label::Detach();
}

void Image::DestroyScaledImage() {
  if (scaledContext != NULL) {
    DeleteDC(scaledContext);
    scaledContext = NULL;
  }
  if (scaledBitmap != NULL) {
    DeleteObject(scaledBitmap);
    scaledBitmap = NULL;
  }
  scaledSize = SIZE{};
}

void Image::DestroyImage() {
  DestroyScaledImage();
  if (imagePtr != NULL) {
    delete imagePtr;
    imagePtr = NULL;
  }
}

bool Image::SetImage(const uint8_t* dataPtr, size_t size) {
  Gdiplus::Image* image = WindowsUtils::LoadPngFromMemory(dataPtr, size);
  if (image == NULL) {
    return false;
  }
  DestroyImage();
  imagePtr = image;
  RedrawControl();
  return true;
}

bool Image::SetImage(Gdiplus::Image* newImagePtr) {
  if (newImagePtr == NULL) {
    return false;
  }
  Gdiplus::Image* clone = newImagePtr->Clone();
  if (clone == NULL || clone->GetLastStatus() != Gdiplus::Ok) {
    delete clone;
    return false;
  }
  DestroyImage();
  imagePtr = clone;
  RedrawControl();
  return true;
}

bool Image::CacheScaledImage(HDC context, LONG width, LONG height) {
  if (scaledContext != NULL && scaledSize.cx == width && scaledSize.cy == height) {
    return true;
  }
  DestroyScaledImage();
  if (width <= 0 || width > MAXLONG / 4 || height <= 0) {
    return false;
  }

  BITMAPINFO info = {};
  info.bmiHeader.biSize = sizeof(info.bmiHeader);
  info.bmiHeader.biWidth = width;
  info.bmiHeader.biHeight = -height;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  void* pixels = NULL;
  scaledBitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
  if (scaledBitmap == NULL) {
    return false;
  }

  Gdiplus::Status status;
  {
    Gdiplus::Bitmap bitmap(width, height, width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels));
    Gdiplus::Graphics graphics(&bitmap);
    graphics.Clear(Gdiplus::Color(0, 0, 0, 0));
    graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    status = graphics.DrawImage(imagePtr,
                                Gdiplus::Rect(0, 0, width, height),
                                0,
                                0,
                                imagePtr->GetWidth(),
                                imagePtr->GetHeight(),
                                Gdiplus::UnitPixel);
  }
  if (status == Gdiplus::Ok) {
    scaledContext = CreateCompatibleDC(context);
    if (scaledContext != NULL && SelectObject(scaledContext, scaledBitmap) != NULL) {
      scaledSize.cx = width;
      scaledSize.cy = height;
      return true;
    }
  }
  DestroyScaledImage();
  return false;
}

LRESULT Image::OnPaint(WPARAM, LPARAM) {
  BufferedPaint paint(*this);
  if (!paint.memoryContext) {
    return 0;
  }

  RECT dirty = {};
  if (imagePtr != NULL && IntersectRect(&dirty, &paint.rcPaint, &paint.windowRectangle)) {
    const LONG width = paint.windowRectangle.right;
    const LONG height = paint.windowRectangle.bottom;
    const LONG dirtyWidth = dirty.right - dirty.left;
    const LONG dirtyHeight = dirty.bottom - dirty.top;
    const BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!CacheScaledImage(paint.memoryContext, width, height) || !AlphaBlend(paint.memoryContext,
                                                                             dirty.left,
                                                                             dirty.top,
                                                                             dirtyWidth,
                                                                             dirtyHeight,
                                                                             scaledContext,
                                                                             dirty.left,
                                                                             dirty.top,
                                                                             dirtyWidth,
                                                                             dirtyHeight,
                                                                             blend)) {
      Gdiplus::Graphics graphics(paint.memoryContext);
      graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
      graphics.DrawImage(imagePtr,
                         Gdiplus::Rect(0, 0, width, height),
                         0,
                         0,
                         imagePtr->GetWidth(),
                         imagePtr->GetHeight(),
                         Gdiplus::UnitPixel);
    }
  }
  return 0;
}
}  // namespace gdi
