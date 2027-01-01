#include "list_item_state.h"
#include "windows_utils.h"
#include <algorithm>

namespace gdi {

ListItemState::ListItemState(const ListItemTemplate& itemTemplate) {
  for (const LIST_SUBITEM_DATA& itemData : itemTemplate.GetSubItems()) {
    subItems.emplace_back(LIST_SUBITEM_STATE(itemData));
  }
}

Control::STATE ListItemState::GetSubItemState(UINT subItemId) const {
  Control::STATE state = Control::STATE::NORMAL;
  for (const LIST_SUBITEM_STATE& subItem : subItems) {
    if (subItem.subitemId == subItemId) {
      state = subItem.state;
      break;
    }
  }
  return state;
}

bool ListItemState::SetSubItemState(UINT subItemId, Control::STATE newState) {
  bool changed = false;
  for (LIST_SUBITEM_STATE& subItem : subItems) {
    // Only one subitem has a state. The others return to NORMAL, including those hidden in the meantime.
    const auto state = subItem.subitemId == subItemId && IsClickable(subItem) ? newState : Control::STATE::NORMAL;
    changed = changed || subItem.state != state;
    subItem.state = state;
  }
  return changed;
}

// SS_SUNKEN is used as replacement for WS_VISIBLE
bool ListItemState::IsClickable(const LIST_SUBITEM_STATE& subItem) {
  constexpr DWORD required = SS_NOTIFY | SS_SUNKEN;
  return (subItem.style & required) == required;
}

const std::vector<LIST_SUBITEM_STATE>& ListItemState::GetSubItems() const {
  return subItems;
}

UINT ListItemState::SubItemHitTest(const ListItemTemplate& itemTemplate, LONG x, LONG y) const {
  UINT id = 0;
  // The template can be replaced after this state was created.
  const auto& layout = itemTemplate.GetSubItems();
  const size_t count = (std::min)(layout.size(), subItems.size());
  for (size_t subItemIndex = 0; subItemIndex < count; ++subItemIndex) {
    if (layout[subItemIndex].subitemId == subItems[subItemIndex].subitemId && IsClickable(subItems[subItemIndex]) &&
        PtInRect(&layout[subItemIndex].subitemRect, {x, y})) {
      id = subItems[subItemIndex].subitemId;
      break;
    }
  }
  return id;
}

// only if subitem is visible (SS_SUNKEN style) and have SS_NOTIFY style
UINT ListItemState::GetHoverSubItem() const {
  UINT item = 0;
  for (const LIST_SUBITEM_STATE& itemState : subItems) {
    if (itemState.state == Control::STATE::HOVER && (itemState.style & SS_SUNKEN) > 0) {
      item = itemState.subitemId;
      break;
    }
  }
  return item;
}

bool ListItemState::SetSubItemStyle(UINT subItemId, DWORD style, bool on) {
  bool styleStatus = false;
  for (LIST_SUBITEM_STATE& itemState : subItems) {
    if (itemState.subitemId == subItemId) {
      styleStatus = (itemState.style & style) > 0;
      itemState.style &= (~style);
      itemState.style |= (on ? style : 0);
      break;
    }
  }
  return styleStatus;
}

bool ListItemState::GetSubItemStyle(UINT subItemId, DWORD style) const {
  bool styleStatus = false;
  for (const LIST_SUBITEM_STATE& itemState : subItems) {
    if (itemState.subitemId == subItemId) {
      styleStatus = (itemState.style & style) > 0;
      break;
    }
  }
  return styleStatus;
}
}  // namespace gdi
