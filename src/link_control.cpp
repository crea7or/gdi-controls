#include "link_control.h"

namespace gdi {

LRESULT Link::OnKeyDown(WPARAM key, LPARAM flags) {
  if (key != VK_SPACE && key != VK_RETURN)
    return Label::OnKeyDown(key, flags);
  // Ignore auto-repeat, including a key that was already down when focus arrived.
  if (IsEnabled() && !(flags & (1LL << 30)))
    pressedKey_ = key;
  return 0;
}
LRESULT Link::OnKeyUp(WPARAM key, LPARAM flags) {
  if (key != VK_SPACE && key != VK_RETURN)
    return Label::OnKeyUp(key, flags);
  // The release may belong to a press in another window, such as a message box that just closed.
  if (key == pressedKey_) {
    CancelKeyPress();
    if (IsEnabled())
      Activate();
  }
  return 0;
}
void Link::Activate() {
  PostCommand(BN_CLICKED);
}
Link::Link() {
  hoverColor = RGB(0x30, 0x88, 0xe0);
  linkCursor = LoadCursor(NULL, IDC_HAND);
}

void Link::OnFontReplaced(const LOGFONTW& spec) {
  LOGFONTW underlined = spec;
  underlined.lfUnderline = TRUE;
  linkFont.Replace(&underlined);
}

void Link::UpdateHover(LPARAM point) {
  SetState(!IsInsideClient(point) ? STATE::NORMAL : pressed_ ? STATE::CLICK : STATE::HOVER);
}

LRESULT Link::OnSetCursor(WPARAM wParam, LPARAM lParam) {
  if (LOWORD(lParam) == HTCLIENT && enabled && linkCursor != NULL) {
    SetCursor(linkCursor);
    return TRUE;
  }
  return Label::OnSetCursor(wParam, lParam);
}

HFONT Link::GetFont() {
  if (currentState == STATE::NORMAL) {
    return Control::GetFont();
  } else {
    return linkFont != NULL ? linkFont : Control::GetFont();
  }
}

void Link::SetState(STATE newState) {
  if (newState != currentState && (enabled || newState == STATE::NORMAL)) {
    currentState = newState;
    RedrawControl();
  }
}

void Link::OnPressCancelled() {
  CancelKeyPress();
  Label::OnPressCancelled();
}

LRESULT Link::OnLeftButtonDown(WPARAM wParam, LPARAM lParam) {
  if (BeginPress(wParam, lParam))
    UpdateHover(lParam);
  return (LRESULT)1;
}

LRESULT Link::OnLeftButtonDoubleDown(WPARAM wParam, LPARAM lParam) {
  return OnLeftButtonDown(wParam, lParam);
}

LRESULT Link::OnLeftButtonUp(WPARAM, LPARAM lParam) {
  if (EndPress(lParam) && IsInsideClient(lParam))
    Activate();
  return (LRESULT)1;
}
}  // namespace gdi
