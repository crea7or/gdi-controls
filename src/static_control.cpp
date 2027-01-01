#include "static_control.h"
#include <windowsx.h>

namespace gdi {

Label::Label() {
  iconToDraw = NULL;
  // do not erase background - use in memory copy
  eraseBackground = false;
}

Label::~Label() = default;

void Label::DestroyBackground() {
  background_.Reset();
  backgroundSize = {};
}

bool Label::Detach() {
  paintedOpaque_ = false;
  DestroyBackground();
  paintBuffer.DestroyBuffer();
  return Control::Detach();
}

std::wstring Label::GetText() {
  if (windowText.empty()) {
    windowText = Control::GetText();
  }
  return windowText;
}

LRESULT Label::OnNcMouseMove(WPARAM wParam, LPARAM lParam) {
  // Nonclient messages carry screen coordinates.
  POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
  ScreenToClient(windowHandle, &point);
  return OnMouseMove(wParam, MAKELPARAM(point.x, point.y));
}

LRESULT Label::OnNcMouseLeave(WPARAM wParam, LPARAM lParam) {
  return OnMouseLeave(wParam, lParam);
}

void Label::SetText(const std::wstring& text) {
  if (windowText != text)
    Control::SetText(text);
}

DWORD Label::GetControlStyles(const DWORD initialStyle) const {
  // Text is literal, as in buttons and list rows. An ampersand never marks a shortcut.
  return initialStyle | DT_NOPREFIX | GetStaticStyle(GetWindowLong(windowHandle, GWL_STYLE));
}

COLORREF Label::GetControlTextColor() const {
  return InteractionColor(currentState, foregroundColor, disabledForegroundColor);
}

bool Label::Prepaint(PAINTSTRUCTEX& paint) {
  if (!BeginPainting(paint)) {
    return false;
  }
  // Print straight into the caller's device context. The buffer and the saved background belong to the screen.
  const bool printing = IsPrinting();
  if (!GetClientRect(windowHandle, &paint.windowRectangle) || IsRectEmpty(&paint.rcPaint)) {
    EndPainting(paint);
    return false;
  }

  const LONG width = paint.windowRectangle.right;
  const LONG height = paint.windowRectangle.bottom;
  if (!printing && background_.DC() && (backgroundSize.cx != width || backgroundSize.cy != height)) {
    DestroyBackground();
  }

  paint.memoryContext = NULL;
  if (!printing) {
    paintBuffer.BufferCheck(paint.hdc, WindowsUtils::RectHolder(width, height));
    paint.memoryContext = paintBuffer.GetBufferDC();
  }
  if (paint.memoryContext == NULL) {
    paint.memoryContext = paint.hdc;
  }
  paint.savedDC = SaveDC(paint.memoryContext);
  if (paint.savedDC == 0) {
    EndPainting(paint);
    return false;
  }

  const bool opaque = eraseBackground && windowBackgroundBrush;
  if (!printing && !opaque && !background_.DC() && background_.Create(paint.hdc, width, height)) {
    // After an opaque paint, the screen already contains the old caption.
    // Rebuild its clean backing color instead of saving the glyphs as background.
    if (paintedOpaque_ && windowBackgroundBrush
            ? FillRect(background_.DC(), &paint.windowRectangle, windowBackgroundBrush)
            : BitBlt(background_.DC(), 0, 0, width, height, paint.hdc, 0, 0, SRCCOPY))
      backgroundSize = {width, height};
    else
      DestroyBackground();
  }
  if (!printing)
    paintedOpaque_ = opaque;
  const RECT& dirty = paint.rcPaint;
  IntersectClipRect(paint.memoryContext, dirty.left, dirty.top, dirty.right, dirty.bottom);
  HDC source = !printing && background_.DC() != NULL ? background_.DC() : paint.hdc;
  if (!opaque && source != paint.memoryContext &&
      !BitBlt(paint.memoryContext,
              dirty.left,
              dirty.top,
              dirty.right - dirty.left,
              dirty.bottom - dirty.top,
              source,
              dirty.left,
              dirty.top,
              SRCCOPY)) {
    FillRect(
        paint.memoryContext, &dirty, windowBackgroundBrush ? windowBackgroundBrush : GetSysColorBrush(COLOR_WINDOW));
  }
  if (opaque)
    FillRect(paint.memoryContext, &dirty, windowBackgroundBrush);
  SetBkMode(paint.memoryContext, TRANSPARENT);
  return true;
}

LRESULT Label::OnPaint(WPARAM, LPARAM) {
  BufferedPaint psEx(*this);
  if (!psEx.memoryContext) {
    return 0;
  }

  if (iconToDraw != NULL) {
    DrawIconEx(psEx.memoryContext,
               0,
               0,
               iconToDraw,
               psEx.windowRectangle.right - psEx.windowRectangle.left,
               psEx.windowRectangle.bottom - psEx.windowRectangle.top,
               0,
               NULL,
               DI_NORMAL);
  } else {
    SetTextColor(psEx.memoryContext, GetControlTextColor());
    SelectObject(psEx.memoryContext, GetFont());
    DrawText(psEx.memoryContext,
             windowText.c_str(),
             -1,
             &psEx.windowRectangle,
             GetControlStyles(DT_EDITCONTROL | DT_WORDBREAK | DT_TOP));
  }
  return 0;
}

void Label::Postpaint(PAINTSTRUCTEX& paintStruct) {
  RestoreDC(paintStruct.memoryContext, paintStruct.savedDC);
  if (paintStruct.memoryContext != paintStruct.hdc) {
    const RECT& dirty = paintStruct.rcPaint;
    BitBlt(paintStruct.hdc,
           dirty.left,
           dirty.top,
           dirty.right - dirty.left,
           dirty.bottom - dirty.top,
           paintStruct.memoryContext,
           dirty.left,
           dirty.top,
           SRCCOPY);
  }

  EndPainting(paintStruct);
}

LRESULT Label::OnEraseBackground(HDC dc) {
  if (eraseBackground) {
    DestroyBackground();
    return Control::OnEraseBackground(dc);
  } else {
    return (LRESULT)TRUE;
  }
}

void Label::SetBackgroundColor(const COLORREF color) {
  if (IsRescaling())
    return;
  DoEraseBackground(true);
  DestroyBackground();
  Control::SetBackgroundColor(color);
  RedrawControl(true);
}

LRESULT Label::OnUserDpiChanged(WPARAM wParam, LPARAM lParam) {
  DestroyBackground();
  paintBuffer.DestroyBuffer();
  return Control::OnUserDpiChanged(wParam, lParam);
}
}  // namespace gdi
