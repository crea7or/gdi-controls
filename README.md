# GDI Controls

**Old but good.** GDI has drawn Windows applications for decades, and every Windows PC still ships with it. GDI Controls is a small C++17 library that gives it a modern look: flat themes, dark mode, rounded buttons, crisp scaling on high-DPI monitors, smooth lists and trees, and screen reader support.

There is no runtime to install, no markup language and no framework to adopt. Each control attaches to a child window you already have, so it fits a new tool or a twenty-year-old Win32 program equally well.

![Tree demo in the light theme](docs/gallery.png)

[Download the v0.0.1 gallery for Windows x64](https://github.com/crea7or/gdi-controls/releases/download/v0.0.1/gdi-controls-gallery-v0.0.1-windows-x64.zip) · [Release notes](https://github.com/crea7or/gdi-controls/releases/tag/v0.0.1) · [Quick start](#quick-start) · [Documentation](#documentation)

## Why choose GDI today

| | |
| --- | --- |
| **Small** | The gallery with 14 demos, icons and a picture is one x64 executable under 450 KiB, built with the static C++ runtime and link-time optimization. |
| **Nothing to deploy** | The library links statically and uses only DLLs that are part of Windows 10 and 11. Link the C++ runtime statically too, and your program is one file. |
| **Yours to control** | You keep the message loop, the windows and the layout. Move one dialog at a time and leave the rest of the program alone. |
| **Modern where it counts** | Per-monitor v2 DPI, light and dark palettes, high contrast, buffered painting, touchpad scrolling, keyboard navigation, UI Automation and MSAA are built in. |
| **Easy to read and change** | Plain C++ classes over documented Win32 calls, under the MIT license. |

**A good match for** utilities, installers, tray and configuration tools, in-house software, plug-in windows and existing Win32 code that needs a fresh look.

### A thin wrapper that saves work

GDI Controls is only a wrapper. You can do everything it does with plain GDI and the Win32 API, and mix your own GDI code with it at any time. The library takes care of the tedious parts: buffered painting, hover and press states, keyboard input, DPI changes, scrolling and accessibility.

**It also helps when you build apps with an LLM.** The model writes a few lines against a small, consistent API instead of hundreds of lines of window procedures, which leaves you less code to review and debug. Point it to the [quick start](#quick-start) and the [control pages](#controls).

### See it in a larger app

The [gallery](#explore-the-gallery) shows each control on its own. For a more complex example, see [gitdesktop](https://github.com/crea7or/gitdesktop), a Git client written with native Windows controls.

### When to choose something else

GDI Controls has no animation, GPU effects, automatic layout, rich text editing or visual designer, and it runs only on Windows. It is also a young library at version 0.0.1, so the API can still change.

If you want GPU rendering and prefer to stay in C++, try these ports of the Rust GPUI family. They are early versions too.

| Project | What it is |
| --- | --- |
| [gpui-cpp](https://github.com/crea7or/gpui-cpp) | C++20 port of GPUI, the UI framework from the Zed editor, on Direct3D 11 and DirectWrite |
| [gpuikit-cpp](https://github.com/crea7or/gpuikit-cpp) | C++20 port of GPUI Kit, with controls, text editing, Markdown and virtualized message lists |
| [gpuicn-cpp](https://github.com/crea7or/gpuicn-cpp) | More UI controls for GPUI Kit |

## Controls

| Control | What it gives you |
| --- | --- |
| [Button](docs/Button.md) | Rounded, themed push button with an optional progress fill |
| [CheckBox](docs/CheckBox.md) | Scalable check mark, with links inside the caption if you want them |
| [Edit](docs/Edit.md) | The native edit control with theme colors, a hint and centered text |
| [Label](docs/Label.md) | Flicker-free text or an icon |
| [LayeredLabel](docs/LayeredLabel.md) | Several colored texts on top of each other |
| [Link](docs/Link.md) | Text that acts like a button |
| [RichLink](docs/RichLink.md) | A sentence with several links in one tab stop |
| [List](docs/List.md) | Filtering, check marks, one or two lines per row, custom rows and a slim scrollbar |
| [TreeControl](docs/Tree.md) | Expandable branches with icons and two-line labels |
| [Progress](docs/Progress.md) | Determinate and indeterminate progress |
| [Image](docs/Image.md) | PNG and GDI+ images with transparency |
| [Frame](docs/Frame.md) | A themed background that groups other controls |

All of them share one [Style](docs/Style.md) with colors, fonts and sizes, and each can have its own copy.

| List with 5,000 rows, dark theme | Style lab |
| --- | --- |
| ![Dark list demo with colored build states](docs/list.png) | ![Style lab with live button preview](docs/style-lab.png) |

## Quick start

Add the library to your CMake project. From your application project root, run

```powershell
git clone https://github.com/crea7or/gdi-controls.git
```

```cmake
add_subdirectory(gdi-controls)
add_executable(hello WIN32 hello.cpp)
target_link_libraries(hello PRIVATE gdi::controls)
```

This is a complete program with a dark theme, keyboard navigation and DPI scaling.

```cpp
#include <gdi/controls.h>
#include <commctrl.h>
#include <ole2.h>

// Selects the Common Controls version that the edit hint needs.
#pragma comment(linker, "\"/manifestdependency:type='win32' \
name='Microsoft.Windows.Common-Controls' version='6.0.0.0' \
processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

enum { Name = 101, Greeting = 102 };  // The button is IDOK, so Enter works in the edit too.

struct Ui {
  gdi::Edit name;
  gdi::Button hello;
  gdi::Label greeting;
  HWND focus = nullptr;
};

void Create(Ui& ui, HWND window) {
  auto child = [&](const wchar_t* type, DWORD style, int id) {
    return CreateWindowW(type, L"", WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, window,
                         reinterpret_cast<HMENU>(INT_PTR(id)), nullptr, nullptr);
  };
  ui.name.Attach(child(L"EDIT", WS_TABSTOP | ES_AUTOHSCROLL, Name));
  ui.hello.Attach(child(L"STATIC", WS_TABSTOP | SS_NOTIFY | SS_CENTERIMAGE, IDOK));
  ui.greeting.Attach(child(L"STATIC", SS_CENTERIMAGE, Greeting));

  const auto style = gdi::Style::Dark();
  ui.name.SetStyle(style);
  ui.hello.SetStyle(style);
  ui.greeting.SetStyle(style);
  ui.name.SetHintText(L"Your name");
  ui.name.SetAccessibleName(L"Your name");
  ui.hello.SetText(L"Say hello");
}

void Layout(Ui& ui, HWND window) {
  const int dpi = int(GetDpiForWindow(window));
  auto put = [&](gdi::Control& control, int x, int y, int width, int height) {  // Sizes at 96 DPI.
    control.SetBounds(MulDiv(x, dpi, 96), MulDiv(y, dpi, 96), MulDiv(width, dpi, 96), MulDiv(height, dpi, 96));
  };
  put(ui.name, 20, 20, 220, 34);
  put(ui.hello, 252, 20, 110, 34);
  put(ui.greeting, 20, 66, 342, 28);
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM w, LPARAM l) {
  auto* ui = reinterpret_cast<Ui*>(GetWindowLongPtrW(window, GWLP_USERDATA));
  switch (message) {
    case WM_CREATE:
      ui = static_cast<Ui*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
      SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(ui));
      Create(*ui, window);
      Layout(*ui, window);
      return 0;
    case WM_COMMAND:
      if (LOWORD(w) == IDOK && HIWORD(w) == BN_CLICKED)
        ui->greeting.SetText(L"Hello, " + ui->name.GetText() + L"!");
      return 0;
    // Remember the focused control while another window is active.
    case WM_ACTIVATE:
      if (LOWORD(w) == WA_INACTIVE && IsChild(window, GetFocus()))
        ui->focus = GetFocus();
      break;
    case WM_SETFOCUS:
      SetFocus(ui->focus ? ui->focus : ui->name.GetWindow());
      return 0;
    case WM_DPICHANGED: {
      const auto& r = *reinterpret_cast<const RECT*>(l);
      SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_SIZE:
      Layout(*ui, window);
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(window, message, w, l);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  if (FAILED(OleInitialize(nullptr)))
    return 1;
  const INITCOMMONCONTROLSEX common{sizeof(common), ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&common);

  const HBRUSH background = CreateSolidBrush(gdi::Style::Dark().surface);
  WNDCLASSW type{};
  type.lpfnWndProc = WindowProc;
  type.hInstance = instance;
  type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  type.hbrBackground = background;
  type.lpszClassName = L"Hello";
  RegisterClassW(&type);
  {
    Ui ui;  // Outlives the window.
    const int dpi = int(GetDpiForSystem());
    const HWND window = CreateWindowW(type.lpszClassName, L"Hello", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                      CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(400, dpi, 96), MulDiv(150, dpi, 96),
                                      nullptr, nullptr, instance, &ui);
    ShowWindow(window, show);
    SetFocus(ui.name.GetWindow());
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
      if (!IsDialogMessageW(window, &message)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
      }
    }
  }
  DeleteObject(background);
  OleUninitialize();
  return 0;
}
```

Three rules cover most of the library.

1. Create a STATIC or EDIT child window, attach a control to it and apply a style.
2. Keep the control object alive while the window uses it, and stay on the window's thread.
3. Handle WM_COMMAND for buttons, links, check boxes and edits. Handle WM_NOTIFY for lists, trees and rich links.

The [integration guide](docs/API.md) has the full rules for setup, notifications and lifetime.

### Requirements

- Windows 10 version 1703 or newer, or Windows 11
- Visual Studio 2022 with C++17 and a recent Windows SDK
- CMake 3.25 or newer. You can also [compile the sources directly](docs/API.md#host-responsibilities).

### Use an installed package

Build this repository, run `cmake --install` on the build and point `CMAKE_PREFIX_PATH` to the result.

```cmake
find_package(gdi-controls 0.0 REQUIRED)
target_link_libraries(my_app PRIVATE gdi::controls)
```

## Explore the gallery

To see every control without building anything, extract the release ZIP and open `gallery.exe`.

To build the current version, open this repository in an x64 Visual Studio 2022 developer shell and run

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
.\build\gallery.exe
```

For the small single-file version, add `-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON` to the first command.

Select a demo on the left. The line below it shows the last notification the demo sent. Type in the search box to filter the demos by title or description.

- **Build form** combines several controls into a small dialog. Its build is simulated.
- **List** holds 5,000 custom rows that you can filter, check, add and delete.
- **Tree** shows project folders with icons, two-line labels and expandable branches.
- **Button**, **Progress** and **Layered label** show progress fills, indeterminate progress and stacked text.
- **Check box** and **Rich link** place several actions in one line. Tab to the line and use the arrow keys.
- **Style lab** changes the font weight, size and corner radius of a button while you watch. See [how it works](docs/Style.md#live-preview).

The gallery follows the Windows app theme until you select **Light** or **Dark**. High contrast takes priority over all choices. Click **change accent** to restyle every control.

Each demo is a self-contained class in [demos.h](examples/demos.h) that you can copy from. The window, navigation and themes are in [gallery.cpp](examples/gallery.cpp).

## DPI, keyboard and accessibility

Controls rescale fonts and metrics from their original sizes when a window moves between monitors, and keep the colors you set. Your layout code only has to scale its own coordinates, as in the [quick start](#quick-start).

Every interactive control works from the keyboard. The controls draw no focus frames, so [mark the focused control](docs/Accessibility.md#keyboard) yourself if your users need to see it.

Screen readers and test tools can use the controls through UI Automation and MSAA. The [accessibility guide](docs/Accessibility.md) lists the roles and patterns, and what to check before a release.

## Flicker-free painting

The controls paint through an off-screen buffer. The host window can still flicker if Windows clears the area behind them first. Create the parent with `WS_CLIPCHILDREN` so it never paints over its children. If the parent draws its own background, paint it once in `WM_PAINT`.

```cpp
case WM_ERASEBKGND:
    return 1;  // WM_PAINT covers the entire invalid region.

case WM_PAINT: {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);
    FillRect(dc, &ps.rcPaint, GetSysColorBrush(COLOR_WINDOW));
    // Draw any parent-owned content here, over the background.
    EndPaint(hwnd, &ps);
    return 0;
}
```

**Only suppress erasure when your paint handler redraws every invalid pixel.** Otherwise, resizing or moving a child can leave stale pixels. Request a routine repaint with `InvalidateRect(hwnd, &dirtyRect, FALSE)`.

In your own controls, [`PaintScope` or `BufferedPaint`](docs/Style.md#extending-the-painter) finish painting automatically, including on early returns.

## Documentation

- [Integration guide](docs/API.md) covers setup, notifications, lifetime and exceptions.
- [Style](docs/Style.md) covers colors, fonts, sizes and custom painting.
- [Accessibility](docs/Accessibility.md) covers keyboard use, DPI and screen readers.
- [Control](docs/Control.md) describes the base class and how to write your own control.
- Each control in the [table above](#controls) links to its own page.

## Tests

The presets build and test with Visual Studio 2022. Replace `x64` with `x86`, or with `asan` to run the tests under AddressSanitizer.

```powershell
cmake --preset x64
cmake --build --preset x64 --parallel
ctest --preset x64
```

The tests need an interactive Windows desktop, because they open short-lived windows. They cover window lifetime, keyboard and mouse input, filtering, scrolling, resource cleanup, MSAA, UI Automation and simulated scales of 96, 120, 144 and 192 DPI. Install PowerShell 7 before configuring to include the cross-process UI Automation test.

The [consumer project](tests/consumer) checks that an application can use the library. It compiles the program above and the first example from each control's page.

```powershell
cmake -S tests/consumer -B build/consumer -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/consumer
.\build\consumer\consumer.exe
```

## License

GDI Controls is distributed under the [MIT License](LICENSE).
