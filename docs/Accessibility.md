# Keyboard, scaling and accessibility

[Integration](API.md) · [Styles](Style.md) · [Gallery](../examples/gallery.cpp)

## Host checklist

- Initialize COM on the window thread as an STA. The gallery calls OleInitialize before creating controls and OleUninitialize after destroying them. Keep the message pump responsive.
- Put WS_TABSTOP on interactive children in logical creation order. Give painted interactive statics SS_NOTIFY. Keep labels, decorative images, progress indicators and frames outside the tab chain. Use a dialog manager or implement Tab and Shift+Tab using GetNextDlgTabItem.
- Restore the focus when the window becomes active again. Windows gives it to the top-level window, which has no use for it. Save `GetFocus()` on WM_ACTIVATE with WA_INACTIVE and set it again on WM_SETFOCUS, as in the [quick start](../README.md#quick-start).
- Call SetAccessibleName on inputs, groups, lists, images and progress indicators. Use short, stable labels. For example, name an edit “Project name” and leave its typed text in the value. An empty override restores the default. Supply meaningful names for custom list rows.
- Use Style::System when high contrast is active. Handle WM_SETTINGCHANGE and WM_SYSCOLORCHANGE, as in the gallery. Reapply the palette when system colors change.

## Keyboard

The library draws no focus rectangles. Tab navigation, keyboard activation, the native edit caret and accessibility focus events remain active. To make keyboard position visible, hosts can change a caption color or background on focus changes. In lists, keep the focused row distinct from checked rows. `MarkedList` and `MarkedRow` in the [gallery demos](../examples/demos.h) draw a small bar on the current row. For native controls in the gallery, the host requests hidden focus rectangles through Windows UI state.

| Target | Keys | Result |
| --- | --- | --- |
| Gallery | Tab and Shift+Tab | Move between enabled visible tab stops |
| Button and Link | Enter or Space | Invoke when the key is released |
| CheckBox | Enter or Space | Toggle the box or invoke the focused link |
| RichLink and linked check boxes | Arrows, Home, End | Move within the single tab stop |
| TreeControl | Left, Right | Collapse or move to the parent, expand or move to the first child |
| TreeControl | Numpad + and - | Expand or collapse the focused branch |
| TreeControl | Up, Down, Page Up, Page Down, Home, End | Move through the visible rows |
| TreeControl | Enter or Space | Toggle the branch or activate the leaf |
| List | Up, Down, Page Up, Page Down, Home, End | Move the focused row without changing check states |
| List | Enter or Space | Activate the focused row once per press |
| Edit | Standard Windows editing shortcuts | Edit, select, copy, paste and undo |

Mouse and keyboard activation use the same host notifications. In a tree the selection follows the focused row. A list row's check mark and keyboard focus are independent. Filtering and ClearItems reset the focus index. DeleteItem, RemoveItems and RemoveUncheckedItems keep the same row focused, or move to its neighbor if that row was deleted. Query the index again after changing the data.

## DPI

Select per-monitor v2 awareness before creating windows. In WM_DPICHANGED apply the suggested top-level rectangle. Reflow children on WM_SIZE from the original 96-DPI design, avoiding cumulative scaling. Use physical SetBounds for pixel measurements or SetLogicalBounds for design coordinates. During the parent's monitor transition, compute edges using the new host DPI if children's WM_DPICHANGED_AFTERPARENT messages are still pending.

Each wrapper stores its current DPI and synchronizes on attachment and WM_DPICHANGED_AFTERPARENT. UpdateDpi is available for explicit scale delivery and tests. Fonts use points. Padding, radius, check size, checkbox offsets, border width, scroll width and fixed list heights use logical pixels. Layout remains host-owned. Make room for the largest font.

## Provider behavior

The library handles WM_GETOBJECT and exposes Microsoft Active Accessibility (MSAA) and Windows UI Automation. Do not intercept that message without passing it through the subclass chain. The native edit retains its MSAA implementation, with an optional accessible name annotation. The Windows UI Automation provider exposes Value, respects disabled and read-only state, and withholds protected text.

| Wrapper | Automation role | Pattern or content |
| --- | --- | --- |
| Button | Button | Invoke |
| Link, RichLink | Hyperlink | Invoke, with separate children for rich actions |
| CheckBox | CheckBox | Toggle, with linked child actions when present |
| TreeControl | Tree | Nested TreeItem children with ExpandCollapse, Invoke and Level |
| List | List | ListItem children with Toggle for checkable rows or Invoke in subitem mode |
| Edit | Edit | Value |
| Progress | ProgressBar | Read-only RangeValue for determinate progress, status otherwise |
| Label, LayeredLabel | Text | Caption or longest layer |
| Image | Image | Supplied alternative name |
| Frame | Group | Named background, contents remain HWND siblings |

MSAA child IDs start at one. CHILDID_SELF addresses the wrapper. UI Automation clients should reacquire row and link elements after a structure change. Retained elements become unavailable after detachment. The providers send focus, state, name, value and structure notifications. Checkable rows use Toggle rather than a single-selection model. UI Automation TextPattern, virtualized row retrieval and an automatic tab manager are outside the current implementation.

## Verification

Run CTest from the [build instructions](../README.md#tests) on an interactive Windows desktop. The accessibility executable checks MSAA roles, state, action, focus, hit testing, detachment and simulated scale changes. It also checks the UI Automation Invoke and Toggle patterns when switching list modes. The PowerShell 7 automation test launches a second process and exercises UI Automation patterns in the gallery.

Before release, move a real window between displays at different scales, check the high-contrast system palette, and use Narrator to verify names, editing, row announcements and focus after filtering. Simulated DPI and API tests cannot verify speech or monitor transitions.
