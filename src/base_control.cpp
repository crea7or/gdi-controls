#include "base_control.h"
#include "controls.h"
#include <atomic>
#include "windows_utils.h"
#include <commctrl.h>
#include <windowsx.h>
#include <ole2.h>  // Missing from windows.h when the host defines WIN32_LEAN_AND_MEAN.
#include <UIAutomation.h>
#include <utility>

#ifndef WM_GESTURE
#define WM_GESTURE 0x0119
#endif

namespace gdi {

Control::Control() {
  foregroundColor = GetSysColor(COLOR_WINDOWTEXT);
  backgroundColor = GetSysColor(COLOR_WINDOW);
  disabledForegroundColor = GetSysColor(COLOR_INACTIVEBORDER);
  hoverColor = GetSysColor(COLOR_HOTLIGHT);
  clickColor = GetSysColor(COLOR_3DFACE);
  // prepare tracking structure for a first use
  ZeroMemory(&mouseEvent, sizeof(mouseEvent));

  LOGFONT fontStruct;
  WindowsUtils::FillLogFont(fontStruct, 10);
  SetFont(&fontStruct);
}

Control::~Control() {
  Detach();
  if (windowBackgroundBrush != NULL) {
    DeleteObject(windowBackgroundBrush);
  }
}

void Control::SetFont(LOGFONT* fontStruct) {
  if (ownedFont_.Replace(fontStruct)) {
    textFont = ownedFont_;
    if (applying_ == Applying::None)
      directFont_ = {*fontStruct, FontDpi()};
    OnFontReplaced(*fontStruct);
    RedrawControl();
  }
}

BOOL Control::SetFontFromHandle(HFONT fontHandle) {
  if (fontHandle != textFont) {
    LOGFONTW spec{};
    const HGDIOBJ source = fontHandle ? fontHandle : GetStockObject(DEFAULT_GUI_FONT);
    const bool known = GetObjectW(source, sizeof(spec), &spec) != 0;
    if (known)
      directFont_ = {spec, FontDpi()};
    // A native control keeps using the borrowed font itself.
    if (defaultFontProcedure == FALSE) {
      ownedFont_.Reset();
      textFont = fontHandle;
      if (known)
        OnFontReplaced(spec);
    }
  }
  return defaultFontProcedure;
}

void Control::MoveControl(LONG x, LONG y) {
  WindowsUtils::RectHolder childRect;
  GetWindowRect(windowHandle, &childRect);
  MapWindowPoints(HWND_DESKTOP, GetParent(windowHandle), (LPPOINT)&childRect, 2);
  childRect.AddOffset(x, y);
  SetWindowPos(windowHandle,
               NULL,
               childRect.left,
               childRect.top,
               childRect.Width(),
               childRect.Height(),
               SWP_NOZORDER | SWP_NOACTIVATE);
}

void Control::ResizeControl(LONG width, LONG height) {
  WindowsUtils::RectHolder childRect;
  GetWindowRect(windowHandle, &childRect);
  MapWindowPoints(HWND_DESKTOP, GetParent(windowHandle), (LPPOINT)&childRect, 2);
  childRect.right = childRect.left + width;
  childRect.bottom = childRect.top + height;
  SetWindowPos(windowHandle,
               NULL,
               childRect.left,
               childRect.top,
               childRect.Width(),
               childRect.Height(),
               SWP_NOZORDER | SWP_NOACTIVATE);
}

LRESULT Control::SubclassProc(
    HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR) noexcept {
  Control* controlPtr = (Control*)uIdSubclass;
  LRESULT result = 0;

  if (controlPtr != NULL) {
    if (message == WM_PAINT || message == WM_PRINTCLIENT || message == WM_WINDOWPOSCHANGED)
      controlPtr->SyncParent();
    switch (message) {
      case WM_GETOBJECT:
        if ((static_cast<LONG>(lParam) == OBJID_CLIENT && !dynamic_cast<Edit*>(controlPtr)) ||
            static_cast<LONG>(lParam) == UiaRootObjectId)
          return controlPtr->AccessibleObject(wParam, lParam);
        return DefSubclassProc(window, message, wParam, lParam);
      case WM_GETDLGCODE: {
        auto code = DefSubclassProc(window, message, wParam, lParam);
        bool link = dynamic_cast<Link*>(controlPtr) != nullptr, list = dynamic_cast<RowView*>(controlPtr) != nullptr;
        if (list || dynamic_cast<RichLink*>(controlPtr))
          code |= DLGC_WANTARROWS;
        if ((link || list) && (wParam == VK_RETURN || wParam == VK_SPACE))
          code |= DLGC_WANTMESSAGE;
        return code;
      }
      case WM_CHAR:
        if ((wParam == VK_SPACE || wParam == VK_RETURN) &&
            (dynamic_cast<Link*>(controlPtr) || dynamic_cast<RowView*>(controlPtr)))
          return 0;
        return DefSubclassProc(window, message, wParam, lParam);
      case WM_KILLFOCUS:
      case WM_SETFOCUS:
        controlPtr->RedrawControl();
        if (message == WM_KILLFOCUS) {
          controlPtr->CancelPress();
          return DefSubclassProc(window, message, wParam, lParam);
        }
        controlPtr->AccessibilityEvent(EVENT_OBJECT_FOCUS, controlPtr->FocusChild());
        return controlPtr->OnSetFocus(wParam, lParam);
      case WM_ENABLE:
        controlPtr->enabled = wParam != 0;
        if (!wParam && !controlPtr->CancelPress())
          return DefSubclassProc(window, message, wParam, lParam);
        if (wParam)
          controlPtr->RefreshHover();
        controlPtr->AccessibilityEvent(EVENT_OBJECT_STATECHANGE);
        controlPtr->RedrawControl();
        if (controlPtr->PaintsItself()) {
          // A STATIC repaints itself here. Keep only its notification.
          if (GetWindowLongPtrW(window, GWL_STYLE) & SS_NOTIFY)
            SendMessageW(controlPtr->SyncParent(),
                         WM_COMMAND,
                         MAKEWPARAM(controlPtr->controlId, wParam ? STN_ENABLE : STN_DISABLE),
                         reinterpret_cast<LPARAM>(window));
          return 0;
        }
        return DefSubclassProc(window, message, wParam, lParam);
      case WM_SETTEXT:
        if (controlPtr->PaintsItself()) {
          // A STATIC draws the new caption immediately. Store it and use our own painter.
          result = DefWindowProcW(window, message, wParam, lParam);
          controlPtr->windowText = controlPtr->Control::GetText();
          controlPtr->OnCaptionChanged();
          controlPtr->RedrawControl();
          return result;
        }
        return controlPtr->ProcessUnhandled(message, wParam, lParam);
      case WM_CAPTURECHANGED:
      case WM_CANCELMODE:
        if (!controlPtr->CancelPress())
          return DefSubclassProc(window, message, wParam, lParam);
        result = controlPtr->ProcessUnhandled(message, wParam, lParam);
        break;
      case WM_DPICHANGED_AFTERPARENT:
        controlPtr->UpdateDpi(WindowsUtils::GetWindowDpi(window));
        return DefSubclassProc(window, message, wParam, lParam);
      case WM_ERASEBKGND:
        result = controlPtr->OnEraseBackground(wParam, lParam);
        break;
      case WM_PAINT:
        result = controlPtr->OnPaint(wParam, lParam);
        break;
      case WM_SIZE:
        // Windows repaints only newly exposed parts, so a smaller control would keep its old picture.
        if (controlPtr->PaintsItself())
          controlPtr->RedrawControl();
        result = controlPtr->ProcessUnhandled(message, wParam, lParam);
        break;
      case WM_SETREDRAW:
        result = controlPtr->ProcessUnhandled(message, wParam, lParam);
        // Windows drops every repaint requested while drawing was off.
        if (wParam)
          RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME);
        break;
      case WM_PRINTCLIENT: {
        // The native STATIC would print its own appearance.
        if (!controlPtr->PaintsItself() || wParam == 0)
          return controlPtr->ProcessUnhandled(message, wParam, lParam);
        // A custom painter may synchronously print this window into another DC.
        const auto outer = std::exchange(controlPtr->printContext_, reinterpret_cast<HDC>(wParam));
        const int saved = std::exchange(controlPtr->printState_, 0);
        controlPtr->OnPaint(wParam, lParam);
        controlPtr->printState_ = saved;
        controlPtr->printContext_ = outer;
        break;
      }
      case WM_SETFONT:
        if (controlPtr->SetFontFromHandle((HFONT)wParam) == FALSE) {
          if (LOWORD(lParam) > 0) {
            controlPtr->RedrawControl();
          }
        } else {
          result = controlPtr->ProcessUnhandled(message, wParam, lParam);
        }
        break;
      case WM_GETFONT:
        // The native STATIC never hears about the font that a painted control uses.
        if (controlPtr->PaintsItself())
          return reinterpret_cast<LRESULT>(controlPtr->Control::GetFont());
        return controlPtr->ProcessUnhandled(message, wParam, lParam);
      case WM_MOUSEHOVER:
        result = controlPtr->OnMouseHover(wParam, lParam);
        break;
      case WM_NCMOUSEMOVE:
        result = controlPtr->OnNcMouseMove(wParam, lParam);
        break;
      case WM_MOUSEMOVE:
        result = controlPtr->OnMouseMove(wParam, lParam);
        break;
      case WM_NCMOUSELEAVE:
        result = controlPtr->OnNcMouseLeave(wParam, lParam);
        break;
      case WM_GESTURE:
        result = controlPtr->OnGesture(wParam, lParam);
        break;
      case WM_MOUSELEAVE:
        result = controlPtr->OnMouseLeave(wParam, lParam);
        break;
      case WM_LBUTTONDOWN:
        result = controlPtr->OnLeftButtonDown(wParam, lParam);
        break;
      case WM_LBUTTONDBLCLK:
        result = controlPtr->OnLeftButtonDoubleDown(wParam, lParam);
        break;
      case WM_LBUTTONUP:
        result = controlPtr->OnLeftButtonUp(wParam, lParam);
        break;
      case WM_RBUTTONDOWN:
        result = controlPtr->OnRightButtonDown(wParam, lParam);
        break;
      case WM_RBUTTONDBLCLK:
        result = controlPtr->OnRightButtonDoubleDown(wParam, lParam);
        break;
      case WM_RBUTTONUP:
        result = controlPtr->OnRightButtonUp(wParam, lParam);
        break;
      case WM_SETCURSOR:
        result = controlPtr->OnSetCursor(wParam, lParam);
        break;
      case WM_MOUSEWHEEL:
        result = controlPtr->OnMouseWheel(wParam, lParam);
        break;
      case WM_NCDESTROY:
        // remove your window subclass before the window being subclassed is destroyed
        controlPtr->Detach();
        result = DefSubclassProc(window, message, wParam, lParam);
        break;
      case WM_NOTIFY:
        result = controlPtr->OnNotify(wParam, lParam);
        break;
      case WM_KEYDOWN:
        result = controlPtr->OnKeyDown(wParam, lParam);
        break;
      case WM_KEYUP:
        result = controlPtr->OnKeyUp(wParam, lParam);
        break;
      case WM_VSCROLL:
        result = controlPtr->OnVScroll(wParam, lParam);
        break;
      case WM_HSCROLL:
        result = controlPtr->OnHScroll(wParam, lParam);
        break;

      case USER_DPI_CHANGED:
        controlPtr->UpdateDpi(static_cast<UINT>(lParam));
        break;

      case ITEM_INVOKED:
        if (wParam && wParam == controlPtr->attachmentId_)
          controlPtr->OnItemInvoked(static_cast<UINT_PTR>(lParam));
        break;

      default:
        result = controlPtr->ProcessUnhandled(message, wParam, lParam);
    }
  } else {
    result = DefWindowProc(window, message, wParam, lParam);
  }
  return result;
}

