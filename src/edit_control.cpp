#include "edit_control.h"
#include <commctrl.h>
namespace gdi {
namespace {
void RecalculateClient(HWND h) {
  SetWindowPos(h,
               nullptr,
               0,
               0,
               0,
               0,
               SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}
}  // namespace

void Edit::InitControl() {
  original_ = reinterpret_cast<HFONT>(SendMessageW(windowHandle, WM_GETFONT, 0, 0));
  originalMargins_ = SendMessageW(windowHandle, EM_GETMARGINS, 0, 0);
  originalHint_.clear();
  for (size_t size = 128;; size *= 2) {
    originalHint_.resize(size);
    SendMessageW(windowHandle, EM_GETCUEBANNER, reinterpret_cast<WPARAM>(originalHint_.data()), size);
    originalHint_.resize(wcslen(originalHint_.c_str()));
    if (originalHint_.size() < size - 1)
      break;
  }
}

LRESULT Edit::OnMouseMove(WPARAM w, LPARAM l) {
  Control::OnMouseMove(w, l);
  // Native EDIT extends the selection during a drag.
  return DefSubclassProc(windowHandle, WM_MOUSEMOVE, w, l);
}

void Edit::SetBackgroundColor(COLORREF color) {
  Control::SetBackgroundColor(color);
  // The centered edit paints its vertical padding in WM_NCPAINT.
  if (windowHandle && (top_ || bottom_))
    RedrawWindow(windowHandle, nullptr, nullptr, RDW_INVALIDATE | RDW_FRAME);
}

void Edit::PaintPadding(HDC dc) {
  RECT outer{}, client{};
  GetWindowRect(windowHandle, &outer);
  GetClientRect(windowHandle, &client);
  MapWindowPoints(windowHandle, nullptr, reinterpret_cast<POINT*>(&client), 2);
  OffsetRect(&client, -outer.left, -outer.top);
  RECT above{client.left, client.top - top_, client.right, client.top};
  RECT below{client.left, client.bottom, client.right, client.bottom + bottom_};
  FillRect(dc, &above, windowBackgroundBrush);
  FillRect(dc, &below, windowBackgroundBrush);
}

LRESULT Edit::ProcessUnhandled(UINT msg, WPARAM w, LPARAM l) {
  if (msg != WM_SETFONT && msg != WM_NCCALCSIZE && msg != WM_NCPAINT && msg != WM_PRINT && msg != WM_NCHITTEST)
    return Control::ProcessUnhandled(msg, w, l);
  HWND h = windowHandle;
  auto result = Control::ProcessUnhandled(msg, w, l);
  if (!h || windowHandle != h || (GetWindowLongPtrW(h, GWL_STYLE) & ES_MULTILINE))
    return result;
  if (msg == WM_SETFONT && ownsFont_) {
    RecalculateClient(h);
  } else if (msg == WM_NCCALCSIZE) {
    // A single-line EDIT ignores EM_SETRECT. Center its native client so
    // the caret, selection, cue banner and text use the same coordinates.
    RECT& r = w ? reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0] : *reinterpret_cast<RECT*>(l);
    top_ = bottom_ = 0;
    HDC dc = GetDC(h);
    if (dc) {
      auto old = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0)));
      TEXTMETRICW metrics{};
      if (GetTextMetricsW(dc, &metrics)) {
        LONG extra = (std::max)(0L, r.bottom - r.top - metrics.tmHeight);
        top_ = extra / 2;
        bottom_ = extra - top_;
        r.top += top_;
        r.bottom -= bottom_;
      }
      if (old)
        SelectObject(dc, old);
      ReleaseDC(h, dc);
    }
  } else if (top_ || bottom_) {
    if (msg == WM_NCPAINT) {
      if (auto dc = GetWindowDC(h)) {
        PaintPadding(dc);
        ReleaseDC(h, dc);
      }
    } else if (msg == WM_PRINT && (l & PRF_NONCLIENT)) {
      PaintPadding(reinterpret_cast<HDC>(w));
    } else if (msg == WM_NCHITTEST && (result == HTNOWHERE || result == HTBORDER)) {
      return HTCLIENT;
    }
  }
  return result;
}

LRESULT CALLBACK Edit::Parent(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) noexcept {
  auto self = reinterpret_cast<Edit*>(id);
  if ((m == WM_CTLCOLOREDIT || m == WM_CTLCOLORSTATIC) && reinterpret_cast<HWND>(l) == self->GetWindow()) {
    auto dc = reinterpret_cast<HDC>(w);
    SetBkColor(dc, self->backgroundColor);
    SetTextColor(dc, self->enabled ? self->foregroundColor : self->disabledForegroundColor);
    return reinterpret_cast<LRESULT>(self->windowBackgroundBrush);
  }
  if (m == WM_COMMAND && HIWORD(w) == EN_CHANGE && reinterpret_cast<HWND>(l) == self->GetWindow())
    self->AccessibilityEvent(EVENT_OBJECT_VALUECHANGE);
  if (m == WM_NCDESTROY) {
    RemoveWindowSubclass(h, Parent, id);
    self->hooked_ = false;
  }
  return DefSubclassProc(h, m, w, l);
}
void Edit::HookParent() {
  hooked_ = SetWindowSubclass(parentWindowHandle, Parent, reinterpret_cast<UINT_PTR>(this), 0) != FALSE;
}
void Edit::OnParentChanged(HWND previous) {
  if (hooked_)
    RemoveWindowSubclass(previous, Parent, reinterpret_cast<UINT_PTR>(this));
  HookParent();
}
void Edit::ApplyStyle(const Style& s, const LOGFONTW&) {
  if (!IsRescaling())
    SetBackgroundColor(s.field);
  if (!windowHandle)
    return;
  if (!hooked_)
    HookParent();
  if (!ownsFont_) {
    // Later styles reach the native edit through SetFont.
    ownsFont_ = true;
    UpdateNativeFont();
  }
  SetHintText(hint_);
}
void Edit::SetFont(LOGFONT* fontStruct) {
  const HFONT previous = textFont;
  Control::SetFont(fontStruct);
  // The native edit draws with this font, so it must not keep a handle that was just deleted.
  if (ownsFont_ && textFont != previous)
    UpdateNativeFont();
}
void Edit::UpdateNativeFont() {
  SendMessageW(windowHandle, WM_SETFONT, reinterpret_cast<WPARAM>(textFont), TRUE);
  // A native edit may choose new margins for a new font.
  const int padding = Px(GetStyle().padding);
  SendMessageW(windowHandle, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(padding, padding));
}
bool Edit::Detach() {
  if (hooked_)
    RemoveWindowSubclass(parentWindowHandle, Parent, reinterpret_cast<UINT_PTR>(this));
  HWND h = windowHandle;
  hooked_ = ownsFont_ = false;
  if (h) {
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(original_), FALSE);
    SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, originalMargins_);
    SendMessageW(h, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(originalHint_.c_str()));
  }
  original_ = nullptr;
  originalHint_.clear();
  const bool padded = top_ || bottom_;
  top_ = bottom_ = 0;
  // Releasing a selection drag runs application code, so use nothing but the window afterwards.
  const bool detached = Control::Detach();
  if (h && padded)
    RecalculateClient(h);
  return detached;
}
void Edit::SetHintText(const std::wstring& text) {
  hint_ = text;
  if (windowHandle)
    SendMessageW(windowHandle, EM_SETCUEBANNER, 0, reinterpret_cast<LPARAM>(hint_.c_str()));
}
}  // namespace gdi
