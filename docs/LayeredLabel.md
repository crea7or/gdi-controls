# Layered label

[`gdi::LayeredLabel`](../include/gdi/layered_static_control.h) · [Common API](API.md) · [Style](Style.md)

STATIC. Text layers share the bounds and font.

```cpp
gdi::LayeredLabel badge;
badge.Attach(parent, 101);
badge.AddLayer(L"ABC", RGB(71,80,96));
badge.AddLayer(L"A", RGB(20,104,173));
```

Layers draw in insertion order at the same origin with transparent text backgrounds. In the example the second layer recolors only the A. The surface and font follow Style. Layer colors are explicit COLORREF values, so rebuild them when switching themes if they depend on the palette.

`ClearLayers()` removes all layers. For consecutive text spans use RichLink instead.

## Accessibility and scaling

Exposes Text with the longest layer as the fallback name. Supply a single readable alternative with `SetAccessibleName` for artistic overlays. All layers share the scaled font.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