HDC Control::BeginPainting(PAINTSTRUCT& paint) {
  if (!printContext_)
    return BeginPaint(windowHandle, &paint);
  paint = {};
  paint.hdc = printContext_;
  GetClientRect(windowHandle, &paint.rcPaint);
  printState_ = SaveDC(printContext_);
  return printContext_;
}
void Control::EndPainting(PAINTSTRUCT& paint) {
  if (!printContext_)
    EndPaint(windowHandle, &paint);
  else if (printState_)
    RestoreDC(printContext_, std::exchange(printState_, 0));
}

#pragma region default handlers

LRESULT Control::ProcessUnhandled(UINT message, WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, message, wParam, lParam);
}

LRESULT Control::OnPaint(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_PAINT, wParam, lParam);
}

LRESULT Control::OnMouseHover(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_MOUSEHOVER, wParam, lParam);
}

LRESULT Control::OnNcMouseMove(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_NCMOUSEMOVE, wParam, lParam);
}

LRESULT Control::OnNcMouseLeave(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_NCMOUSELEAVE, wParam, lParam);
}

LRESULT Control::OnGesture(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_GESTURE, wParam, lParam);
}

LRESULT Control::OnSetCursor(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_SETCURSOR, wParam, lParam);
}

LRESULT Control::OnMouseWheel(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_MOUSEWHEEL, wParam, lParam);
}

