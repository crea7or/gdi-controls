#include "composite_checkbox_control.h"
#include <algorithm>
#include <utility>

#include <windowsx.h>

namespace gdi {

size_t RichLink::ActionCount() const {
  return std::count_if(pieces.begin(), pieces.end(), [](auto& p) {
    return p.message != MAXDWORD;
  });
}
size_t RichLink::ActionPiece(LONG child) const {
  for (size_t i = 0; i < pieces.size(); ++i)
    if (pieces[i].message != MAXDWORD && --child == 0)
      return i;
  return NOT_AN_INDEX;
}
RECT RichLink::ActionBounds(LONG child) const {
  RECT r{};
  GetClientRect(windowHandle, &r);
  if (!child)
    return r;
  auto i = ActionPiece(child);
  if (i == NOT_AN_INDEX)
    return {};
  // Only the layout cache changes. An attached wrapper is mutable.
  if (windowHandle)
    const_cast<RichLink*>(this)->EnsureLayout();
  r.left = drawRectangleOffset + CheckboxSize();
  for (size_t j = 0; j < i; ++j)
    r.left += pieces[j].size.cx;
  r.right = r.left + pieces[i].size.cx;
  return r;
}
LONG RichLink::FocusChild() const {
  if (action_)
    return action_;
  return CheckboxSize() || dynamic_cast<const CheckBox*>(this) || !ActionCount() ? 0 : 1;
}
bool RichLink::FocusAction(LONG child) {
  if (child < 0 || size_t(child) > ActionCount() || !IsEnabled())
    return false;
  const LONG previous = FocusChild();
  action_ = child;
  if (FocusChild() != previous)
    CancelKeyPress();
  RedrawControl();
  if (GetFocus() == windowHandle)
    AccessibilityEvent(EVENT_OBJECT_FOCUS, FocusChild());
  return true;
}
bool RichLink::ActivateAction(LONG child) {
  auto i = ActionPiece(child);
  if (i == NOT_AN_INDEX || !IsEnabled())
    return false;
  NotifyItem(i, pieces[i].message);
  return true;
}
bool RichLink::InvokeAction(LONG child) {
  const auto i = ActionPiece(child);
  return i != NOT_AN_INDEX && IsEnabled() && PostInvoked(pieces[i].registration);
}
void RichLink::OnItemInvoked(UINT_PTR registration) {
  for (size_t i = 0; i < pieces.size(); ++i) {
    if (pieces[i].registration == registration && pieces[i].message != MAXDWORD) {
      NotifyItem(i, pieces[i].message);
      return;
    }
  }
}
LRESULT RichLink::OnKeyDown(WPARAM key, LPARAM flags) {
  LONG last = LONG(ActionCount()), first = dynamic_cast<CheckBox*>(this) ? 0 : 1;
  LONG next = FocusChild();
  switch (key) {
    case VK_HOME:
      next = first;
      break;
    case VK_END:
      next = last;
      break;
    case VK_LEFT:
    case VK_UP:
      --next;
      break;
    case VK_RIGHT:
    case VK_DOWN:
      ++next;
      break;
    default:
      return Link::OnKeyDown(key, flags);
  }
  // A key or button that is down belongs to the link that had the focus.
  if (CancelPress() && last >= first)
    FocusAction(std::clamp(next, first, last));
  return 0;
}
void RichLink::Activate() {
  ActivateAction(FocusChild());
}
RichLink::RichLink() {
  drawRectangleOffset = 0;
  activePiece = -1;
  linkColor = MAXDWORD;
}

bool RichLink::AttachWithText(const HWND controlWindow) {
  bool result = Attach(controlWindow);
  if (result)
    SetText(windowText);
  return result;
}

bool RichLink::AttachWithText(const HWND ownerWindow, const int windowId) {
  bool result = Attach(ownerWindow, windowId);
  if (result)
    SetText(windowText);
  return result;
}

void RichLink::ReplacePieces(std::vector<TextPiece> replacement) {
  pieces = std::move(replacement);
  for (auto& piece : pieces)
    piece.registration = ++lastRegistration_;
  windowCaption_ = false;
  followsCaption_ = false;
  action_ = 0;
  activePiece = -1;
  if (pressedPiece_ >= 0)
    pressedPiece_ = REPLACED_PIECE;
  InvalidateTextMetrics();
  AccessibilityEvent(EVENT_OBJECT_REORDER);
  RedrawControl();
}

void RichLink::ClearPieces() {
  ReplacePieces({});
  CancelPress();
}

void RichLink::SetText(const std::wstring& text) {
  // The argument may refer to the text that is replaced here.
  const std::wstring caption = text;
  const bool changed = windowText != caption || pieces.size() != 1 || pieces.front().text != caption;
  ReplacePieces({TextPiece(caption)});
  followsCaption_ = true;
  if (CancelPress() && changed)
    Control::SetText(caption);
}

void RichLink::OnFontReplaced(const LOGFONTW& spec) {
  Link::OnFontReplaced(spec);
  InvalidateTextMetrics();
}

LRESULT RichLink::OnUserDpiChanged(WPARAM previousDpi, LPARAM newDpi) {
  InvalidateTextMetrics();
  return Link::OnUserDpiChanged(previousDpi, newDpi);
}

void RichLink::OnCaptionChanged() {
  // Explicit pieces belong to the caller.
  if (!followsCaption_ || pieces.empty())
    return;
  pieces.front().text = windowText;
  InvalidateTextMetrics();
  Link::OnCaptionChanged();
}

void RichLink::InvalidateTextMetrics() {
  measuredFont = NULL;
}

void RichLink::EnsureLayout(HDC context) {
  RECT client{};
  if (!GetClientRect(windowHandle, &client))
    return;
  const HFONT font = Control::GetFont();
  if (measuredFont != font) {
    // Bounds and hit testing can be requested before WM_PAINT.
    const HDC dc = context ? context : GetDC(windowHandle);
    if (!dc)
      return;
    auto old = SelectObject(dc, font);
    measuredWidth = CalculateCheckboxSize(dc);
    for (auto& piece : pieces) {
      RECT rect{};
      piece.size.cx = DrawTextW(dc, piece.text.c_str(), -1, &rect, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX)
                          ? rect.right - rect.left
                          : 0;
      measuredWidth += piece.size.cx;
    }
    if (old)
      SelectObject(dc, old);
    if (!context)
      ReleaseDC(windowHandle, dc);
    measuredFont = font;
    refreshHover_ = true;
  }
  const LONG spare = (std::max)(0L, client.right - measuredWidth);
  const auto style = GetWindowLongW(windowHandle, GWL_STYLE) & SS_TYPEMASK;
  const LONG offset = style == SS_CENTER ? spare / 2 : style == SS_RIGHT ? spare : 0;
  if (offset != drawRectangleOffset) {
    drawRectangleOffset = offset;
    refreshHover_ = true;
  }
}

LRESULT RichLink::OnPaint(WPARAM, LPARAM) {
  BufferedPaint psEx(*this);
  if (!psEx.memoryContext)
    return 0;
  EnsureLayout(psEx.memoryContext);
  RECT drawRectangle = psEx.windowRectangle;
  drawRectangle.left += drawRectangleOffset;
  constexpr DWORD outerStyle = DT_NOPREFIX | DT_EDITCONTROL | DT_SINGLELINE | DT_VCENTER;
  // A query before paint may already have updated the layout.
  if (std::exchange(refreshHover_, false))
    RefreshHover();

  // main color for pieces
  const COLORREF textColor = enabled ? foregroundColor : disabledForegroundColor;
  SetTextColor(psEx.memoryContext, textColor);

  // if there is checkbox, RECT will be modified to appropriate size
  DrawCheckbox(psEx.memoryContext, drawRectangle, outerStyle);

  // paint pieces separately
  for (const TextPiece& tp : pieces) {
    if (tp.size.cx > 0) {
      const bool link = tp.message != MAXDWORD;
      const auto color = link ? InteractionColor(tp.state, linkColor, disabledForegroundColor) : textColor;
      HFONT font = Control::GetFont();
      if (link && enabled && tp.state != NORMAL && linkFont)
        font = linkFont;
      SelectObject(psEx.memoryContext, font);
      SetTextColor(psEx.memoryContext, color);
      DrawText(psEx.memoryContext, tp.text.c_str(), -1, &drawRectangle, outerStyle);
      drawRectangle.left += tp.size.cx;
    }
  }
  return 0;
}

int RichLink::GetPieceByPosition(int xPosition) const {
  if (windowHandle)
    const_cast<RichLink*>(this)->EnsureLayout();
  LONG offsetFromStart = drawRectangleOffset + CheckboxSize();
  for (size_t index = 0; index < pieces.size(); ++index) {
    if (xPosition >= offsetFromStart && xPosition < (offsetFromStart + pieces[index].size.cx)) {
      return static_cast<int>(index);
    }
    offsetFromStart += pieces[index].size.cx;
  }
  return -1;
}

int RichLink::GetLinkByPosition(LPARAM point) const {
  const int piece = IsInsideClient(point) ? GetPieceByPosition(GET_X_LPARAM(point)) : -1;
  return piece >= 0 && pieces[piece].message != MAXDWORD ? piece : -1;
}

void RichLink::ClearHover() {
  SetState(STATE::NORMAL, -1);
}

void RichLink::UpdateHover(LPARAM point) {
  const int piece = GetLinkByPosition(point);
  if (piece == -1 || (pressed_ && piece != pressedPiece_))
    SetState(STATE::NORMAL, -1);
  else
    SetState(pressed_ ? STATE::CLICK : STATE::HOVER, piece);
}

void RichLink::SetState(STATE newState, int overPiece) {
  if (newState != currentState || overPiece != activePiece) {
    // reset all except the new one
    for (size_t index = 0; index < pieces.size(); ++index)
      pieces[index].state = index == (size_t)overPiece ? newState : STATE::NORMAL;
    activePiece = overPiece;
    Link::SetState(newState);
    // The control state stays the same when the pointer moves between adjoining links.
    RedrawControl();
  }
}

LRESULT RichLink::OnLeftButtonDown(WPARAM wParam, LPARAM lParam) {
  if (!BeginPress(wParam, lParam))
    return (LRESULT)1;
  pressedPiece_ = GetLinkByPosition(lParam);
  LONG target = 0;
  for (int i = 0; i <= pressedPiece_; ++i)
    if (pieces[i].message != MAXDWORD)
      ++target;
  FocusAction(target);
  SetState(STATE::CLICK, pressedPiece_);
  return (LRESULT)1;
}

LRESULT RichLink::OnLeftButtonUp(WPARAM, LPARAM lParam) {
  if (!EndPress(lParam))
    return (LRESULT)1;
  // A handler of the capture change may have replaced the links, which withdraws the click.
  const int piece = GetLinkByPosition(lParam);
  if (piece != pressedPiece_ || !IsInsideClient(lParam))
    return (LRESULT)1;
  if (piece != -1)
    NotifyItem(piece, pieces[piece].message);
  else
    CheckboxClick();
  return (LRESULT)1;
}
}  // namespace gdi
