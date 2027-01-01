# Frame

[`gdi::Frame`](../include/gdi/frame_control.h) · [Common API](API.md) · [Style](Style.md)

A background STATIC sibling placed behind its contents. Give all overlapping siblings WS_CLIPSIBLINGS.

```cpp
gdi::Frame panel;
panel.Attach(parent, 101);
auto s = panel.GetStyle();
s.border = RGB(140,161,185);
s.borderWidth = 2;
panel.SetStyle(s);
SetWindowPos(panel.GetWindow(), HWND_BOTTOM, 0,0,0,0,
             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
```

The control fills the interior with surface and paints an inset rectangular border. The frame does not reparent other controls or provide layout. Position siblings in the same parent coordinates. The gallery creates frames last so the content remains above them.

## Accessibility and scaling

Exposes a Group. Give it a short name and omit WS_TABSTOP. Content HWNDs remain siblings in the accessibility tree. Border thickness follows the current scale.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
