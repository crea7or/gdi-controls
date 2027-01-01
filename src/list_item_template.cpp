#include <algorithm>
#include "list_item_template.h"
#include "windows_utils.h"

namespace gdi {

ListItemTemplate::ListItemTemplate(UINT templateId) {
  SetTemplate(templateId);
}

bool ListItemTemplate::SetTemplate(UINT templateId, HINSTANCE module) {
  const auto* dialog = WindowsUtils::GetDialogTemplate(module, templateId);
  if (dialog == nullptr || dialog->cx <= 0 || dialog->cy <= 0) {
    return false;
  }

  std::vector<LIST_SUBITEM_DATA> items;
  items.reserve(dialog->cDlgItems);
  const auto* item = WindowsUtils::GetFirstItemTemplateEx(dialog);
  for (WORD index = 0; index < dialog->cDlgItems; ++index) {
    items.emplace_back(item);
    item = WindowsUtils::GetNextItemTemplateEx(item);
  }

  subItems = std::move(items);
  itemTemplateId = templateId;
  itemWidthDlu = dialog->cx;
  itemHeightDlu = dialog->cy;
  rowHeightAt96Dpi = 0;
  const UINT dpi = currentDpi;
  currentDpi = 0;
  ScaleToDpi(dpi);
  return true;
}

void ListItemTemplate::SetRowHeight(LONG heightAt96Dpi) {
  subItems.clear();
  itemTemplateId = 0;
  itemWidthDlu = itemHeightDlu = 0;
  rowHeightAt96Dpi = (std::max)(0L, heightAt96Dpi);
  itemHeight = MulDiv(rowHeightAt96Dpi, currentDpi, DefaultDpi);
}

uint32_t ListItemTemplate::GetTemplateId() const {
  return itemTemplateId;
}

void ListItemTemplate::ScaleToDpi(const uint32_t dpi) {
  // store DPI
  if (currentDpi != dpi && dpi > 0) {
    // scale main item
    WindowsUtils::RectHolder pixelsRect;
    pixelsRect.right = itemWidthDlu;
    pixelsRect.bottom = itemHeightDlu;
    // convert DLU to Pixels
    WindowsUtils::ConvertDLUToPixels(pixelsRect);
    pixelsRect.Scale(dpi, DefaultDpi);
    // in pixels
    itemWidth = pixelsRect.right;
    itemHeight = rowHeightAt96Dpi > 0 ? MulDiv(rowHeightAt96Dpi, dpi, DefaultDpi) : pixelsRect.bottom;
    // scale subitems
    for (LIST_SUBITEM_DATA& subItem : subItems) {
      // resize to match current DPI
      subItem.subitemRect = subItem.subitemDluRect;
      WindowsUtils::ConvertDLUToPixels(subItem.subitemRect);
      subItem.subitemRect.Scale(dpi, DefaultDpi);
    }
    currentDpi = dpi;
  }
}

// detect initial scale use
// used to move/resize controls that have right-align property
void ListItemTemplate::ScaleToWidth(const uint32_t width) {
  // get width in DLU
  WindowsUtils::RectHolder rect;
  rect.right = width;
  itemWidth = width;
  // scale back to default DPI
  rect.Scale(DefaultDpi, currentDpi);
  // convert pixels to DLUs
  WindowsUtils::ConvertPixelsToDLU(rect);

  for (LIST_SUBITEM_DATA& subItem : subItems) {
    // move/resize to match current width
    if ((subItem.style & SS_TYPEMASK) == SS_RIGHT) {
      LONG itemRightSpacingDlu = itemWidthDlu - subItem.subitemDluRect.right;
      // we need to process size changes in both directions
      LONG differenceDlu = (subItem.subitemDluRect.right + itemRightSpacingDlu) - rect.right;
      if (differenceDlu != 0)  // meand not qual
      {
        subItem.subitemDluRect.left -= differenceDlu;
        subItem.subitemDluRect.right -= differenceDlu;
        subItem.subitemRect = subItem.subitemDluRect;
        WindowsUtils::ConvertDLUToPixels(subItem.subitemRect);
        subItem.subitemRect.Scale(currentDpi, DefaultDpi);
      }
    }
  }

  // store as whole item width after processing subitems
  itemWidthDlu = rect.right;
}

uint32_t ListItemTemplate::GetItemWidth() const {
  return itemWidth;
}

uint32_t ListItemTemplate::GetItemHeight() const {
  return itemHeight;
}

uint32_t ListItemTemplate::GetItemWidthDlu() const {
  return itemWidthDlu;
}

uint32_t ListItemTemplate::GetItemHeightDlu() const {
  return itemHeightDlu;
}

uint32_t ListItemTemplate::GetCurrentDpi() const {
  return currentDpi;
}

const std::vector<LIST_SUBITEM_DATA>& ListItemTemplate::GetSubItems() const {
  return subItems;
}

void ListItemTemplate::SetSubItemStyle(UINT subItemId, DWORD style, bool on) {
  for (LIST_SUBITEM_DATA& subItem : subItems) {
    if (subItem.subitemId == subItemId)
      subItem.style = on ? subItem.style | style : subItem.style & ~style;
  }
}

UINT ListItemTemplate::SubItemHitText(LONG x, LONG y) const {
  for (const auto& item : subItems)
    if ((item.style & SS_SUNKEN) && PtInRect(&item.subitemRect, {x, y}))
      return item.subitemId;
  return 0;
}
}  // namespace gdi
