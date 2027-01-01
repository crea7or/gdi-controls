# Progress

[`gdi::Progress`](../include/gdi/progress_control.h) · [Common API](API.md) · [Style](Style.md)

STATIC. No timer or worker thread is created.

```cpp
gdi::Progress progress;
progress.Attach(parent, 101);
progress.SetValue(200, 85);
DWORD total, current;
progress.GetValue(total, current);
```

SetValue takes total first and current second. A positive total clamps the current value to the total. A zero total advances indeterminate stripes on each call. Use a host timer to repeat SetValue(0, 0), then return to a positive total to stop.

The filled region uses accent and the remaining track uses field. SetBounds controls thickness. Post progress from worker threads to the host UI thread.

## Accessibility and scaling

Exposes a read-only ProgressBar. Set a stable accessible name identifying the operation. A positive total exposes an integer percentage through RangeValue. A zero total indicates busy status and omits RangeValue. Leave progress indicators out of the tab order.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
