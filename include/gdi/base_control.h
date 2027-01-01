#pragma once

#include <cstdint>

#include <windows.h>
#include <string>

#include "windows_utils.h"
#include "resources.h"
#include "style.h"

namespace gdi {

// messages
enum {
  USER_DPI_CHANGED = WM_APP + 0x540,
  MOUSE_OVER_CONTROL,
  ITEM_INVOKED,

  // last control message
  USER_LAST_MESSAGE,
};

// Sent synchronously through WM_NOTIFY. Copy values before returning.
struct ItemEvent {
  static constexpr UINT Activated = 0U - 854U;
  NMHDR header;
  size_t index;
  UINT action;
};

class Accessible;
class Control {
  friend class Accessible;
  class Automation* automation_ = nullptr;
  Accessible* provider_ = nullptr;
  std::wstring accessibleName_;
  UINT dpi_ = 96;
  LRESULT AccessibleObject(WPARAM, LPARAM);
  void DisconnectAccessibility();
  void AnnotateEdit(bool clear);

 public:
  Control();
  // Apply a snapshot now, then regenerate DPI-dependent resources on attachment.
  void SetStyle(const Style& style);
  const Style& GetStyle() const { return style_; }
  int Px(int units) const;
  UINT GetDpi() const { return dpi_; }
  void SetLogicalBounds(int x, int y, int width, int height);
  void SetAccessibleName(std::wstring name);
  const std::wstring& GetAccessibleName() const { return accessibleName_; }
  // Rebuild from logical values. Hosts normally receive WM_DPICHANGED_AFTERPARENT.
  // Colors and fonts set directly on an attached control survive. Those fonts are rescaled.
  void UpdateDpi(UINT dpi);
  void SetBounds(int x, int y, int width, int height);
  virtual ~Control();
  Control(const Control&) = delete;
  Control& operator=(const Control&) = delete;

  enum STATE : uint8_t {
    NORMAL = 0,
    HOVER = 1,
    CLICK = 2,
  };

  virtual bool Attach(const HWND ownerWindow, const UINT windowId);
  virtual bool Attach(const HWND window);
  virtual bool Detach();
  bool IsAttached() const;

  // init after attach
  virtual void InitControl() {};

  // Windows calls this, and no exception may cross into Windows. An override that throws ends the program.
  static LRESULT CALLBACK SubclassProc(
      HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR uIdSubclass, DWORD_PTR dwRefData) noexcept;