LRESULT Control::OnLeftButtonDown(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_LBUTTONDOWN, wParam, lParam);
}

LRESULT Control::OnLeftButtonDoubleDown(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_LBUTTONDBLCLK, wParam, lParam);
}

LRESULT Control::OnLeftButtonUp(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_LBUTTONUP, wParam, lParam);
}

LRESULT Control::OnRightButtonDown(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_RBUTTONDOWN, wParam, lParam);
}

LRESULT Control::OnRightButtonDoubleDown(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_RBUTTONDBLCLK, wParam, lParam);
}

LRESULT Control::OnRightButtonUp(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_RBUTTONUP, wParam, lParam);
}

LRESULT Control::OnNotify(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_NOTIFY, wParam, lParam);
}

LRESULT Control::OnVScroll(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_VSCROLL, wParam, lParam);
}

LRESULT Control::OnHScroll(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_HSCROLL, wParam, lParam);
}

LRESULT Control::OnSetFocus(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_SETFOCUS, wParam, lParam);
}

LRESULT Control::OnUserDpiChanged(WPARAM wParam, LPARAM lParam) {
  (void)wParam;
  (void)lParam;
  return 0;
}

LRESULT Control::OnMouseMove(WPARAM wParam, LPARAM lParam) {
  pointer_ = lParam;
  if (NULL == mouseEvent.hwndTrack) {
    memset(&mouseEvent, 0, sizeof(mouseEvent));
    mouseEvent.cbSize = sizeof(TRACKMOUSEEVENT);
    mouseEvent.dwFlags = TME_LEAVE;
    mouseEvent.hwndTrack = windowHandle;
    if (!TrackMouseEvent(&mouseEvent))
      mouseEvent.hwndTrack = NULL;
    OnMouseEnter(wParam, lParam);
    if (reportOnHover) {
      PostMessage(SyncParent(), MOUSE_OVER_CONTROL, controlId, TRUE);
    }
  }
  if (enabled)
    UpdateHover(lParam);
  return 0;
}

