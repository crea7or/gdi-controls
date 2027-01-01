# Check box

[`gdi::CheckBox`](../include/gdi/composite_checkbox_control.h) · [Common API](API.md) · [Style](Style.md)

STATIC with SS_NOTIFY, SS_CENTERIMAGE and WS_TABSTOP. Each attachment reads the window caption unless you supplied your own text or pieces.

```cpp
gdi::CheckBox enabled;
enabled.Attach(parent, 101);
enabled.SetText(L"Enable preview");
enabled.SetChecked(true);
bool showPreview = enabled.IsChecked();
```

Clicking the box or plain caption, or pressing Space, toggles the value. A changed value posts WM_COMMAND with CheckBox::CheckChanged and the child HWND, including changes from SetChecked. As with a [button](Button.md), a click or key needs both its press and its release on the control. Repeating the same value sends nothing.

The default mark uses checkSize, border, accent, onAccent and disabledText. For a glyph-based mark, SetCheckSymbol and SetCheckFont provide low-level overrides. They survive SetStyle, and the font is rescaled when the DPI changes. Custom symbols use text and disabledText until you set their colors with SetCheckFrontColor and SetCheckFrontSelectedColor. RichLink pieces can add an independent action to the caption.

## Accessibility and scaling

Exposes CheckBox and Toggle. Enter or Space toggles the box when it has focus. With linked text, press Right to reach the first link, then Left or Home to return to the box. Margins and the standard check glyph scale with DPI.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
