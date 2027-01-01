# Integration and API conventions

[Overview](../README.md) · [Base control](Control.md) · [Style](Style.md)

## Host responsibilities

The [quick start](../README.md#quick-start) is a complete program that follows these steps.

Target Windows 10 version 1703 or later with Unicode, C++17 and a current Windows SDK. The CMake target exports the public include path, Unicode definitions, language standard and Windows link dependencies. For direct source integration compile all source files in `src`, add `include` and `include/gdi` to the compiler search path and define UNICODE and _UNICODE. Link comctl32, gdiplus, msimg32, ole32, oleacc, oleaut32, uuid, uiautomationcore, user32 and gdi32. Include `<gdi/controls.h>` in your application.

1. Initialize the UI thread with `OleInitialize(nullptr)` and balance successful initialization with `OleUninitialize()` after window teardown. Select per-monitor v2 DPI awareness before creating any HWNDs. Use the application manifest or SetProcessDpiAwarenessContext.
2. Enable Microsoft.Windows.Common-Controls version 6 in the executable manifest. The MSVC pragma in [gallery.cpp](../examples/gallery.cpp) is one option. Call InitCommonControlsEx with ICC_STANDARD_CLASSES and check the result.
3. For Image, initialize GDI+ first. Include objidl.h and gdiplus.h when constructing GDI+ objects. Destroy wrappers and images before GdiplusShutdown.
4. Create the host and children. Use STATIC for painted controls and EDIT for Edit. Add SS_NOTIFY for interactive statics and WS_TABSTOP for keyboard focus. Use WS_CLIPCHILDREN on the parent and WS_CLIPSIBLINGS for overlapping siblings.
5. Store wrappers in the owning window's state. Attach each on the UI thread, set its style and populate it. Layout with SetBounds on WM_SIZE. Use normal Win32 message dispatch and provide tab traversal, as in the gallery.
6. Detach or destroy wrappers before reusing their HWNDs. WM_NCDESTROY detaches automatically. Detach leaves the child window alive. A wrapper never owns the message loop.

## API conventions

All controls use the same names for the same operations.

| Operation | Public API |
| --- | --- |
| Bind / unbind | Attach, IsAttached, GetWindow, Detach |
| Appearance | SetStyle, GetStyle, Px |
| Placement and state | SetBounds, Show, SetEnabled, IsEnabled |
| Text | SetText, GetText |
| Check state | SetChecked, IsChecked |
| Rows | AddItem, FilterResults and RemoveItems for List, SetNodes and SetExpanded for TreeControl |
| Progress | SetValue, GetValue |
| Redraw | RedrawControl, SetRedraw |

The wrapper and HWND stay on the same thread. Keep list item addresses stable and owned by the caller. Images are copied. HICON handles passed to Label and TreeControl are borrowed. Pass external font handles only if you can maintain their lifetime.

## Notifications

For WM_COMMAND route by LOWORD(wParam) and HIWORD(wParam). The child HWND is in lParam. Button and Link post BN_CLICKED. CheckBox posts CheckChanged when the value changes. Edit retains native notifications such as EN_CHANGE. Ignore unrelated static notifications.

RichLink, List and TreeControl send WM_NOTIFY synchronously. Read the event only for the duration of the call. Copy required values if you queue work. When an accessibility client invokes an item, the event arrives from the message queue instead, so the client does not wait for your handler. The control drops the event if the row or link is removed or replaced, or if the HWND attachment ends before delivery.

Notifications go to the current parent, also after SetParent.

```cpp
case WM_NOTIFY: {
    auto* header = reinterpret_cast<const NMHDR*>(lParam);
    if (header && header->code == gdi::ItemEvent::Activated) {
        const auto& e = *reinterpret_cast<const gdi::ItemEvent*>(lParam);
        // header->idFrom identifies the child.
        // e.index is the visible row or span, e.action is its action ID.
        return 0;
    }
    break;
}
```

The optional SetReportOnHover feature posts MOUSE_OVER_CONTROL with the control ID and a Boolean hover state. Reserve the three application message values starting at WM_APP + 0x540 used by this library.

## Exceptions

Overrides such as `Draw`, `Match`, `OnPaint` and `ApplyStyle` can run inside a window procedure, and an exception must not cross into Windows. Catch exceptions in the override. One that escapes from a message handler ends the program. When you call `AddItem`, `FilterResults` or `RemoveItems` yourself and `Match` or the predicate throws, the exception reaches you and the rows in the list stay as they were.

## Windows accessibility

See [keyboard and accessibility](Accessibility.md) for focus movement, names, events, UI Automation patterns and Microsoft Active Accessibility. The host owns tab traversal, top-level layout and choosing a high-contrast palette.