  virtual LRESULT OnEraseBackground(HDC deviceContext);
  virtual LRESULT OnEraseBackground(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnPaint(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnMouseHover(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnMouseMove(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnMouseLeave(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnMouseWheel(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnNcMouseMove(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnNcMouseLeave(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnGesture(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnSetCursor(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnLeftButtonDown(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnLeftButtonDoubleDown(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnLeftButtonUp(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnRightButtonDown(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnRightButtonDoubleDown(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnRightButtonUp(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnNotify(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnUserDpiChanged(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnKeyDown(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnKeyUp(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnVScroll(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnHScroll(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnSetFocus(WPARAM wParam, LPARAM lParam);

  virtual void OnMouseEnter(WPARAM, LPARAM){};
  virtual void OnMouseExit(WPARAM, LPARAM) { ClearHover(); }

  // process not handled messages
  virtual LRESULT ProcessUnhandled(UINT message, WPARAM wParam, LPARAM lParam);

  void MoveControl(LONG x, LONG y);
  void ResizeControl(LONG width, LONG height);

  void Show(bool action);

  void SetForegroundColor(const COLORREF color);
  COLORREF GetForegroundColor() const;
  virtual void SetBackgroundColor(const COLORREF color);

  COLORREF GetBackgroundColor() const;
  void SetDisabledForegroundColor(const COLORREF color);
  COLORREF GetDisabledForegroundColor() const;

  void SetHoverColor(COLORREF color);
  COLORREF GetHoverColor() const;

  void SetPressedColor(COLORREF color);
  COLORREF GetPressedColor() const;

  HWND GetWindow() const;

  // to be able to override font relative to the internal state
  virtual HFONT GetFont();
  virtual void SetFont(LOGFONT* fontStruct);
  virtual std::wstring GetText();
  virtual void SetText(const std::wstring& text);

  void RedrawControl(bool erase = false);
  void SetRedraw(bool redraw);
  void SetEnabled(bool enabled);
  bool IsEnabled();
  void SetReportOnHover(bool report);

  static DWORD GetStaticStyle(DWORD controlStyle);

 protected:
  // A font set directly, with the scale it was made for. Scaling the original avoids rounding drift.
  struct DirectFont {
    LOGFONTW spec{};
    UINT dpi = 0;  // Zero when no font was set.
    LOGFONTW At(UINT newDpi) const;
  };

  // Runs for SetStyle, for attachment and for a new scale. Receives the font in use.
  virtual void ApplyStyle(const Style&, const LOGFONTW&) {}
  // True in ApplyStyle and OnFontReplaced when only the scale changed. Keep colors then, because the
  // application may have set them directly. The base color setters already do nothing.
  bool IsRescaling() const { return applying_ == Applying::Scale; }
  // True when SetFont or WM_SETFONT replaced the font of the style.
  bool HasDirectFont() const { return directFont_.dpi != 0; }
  // The scale that a font set now is meant for.
  UINT FontDpi() const;
  // Return true when OnPaint draws the whole control. Text and enabled-state changes
  // then bypass the native window procedure, which would otherwise paint over it.
  virtual bool PaintsItself() const { return false; }

  // Presses and the pointer. Focus and capture changes run application code, which may detach or destroy
  // the control, so these three report whether the caller may go on. Nothing else has to deal with that.

  // Take focus and mouse capture. False when a handler of these changes withdrew the press.
  bool BeginPress(WPARAM wParam, LPARAM lParam);
  // Release capture. False when no press started here, or when the control is disabled or gone.
  bool EndPress(LPARAM point);
  // Abandon a pending key or mouse press: focus or capture was lost, or the control was disabled.
  // False when the control is gone.
  bool CancelPress();
  // Forget what was pressed. Runs before the capture is released, so it must not call application code.
  virtual void OnPressCancelled() { SetState(STATE::NORMAL); }
  // Highlight what is under the pointer. While pressed_ is set, only what was pressed may light up.
  virtual void UpdateHover(LPARAM) {}
  // Clear only the visual state. Disabling a control need not mean the pointer left it.
  virtual void ClearHover() { SetState(STATE::NORMAL); }
  // Call after content has moved, because a resting pointer sends no messages.
  void RefreshHover();
  bool pressed_{false};

  bool IsInsideClient(LPARAM point) const;
  // This only compares the pointer, so it is safe to call with a control that is gone.
  static bool IsAttachedTo(HWND window, const Control* control);
  // Use these in OnPaint instead of BeginPaint and EndPaint. While the window prints, for example during
  // AnimateWindow, they supply the caller's device context. A null result needs no EndPainting.
  HDC BeginPainting(PAINTSTRUCT& paint);
  void EndPainting(PAINTSTRUCT& paint);
  class PaintScope : public PAINTSTRUCT {
   public:
    explicit PaintScope(Control& owner) : PAINTSTRUCT{}, owner_(owner) { owner_.BeginPainting(*this); }
    ~PaintScope() {
      if (hdc)
        owner_.EndPainting(*this);
    }
    PaintScope(const PaintScope&) = delete;
    PaintScope& operator=(const PaintScope&) = delete;

   private:
    Control& owner_;
  };
  COLORREF InteractionColor(STATE state, COLORREF normal, COLORREF disabled) const {
    if (!enabled)
      return disabled;
    return state == CLICK ? clickColor : state == HOVER ? hoverColor : normal;
  }
  bool ApplyingStyle() const { return applying_ != Applying::None; }
  bool IsPrinting() const { return printContext_ != nullptr; }
  // WM_SETFONT or SetFont supplied a new font. Rebuild fonts derived from it.
  virtual void OnFontReplaced(const LOGFONTW&) {}
  // A painted control received a new window text, from SetText or from the application.
  virtual void OnCaptionChanged() { AccessibilityEvent(EVENT_OBJECT_NAMECHANGE); }

 private:
  enum class Applying : uint8_t { None, Style, Scale };
  void ApplyAll(Applying reason);

  Style style_;
  Applying applying_{Applying::None};
  DirectFont directFont_;
  // DPI of the window when dpi_ was last set. They differ when the host supplies its own scale.
  UINT windowDpi_{0};
  HDC printContext_{nullptr};
  int printState_{0};
  bool pressing_{false};
  // last pointer position, valid while mouseEvent tracks the pointer
  LPARAM pointer_{0};

 protected:
  void AccessibilityEvent(DWORD event, LONG child = 0) const;
  virtual LONG FocusChild() const { return 0; }
  virtual void SetState(STATE newState);
  void NotifyItem(size_t index, UINT action);
  void PostCommand(UINT code);
  // An accessibility client waits for the control but not for the host, so the host hears about the action
  // from a posted message. OnItemInvoked has to check that the item is still the same one.
  bool PostInvoked(UINT_PTR item);
  virtual void OnItemInvoked(UINT_PTR) {}
  UINT_PTR AttachmentId() const { return attachmentId_; }

 private:
  UINT_PTR attachmentId_ = 0;

 protected:
  // SetParent does not tell the child. Returns the current parent, which hears the notifications.
  HWND SyncParent();
  virtual void OnParentChanged(HWND) {}

  STATE currentState{STATE::NORMAL};

  BOOL SetFontFromHandle(HFONT fontHandle);


  COLORREF foregroundColor{0};
  COLORREF disabledForegroundColor{0};
  COLORREF backgroundColor{0};
  COLORREF hoverColor{0};
  COLORREF clickColor{0};

  HBRUSH windowBackgroundBrush{NULL};

  // current window handle
  HWND windowHandle{NULL};
  HWND parentWindowHandle{NULL};
  UINT controlId{0};

  // edit
  BOOL defaultFontProcedure{FALSE};

  // enabled status
  bool enabled{true};

  // default font
  HFONT textFont{NULL};
  detail::OwnedFont ownedFont_;

  // mouse tracking
  TRACKMOUSEEVENT mouseEvent;

  // hover report to parent
  bool reportOnHover{false};

  // windows text that will be captured on Attach
  std::wstring windowText;
};
}  // namespace gdi
