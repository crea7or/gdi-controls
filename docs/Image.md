# Image

[`gdi::Image`](../include/gdi/png_image.h) · [Common API](API.md) · [Style](Style.md)

STATIC. Start GDI+ before constructing image data and keep it running until image objects are destroyed.

```cpp
gdi::Image preview;
preview.Attach(parent, 101);
Gdiplus::Bitmap bitmap(32, 32);
{
    Gdiplus::Graphics canvas(&bitmap);
    canvas.Clear(Gdiplus::Color(255, 30, 90, 205));
}
bool loaded = preview.SetImage(&bitmap);
```

SetImage accepts a GDI+ image pointer or encoded PNG bytes and byte count. The pointer overload clones the image. The byte overload decodes it into owned storage. It accepts PNG only, up to 64 megapixels (`MaxPngPixels`). Load other formats with GDI+ and pass the image pointer. Check the result before reporting success. Invalid input leaves the previous image in place.

The painter scales to the entire client area, caches the result by size and composites alpha over surface. Preserve aspect ratio with the bounds. Use DestroyImage followed by RedrawControl to clear the display.

## Accessibility and scaling

Exposes an Image. Assign a short alternative with `SetAccessibleName`. Omit WS_TABSTOP. The image cache follows physical client size after the parent relayout.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
