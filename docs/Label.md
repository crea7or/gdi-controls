# Label

[`gdi::Label`](../include/gdi/static_control.h) · [Common API](API.md) · [Style](Style.md)

STATIC. Add SS_CENTERIMAGE for a vertically centered line, SS_CENTER or SS_RIGHT for horizontal alignment.

```cpp
gdi::Label caption;
caption.Attach(parent, 101);
caption.SetText(L"Project name");
auto s = caption.GetStyle();
s.weight = FW_SEMIBOLD;
caption.SetStyle(s);
```

The buffered painter uses text, surface, disabledText, face, pointSize and weight. Use the wrapper's SetText to update both the caption and the cached drawing text. Without SS_CENTERIMAGE, allow enough height for wrapping. Text is literal, so `R&D` needs no escaping and an ampersand never underlines a shortcut key. This applies to every painted control.

`SetIcon(icon)` borrows an HICON. Keep it valid until replaced and request a redraw after changing it. Pass nullptr to resume drawing text.

## Accessibility and scaling

Exposes Text and uses the caption for its name. Leave ordinary captions out of the tab chain. Give the associated input an explicit name as well.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
