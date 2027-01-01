# Tree

[`gdi::TreeControl`](../include/gdi/tree_control.h) · [Common API](API.md) · [Style](Style.md)

STATIC with SS_NOTIFY and WS_TABSTOP. Leave WS_VSCROLL off. The tree draws its own scrollbar.

![Tree demo with folders, icons and two-line labels](gallery.png)

```cpp
// The tree borrows icons. Use your own in an application.
HICON folder = LoadIcon(nullptr, IDI_APPLICATION);
HICON file = LoadIcon(nullptr, IDI_INFORMATION);

gdi::TreeControl tree;
tree.Attach(parent, 101);
tree.SetAccessibleName(L"Project files");
auto style = gdi::Style::Dark();
style.rowHeight = 54;
tree.SetStyle(style);
tree.SetNodes({
    {0, L"Project", L"Desktop application", folder, true},
    {1, L"Source", L"Implementation", folder},
    {2, L"main.cpp", L"Entry point", file},
    {1, L"README.md", L"Instructions", file},
});
```

Each node has a depth, a title, a detail line, an icon, its initial expansion and an optional icon for the expanded state. See `TreePage` in the [gallery](../examples/demos.h) for a complete example that loads the Windows folder and file icons.

The tree shares painting, scrolling and DPI handling with the [list](List.md). To write a helper that works with both, take a `gdi::RowView&`. Only `gdi::List` accepts your own row objects and filters.

## Data and lifetime

Supply the nodes in preorder. Depth zero starts a root. A depth increase of one starts a child. A decrease returns to an ancestor's level. Multiple roots are allowed. A missing parent makes `SetNodes` return false and leaves the previous tree intact. Pass an empty vector to clear it.

The control owns the strings and borrows the optional HICON handles until the next successful replacement or destruction. The expanded icon falls back to the regular icon. The default row is 54 logical pixels high with a 36-pixel icon. Set the row height when applying a shared style and allow more space for large fonts. Use `SetFont` with `BOLD_FONT` and `SECONDARY_FONT` to customize the two lines.

## Changing the node layout

### One or two lines and different icons

Leave `detail` empty for a vertically centered bold title. Supply a nonempty string for a smaller second line. Each line truncates independently. All nodes use the same height, including nodes without icons. Set the height for the tallest combination of text and icon.

```cpp
auto layout = tree.GetStyle();
layout.rowHeight = 52;  // Try 36 for a compact, single-line tree.
layout.padding = 8;     // Gap before the text and margin at the right.
tree.SetStyle(layout);

// folderIcon, openFolderIcon and fileIcon are icons that your application owns.
std::vector<gdi::TreeNode> nodes{
    {0, L"Project", L"", folderIcon, true, openFolderIcon},
    {1, L"Readme", L"Getting started", fileIcon},
    {1, L"Notes", L""},  // No icon
};
tree.SetNodes(nodes);
```

The fields are depth, title, detail, regular icon, initial expansion and expanded icon. Only branches use the expanded icon. Omit it to keep the same image in both states. Omit both icons to move the text left. The disclosure column stays reserved on leaves. The painter scales the image to the smaller of 36 logical pixels and the row height. Loading a larger image alone changes its resolution.

To update a title or icon, keep the input vector and resubmit it. `SetNodes` replaces the whole model and resets the visible position. For unchanged node order and hierarchy, copy the current expansion and selection first.

```cpp
const auto selected = tree.NodeAt(tree.GetFocusedIndex());
for (size_t i = 0; i < nodes.size(); ++i)
  nodes[i].expanded = tree.IsExpanded(i);
nodes[1].icon = replacementIcon;
nodes[1].detail.clear();  // Switch this node to one line.
if (tree.SetNodes(nodes)) {
  const auto index = tree.VisibleIndex(selected);
  if (index != gdi::NOT_AN_INDEX)
    tree.FocusItem(index);
}
```

