#pragma once

#include <cstdint>

#include "base_control.h"
#include <array>
#include <functional>
#include <vector>
#include <string>
#include "windows_utils.h"
#include "list_item_template.h"
#include "list_item.h"
#include "items_buffer.h"
#include <limits>
#include <unordered_map>

namespace gdi {


typedef std::vector<PLIST_ITEM> ITEMS_ARRAY;

// Shared viewport and input handling. Only List accepts borrowed rows.
class RowView : public Control {
  friend class Accessible;

 public:
  size_t GetFocusedIndex() const { return GetItemCount() ? (std::min)(focused_, GetItemCount() - 1) : NOT_AN_INDEX; }
  bool FocusItem(size_t index);
  RECT ItemBounds(size_t index) const;
  LONG FocusChild() const override { return GetItemCount() ? LONG(GetFocusedIndex() + 1) : 0; }
  using Control::SetFont;
  size_t GetItemCount() const { return displayingItemsPtr->size(); }
  ~RowView() override;

  bool Detach() override;
  void InitControl() override;

#pragma region messages overrides

  LRESULT OnUserDpiChanged(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnSetCursor(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnMouseMove(WPARAM wParam, LPARAM lParam) override;
  virtual void OnMouseEnter(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnLeftButtonDown(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnLeftButtonUp(WPARAM wParam, LPARAM lParam);
  virtual LRESULT OnLeftButtonDoubleDown(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnMouseWheel(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnKeyDown(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnKeyUp(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnEraseBackground(HDC deviceContext) override;
  virtual LRESULT OnPaint(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnVScroll(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT ProcessUnhandled(UINT message, WPARAM wParam, LPARAM lParam) override;

#pragma endregion

  void AdjustWidth();

#pragma region checking

  size_t GetCheckedItemsCount(bool checked) const;
  bool IsChecked(size_t index) const;

#pragma endregion

  bool IsSubitemClickMode() const;

  // paint data
  void SetColor(const LIST_COLOR colorIndex, const COLORREF color);
  void SetFont(const LIST_FONT fontIndex, const LOGFONT* fontStruct);

  void SetRowHeight(LONG heightAt96Dpi);

#pragma region get item

  // get item under cursor in client coordinates
  // NOT_AN_INDEX if no item
  size_t GetItemUnderCursor(const WindowsUtils::RectHolder& coords) const;
  size_t GetItemIndexByPtr(const ListItem* itemPtr) const;
  // get item by index
  const ListItem* GetItemByIndex(size_t index) const { return MutableItem(index); }

#pragma endregion

  // Draw the cached rows again. Pass false to leave the window as it is until its next paint.
  void RepaintItems(bool immediateRepaint = true);

  // repaint item
  bool RepaintItem(size_t itemIndex, bool immediateRepaint);

 protected:  // methods
  RowView();
  void ApplyStyle(const Style&, const LOGFONTW&) override;
  bool PaintsItself() const override { return true; }
  void OnPressCancelled() override;
  void ClearHover() override;
  void UpdateHover(LPARAM point) override;
  void OnFontReplaced(const LOGFONTW& spec) override;
  LRESULT PaintViewport(size_t requestedRow);
  // Where the next paint scrolls to when it has to rebuild the buffer.
  int64_t RestoredOffset(size_t requestedRow = NOT_AN_INDEX) const;
  virtual void PaintViewportOverlay();
  struct Bar {
    RECT track{}, thumb{};
    int range = 0, offset = 0, page = 0;  // Valid even when the bar does not fit.
    int travel = 0;                       // Zero when no bar is drawn.
  };
  int grab = -1;
  Bar scrollbar() const;
  void scrollToPixel(int offset);
  // Pixels of the focused row outside the view, or -1 when none of the row shows.
  int HiddenFocusPixels() const;
  // Rows end where the scrollbar begins.
  LONG ContentWidth() const;
  void SetRowFonts(const LOGFONTW& spec, LONG secondaryHeight);
  // Page towards the pointer or grab the thumb. False outside the scrollbar.
  bool PressBar(LPARAM);
  void DragThumb(LPARAM);
  void RedrawListerControl();
  bool IsValidCoords(const WindowsUtils::RectHolder& clientRect, const WindowsUtils::RectHolder& coords) const;
  UINT HitAction(size_t index, LONG x, LONG y) const;
  void OnItemInvoked(UINT_PTR registration) override;
  PLIST_ITEM MutableItem(size_t index) const;
  UINT_PTR Registration(const ListItem* item) const;

  // paint one item to the buffer if this item is on screen
  bool PaintItem(size_t itemIndex);

  // reset state of the item that was hot before
  void ResetHoverState(size_t newHotItemIndex);
  // Cursor management
  void SetLinkCursor();
  void ResetLinkCursor();
  // What a click, key or accessibility client does to a row.
  virtual void ApplyItemAction(size_t index) = 0;
  virtual void SetFocusedIndex(size_t index) { focused_ = index; }
  void ActivateItem(size_t index, UINT action);
  // The same for an accessibility client, without waiting for the host.
  bool InvokeItem(size_t index);

  void PageUp();
  void PageDown();

  // paint all items starting from the specified to the buffer
  bool PaintList(size_t itemIndex, bool checkViewport = true);

  // scroll implementation
  // scroll list to the specified positions up or down
  // return success scroll or not (no more items etc.)
  void ScrollTick();
  bool StartScroll(LONG scrollValue);
  void KillScrollTimer();
  void ResetViewport();
  // What the user sees, captured before rows are removed and restored by the next paint.
  struct Place {
    size_t focus = 0, top = 0;
    int offset = 0, hidden = 0;
    bool exact = false;
  };
  Place CapturePlace() const;
  void RestorePlace(const Place& place);
  void ReindexDisplayedItems();
  void RebuildDisplayedIndices();
  void ResetItemTemplates();
  void CreateItemState(PLIST_ITEM item);

  // scrollbar


  // buffer info
  LONG CanMoveViewport(LONG scrollTo) const;


 protected:  // data
  size_t focused_ = 0;
  size_t restoreTop_ = 0;
  // exact scroll position for the next paint, or -1 to align to restoreTop_
  int restoreOffset_ = -1;
  // HiddenFocusPixels when the buffer was discarded
  int focusHidden_ = 0;
  std::wstring lastUsedFilter;

  UINT_PTR lastRegistration_ = 0;
  // Includes hidden rows and stays independent of the borrowed row's own state.
  std::unordered_map<const ListItem*, UINT_PTR> registrations_;

  // hover items tracking
  size_t lastHotItem;
  size_t lastClickItem;
  UINT pressedAction_ = 0;

  // cursors
  HCURSOR previousCursor;
  HCURSOR linkCursor;

  // colors and fonts
  PaintData paintInfo;
  // fonts of single roles, set by the application
  std::array<DirectFont, TOTAL_FONTS> directFonts_;

  // default list item template
  ListItemTemplate itemTemplate;

  // click mode switch
  bool subitemClickMode;

  // items array and pointers to them
  ITEMS_ARRAY allItems;
  ITEMS_ARRAY filteredItems;
  // always work with items by this pointer
  ITEMS_ARRAY* displayingItemsPtr;
  std::unordered_map<const ListItem*, size_t> displayedIndices;

  UINT_PTR timerId{0};
  LONG scrollValue{0};
  // wheel distance below one pixel, in 1/WHEEL_DELTA pixels
  int64_t wheelRemainder_{0};


  // scrollbar

  ItemsBuffer controlBuffer;
};

class List : public RowView {
 public:
  PLIST_ITEM GetItemByIndex(size_t index) const { return MutableItem(index); }
  void FilterResults(const std::wstring& filter);

  void SetChecked(size_t index, bool checked);
  void ToggleChecked(size_t index);
  void SetCheckForAll(bool checked);
  void RemoveUncheckedItems();

  // subitem click mode or item click mode
  void SetSubitemClickMode(bool subitemClick);
  // set default item template
  bool SetTemplate(UINT templateId, HINSTANCE module = nullptr);
  // Rows are borrowed. Remove an item before destroying its storage while the list is in use.
  // Destroying the list itself never touches the rows, so either may go first.
  // index on success or NOT_AN_INDEX if fail
  size_t AddItem(PLIST_ITEM listItemPtr, bool immediateRepaint = true);
  // remove item
  // total items or NOT_AN_INDEX if fail
  size_t DeleteItem(size_t index, bool immediateRepaint = true);
  size_t DeleteItem(PLIST_ITEM listItemPtr, bool immediateRepaint = true);
  // Remove every row at once. An active filter stays and applies to rows added later.
  void ClearItems();
  // Remove the rows that match, including rows hidden by a filter. Returns how many went.
  // Much faster than DeleteItem for many rows. Like DeleteItem, it keeps the same rows in view and focused.
  size_t RemoveItems(const std::function<bool(const ListItem&)>& remove);
  // reserve items in internal vector
  void ReserveItems(size_t items);
  // Show or hide a template subitem in every row, including rows added later. SetTemplate starts over.
  void SetTemplateSubitemVisibility(UINT subitemId, bool visibility);

 protected:
  void ApplyItemAction(size_t index) override;
};

typedef List* PLIST_CONTROL;
}  // namespace gdi
