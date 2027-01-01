#pragma once

#include <cstdint>

#include "link_control.h"

#include <string>
#include <vector>

namespace gdi {

struct TextPiece {
  // initially set
  TextPiece(const std::wstring& _text, const UINT _message = MAXDWORD)
      : text(_text), size({0}), state(Label::STATE::NORMAL), message(_message) {};
  std::wstring text;
  // Calculated on demand for painting, input and accessibility.
  SIZE size;
  // piece state
  Label::STATE state;
  // message to be sent on click
  UINT message;
  UINT_PTR registration = 0;
};

class RichLink : public Link {
 public:
  RichLink();
  LRESULT OnKeyDown(WPARAM, LPARAM) override;
  LONG FocusChild() const override;
  size_t ActionCount() const;
  size_t ActionPiece(LONG child) const;
  RECT ActionBounds(LONG child) const;
  bool FocusAction(LONG child);
  bool ActivateAction(LONG child);
  // The same for an accessibility client, without waiting for the host.
  bool InvokeAction(LONG child);
  void OnItemInvoked(UINT_PTR registration) override;
  const auto& Pieces() const { return pieces; }
  void ClearPieces();
  void SetText(const std::wstring& text) override;

  bool AttachWithText(const HWND ownerWindow, const int windowId);
  bool AttachWithText(const HWND controlWindow);

  void AddPiece(const std::wstring& _text, const UINT _message = MAXDWORD) {
    pieces.push_back(TextPiece(_text, _message));
    pieces.back().registration = ++lastRegistration_;
    InvalidateTextMetrics();
    AccessibilityEvent(EVENT_OBJECT_REORDER);
    RedrawControl();
  }

  LRESULT OnUserDpiChanged(WPARAM previousDpi, LPARAM newDpi) override;
  virtual LRESULT OnPaint(WPARAM wParam, LPARAM lParam) override;

  virtual LRESULT OnLeftButtonDown(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnLeftButtonUp(WPARAM wParam, LPARAM lParam) override;

  virtual LONG CheckboxSize() const { return 0; }
  virtual LONG CalculateCheckboxSize(const HDC) { return 0; }
  virtual LONG DrawCheckbox(const HDC, RECT&, const UINT) { return 0; }
  virtual void CheckboxClick() {}

  void SetLinkColor(COLORREF color) {
    linkColor = color;
    RedrawControl();
  }

 protected:
  void ApplyStyle(const Style& s, const LOGFONTW&) override {
    if (!IsRescaling())
      SetLinkColor(s.accent);
  }
  void SetState(STATE newState, int overPiece);
  void ClearHover() override;
  void UpdateHover(LPARAM point) override;
  void OnCaptionChanged() override;
  void OnFontReplaced(const LOGFONTW& spec) override;
  void Activate() override;
  // Actionable piece at a client position, or -1.
  int GetLinkByPosition(LPARAM point) const;
  int GetPieceByPosition(int xPosition) const;
  void InvalidateTextMetrics();

  std::vector<TextPiece> pieces;
  bool windowCaption_ = false;   // The first piece was taken from the attached HWND.
  bool followsCaption_ = false;  // The first piece shows the window text.

  COLORREF linkColor;

  // piece index that have some highlighting or -1
  LONG activePiece;
  // offset used to draw the text (to handle aligning of text)
  LONG drawRectangleOffset;

 private:
  // A press that began on a link that is gone. It never matches a piece.
  static constexpr int REPLACED_PIECE = -2;

  // Measurement also calls the virtual check mark layout hook.
  void EnsureLayout(HDC context = nullptr);
  UINT_PTR lastRegistration_ = 0;
  bool refreshHover_ = false;
  void ReplacePieces(std::vector<TextPiece> replacement);

  LONG action_ = 0;
  // actionable piece under the pointer when the button went down, -1 or REPLACED_PIECE
  int pressedPiece_ = -1;
  HFONT measuredFont{NULL};
  LONG measuredWidth{0};
};
}  // namespace gdi
