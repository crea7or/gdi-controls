// Drives an unmodified gallery.exe from a second process, using the messages Windows would send.
#include <gdi/controls.h>
#include <commctrl.h>
#include <cstdio>
#include <functional>
#include "../examples/gallery_ids.h"

#define REQUIRE(x)                                       \
  do {                                                   \
    if (!(x)) {                                          \
      std::printf("line %d failed: %s\n", __LINE__, #x); \
      return false;                                      \
    }                                                    \
  } while (0)

namespace {
PROCESS_INFORMATION process{};
HWND host{};

bool Wait(const std::function<bool()>& ready, DWORD timeout = 3000) {
  const auto end = GetTickCount64() + timeout;
  while (!ready()) {
    if (GetTickCount64() > end || WaitForSingleObject(process.hProcess, 10) == WAIT_OBJECT_0)
      return false;
  }
  return true;
}
std::wstring Text(HWND h) {
  wchar_t text[256]{};
  SendMessageW(h, WM_GETTEXT, 256, reinterpret_cast<LPARAM>(text));
  return text;
}
HWND Item(int id) {
  return GetDlgItem(host, id);
}
HWND Page() {
  return FindWindowExW(host, nullptr, L"GdiGalleryPage", nullptr);
}
// Painted controls keep their caption as the window text, so it identifies them on a page.
HWND OnPage(LPCWSTR caption) {
  return FindWindowExW(Page(), nullptr, nullptr, caption);
}
void Press(HWND h, WPARAM key) {
  SendMessageW(h, WM_KEYDOWN, key, 0);
  SendMessageW(h, WM_KEYUP, key, 0);
}
void Click(HWND h, int x, int y) {
  SendMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
  SendMessageW(h, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
}
void Open(int row) {
  Press(Item(gallery::Rows), VK_HOME);
  for (int i = 0; i < row; ++i)
    Press(Item(gallery::Rows), VK_DOWN);
  Press(Item(gallery::Rows), VK_SPACE);
}
bool EventContains(LPCWSTR text) {
  return Wait([=] {
    return Text(Item(gallery::Event)).find(text) != std::wstring::npos;
  });
}

constexpr const wchar_t* names[] = {L"Build form",
                                    L"Button",
                                    L"Check box",
                                    L"Edit",
                                    L"Frame",
                                    L"Image",
                                    L"Label",
                                    L"Layered label",
                                    L"Link",
                                    L"List",
                                    L"Tree",
                                    L"Progress",
                                    L"Rich link",
                                    L"Style lab"};
constexpr int count = int(std::size(names));

bool Pages() {
  // Open every page twice before measuring, so that shared resources are warm.
  DWORD before = 0;
  for (int pass = 0; pass < 4; ++pass) {
    for (int i = 0; i < count; ++i) {
      Open(i);
      REQUIRE(Text(Item(gallery::PageTitle)) == names[i]);
      REQUIRE(Page() && IsWindowVisible(Page()) && !FindWindowExW(host, Page(), L"GdiGalleryPage", nullptr));
      UpdateWindow(Page());
      RedrawWindow(Page(), nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
    }
    if (pass == 1)
      before = GetGuiResources(process.hProcess, GR_GDIOBJECTS);
  }
  const DWORD after = GetGuiResources(process.hProcess, GR_GDIOBJECTS);
  std::printf("GDI handles %lu, after 28 more pages %lu\n", before, after);
  REQUIRE(before && after <= before + 4);
  return true;
}
// Captions, images and frames must not act like buttons.
bool PassiveClicks() {
  for (int i = 0; i < count; ++i) {
    Open(i);
    const auto before = Text(Item(gallery::Event));
    REQUIRE(!before.empty());
    HWND child = nullptr;
    while ((child = FindWindowExW(Page(), child, L"STATIC", nullptr)) != nullptr) {
      if (!(GetWindowLongPtrW(child, GWL_STYLE) & WS_TABSTOP))
        Click(child, 3, 3);
    }
    SendMessageW(Page(), WM_COMMAND, MAKEWPARAM(0, STN_CLICKED), 0);
    REQUIRE(Text(Item(gallery::Event)) == before);
  }
  return true;
}
bool Form() {
  Open(0);
  REQUIRE(OnPage(L"65%"));
  Press(OnPage(L"Run build"), VK_RETURN);
  REQUIRE(Wait([] {
    return OnPage(L"80%") != nullptr;
  }));
  REQUIRE(EventContains(L"Run build"));
  const HWND run = OnPage(L"Run build");
  Press(OnPage(L"Enable build action"), VK_SPACE);
  REQUIRE(Wait([=] {
    return !IsWindowEnabled(run);
  }));
  Press(OnPage(L"Reset"), VK_SPACE);
  REQUIRE(Wait([=] {
    return IsWindowEnabled(run) && OnPage(L"0%");
  }));
  return true;
}
bool Navigation() {
  const HWND list = Item(gallery::Rows);
  SendMessageW(Item(gallery::Filter), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"link"));
  REQUIRE(FindWindowExW(host, nullptr, nullptr, L"2 of 14 demos"));
  Open(1);
  REQUIRE(Text(Item(gallery::PageTitle)) == L"Rich link");
  SendMessageW(Item(gallery::Filter), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L"nothing like this"));
  REQUIRE(FindWindowExW(host, nullptr, nullptr, L"No matches"));
  SendMessageW(Item(gallery::Filter), WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
  Open(0);
  // Drag the thumb to the end, then click the first visible row.
  RECT area{};
  GetClientRect(list, &area);
  UpdateWindow(list);
  SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(area.right - 2, 3));
  GUITHREADINFO info{sizeof(info)};
  REQUIRE(GetGUIThreadInfo(process.dwThreadId, &info) && info.hwndCapture == list);
  SendMessageW(list, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(area.right - 2, area.bottom - 1));
  SendMessageW(list, WM_LBUTTONUP, 0, MAKELPARAM(area.right - 2, area.bottom - 1));
  REQUIRE(GetGUIThreadInfo(process.dwThreadId, &info) && info.hwndCapture == nullptr);
  UpdateWindow(list);
  Click(list, 20, area.bottom - 5);
  REQUIRE(Text(Item(gallery::PageTitle)) == names[count - 1]);
  return true;
}
bool FocusReturns() {
  auto focused = [] {
    GUITHREADINFO info{sizeof(info)};
    GetGUIThreadInfo(GetWindowThreadProcessId(host, nullptr), &info);
    return info.hwndFocus;
  };
  Click(Item(gallery::Filter), 5, 5);
  REQUIRE(focused() == Item(gallery::Filter));
  // What Windows sends when the user switches away and back.
  SendMessageW(host, WM_ACTIVATE, WA_INACTIVE, 0);
  SendMessageW(host, WM_ACTIVATE, WA_ACTIVE, 0);
  REQUIRE(focused() == Item(gallery::Filter));
  return true;
}
bool TreePage() {
  Open(10);
  REQUIRE(OnPage(L"Expand all") && OnPage(L"Collapse all"));
  Press(OnPage(L"Expand all"), VK_RETURN);
  REQUIRE(EventContains(L"13 visible items"));
  Press(OnPage(L"Collapse all"), VK_RETURN);
  REQUIRE(EventContains(L"2 visible items"));
  return true;
}
bool StyleLab() {
  Open(count - 1);
  const HWND weight = FindWindowExW(Page(), nullptr, L"COMBOBOX", nullptr);
  const HWND size = FindWindowExW(Page(), nullptr, TRACKBAR_CLASSW, nullptr);
  const HWND radius = FindWindowExW(Page(), size, TRACKBAR_CLASSW, nullptr);
  REQUIRE(weight && size && radius);
  SendMessageW(weight, CB_SETCURSEL, 2, 0);
  SendMessageW(size, WM_KEYDOWN, VK_HOME, 0);
  SendMessageW(radius, WM_KEYDOWN, VK_END, 0);
  REQUIRE(OnPage(L"Font size    8 pt") && OnPage(L"Corner radius    19 px"));
  Press(OnPage(L"Restore defaults"), VK_RETURN);
  REQUIRE(Wait([] {
    return OnPage(L"Font size    10 pt") != nullptr;
  }));
  REQUIRE(SendMessageW(weight, CB_GETCURSEL, 0, 0) == 0);
  return true;
}
bool Themes() {
  HIGHCONTRASTW contrast{sizeof(contrast)};
  SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
  if (contrast.dwFlags & HCF_HIGHCONTRASTON) {
    std::printf("themes skipped in high contrast\n");
    return true;
  }
  auto background = [] {
    HDC dc = GetDC(host);
    const COLORREF color = GetPixel(dc, 4, 4);
    ReleaseDC(host, dc);
    return color;
  };
  DWORD light = 1, size = sizeof(light);
  constexpr auto key = LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)";
  const auto status =
      RegGetValueW(HKEY_CURRENT_USER, key, L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
  const bool darkApps = status == ERROR_SUCCESS && light == 0;
  const auto lightField = gdi::Style::Light().field, darkField = gdi::Style::Dark().field;
  const auto systemField = darkApps ? darkField : lightField;
  REQUIRE(Wait([&] {
    return background() == systemField;
  }));
  auto selectTheme = [&](int id, COLORREF expected) {
    Press(Item(id), VK_SPACE);
    return Wait([&] {
      return background() == expected;
    });
  };
  REQUIRE(selectTheme(gallery::Dark, darkField));
  REQUIRE(selectTheme(gallery::Light, lightField));
  // Start from the opposite palette so selecting System has to repaint.
  if (!darkApps)
    REQUIRE(selectTheme(gallery::Dark, darkField));
  REQUIRE(selectTheme(gallery::SystemMode, systemField));
  return true;
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc != 2)
    return 2;
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  STARTUPINFOW startup{sizeof(startup)};
  if (!CreateProcessW(argv[1], nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
    return 2;
  WaitForInputIdle(process.hProcess, 5000);
  bool ok = Wait(
      [] {
        EnumThreadWindows(
            process.dwThreadId,
            [](HWND h, LPARAM) {
              wchar_t name[32]{};
              GetClassNameW(h, name, 32);
              if (wcscmp(name, L"GdiGallery") == 0 && IsWindowVisible(h))
                host = h;
              return TRUE;
            },
            0);
        return host != nullptr;
      },
      8000);
  if (!ok)
    std::printf("the gallery did not open\n");
  struct {
    const char* name;
    bool (*run)();
  } tests[] = {{"pages", Pages},
               {"passive clicks", PassiveClicks},
               {"form", Form},
               {"navigation", Navigation},
               {"focus returns", FocusReturns},
               {"tree", TreePage},
               {"style lab", StyleLab},
               {"themes", Themes}};
  if (ok) {
    for (auto& test : tests) {
      const bool passed = test.run();
      std::printf("%s: %s\n", passed ? "ok" : "FAILED", test.name);
      ok = ok && passed;
    }
    PostMessageW(host, WM_CLOSE, 0, 0);
  }
  DWORD code = 1;
  if (WaitForSingleObject(process.hProcess, 5000) != WAIT_OBJECT_0) {
    std::printf("the gallery did not close\n");
    TerminateProcess(process.hProcess, 1);
  } else {
    GetExitCodeProcess(process.hProcess, &code);
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return ok && code == 0 ? 0 : 1;
}
