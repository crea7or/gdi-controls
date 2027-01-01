#include "list_item.h"
#include "windows_utils.h"

namespace gdi {


// predraw

void ListItem::BeforeDraw(ITEM_DRAW_STRUCT* drawStructPtr) {
  const LIST_COLOR role = IsChecked() ? SELECTED_BACKGROUND : (IsHoverState() ? HOVER_BACKGROUND : NORMAL_BACKGROUND);
  HBRUSH brush = drawStructPtr->paintData.brushes[role];
  if (brush == nullptr)
    brush = GetSysColorBrush(IsChecked() ? COLOR_HIGHLIGHT : COLOR_WINDOW);
  FillRect(drawStructPtr->deviceContext, &drawStructPtr->paintCoords, brush);
}

void ListItem::Draw(ITEM_DRAW_STRUCT* drawStructPtr) {
  // populate subitems from template if not set
  if (itemStatePtr == NULL) {
    itemStatePtr = std::make_unique<ListItemState>(drawStructPtr->defaultTemplate);
  }

  if (itemStatePtr != NULL) {
    // do we need paint or not
    // local item custom predraw
    BeforeDraw(drawStructPtr);

    for (const LIST_SUBITEM_DATA& data : drawStructPtr->defaultTemplate.GetSubItems()) {
      // draw only visible items ( SS_SUNKEN style ), use styles from an item storage, not a LIST_SUBITEM_DATA
      if (itemStatePtr->GetSubItemStyle(data.subitemId, SS_SUNKEN)) {
        WindowsUtils::RectHolder controlCoords(data.subitemRect);
        controlCoords.AddOffset(drawStructPtr->paintCoords.left, drawStructPtr->paintCoords.top);
        DrawSubitem(drawStructPtr->deviceContext, drawStructPtr->paintData, controlCoords, data);
      }
    }

    // local item custom afterdraw
    AfterDraw(drawStructPtr);
  }
}

// afterdraw

void ListItem::AfterDraw(ITEM_DRAW_STRUCT*) {}

bool ListItem::Match(const std::wstring&) {
  return true;
}

bool ListItem::SetHoverState(bool state) {
  if (state != hoverState) {
    hoverState = state;
    return true;
  } else {
    return false;
  }
}

bool ListItem::IsHoverState() const {
  return hoverState;
}

bool ListItem::IsChecked() const {
  return checked;
}

void ListItem::SetChecked(bool value) {
  if (value != checked) {
    checked = value;
  }
}

DWORD ListItem::GetClickTicks() const {
  return clickTicks;
}

void ListItem::SetClickTicks(DWORD ticks) {
  clickTicks = ticks;
}


// methods

void ListItem::DrawSubitem(HDC, const PaintData&, const WindowsUtils::RectHolder&, const LIST_SUBITEM_DATA&) {}

void ListItem::DrawStaticText(const std::wstring& text,
                              const HDC deviceContext,
                              const WindowsUtils::RectHolder& coords,
                              const LIST_COLOR color,
                              const LIST_FONT font,
                              const PaintData& pd,
                              const DWORD style) {
  DrawStaticText(text, deviceContext, coords, pd.colors[color], pd.fonts[font], style);
}

void ListItem::DrawStaticText(const std::wstring& text,
                              const HDC deviceContext,
                              const WindowsUtils::RectHolder& coords,
                              const COLORREF color,
                              const HFONT font,
                              const DWORD style) {
  RECT subItemRect = coords;
  HFONT previousFont = (HFONT)SelectObject(deviceContext, font != nullptr ? font : GetStockObject(DEFAULT_GUI_FONT));
  SetTextColor(deviceContext, color);
  DWORD textStyle = DT_NOPREFIX | DT_EDITCONTROL | DT_WORDBREAK | DT_TOP;
  const DWORD type = style & SS_TYPEMASK;
  if (type == SS_CENTER) {
    textStyle |= DT_CENTER;
  } else if (type == SS_RIGHT) {
    textStyle |= DT_RIGHT;
  }
  DrawText(deviceContext, text.c_str(), -1, &subItemRect, textStyle);
  if (previousFont != nullptr)
    SelectObject(deviceContext, previousFont);
}

void ListItem::DrawStaticIcon(const HICON icon, const HDC deviceContext, const WindowsUtils::RectHolder& coords) {
  DrawIconEx(deviceContext, coords.left, coords.top, icon, 0, 0, 0, NULL, DI_NORMAL);
}

bool ListItem::SetSubItemState(UINT subItemId, Control::STATE state) {
  if (itemStatePtr != NULL) {
    return itemStatePtr->SetSubItemState(subItemId, state);
  } else {
    return false;
  }
}

UINT ListItem::SubItemHitText(const ListItemTemplate& itemTemplate, LONG x, LONG y) const {
  if (itemStatePtr != NULL) {
    return itemStatePtr->SubItemHitTest(itemTemplate, x, y);
  } else {
    return 0;
  }
}

UINT ListItem::GetHoverSubItem() const {
  if (itemStatePtr != NULL) {
    return itemStatePtr->GetHoverSubItem();
  } else {
    return 0;
  }
}

bool ListItem::SetSubItemStyle(UINT subItemId, DWORD style, bool on) {
  if (itemStatePtr != NULL) {
    return itemStatePtr->SetSubItemStyle(subItemId, style, on);
  } else {
    return false;
  }
}

bool ListItem::GetSubItemStyle(UINT subItemId, DWORD style) const {
  if (itemStatePtr != NULL) {
    return itemStatePtr->GetSubItemStyle(subItemId, style);
  } else {
    return false;
  }
}
}  // namespace gdi