Keep the old handles alive until replacement succeeds. When reordering or inserting nodes, track identity in the application and remap the indices. Use the gallery's [TreePage](../examples/demos.h) for an example of owning shell icons.

### Three lines and custom spacing

`TreeControl` is final and owns its private row type. Its public API supports one or two lines. A third line, an independent icon size or a different indentation step requires a library change. To customize a local build, follow these steps.

1. Append `std::wstring extra;` after `expandedIcon` in [TreeNode](../include/gdi/tree_control.h). Keeping it last lets existing aggregate initializers omit it. Rebuild the library and all consumers together because the structure size changes.
2. In [TreeControl::Row](../src/tree_control.cpp), declare `std::wstring extra;` after `expanded` and append `extra(std::move(n.extra))` to the constructor's initializer list. Copy the [three-line helper](List.md#three-lines) above the row definition and its `AccessibleName` override inside the row.
3. In `Row::Draw`, replace the final `if (r.left < r.right)` and its text call with the block below. Use the adjusted `r` so text clears the arrow and icon. Keep the surrounding DC save, clipping and restore.

```cpp
if (r.left < r.right) {
  if (extra.empty())
    DrawTextLines(d, r, true);
  else
    DrawThree(d, r, IsChecked(), text, description, extra);
}
```

4. Set `layout.rowHeight = 72` before applying the style. Supply the third line as the last field, for example `{1, L"Report", L"PDF document", fileIcon, false, nullptr, L"Updated today"}`. An empty detail leaves the middle band empty.
5. For a larger icon, change `tree.Px(36)` in the `side` calculation to `tree.Px(48)`. Keep the height clamp and advance the text by the actual icon width. To align labels with and without icons, compute and reserve that width for every row and guard only the `DrawIconEx` call with the image check. The `tree.Px(20)` step controls both indentation and the arrow column. Adjust the narrow-window reserve of `tree.Px(130)` if you enlarge either.

Check the result with a narrow window, a long title, both expansion states and higher DPI. For an application-defined row painter without modifying the library, see [custom list rows](List.md#changing-the-row-layout).

## Navigation and events

- Node IDs are zero-based positions in the input vector. They stay stable until replacement. Use them with `ParentNode`, `HasChildren`, `IsExpanded` and `SetExpanded`.
- `GetItemCount`, `FocusItem`, `GetFocusedIndex` and `ItemEvent::index` refer to visible rows. Convert with `NodeAt` and `VisibleIndex`. A hidden node has visible index `gdi::NOT_AN_INDEX`.
- A click, Enter or Space activates a row and sends [ItemEvent](API.md). A branch toggles before notification. Left collapses or moves to the parent. Right expands or moves to the first child. Up, Down, Home, End and page keys move through visible rows.
- Collapsing a branch preserves its descendants' expansion states and moves a hidden selection to the closest visible ancestor. `ExpandAll()` opens all branches and `ExpandAll(false)` closes them all.
- Use `SetNodes` for structural changes. The control manages its own rows.
- `GetItemByIndex(index)` returns a read-only row through the tree and `RowView`. Use `FocusItem` to change the selected row.
- One row is always selected unless the tree is empty. It is the focused row, and `IsChecked(index)` reports it immediately, even before repainting.

## Accessibility and scaling

Exposes Tree with nested TreeItem children. Each has ExpandCollapse, Invoke and its level, and announces when it opens or closes. The title and detail line form one accessible name. Give the tree its own name with `SetAccessibleName`.

MSAA presents the visible rows as a flat outline. The value of a row is its level, starting at zero for roots. Clients can use `SELFLAG_TAKESELECTION` to select a row without moving keyboard focus, or combine it with `SELFLAG_TAKEFOCUS`.

Row height, indentation and icons scale with DPI. Very deep levels stop indenting when the tree is narrow, so the arrow and the start of the title stay visible.

[Keyboard and accessibility guide](Accessibility.md)

The first snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction.
