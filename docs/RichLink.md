# Rich link

[`gdi::RichLink`](../include/gdi/composite_link_control.h) · [Common API](API.md) · [Style](Style.md)

A single-line STATIC with SS_NOTIFY, SS_CENTERIMAGE and WS_TABSTOP.

```cpp
gdi::RichLink help;
help.Attach(parent, 101);
help.AddPiece(L"Read the ");
help.AddPiece(L"guide", 42);
help.AddPiece(L" first.");
```

AddPiece copies the text. Omitting the action or passing MAXDWORD adds a plain span. An actionable span uses accent, hover and pressed. Plain spans use text. Use `ClearPieces()` to rebuild the line. `SetText()` replaces it with one plain piece. Use `AttachWithText()` to start with an existing HWND caption.

Use `AddPiece` in derived RichLink and CheckBox classes so each link receives a unique registration ID for queued accessibility activation.

Pressing and releasing on the same actionable span sends a synchronous WM_NOTIFY with ItemEvent::Activated. For the example, index is 1 and action is 42. The entire line occupies one tab stop.

## Accessibility and scaling

The control and actionable spans expose Hyperlink and Invoke. Use Left/Right or Up/Down to move between actions and Home/End to jump to the first/last. Enter or Space activates the focused span. `FocusAction` numbers actionable spans starting at one. `ActionPiece` maps that position to the zero-based index among all pieces. For example, `FocusAction(1)` focuses “guide” above, and activating it sends action code 42.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
