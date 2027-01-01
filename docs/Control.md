# Attaching a control

[`gdi::Control`](../include/gdi/base_control.h) · [Common API](API.md) · [Style](Style.md)

An existing child window on its owning UI thread. The wrapper is noncopyable and borrows the HWND.

```cpp
gdi::Control control;
if (!control.Attach(parent, 101)) return;
control.SetStyle(gdi::Style::Dark());
control.SetBounds(16, 24, 220, 32);
control.SetEnabled(true);
```

Use `Attach(HWND)` or `Attach(parent, id)`. Check the result. Reattaching detaches the previous subclass. `Detach()` and window destruction clear the attachment. Destroying the C++ object leaves the HWND alive. Keep one wrapper per HWND and avoid moving the wrapper in memory.

Use `GetWindow()`, `IsAttached()`, `Show(bool)`, `SetEnabled(bool)`, `SetText()`, `GetText()` and `RedrawControl()`. Bounds are physical parent-client pixels. Convert logical sizes with `Px()`. Attach before setting content. `SetStyle()` can also be called before attachment.

For a new control, override `ApplyStyle` and the required message handlers. Forward unhandled messages through the base class. Avoid reusing the library's messages starting at WM_APP + 0x540. Derived classes that own other subclasses or handles must release them during detachment and destruction.

## Accessibility and scaling

Use `SetLogicalBounds(x,y,width,height)` for coordinates at 96 DPI. `GetDpi()` reports the current scale. `UpdateDpi(dpi)` supports hosts with explicit DPI delivery. Set a stable name with `SetAccessibleName`. An empty override restores automatic naming.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
