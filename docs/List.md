# List and text items

[`gdi::List`](../include/gdi/list_control.h) · [Common API](API.md) · [Style](Style.md)

STATIC with SS_NOTIFY and WS_TABSTOP. Leave WS_VSCROLL off. The list draws its own scrollbar.

```cpp
std::deque<gdi::TextItem> rows;
gdi::List list;
list.Attach(parent, 101);
auto style = gdi::Style::Light();
style.rowHeight = 51;
list.SetStyle(style);
rows.emplace_back(L"Amber");
rows.emplace_back(L"Ocean", L"Deep blue");
for (auto& row : rows) list.AddItem(&row, false);
list.FilterResults(L"blue");
list.SetChecked(0, true);
list.RedrawControl();
```

Include `<deque>` for the example. The list borrows stable row addresses. Remove rows before freeing them while the list is in use. Destroying the list never touches its rows, so the list and its storage may be destroyed in either order. Null and duplicate pointers are rejected. AddItem returns an index into all rows or NOT_AN_INDEX. For a filtered view, GetItemCount, GetItemByIndex, GetItemIndexByPtr, SetChecked and DeleteItem(index) use visible indices. GetCheckedItemsCount counts matching check states across all rows, including hidden ones.

To remove many rows, use `ClearItems` or `RemoveItems` with a predicate instead of calling DeleteItem for each one. Both update the list once. `RemoveItems` keeps the scroll position and the current row, like DeleteItem.

```cpp
list.RemoveItems([](const gdi::ListItem& row) { return row.IsChecked(); });
```

`ClearItems` resets the focused row and the scroll position. A filter stays active and applies to rows added later.

A right click sends WM_CONTEXTMENU to the parent, as with other controls.

![List demo in the dark theme](list.png)

## Two-line items

Pass a title and an optional description to [TextItem](../include/gdi/text_item.h). A title alone stays vertically centered. Both forms can share one list and the same fixed row height. The gallery uses 51 logical pixels for a 10-point title and 9-point description. Increase the height for larger fonts. Long lines ellipsize independently.

The title uses the normal list font and becomes bold when a two-line item is checked. The description uses `SECONDARY_FONT`, one point smaller, and `Style::muted`. Checked descriptions use a softer shade of the selection text. The System palette keeps full contrast. To customize the fonts or colors, call `List::SetFont` or `List::SetColor` after styling. They last until the next SetStyle, and a DPI change rescales the fonts. WM_SETFONT replaces all row fonts at once and keeps the second line one point smaller. See [styling](Style.md).

TextItem matches case-insensitive substrings in either line. An empty filter restores all rows. By default, each row click toggles the check state and sends `ItemEvent::Activated` with the visible index. In subitem mode, clicks send an action ID and leave the check state unchanged. Scroll with the wheel, a precision touchpad or the draggable thumb. The wheel distance follows the Windows setting for lines per notch, up to one page. One line is one row.

Style controls rowHeight, padding, surface, text, rowHover, accent, onAccent, scrollWidth, field and muted. The scrollbar uses accent during thumb capture. For custom rows derive from ListItem, override Match and Draw, and use BeforeDraw and AfterDraw for shared background painting. SetTemplate supports resource-based rows. SetRowHeight switches back to fixed-height rows. Rows and right-aligned subitems end where the scrollbar begins.