LRESULT Control::OnMouseLeave(WPARAM wParam, LPARAM lParam) {
  mouseEvent.hwndTrack = NULL;
  OnMouseExit(wParam, lParam);
  if (reportOnHover) {
    PostMessage(SyncParent(), MOUSE_OVER_CONTROL, controlId, FALSE);
  }
  return 0;
}

LRESULT Control::OnKeyDown(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_KEYDOWN, wParam, lParam);
}

LRESULT Control::OnKeyUp(WPARAM wParam, LPARAM lParam) {
  return DefSubclassProc(windowHandle, WM_KEYUP, wParam, lParam);
}

#pragma endregion

std::wstring Control::GetText() {
  std::wstring text;
  int textSize = GetWindowTextLength(windowHandle);
  if (textSize > 0) {
    ++textSize;  // because \0 is not included
    text.assign(textSize, (wchar_t)0);
    textSize = GetWindowText(windowHandle, text.data(), textSize);
    text.resize(textSize);
  }
  if (textSize == 0) {
    text.clear();
  }
  return text;
}

void Control::SetText(const std::wstring& text) {
  windowText = text;
  // Last, because the application hears about new text and may destroy the control.
  // A painted control repaints and announces itself when the text arrives.
  if (windowHandle)
    SetWindowText(windowHandle, text.c_str());
}

bool Control::Attach(const HWND ownerWindow, const UINT windowId) {
  return Attach(GetDlgItem(ownerWindow, windowId));
}

