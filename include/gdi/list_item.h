#pragma once

#include <cstdint>

#include "windows_utils.h"
#include "list_defines.h"
#include "list_item_state.h"
#include "item_draw_struct.h"

#include <windows.h>

#include <string>
#include <memory>

namespace gdi {

class ListItem {
 public:
  virtual ~ListItem() = default;
  virtual std::wstring AccessibleName() const { return {}; }

  // The drawing overrides run inside a window procedure, so they must not throw.
  // predraw
  virtual void BeforeDraw(ITEM_DRAW_STRUCT* drawStructPtr);
  // draw the item
  virtual void Draw(ITEM_DRAW_STRUCT* drawStructPtr);
  // afterdraw
  virtual void AfterDraw(ITEM_DRAW_STRUCT* drawStructPtr);

  // Filtering
  virtual bool Match(const std::wstring& filter);

  bool IsChecked() const;
  void SetChecked(bool);

  bool IsHoverState() const;
  bool SetHoverState(bool state);

  DWORD GetClickTicks() const;
  void SetClickTicks(DWORD);

  bool GetSubItemStyle(UINT subItemId, DWORD style) const;
  bool SetSubItemStyle(UINT subItemId, DWORD style, bool on);

  bool SetSubItemState(UINT subItemId, Control::STATE state);
  // test coords to match the subitem rect return matched subitem resource ID, if no match - 0
  UINT SubItemHitText(const ListItemTemplate& itemTemplate, LONG x, LONG y) const;
  // get resource item that have hover status now
  UINT GetHoverSubItem() const;

 protected:  // methods
  virtual void DrawSubitem(const HDC deviceContext,
                           const PaintData& paintData,
                           const WindowsUtils::RectHolder& coords,
                           const LIST_SUBITEM_DATA& data);

  void DrawStaticText(const std::wstring& text,
                      const HDC deviceContext,
                      const WindowsUtils::RectHolder& coords,
                      const LIST_COLOR color,
                      const LIST_FONT font,
                      const PaintData& pd,
                      const DWORD style = 0);

  void DrawStaticText(const std::wstring& text,
                      const HDC deviceContext,
                      const WindowsUtils::RectHolder& coords,
                      const COLORREF color,
                      const HFONT font,
                      const DWORD style = 0);

  void DrawStaticIcon(const HICON icon, const HDC deviceContext, const WindowsUtils::RectHolder& coords);

 protected:  // data
  bool hoverState{false};
  bool checked{false};
  DWORD clickTicks{0};
  std::unique_ptr<ListItemState> itemStatePtr;

 private:
  friend class List;
  friend class RowView;
};

typedef ListItem* PLIST_ITEM;
}  // namespace gdi
