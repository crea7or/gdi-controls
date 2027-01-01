#pragma once

#include <cstdint>

#include "windows_utils.h"
#include "list_defines.h"
#include "list_item_template.h"

#include <windows.h>
#include <string>
#include <array>
#include <vector>

namespace gdi {

class ListItemState {
 public:
  // Copies what belongs to the row. The template may change or go away afterwards.
  explicit ListItemState(const ListItemTemplate& itemTemplate);

  Control::STATE GetSubItemState(UINT subItemId) const;
  // return true if state actually changed
  bool SetSubItemState(UINT subItemId, Control::STATE newState);

  const std::vector<LIST_SUBITEM_STATE>& GetSubItems() const;

  bool GetSubItemStyle(UINT subItemId, DWORD style) const;
  bool SetSubItemStyle(UINT subItemId, DWORD style, bool on);

  // test coords to match the subitem rect return matched subitem resource ID, if no match - 0
  UINT SubItemHitTest(const ListItemTemplate& itemTemplate, LONG x, LONG y) const;
  // get resource item that have hover status now, only if subitem is visible
  UINT GetHoverSubItem() const;

 protected:
  // visible and SS_NOTIFY
  static bool IsClickable(const LIST_SUBITEM_STATE& subItem);

  // subitems states vector
  std::vector<LIST_SUBITEM_STATE> subItems;
};

typedef ListItemState* PLISTITEMSTATE;
}  // namespace gdi