bool Control::Attach(const HWND window) {
  if (!IsWindow(window)) {
    return false;
  }
  if (windowHandle == window) {
    return true;
  }
  Detach();
  if (!SetWindowSubclass(window, Control::SubclassProc, (UINT_PTR)this, 0)) {
    return false;
  }
  windowHandle = window;
  parentWindowHandle = GetParent(window);
  controlId = GetDlgCtrlID(window);
  enabled = IsWindowEnabled(window) != FALSE;
  windowText = Control::GetText();
  dpi_ = windowDpi_ = WindowsUtils::GetWindowDpi(window);
  InitControl();
  static std::atomic<UINT_PTR> nextAttachment{0};
  attachmentId_ = ++nextAttachment;
  SetStyle(style_);
  if (!accessibleName_.empty())
    AnnotateEdit(false);
  return TRUE;
}

bool Control::Detach() {
  if (windowHandle != NULL) {
    attachmentId_ = 0;
    const HWND window = windowHandle;
    // Cancellation must not restore a highlight on the old window.
    mouseEvent.hwndTrack = NULL;
    if (!CancelPress())
      return TRUE;
    DisconnectAccessibility();
    RemoveWindowSubclass(windowHandle, SubclassProc, (UINT_PTR)this);
    windowHandle = NULL;
    parentWindowHandle = NULL;
    controlId = 0;
    currentState = STATE::NORMAL;
    // A native edit may still be selecting. Last, because the application hears about it.
    if (GetCapture() == window)
      ReleaseCapture();
  }
  return TRUE;
}

LRESULT Control::OnEraseBackground(WPARAM wParam, LPARAM) {
  return OnEraseBackground((HDC)wParam);
}

LRESULT Control::OnEraseBackground(HDC deviceContext) {
  RECT mainWindow = {};
  if (deviceContext != NULL && windowBackgroundBrush != NULL && GetClientRect(windowHandle, &mainWindow)) {
    return FillRect(deviceContext, &mainWindow, windowBackgroundBrush) != 0;
  }
  return DefSubclassProc(windowHandle, WM_ERASEBKGND, reinterpret_cast<WPARAM>(deviceContext), 0);
}

void Control::Show(bool action) {
  if (action) {
    ShowWindow(windowHandle, SW_SHOWNORMAL);
  } else {
    ShowWindow(windowHandle, SW_HIDE);
  }
}

// static
DWORD Control::GetStaticStyle(DWORD controlStyle) {
  DWORD style = 0;
  const DWORD type = controlStyle & SS_TYPEMASK;
  if (type == SS_CENTER) {
    style |= DT_CENTER;
  } else {
    style |= type == SS_RIGHT ? DT_RIGHT : DT_LEFT;
  }
  if (controlStyle & SS_CENTERIMAGE) {
    style |= (DT_VCENTER | DT_SINGLELINE);
  }
  return style;
}

#pragma region colors setters& getters

void Control::SetForegroundColor(const COLORREF color) {
  if (IsRescaling())
    return;
  foregroundColor = color;
  RedrawControl();
}

COLORREF Control::GetForegroundColor() const {
  return foregroundColor;
}

void Control::SetBackgroundColor(const COLORREF color) {
  if (IsRescaling())
    return;
  backgroundColor = color;
  if (windowBackgroundBrush != NULL) {
    DeleteObject(windowBackgroundBrush);
  }
  windowBackgroundBrush = CreateSolidBrush(color);
  RedrawControl(true);
}

COLORREF Control::GetBackgroundColor() const {
  return backgroundColor;
}

void Control::SetDisabledForegroundColor(const COLORREF color) {
  if (IsRescaling())
    return;
  disabledForegroundColor = color;
  RedrawControl();
}

COLORREF Control::GetDisabledForegroundColor() const {
  return disabledForegroundColor;
}

void Control::SetHoverColor(COLORREF color) {
  if (IsRescaling())
    return;
  hoverColor = color;
  RedrawControl();
}

COLORREF Control::GetHoverColor() const {
  return hoverColor;
}

void Control::SetPressedColor(COLORREF color) {
  if (IsRescaling())
    return;
  clickColor = color;
  RedrawControl();
}

COLORREF Control::GetPressedColor() const {
  return clickColor;
}

#pragma endregion

HWND Control::GetWindow() const {
  return windowHandle;
}