When drawing custom rows, borrow a font with `HFONT font = data.fonts[NORMAL_FONT];`. The entries in `PaintData::fonts` own their handles and cannot be copied. See [custom painting](Style.md#extending-the-painter) for lifetime rules.

## Changing the row layout

### One or two lines

Use `gdi::TextItem row(L"Report")` for one centered line. Set `row.description = L"Updated today"` to show a second line, or call `row.description.clear()` to return to one. Both lines use single-line drawing, so a newline does not add a third line.

Choose one height for the whole list. Try 32 logical pixels for a single line, 50 for two or 72 for three at 10 points. Use the tallest layout when mixing rows. Set `style.rowHeight` before `SetStyle`, or call `list.SetRowHeight(50)` after styling. For a row already in the list, refresh the cached pixels after changing its text or icon.

```cpp
const auto index = list.GetItemIndexByPtr(&row);
if (index != gdi::NOT_AN_INDEX)
  list.RepaintItem(index, true);
```

Repainting does not rerun an active filter. If the edit affects membership, clear and reapply the filter. This resets the scroll position and focus.

### Add or resize an icon

Derive from `TextItem` to retain its filtering, accessible name and text alignment. Draw the background over the full row, then reserve space in a local rectangle. The buffer can start a row below y = 0, so use the supplied coordinates.

```cpp
struct IconRow : gdi::TextItem {
  using gdi::TextItem::TextItem;
  HICON icon = nullptr;  // Borrowed from the application.
  int iconSize = 32;     // Logical pixels.

  void Draw(gdi::ITEM_DRAW_STRUCT* d) override {
    BeforeDraw(d);
    RECT r = d->paintCoords;
    const int side = (std::min)(LONG(MulDiv(iconSize, d->defaultTemplate.GetCurrentDpi(), 96)),
                                r.bottom - r.top);
    if (icon && side > 0 && r.right - r.left >= side + d->paintData.padding) {
      const int x = r.left + d->paintData.padding;
      const int y = r.top + (r.bottom - r.top - side) / 2;
      DrawIconEx(d->deviceContext, x, y, icon, side, side, 0, nullptr, DI_NORMAL);
      r.left = x + side;
    }
    DrawTextLines(d, r, IsChecked());
    AfterDraw(d);
  }
};
```

Set `row.icon` to another live handle to change the image or to `nullptr` to reclaim the space. Choose a source image close to the target pixel size. Keep the icon alive while the row uses it. Destroy only handles your code owns.

### Three lines

The following helper divides the remaining space into three equal bands. Put it above `IconRow` and replace the call to `DrawTextLines` with `DrawThree(d, r, IsChecked(), text, description, extra);`. Add a public `std::wstring extra;` member to the row. This also works without an icon. Increase the row height if the tallest font does not fit in one band.

```cpp
inline void DrawThree(gdi::ITEM_DRAW_STRUCT* d, RECT r, bool selected,
                      const std::wstring& title, const std::wstring& detail,
                      const std::wstring& extra) {
  using namespace gdi;
  const auto& p = d->paintData;
  r.left += p.padding;
  r.right -= p.padding;
  if (r.left >= r.right) return;
  HDC dc = d->deviceContext;
  const int saved = SaveDC(dc);
  if (!saved) return;
  SetBkMode(dc, TRANSPARENT);
  const LONG height = r.bottom - r.top;
  const std::wstring* lines[] = {&title, &detail, &extra};
  for (int i = 0; i < 3; ++i) {
    RECT band{r.left, r.top + height * i / 3, r.right, r.top + height * (i + 1) / 3};
    HFONT font = p.fonts[i == 0 ? BOLD_FONT : SECONDARY_FONT];
    SelectObject(dc, font);
    const auto ink = i == 0 ? (selected ? SELECTED_FOREGROUND : NORMAL_FOREGROUND)
                            : (selected ? SECONDARY_SELECTED_FOREGROUND : SECONDARY_NORMAL_FOREGROUND);
    SetTextColor(dc, p.colors[ink]);
    DrawTextW(dc, lines[i]->c_str(), -1, &band,
              DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
  }
  RestoreDC(dc, saved);
}
```

Include the extra information in accessibility and filtering. Add these overrides inside the three-line row.

```cpp
std::wstring AccessibleName() const override {
  auto name = TextItem::AccessibleName();
  if (!extra.empty()) name += (name.empty() ? L"" : L", ") + extra;
  return name;
}
bool Match(const std::wstring& query) override {
  return TextItem::Match(query) ||
         (!extra.empty() && FindStringOrdinal(FIND_FROMSTART, extra.c_str(), -1,
                                               query.c_str(), -1, TRUE) >= 0);
}
```

Keep drawing callbacks nonthrowing. See [tree layouts](Tree.md#changing-the-node-layout) for reusing this helper with the tree's indentation and disclosure arrows.

## Rows from a dialog template

SetTemplate lays out rows from a DIALOGEX resource with one STATIC per subitem. Override `ListItem::DrawSubitem` to draw each one. In the resource, SS_SUNKEN makes a subitem visible and SS_NOTIFY makes it clickable. After `SetSubitemClickMode(true)`, a press and release on the same visible, clickable subitem reports its ID. A click on the rest of the row reports zero. Dragging between actions cancels the click.

`SetTemplateSubitemVisibility(id, false)` hides a subitem in every row, including filtered rows and rows added later, and repaints the list. For a single row, call `ListItem::SetSubItemStyle(id, SS_SUNKEN, false)` after adding it to the list, then `RepaintItem`. Both choices survive filtering and DPI changes. Setting a template again starts over.

## Accessibility and scaling

Use Up, Down, Home, End, Page Up and Page Down to move the keyboard cursor. Space and Enter toggle the focused row once per key press. In subitem mode they send the row action with ID zero. `FocusItem` and `GetFocusedIndex` use visible zero-based indices. Filtering resets the cursor. DeleteItem keeps the scroll position and the current row. `ItemBounds` returns client coordinates. ListItem children expose Toggle by default. In subitem mode they expose Invoke, which sends action zero and leaves the check state unchanged. Override `ListItem::AccessibleName` for custom rows. TextItem announces the title and description as one accessible name.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
