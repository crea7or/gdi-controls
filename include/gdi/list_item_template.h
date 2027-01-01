#pragma once

#include <cstdint>

#include "windows_utils.h"
#include "list_defines.h"

#include <windows.h>

#include <string>
#include <array>
#include <vector>

namespace gdi {


class ListItemTemplate {
 public:
  ListItemTemplate() = default;
  ListItemTemplate(UINT templateId);

  // set template from resources
  bool SetTemplate(UINT templateId, HINSTANCE module = nullptr);
  void SetRowHeight(LONG heightAt96Dpi);
  // scale template to the specified DPI
  void ScaleToDpi(const uint32_t dpi);
  // scale to the specified width for right aligned control in template
  void ScaleToWidth(const uint32_t width);

  // test coords to match the subitem rect return matched subitem resource ID, if no match - 0
  UINT SubItemHitText(LONG x, LONG y) const;

  uint32_t GetItemWidth() const;
  uint32_t GetItemHeight() const;
  uint32_t GetItemWidthDlu() const;
  uint32_t GetItemHeightDlu() const;

  uint32_t GetTemplateId() const;
  uint32_t GetCurrentDpi() const;

  const std::vector<LIST_SUBITEM_DATA>& GetSubItems() const;
  // change the style that new rows start with
  void SetSubItemStyle(UINT subItemId, DWORD style, bool on);

 protected:
  // item width and height in pixels
  uint32_t itemWidth{0};
  uint32_t itemHeight{0};
  // item width and height in dialog units
  uint32_t itemWidthDlu{0};
  uint32_t itemHeightDlu{0};

  // item template id from resources
  uint32_t itemTemplateId{0};
  LONG rowHeightAt96Dpi{0};
  // current used DPI
  uint32_t currentDpi{DefaultDpi};

  // subitems vector
  std::vector<LIST_SUBITEM_DATA> subItems;
};

typedef ListItemTemplate* PLISTITEMTEMPLATE;
}  // namespace gdi
