# Edit

[`gdi::Edit`](../include/gdi/edit_control.h) · [Common API](API.md) · [Style](Style.md)

Native EDIT with ES_AUTOHSCROLL and WS_TABSTOP. Use Common Controls v6 for cue banners.

```cpp
gdi::Edit query;
query.Attach(parent, 101);
query.SetHintText(L"Search");
query.SetStyle(gdi::Style::Dark());
auto value = query.GetText();
```

The native control handles selection, keyboard input, clipboard and undo. Handle EN_CHANGE on the parent and read GetText. ClearText clears the value. The hint is a native single-line cue banner and never enters the value. Use GetHintText to retrieve the requested hint.

The wrapper subclasses the parent to handle WM_CTLCOLOREDIT and WM_CTLCOLORSTATIC for this HWND only. It sets field, text, horizontal padding and font and restores the original font, horizontal margins and cue banner text on detach. SetFont replaces the font until the next SetStyle. A DPI change rescales it. Windows controls cue banner color and some disabled rendering. Single-line fields center the native editing area vertically using the current font metrics. Text, the cue banner, selection and caret share this area. Changes to the font, height or DPI recalculate the padding. Use the outer window bounds for layout because the client height now represents one line. Allow enough height for the font. Multiline edits retain their full native editing area and top alignment.

## Accessibility and scaling

Call `SetAccessibleName` with the label, such as `Project name`. The native edit retains normal selection, caret and clipboard behavior. UI Automation exposes Value and read-only state. Password values are withheld. Horizontal margins scale in logical pixels.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