void Control::RedrawControl(bool erase) {
  if (windowHandle != NULL) {
    RedrawWindow(windowHandle, NULL, NULL, RDW_INVALIDATE | (erase ? RDW_ERASE : 0));
  }
}

void Control::SetRedraw(bool redraw) {
  if (windowHandle != NULL) {
    SendMessage(windowHandle, WM_SETREDRAW, WPARAM(redraw ? TRUE : FALSE), 0);
  }
}

bool Control::IsAttached() const {
  return windowHandle != NULL ? true : false;
}

bool Control::IsAttachedTo(HWND window, const Control* control) {
  return GetWindowSubclass(window, SubclassProc, reinterpret_cast<UINT_PTR>(control), nullptr) != FALSE;
}
bool Control::BeginPress(WPARAM wParam, LPARAM lParam) {
  const HWND window = windowHandle;
  if (!window || !enabled)
    return false;
  if (pressed_ && !CancelPress())
    return false;
  OnMouseMove(wParam, lParam);
  if (!IsAttachedTo(window, this) || !enabled)
    return false;
  // CancelPress clears this when a handler moves the focus on or disables the control.
  pressing_ = true;
  SetFocus(window);
  if (!IsAttachedTo(window, this) || !pressing_ || !enabled)
    return false;
  // Capture guarantees that this control sees the release, wherever it happens.
  SetCapture(window);
  if (!IsAttachedTo(window, this))
    return false;
  pressed_ = std::exchange(pressing_, false) && enabled && GetCapture() == window;
  if (pressed_)
    return true;
  if (GetCapture() == window)
    ReleaseCapture();  // The handler can destroy this control.
  return false;
}
bool Control::EndPress(LPARAM point) {
  if (!std::exchange(pressed_, false))
    return false;
  // WM_CAPTURECHANGED can refresh the highlight before ReleaseCapture returns.
  pointer_ = point;
  const HWND window = windowHandle;
  if (GetCapture() == window)
    ReleaseCapture();
  if (!IsAttachedTo(window, this) || !enabled)
    return false;
  RefreshHover();
  return true;
}
bool Control::CancelPress() {
  const HWND window = windowHandle;
  const bool captured = std::exchange(pressed_, false) && GetCapture() == window;
  pressing_ = false;
  OnPressCancelled();
  RefreshHover();
  if (!captured)
    return true;
  ReleaseCapture();
  return IsAttachedTo(window, this);
}
void Control::RefreshHover() {
  if (enabled && mouseEvent.hwndTrack)
    UpdateHover(pointer_);
  else
    ClearHover();
}
bool Control::IsInsideClient(LPARAM point) const {
  RECT client{};
  return GetClientRect(windowHandle, &client) && PtInRect(&client, {GET_X_LPARAM(point), GET_Y_LPARAM(point)});
}

void Control::NotifyItem(size_t index, UINT action) {
  ItemEvent event{{windowHandle, controlId, ItemEvent::Activated}, index, action};
  SendMessageW(SyncParent(), WM_NOTIFY, controlId, reinterpret_cast<LPARAM>(&event));
}
void Control::PostCommand(UINT code) {
  // Without a parent the message would go to the thread instead.
  if (const HWND parent = SyncParent())
    PostMessageW(parent, WM_COMMAND, MAKEWPARAM(controlId, code), reinterpret_cast<LPARAM>(windowHandle));
}
bool Control::PostInvoked(UINT_PTR item) {
  return attachmentId_ && PostMessageW(windowHandle, ITEM_INVOKED, attachmentId_, static_cast<LPARAM>(item));
}
HWND Control::SyncParent() {
  const HWND parent = windowHandle ? GetParent(windowHandle) : nullptr;
  if (parent != parentWindowHandle)
    OnParentChanged(std::exchange(parentWindowHandle, parent));
  return parent;
}
void Control::SetEnabled(bool newState) {
  enabled = newState;
  if (windowHandle)
    EnableWindow(windowHandle, newState);
}

bool Control::IsEnabled() {
  return enabled;
}

HFONT Control::GetFont() {
  return textFont != NULL ? textFont : static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
}

void Control::SetReportOnHover(bool report) {
  reportOnHover = report;
}

void Control::SetState(STATE newState) {
  currentState = newState;
}
}  // namespace gdi
