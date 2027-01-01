# Link

[`gdi::Link`](../include/gdi/link_control.h) · [Common API](API.md) · [Style](Style.md)

STATIC with SS_NOTIFY, SS_CENTERIMAGE and WS_TABSTOP.

```cpp
gdi::Link reset;
reset.Attach(parent, 101);
reset.SetText(L"Reset");
reset.SetStyle(gdi::Style::Dark());
```

A link uses the accent color normally and an underlined font while hovered or pressed. Its state colors come from hover, pressed and disabledText. The hand cursor is managed by the control.

A click, Enter or Space posts WM_COMMAND with BN_CLICKED. The host decides what to do. No URL is opened automatically. As with a [button](Button.md), the press and the release must both happen on the link.

## Accessibility and scaling

Exposes Hyperlink and Invoke. Use action-oriented text and WS_TABSTOP. The focused link remains keyboard accessible without a focus frame.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
