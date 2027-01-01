# Button

[`gdi::Button`](../include/gdi/rect_button_control.h) · [Common API](API.md) · [Style](Style.md)

STATIC with SS_NOTIFY, SS_CENTERIMAGE and WS_TABSTOP.

```cpp
gdi::Button run;
run.Attach(parent, 101);
run.SetText(L"Build");
auto s = gdi::Style::Light();
s.radius = 9;
s.accent = RGB(17, 103, 82);
run.SetStyle(s);
run.SetBackgroundProgress(70);
```

The fill uses accent, hover, pressed and disabled colors. The caption uses onAccent or disabledText. Padding limits the single-line caption. The radius is in logical pixels. Keyboard focus does not draw a frame.

`SetBackgroundProgress(percent)` fills a fraction of the button. Values above 100 clamp to 100. Use `GetBackgroundProgress()` to query it. Set 100 for a normal button.

A click, Space or Enter posts WM_COMMAND with BN_CLICKED and the child HWND. Filter by notification code as well as control ID because a static can also send enable or disable notifications.

An action needs a press and a release on the same control. Drag out before releasing the mouse to cancel. Losing focus or disabling the control also cancels.

## Accessibility and scaling

Exposes the Button role and Invoke pattern. Use the caption as the name or call `SetAccessibleName` for an icon-only action.

[Keyboard and accessibility guide](Accessibility.md)

The snippet assumes a live parent and child ID 101. Keep the wrapper alive for the lifetime of the interaction. See the [gallery demos](../examples/demos.h) for setup and message routing.
