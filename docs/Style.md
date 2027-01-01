# Styling and custom painting

[Overview](../README.md) · [Style declaration](../include/gdi/style.h) · [Application code](../src/style.cpp)

Start with `Style::Light()`, `Style::Dark()` or `Style::System()`. Each control keeps its own copy of the style.

`Style::System()` reads classic Windows colors through `GetSysColor`. These colors can stay light when Windows apps use dark mode. The gallery's **System** option follows the Windows app preference by choosing the light or dark preset. High contrast takes priority and uses `Style::System()`. See [the gallery's theme handling](../examples/gallery.cpp) for how to reapply the palette when settings change.

```cpp
auto base = gdi::Style::Dark();
base.face = L"Segoe UI";
base.pointSize = 11;
base.rowHeight = 38;
base.scrollWidth = 8;
list.SetStyle(base);

auto primary = base;
primary.accent = RGB(150, 230, 192);
primary.hover = RGB(178, 246, 211);
primary.pressed = RGB(113, 208, 164);
primary.onAccent = RGB(10, 40, 32);
primary.radius = 9;
button.SetStyle(primary);
```

To update one property, copy the result of GetStyle(), change the field and call SetStyle again. It updates fonts, brushes, state colors and control-specific paint data, then schedules a redraw. Attachment applies the snapshot again. Low-level setters such as SetForegroundColor and SetFont are immediate overrides and do not rewrite the snapshot. Call them on an attached control after SetStyle, because both SetStyle and attachment reset them.

When the display scale changes, overrides stay. Colors are kept. A font set with SetFont or WM_SETFONT is rescaled from its original size, so pass a height for the current `GetDpi()`. Everything else follows the snapshot at the new scale.

## Paint roles

| Field | Use |
| --- | --- |
| surface, text | Control background and normal caption |
| field | Edit background, progress track and scrollbar track |
| accent, onAccent | Button fill and caption, selected list row and text, checked box and mark, progress fill and links |
| hover, pressed | Button backgrounds and interactive text states |
| rowHover | List row under the pointer |
| muted | Scrollbar thumb and secondary list text |
| border | Frame and unchecked box outlines |
| disabled, disabledText | Disabled button fill and inactive foreground |

Colors are Win32 COLORREF values. Prefer RGB(r,g,b). For a dark window choose contrasting accent and onAccent values. The same accent must remain readable as a link on surface. To change a single role on one control, use its own Style copy. Label and Image use surface for the background, including transparent image pixels.

## Fonts and geometry

| Field | Unit | Use |
| --- | --- | --- |
| face, pointSize, weight | Font name, points and Win32 weight | Text and template fonts |
| padding | Logical pixels | Button caption inset, edit margins and TextItem inset |
| radius | Logical pixels | Button corner radius |
| rowHeight, scrollWidth | Logical pixels | Fixed-height list rows and thumb width |
| checkSize | Logical pixels | Standard check mark box |
| borderWidth | Logical pixels | Frame thickness |

SetBounds uses physical pixels. Convert logical sizes with Px or MulDiv(value, dpi, 96). Leave enough room for larger fonts. Fixed-height lists use rowHeight. Resource-template lists retain template geometry. The list preserves its first visible row when possible. If the focused row was in view, it stays in view after resizing or restyling. Use SetLogicalBounds for coordinates at 96 DPI. It scales each edge independently to prevent gaps at fractional display scales. See the [DPI checklist](Accessibility.md#dpi).

## Extending the painter

Derive a custom item from ListItem and implement Draw. ITEM_DRAW_STRUCT gives the row rectangle, HDC, current PaintData and template. Call BeforeDraw to fill the row based on hover and checked state, save the device context, draw your content, restore it and call AfterDraw. [TextItem](../src/text_item.cpp) is the smallest complete example.

For buffered drawing, derive from `Label` and create `BufferedPaint paint(*this);` in `OnPaint`. Draw only if `paint.memoryContext` is non-null. For direct drawing, derive from `Control` and use `PaintScope paint(*this);` with `paint.hdc`. Both scopes finish painting automatically on return and support `WM_PRINTCLIENT`. Override `PaintsItself()` to return true when a control draws the entire client area. `Label` already does this.

Override `ApplyStyle` for control-specific resources. When `IsRescaling()` is true, rebuild sizes and preserve custom colors. Use `InteractionColor(state, normal, disabled)` to apply hover and pressed colors. Release caches on resize and detachment.

List row fonts belong to `PaintData`. To borrow a handle, use `HFONT font = data.fonts[NORMAL_FONT];`. The array now holds noncopyable font owners, so use an explicit `HFONT` instead of copying an entry with `auto`. Restore the previous font after drawing and never delete a borrowed handle.

## Shared control behavior

The [base control](../include/gdi/base_control.h) handles Windows messages shared by several controls. Use the following checks when adding a control or fixing a regression.

| Problem | Shared behavior | Control-specific check |
| --- | --- | --- |
| A release activates the wrong target | Call `BeginPress(wParam, lParam)` on button down and `EndPress(lParam)` on button up. Stop on a false result. | Match the original link, row and subitem before activating. A double click starts another press. |
| A focus or capture handler disables, detaches or destroys the control | `CancelPress` withdraws pending input. Keep `OnPressCancelled` free of application callbacks. | Clear pending keys, row indices and thumb drags. Send host notifications last. |
| Hover sticks after release, scrolling or a theme change | `EndPress` records the release position. Call `RefreshHover` when content moves under a stationary pointer. | Implement `UpdateHover` for hit testing and `ClearHover` for span, row and cursor cleanup on leave, disable or detach. |
| Text, fonts or hit areas become stale | Use `OnCaptionChanged` and `OnFontReplaced` for changes made through the wrapper or window messages. | Preserve explicit spans. Measure check symbols with their drawing font and recalculate link bounds. |
| Colors or fonts set directly vanish on another monitor | The base color setters ignore calls while `IsRescaling()`. `DirectFont` rescales a font from its original size. | Skip your own color fields in `ApplyStyle` while `IsRescaling()`. |
| Screen and print output differ | Use `PaintScope` or `BufferedPaint` so screen and print requests follow the same drawing path. | Keep native EDIT selection and cue painting intact. Repaint its nonclient padding when the field color changes. |
| Changes made after `SetRedraw(false)` stay invisible | `SetRedraw(true)` repaints the whole control. | None. |
| Keyboard and accessibility actions disagree | Route activation through the same control method for each input path. | List rows toggle by default. Subitem mode invokes action zero from the keyboard and UI Automation. |

See the [control regressions](../tests/controls.cpp) and [accessibility checks](../tests/accessibility.cpp). Native edit restoration, list scroll offsets and the gallery's choice of Windows theme depend on their own window state.

## Live preview

In [the gallery](../examples/gallery.cpp), open **Style lab** and press Tab to reach the weight selector. Use the arrow keys to change the weight or move either slider. Home and End move a slider to its limits.

The host creates a native dropdown list and two trackbars with `ICC_BAR_CLASSES` enabled. Windows draws these controls. In dark palettes the page asks for the dark combo box theme. They belong to the example and require no additional library wrappers.

On `CBN_SELCHANGE` or `WM_HSCROLL`, `StyleLabPage::Update` in [demos.h](../examples/demos.h) copies the current palette, reads the three values and applies the result to one button with `SetStyle`. The size range is 8–14 points. The radius range is 0–19 logical pixels for a 38-pixel-high button. The preview keeps custom metrics when the palette changes. **Restore defaults** rereads the active theme.
