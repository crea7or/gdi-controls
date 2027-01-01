#include <gdi/controls.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <new>
#include <thread>
#include <utility>
#include <vector>
#include "../examples/demos.h"
#pragma comment( \
    linker,      \
    "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

#define REQUIRE(x)                                                \
  do {                                                            \
    if (!(x)) {                                                   \
      std::fprintf(stderr, "line %d failed: %s\n", __LINE__, #x); \
      return false;                                               \
    }                                                             \
  } while (0)
namespace {
using namespace gdi;
struct Host {
  HWND h = CreateWindowExW(0, L"STATIC", L"tests", WS_POPUP, 0, 0, 640, 480, nullptr, nullptr, nullptr, nullptr);
  ~Host() {
    if (h)
      DestroyWindow(h);
  }
  HWND child(int id = 5, const wchar_t* type = L"STATIC") {
    return CreateWindowExW(0,
                           type,
                           L"sample",
                           WS_VISIBLE | WS_CHILD,
                           0,
                           0,
                           220,
                           40,
                           h,
                           reinterpret_cast<HMENU>(INT_PTR(id)),
                           nullptr,
                           nullptr);
  }
};
void Press(HWND h, WPARAM key) {
  SendMessageW(h, WM_KEYDOWN, key, 0);
  SendMessageW(h, WM_KEYUP, key, 0);
}
void Mouse(HWND h, UINT message, int x, int y) {
  SendMessageW(h, message, message == WM_LBUTTONUP ? 0 : MK_LBUTTON, MAKELPARAM(x, y));
}
void Click(HWND h, int x, int y) {
  Mouse(h, WM_LBUTTONDOWN, x, y);
  Mouse(h, WM_LBUTTONUP, x, y);
}
void Pump(DWORD ms) {
  const auto end = GetTickCount64() + ms;
  do {
    MSG m{};
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
      DispatchMessageW(&m);
    Sleep(1);
  } while (GetTickCount64() < end);
}
// A visible host that counts notifications and never takes activation.
struct Screen {
  int clicks = 0, items = 0, enables = 0;
  UINT action = 0;
  HWND h = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                           L"STATIC",
                           L"tests",
                           WS_POPUP | WS_CLIPCHILDREN,
                           20,
                           20,
                           400,
                           240,
                           nullptr,
                           nullptr,
                           nullptr,
                           nullptr);
  Screen() {
    SetWindowSubclass(h, Proc, 1, reinterpret_cast<DWORD_PTR>(this));
    ShowWindow(h, SW_SHOWNOACTIVATE);
  }
  ~Screen() { DestroyWindow(h); }
  static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    auto* self = reinterpret_cast<Screen*>(data);
    if (m == WM_COMMAND && HIWORD(w) == BN_CLICKED)
      ++self->clicks;
    if (m == WM_COMMAND && (HIWORD(w) == STN_ENABLE || HIWORD(w) == STN_DISABLE))
      ++self->enables;
    if (m == WM_NOTIFY && reinterpret_cast<NMHDR*>(l)->code == ItemEvent::Activated) {
      ++self->items;
      self->action = reinterpret_cast<ItemEvent*>(l)->action;
    }
    return DefSubclassProc(h, m, w, l);
  }
  HWND child(int width, int height) {
    return CreateWindowExW(0,
                           L"STATIC",
                           L"sample",
                           WS_VISIBLE | WS_CHILD | SS_NOTIFY | SS_CENTERIMAGE,
                           0,
                           0,
                           width,
                           height,
                           h,
                           reinterpret_cast<HMENU>(INT_PTR(5)),
                           nullptr,
                           nullptr);
  }
};
struct Rows {
  std::deque<TextItem> items;
  List list;
  HWND h{};
  Rows(Screen& screen, int count, int height = 170) {
    h = screen.child(300, height);
    list.Attach(h);
    for (int i = 0; i < count; ++i) {
      items.emplace_back(L"Row " + std::to_wstring(i));
      list.AddItem(&items.back(), false);
    }
    list.RedrawControl();
    UpdateWindow(h);
  }
  int Offset() const { return -list.ItemBounds(0).top; }
  bool WaitForOffset(int expected) const {
    // WM_TIMER ticks can be delayed or coalesced when the UI thread is busy.
    const auto deadline = GetTickCount64() + 5000;
    while (Offset() != expected && GetTickCount64() < deadline)
      Pump(5);
    const int actual = Offset();
    if (actual != expected)
      std::printf("Scroll timed out at %d px, expected %d px\n", actual, expected);
    return actual == expected;
  }
  int Hovered() const {
    int n = 0;
    for (auto& item : items)
      n += item.IsHoverState();
    return n;
  }
};
// A copy of the pixels a window shows, or prints.
struct Shot {
  int width = 0, height = 0;
  HDC dc = CreateCompatibleDC(nullptr);
  HBITMAP bitmap = nullptr;
  HGDIOBJ previous = nullptr;
  explicit Shot(HWND h, bool print = false) {
    UpdateWindow(h);
    RECT r{};
    GetClientRect(h, &r);
    width = r.right;
    height = r.bottom;
    const HDC screen = GetDC(h);
    // Leave a margin, because a printed child is drawn at an offset.
    bitmap = CreateCompatibleBitmap(screen, width + 10, height + 10);
    previous = SelectObject(dc, bitmap);
    SetViewportOrgEx(dc, 10, 10, nullptr);
    if (print)
      SendMessageW(h, WM_PRINT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT | PRF_ERASEBKGND);
    else
      BitBlt(dc, 0, 0, width, height, screen, 0, 0, SRCCOPY);
    ReleaseDC(h, screen);
    GdiFlush();
  }
  Shot(const Shot&) = delete;
  Shot& operator=(const Shot&) = delete;
  ~Shot() {
    SelectObject(dc, previous);
    DeleteObject(bitmap);
    DeleteDC(dc);
  }
  COLORREF At(int x, int y) const { return GetPixel(dc, x, y); }
  int Count(COLORREF color, int right) const {
    int n = 0;
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < right; ++x)
        n += At(x, y) == color;
    return n;
  }
  // Smoothed text can round differently on the screen and in memory.
  static bool Similar(COLORREF a, COLORREF b) {
    return std::abs(GetRValue(a) - GetRValue(b)) <= 3 && std::abs(GetGValue(a) - GetGValue(b)) <= 3 &&
           std::abs(GetBValue(a) - GetBValue(b)) <= 3;
  }
  bool operator==(const Shot& other) const {
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x)
        if (!Similar(At(x, y), other.At(x, y)))
          return false;
    return width == other.width && height == other.height;
  }
};
// Runs a callback after a window has handled each message.
struct Hook {
  using Callback = std::function<void(UINT, WPARAM)>;
  HWND h;
  Callback run;
  Hook(HWND window, Callback callback) : h(window), run(std::move(callback)) {
    SetWindowSubclass(h, Proc, 2, reinterpret_cast<DWORD_PTR>(this));
  }
  ~Hook() { RemoveWindowSubclass(h, Proc, 2); }
  static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    const auto result = DefSubclassProc(h, m, w, l);
    reinterpret_cast<Hook*>(data)->run(m, w);
    return result;
  }
};
// A control in storage that shows whether anything used it after its destructor ran.
template <class T>
struct Doomed {
  alignas(T) unsigned char storage[sizeof(T)];
  T* control = new (storage) T;
  ~Doomed() { Destroy(); }
  void Destroy() {
    if (control) {
      std::exchange(control, nullptr)->~T();
      std::memset(storage, 0xDD, sizeof(storage));
    }
  }
  bool Untouched() const {
    return !control && std::all_of(std::begin(storage), std::end(storage), [](auto c) {
      return c == 0xDD;
    });
  }
};
struct StateButton : Button {
  STATE State() const { return currentState; }
};
// A release without its own press belongs to another window, for example a message box closed by Enter.
bool KeyRelease() {
  Screen screen;
  Button button;
  REQUIRE(button.Attach(screen.child(120, 30)));
  auto h = button.GetWindow();
  SendMessageW(h, WM_KEYUP, VK_RETURN, 0);
  SendMessageW(h, WM_KEYDOWN, VK_RETURN, 1LL << 30);
  SendMessageW(h, WM_KEYUP, VK_RETURN, 0);
  SendMessageW(h, WM_KEYDOWN, VK_SPACE, 0);
  SendMessageW(h, WM_KILLFOCUS, 0, 0);
  SendMessageW(h, WM_KEYUP, VK_SPACE, 0);
  Pump(5);
  REQUIRE(screen.clicks == 0);
  Press(h, VK_RETURN);
  Press(h, VK_SPACE);
  Pump(5);
  REQUIRE(screen.clicks == 2);
  return true;
}
bool QuickClicks() {
  Screen screen;
  Rows rows(screen, 100);
  Click(rows.h, 20, 10);
  Mouse(rows.h, WM_LBUTTONDBLCLK, 20, 10);
  Mouse(rows.h, WM_LBUTTONUP, 20, 10);
  REQUIRE(screen.items == 2 && !rows.list.IsChecked(0));
  Click(rows.h, 297, 165);
  const int page = rows.Offset();
  Mouse(rows.h, WM_LBUTTONDBLCLK, 297, 165);
  Mouse(rows.h, WM_LBUTTONUP, 297, 165);
  REQUIRE(page > 0 && rows.Offset() == 2 * page);
  return true;
}
bool ForeignMouseRelease() {
  Screen screen;
  CheckBox box;
  REQUIRE(box.Attach(screen.child(200, 30)));
  UpdateWindow(box.GetWindow());
  Mouse(box.GetWindow(), WM_LBUTTONUP, 60, 10);
  REQUIRE(!box.IsChecked());
  Click(box.GetWindow(), 60, 10);
  REQUIRE(box.IsChecked());
  // Dragging out cancels, and the control receives the release through capture.
  Mouse(box.GetWindow(), WM_LBUTTONDOWN, 60, 10);
  REQUIRE(GetCapture() == box.GetWindow());
  Mouse(box.GetWindow(), WM_LBUTTONUP, 60, 90);
  REQUIRE(box.IsChecked() && GetCapture() == nullptr);

  Rows rows(screen, 10);
  Mouse(rows.h, WM_LBUTTONDOWN, 20, 10);
  REQUIRE(GetCapture() == rows.h);
  Mouse(rows.h, WM_LBUTTONUP, 20, 400);
  Mouse(rows.h, WM_LBUTTONUP, 20, 10);
  REQUIRE(screen.items == 0 && GetCapture() == nullptr);
  Mouse(rows.h, WM_LBUTTONDOWN, 20, 10);
  EnableWindow(rows.h, FALSE);
  REQUIRE(GetCapture() == nullptr);
  return true;
}
bool Wheel() {
  Screen screen;
  Rows rows(screen, 100);
  UINT lines = 3;
  SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
  const int notch = int((std::min)(lines, 5u)) * 34;
  auto wheel = [&](int delta) {
    SendMessageW(rows.h, WM_MOUSEWHEEL, MAKEWPARAM(0, WORD(delta)), 0);
  };
  // Thirty small touchpad steps cover the same distance as one wheel notch.
  wheel(-4);
  REQUIRE(rows.Offset() == notch * 4 / WHEEL_DELTA);
  for (int i = 1; i < 30; ++i)
    wheel(-4);
  REQUIRE(rows.Offset() == notch);
  wheel(-WHEEL_DELTA);
  wheel(-WHEEL_DELTA);
  REQUIRE(rows.WaitForOffset(3 * notch));
  // A small step extends a scroll that is still running.
  wheel(-WHEEL_DELTA);
  wheel(-WHEEL_DELTA / 2);
  REQUIRE(rows.WaitForOffset(4 * notch + notch / 2));
  for (int i = 0; i < 6; ++i)
    wheel(WHEEL_DELTA);
  REQUIRE(rows.WaitForOffset(0));
  return true;
}
bool NativePainting() {
  Screen screen;
  Button button;
  REQUIRE(button.Attach(screen.child(120, 30)));
  auto h = button.GetWindow();
  // The real pointer may be over the button.
  auto style = button.GetStyle();
  style.hover = style.accent;
  button.SetStyle(style);
  Pump(30);
  UpdateWindow(h);
  HDC dc = GetDC(h);
  const auto painted = GetPixel(dc, 60, 3);
  button.SetText(L"other");
  GdiFlush();
  const auto text = GetPixel(dc, 60, 3);
  UpdateWindow(h);
  EnableWindow(h, FALSE);
  GdiFlush();
  const auto disabled = GetPixel(dc, 60, 3);
  UpdateWindow(h);
  const auto repainted = GetPixel(dc, 60, 3);
  ReleaseDC(h, dc);
  REQUIRE(painted == button.GetStyle().accent && repainted == button.GetStyle().disabled);
  REQUIRE(text == painted);
  REQUIRE(disabled == painted);
  REQUIRE(screen.enables == 1);
  SetWindowTextW(h, L"direct");
  REQUIRE(button.GetText() == L"direct");
  return true;
}
bool ListHover() {
  Screen screen;
  Rows rows(screen, 100);
  Mouse(rows.h, WM_MOUSEMOVE, 20, 10);
  REQUIRE(rows.Hovered() == 1);
  rows.list.FilterResults(L"Row 1");
  REQUIRE(rows.Hovered() == 0);
  rows.list.FilterResults(L"");
  UpdateWindow(rows.h);
  Mouse(rows.h, WM_MOUSEMOVE, 20, 80);
  REQUIRE(rows.Hovered() == 1);
  rows.list.SetStyle(Style::Dark());
  REQUIRE(rows.Hovered() == 0);
  return true;
}
bool ButtonHover() {
  Screen screen;
  StateButton button;
  REQUIRE(button.Attach(screen.child(120, 30)));
  auto h = button.GetWindow();
  Mouse(h, WM_MOUSEMOVE, 5, 5);
  REQUIRE(button.State() == Control::HOVER);
  button.SetEnabled(false);
  REQUIRE(button.State() == Control::NORMAL);
  SendMessageW(h, WM_MOUSELEAVE, 0, 0);
  button.SetEnabled(true);
  Mouse(h, WM_MOUSEMOVE, 5, 5);
  REQUIRE(button.State() == Control::HOVER);
  Mouse(h, WM_LBUTTONDOWN, 5, 5);
  REQUIRE(button.State() == Control::CLICK);
  Mouse(h, WM_MOUSEMOVE, 5, 90);
  REQUIRE(button.State() == Control::NORMAL);
  Mouse(h, WM_MOUSEMOVE, 5, 5);
  REQUIRE(button.State() == Control::CLICK);
  Mouse(h, WM_LBUTTONUP, 5, 5);
  REQUIRE(button.State() == Control::HOVER);
  SendMessageW(h, WM_MOUSELEAVE, 0, 0);
  REQUIRE(button.State() == Control::NORMAL);
  return true;
}
bool LinkHover() {
  Screen screen;
  RichLink rich;
  rich.AddPiece(L"first link", 1);
  rich.AddPiece(L"second link", 2);
  REQUIRE(rich.Attach(screen.child(300, 30)));
  auto h = rich.GetWindow();
  UpdateWindow(h);
  const int second = rich.ActionBounds(2).left + 5;
  Mouse(h, WM_MOUSEMOVE, 5, 5);
  Mouse(h, WM_MOUSEMOVE, second, 5);
  REQUIRE(rich.Pieces()[0].state == Control::NORMAL && rich.Pieces()[1].state == Control::HOVER);
  // A press on one link must not activate its neighbor.
  Mouse(h, WM_LBUTTONDOWN, 5, 5);
  Mouse(h, WM_LBUTTONUP, second, 5);
  REQUIRE(screen.items == 0);
  Click(h, second, 5);
  REQUIRE(screen.items == 1 && screen.action == 2);
  return true;
}
bool PageScroll() {
  for (int height : {170, 155, 24}) {
    Screen screen;
    Rows rows(screen, 10, height);
    rows.list.UpdateDpi(96);
    UpdateWindow(rows.h);
    const int range = 10 * 34 - height;
    for (int offset = 0; offset < range + height; offset += height) {
      SendMessageW(rows.h, WM_VSCROLL, SB_PAGEDOWN, 0);
      REQUIRE(rows.Offset() == (std::min)(offset + height, range));
    }
    SendMessageW(rows.h, WM_VSCROLL, SB_PAGEUP, 0);
    REQUIRE(rows.Offset() == (std::max)(0, range - height));
  }
  return true;
}
bool ScrollbarUpdate() {
  Screen screen;
  Rows rows(screen, 20);
  TextItem extra(L"extra");
  ValidateRect(rows.h, nullptr);
  REQUIRE(rows.list.AddItem(&extra) == 20);
  RECT dirty{};
  REQUIRE(GetUpdateRect(rows.h, &dirty, FALSE) && dirty.right > 295);
  REQUIRE(rows.list.DeleteItem(&extra) == 20);
  return true;
}
bool DeleteFocusedLast() {
  Screen screen;
  TextItem extra(L"extra");
  Rows rows(screen, 5);
  REQUIRE(rows.list.FocusItem(4));
  rows.list.DeleteItem(size_t(4));
  REQUIRE(rows.list.GetFocusedIndex() == 3);
  rows.list.AddItem(&extra);
  const auto focused = rows.list.GetFocusedIndex();
  rows.list.DeleteItem(&extra);
  REQUIRE(focused == 3);
  while (rows.list.GetItemCount())
    rows.list.DeleteItem(size_t(0));
  REQUIRE(rows.list.GetItemUnderCursor({5, 5, 0, 0}) == NOT_AN_INDEX);
  return true;
}
bool DeleteKeepsPosition() {
  Screen screen;
  Rows rows(screen, 200);
  REQUIRE(rows.list.FocusItem(100));
  UpdateWindow(rows.h);
  const int offset = rows.Offset();
  REQUIRE(offset > 0);
  rows.list.DeleteItem(size_t(199));
  UpdateWindow(rows.h);
  REQUIRE(rows.Offset() == offset && rows.list.GetFocusedIndex() == 100);
  // Rows removed above the view shift the offset so that the same rows stay visible.
  auto* top = rows.list.GetItemByIndex(100);
  const auto before = rows.list.ItemBounds(100);
  rows.list.DeleteItem(size_t(0), false);
  rows.list.DeleteItem(size_t(0));
  UpdateWindow(rows.h);
  REQUIRE(rows.list.GetFocusedIndex() == 98 && rows.list.GetItemByIndex(98) == top);
  REQUIRE(rows.list.ItemBounds(98).top == before.top);
  while (rows.list.GetItemCount() > 2)
    rows.list.DeleteItem(rows.list.GetItemCount() - 1, false);
  rows.list.RedrawControl();
  UpdateWindow(rows.h);
  REQUIRE(rows.Offset() == 0 && rows.list.GetItemUnderCursor({5, 5, 0, 0}) == 0);
  return true;
}
// A new style discards the buffer, and the row is deleted before the next paint.
bool DeleteAfterRestyle() {
  Screen screen;
  Rows rows(screen, 200);
  REQUIRE(rows.list.FocusItem(100));
  UpdateWindow(rows.h);
  const int offset = rows.Offset();
  const int row = rows.list.ItemBounds(0).bottom - rows.list.ItemBounds(0).top;
  REQUIRE(offset > 0 && offset % row == 0);
  rows.list.SetStyle(Style::Dark());
  rows.list.DeleteItem(size_t(199));
  UpdateWindow(rows.h);
  REQUIRE(rows.Offset() == offset && rows.list.GetFocusedIndex() == 100);
  rows.list.SetStyle(Style::Light());
  rows.list.DeleteItem(size_t(0), false);
  rows.list.DeleteItem(size_t(0));
  UpdateWindow(rows.h);
  REQUIRE(rows.Offset() == offset - 2 * row && rows.list.GetFocusedIndex() == 98);
  return true;
}
// Changing the style or the size must not undo a scroll away from the focused row.
bool ScrollKeepsPlace() {
  Screen screen;
  Rows rows(screen, 200);
  SetFocus(rows.h);
  REQUIRE(GetFocus() == rows.h && rows.list.FocusItem(0));
  for (int i = 0; i < 10; ++i)
    SendMessageW(rows.h, WM_VSCROLL, SB_PAGEDOWN, 0);
  UpdateWindow(rows.h);
  const int offset = rows.Offset();
  REQUIRE(offset == 10 * 170);
  rows.list.SetStyle(Style::Dark());
  UpdateWindow(rows.h);
  REQUIRE(rows.Offset() == offset);
  SetWindowPos(rows.h, nullptr, 0, 0, 300, 204, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  UpdateWindow(rows.h);
  REQUIRE(rows.Offset() == offset);
  // A focused row that was in view stays in view.
  REQUIRE(rows.list.FocusItem(55));
  UpdateWindow(rows.h);
  SetWindowPos(rows.h, nullptr, 0, 0, 300, 102, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  UpdateWindow(rows.h);
  const auto row = rows.list.ItemBounds(55);
  REQUIRE(row.top >= 0 && row.bottom <= 102);
  return true;
}
// AnimateWindow and similar callers ask a window to draw into their own device context.
bool Printing() {
  Screen screen;
  auto print = [&](Control& control, int height = 40) {
    const HWND h = screen.child(120, height);
    if (!control.Attach(h))
      return false;
    const bool same = Shot(h) == Shot(h, true);
    DestroyWindow(h);  // The next child would open underneath.
    return same;
  };
  Button button;
  Label label;
  LayeredLabel layers;
  layers.AddLayer(L"layer", RGB(200, 0, 0));
  Frame frame;
  Progress progress;
  progress.SetValue(2, 1);
  CheckBox box;
  RichLink rich;
  rich.AddPiece(L"link", 1);
  Gdiplus::Bitmap bitmap(8, 8);
  Gdiplus::Graphics(&bitmap).Clear(Gdiplus::Color(255, 10, 120, 60));
  Image image;
  REQUIRE(image.SetImage(&bitmap));
  std::deque<TextItem> items;
  items.emplace_back(L"one");
  items.emplace_back(L"two");
  List list;
  for (auto& item : items)
    list.AddItem(&item, false);
  list.SetChecked(1, true);
  for (Control* control :
       std::initializer_list<Control*>{&button, &label, &layers, &frame, &progress, &box, &rich, &image, &list})
    REQUIRE(print(*control));
  // Printing before the first paint must not leave anything behind for the screen.
  Button fresh;
  const HWND h = screen.child(120, 40);
  REQUIRE(fresh.Attach(h));
  const HDC mono = CreateCompatibleDC(nullptr);
  SendMessageW(h, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(mono), PRF_CLIENT);
  DeleteDC(mono);
  REQUIRE(Shot(h).At(60, 3) == fresh.GetStyle().accent);
  return true;
}
bool ListColors() {
  Screen screen;
  Rows rows(screen, 3);
  const auto color = RGB(250, 40, 10);
  rows.list.SetColor(NORMAL_BACKGROUND, color);
  REQUIRE(Shot(rows.h).At(150, 3) == color);
  const Shot before(rows.h);
  LOGFONTW spec{};
  spec.lfHeight = -26;
  wcscpy_s(spec.lfFaceName, L"Segoe UI");
  rows.list.SetFont(NORMAL_FONT, &spec);
  REQUIRE(!(Shot(rows.h) == before));
  return true;
}
// The wheel works even when the list is too narrow to show its scrollbar.
bool NarrowScroll() {
  Screen screen;
  Rows rows(screen, 100);
  auto style = rows.list.GetStyle();
  style.scrollWidth = 48;
  rows.list.SetStyle(style);
  SetWindowPos(rows.h, nullptr, 0, 0, 40, 170, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  UpdateWindow(rows.h);
  SendMessageW(rows.h, WM_VSCROLL, SB_PAGEDOWN, 0);
  REQUIRE(rows.Offset() == 170 && rows.list.ItemBounds(5).right == 40);
  SendMessageW(rows.h, WM_VSCROLL, SB_PAGEUP, 0);
  REQUIRE(rows.Offset() == 0);
  UINT lines = 3;
  SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
  SendMessageW(rows.h, WM_MOUSEWHEEL, MAKEWPARAM(0, WORD(-WHEEL_DELTA)), 0);
  REQUIRE(rows.WaitForOffset(int((std::min)(lines, 5u)) * 34));
  return true;
}
// Scrolling away from the top and straight back must leave the row under the pointer hovered.
bool ReversedScrollHover() {
  UINT lines = 3;
  SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
  POINT pointer{};
  Screen screen;
  Rows rows(screen, 100);
  // Bring the list to the real pointer instead of moving the pointer.
  if (GetCursorPos(&pointer))
    SetWindowPos(screen.h, HWND_TOPMOST, pointer.x - 100, pointer.y - 80, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
  Pump(50);
  if (!lines || WindowFromPoint(pointer) != rows.h) {
    std::printf("reversed scroll hover skipped, the pointer or the wheel is not available\n");
    return true;
  }
  Mouse(rows.h, WM_MOUSEMOVE, 100, 80);
  REQUIRE(rows.Hovered() == 1);
  SendMessageW(rows.h, WM_MOUSEWHEEL, MAKEWPARAM(0, WORD(-WHEEL_DELTA)), 0);
  REQUIRE(rows.Hovered() == 0);
  SendMessageW(rows.h, WM_MOUSEWHEEL, MAKEWPARAM(0, WORD(WHEEL_DELTA)), 0);
  Pump(100);
  REQUIRE(rows.Offset() == 0 && rows.Hovered() == 1);
  return true;
}
// A host can filter the list while it handles the loss of mouse capture.
bool FilterDuringRelease() {
  Screen screen;
  Rows rows(screen, 20);
  Hook hook(rows.h, [&](UINT m, WPARAM) {
    if (m == WM_CAPTURECHANGED) {
      rows.list.FilterResults(L"Row 7");
      UpdateWindow(rows.h);
    }
  });
  Click(rows.h, 20, 10);
  REQUIRE(rows.list.GetItemCount() == 1 && screen.items == 0);
  REQUIRE(!rows.items[0].IsChecked() && !rows.items[7].IsChecked());
  return true;
}
// A host can destroy a control while the control takes focus or releases the mouse.
template <class T>
bool DestroyedByClick() {
  {
    Screen screen;
    Doomed<T> doomed;
    const HWND h = screen.child(200, 90);
    const HWND edit =
        CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE, 0, 100, 80, 30, screen.h, nullptr, nullptr, nullptr);
    REQUIRE(doomed.control->Attach(h));
    SetFocus(edit);
    REQUIRE(GetFocus() == edit);
    Hook hook(screen.h, [&](UINT m, WPARAM w) {
      if (m == WM_COMMAND && HIWORD(w) == EN_KILLFOCUS)
        doomed.Destroy();
    });
    Click(h, 5, 5);
    REQUIRE(doomed.Untouched());
  }
  Screen screen;
  Doomed<T> doomed;
  const HWND h = screen.child(200, 90);
  TextItem item(L"row");
  REQUIRE(doomed.control->Attach(h));
  if constexpr (std::is_same_v<T, List>)
    doomed.control->AddItem(&item);
  UpdateWindow(h);
  Hook hook(h, [&](UINT m, WPARAM) {
    if (m == WM_CAPTURECHANGED)
      doomed.Destroy();
  });
  Click(h, 5, 5);
  REQUIRE(doomed.Untouched());
  return true;
}
bool DestroyDuringClick() {
  return DestroyedByClick<Button>() && DestroyedByClick<RichLink>() && DestroyedByClick<CheckBox>() &&
         DestroyedByClick<List>();
}
// Rows laid out by the dialog template in controls.rc.
struct SubitemRow : ListItem {
  RECT parts[3]{};
  int drawn = 0;
  bool Shows(UINT id) const { return GetSubItemStyle(id, SS_SUNKEN); }
  bool Match(const std::wstring& query) override { return query != L"none"; }
  void BeforeDraw(ITEM_DRAW_STRUCT* d) override {
    ListItem::BeforeDraw(d);
    drawn = 0;
    top_ = d->paintCoords.top;
  }
  void DrawSubitem(HDC dc,
                   const PaintData& paint,
                   const WindowsUtils::RectHolder& r,
                   const LIST_SUBITEM_DATA& data) override {
    ++drawn;
    parts[data.subitemId - 11] = {r.left, r.top - top_, r.right, r.bottom - top_};
    DrawStaticText(L"&", dc, r, NORMAL_FOREGROUND, NORMAL_FONT, paint);
  }

 private:
  LONG top_ = 0;
};
struct SubitemList {
  std::deque<SubitemRow> items;  // Outlives the list.
  struct Probe : List {
    const ListItemTemplate& Layout() const { return itemTemplate; }
  } list;
  HWND h{};
  SubitemList(Screen& screen, int count) : items(count) {
    h = screen.child(390, 170);
    list.Attach(h);
    list.SetSubitemClickMode(true);
    list.SetTemplate(200);
    for (auto& item : items)
      list.AddItem(&item, false);
  }
  void Paint() {
    list.RedrawControl();
    UpdateWindow(h);
  }
};
int Middle(const RECT& r) {
  return (r.left + r.right) / 2;
}
bool SubitemDrag() {
  Screen screen;
  SubitemList rows(screen, 2);
  rows.Paint();
  auto parts = rows.items[0].parts;
  const int first = Middle(parts[0]), second = Middle(parts[1]), plain = Middle(parts[2]);
  Mouse(rows.h, WM_LBUTTONDOWN, first, 5);
  Mouse(rows.h, WM_LBUTTONUP, second, 5);
  REQUIRE(screen.items == 0);
  Mouse(rows.h, WM_LBUTTONDOWN, plain, 5);
  Mouse(rows.h, WM_LBUTTONUP, first, 5);
  REQUIRE(screen.items == 0);
  Mouse(rows.h, WM_LBUTTONDOWN, first, 5);
  Mouse(rows.h, WM_LBUTTONUP, plain, 5);
  REQUIRE(screen.items == 0);
  Click(rows.h, second, 5);
  REQUIRE(screen.items == 1 && screen.action == 12);
  return true;
}
bool SubitemEdges() {
  Screen screen;
  SubitemList rows(screen, 2);
  rows.Paint();
  const auto& row = rows.items[0];
  const auto& scaled = rows.list.Layout();
  const auto r = row.parts[0];
  REQUIRE(row.SubItemHitText(scaled, r.left, r.top) == 11);
  REQUIRE(row.SubItemHitText(scaled, r.right - 1, r.bottom - 1) == 11);
  REQUIRE(row.SubItemHitText(scaled, r.right, r.top) == 0);
  REQUIRE(row.SubItemHitText(scaled, r.left, r.bottom) == 0);
  Click(rows.h, r.right, 5);
  REQUIRE(screen.items == 1 && screen.action == 0);
  ListItemTemplate layout(200);
  const auto rect = layout.GetSubItems().at(0).subitemRect;
  REQUIRE(layout.SubItemHitText(rect.right, rect.top) == 0);
  REQUIRE(layout.SubItemHitText(rect.left, rect.bottom) == 0);
  return true;
}
// A state keeps the subitems it was created with when its template changes.
bool ReplacedTemplate() {
  ListItemTemplate layout;
  const ListItemState before(layout);
  REQUIRE(layout.SetTemplate(200));
  const ListItemState after(layout);
  const auto r = layout.GetSubItems().at(0).subitemRect;
  REQUIRE(before.SubItemHitTest(layout, r.left, r.top) == 0);
  REQUIRE(after.SubItemHitTest(layout, r.left, r.top) == 11);
  return true;
}
bool SubitemClicks() {
  Screen screen;
  SubitemList rows(screen, 3);
  rows.Paint();
  const RECT* parts = rows.items[0].parts;
  const int first = Middle(parts[0]), second = Middle(parts[1]), plain = Middle(parts[2]);
  REQUIRE(rows.items[0].drawn == 3 && first < second && second < plain);
  Click(rows.h, first, 5);
  REQUIRE(screen.items == 1 && screen.action == 11);
  // A subitem without SS_NOTIFY belongs to the row, like the space between subitems.
  Click(rows.h, plain, 5);
  REQUIRE(screen.items == 2 && screen.action == 0);
  rows.list.SetTemplateSubitemVisibility(11, false);
  Click(rows.h, first, 5);
  REQUIRE(screen.items == 3 && screen.action == 0);
  Click(rows.h, second, 5);
  REQUIRE(screen.items == 4 && screen.action == 12);
  return true;
}
bool SubitemHiding() {
  Screen screen;
  SubitemRow late;
  SubitemList rows(screen, 3);
  // Hide before the first paint, for the whole list and for one row.
  rows.list.SetTemplateSubitemVisibility(11, false);
  rows.items[1].SetSubItemStyle(12, SS_SUNKEN, false);
  rows.Paint();
  REQUIRE(rows.items[0].drawn == 2 && rows.items[1].drawn == 1);
  // Rows added later follow the list.
  rows.list.AddItem(&late);
  UpdateWindow(rows.h);
  REQUIRE(late.drawn == 2 && !late.Shows(11));
  // A scale change keeps both choices.
  rows.list.UpdateDpi(144);
  UpdateWindow(rows.h);
  REQUIRE(rows.items[0].drawn == 2 && rows.items[1].drawn == 1);
  rows.list.UpdateDpi(96);
  // Rows hidden by the filter change too, and the list repaints without further calls.
  rows.list.FilterResults(L"none");
  rows.list.SetTemplateSubitemVisibility(11, true);
  rows.list.FilterResults(L"");
  UpdateWindow(rows.h);
  REQUIRE(rows.items[0].drawn == 3 && rows.items[1].drawn == 2);
  rows.list.SetTemplateSubitemVisibility(13, false);
  REQUIRE(GetUpdateRect(rows.h, nullptr, FALSE));
  UpdateWindow(rows.h);
  REQUIRE(rows.items[0].drawn == 2 && rows.items[1].drawn == 1);
  // A new template starts over.
  REQUIRE(rows.list.SetTemplate(200));
  UpdateWindow(rows.h);
  REQUIRE(rows.items[0].drawn == 3 && rows.items[1].drawn == 3);
  rows.list.DeleteItem(&late);
  return true;
}
bool SubitemHover() {
  Screen screen;
  SubitemList rows(screen, 3);
  rows.Paint();
  const RECT* parts = rows.items[0].parts;
  const int first = Middle(parts[0]), second = Middle(parts[1]), gap = (parts[0].right + parts[1].left) / 2;
  auto& row = rows.items[0];
  Mouse(rows.h, WM_MOUSEMOVE, first, 5);
  REQUIRE(row.GetHoverSubItem() == 11);
  Mouse(rows.h, WM_MOUSEMOVE, second, 5);
  REQUIRE(row.GetHoverSubItem() == 12);
  Mouse(rows.h, WM_MOUSEMOVE, gap, 5);
  REQUIRE(row.GetHoverSubItem() == 0);
  Mouse(rows.h, WM_MOUSEMOVE, first, 5);
  REQUIRE(row.GetHoverSubItem() == 11);
  // Hiding the hovered subitem clears its state for good.
  rows.list.SetTemplateSubitemVisibility(11, false);
  SendMessageW(rows.h, WM_MOUSELEAVE, 0, 0);
  rows.list.SetTemplateSubitemVisibility(11, true);
  REQUIRE(row.GetHoverSubItem() == 0);
  // It lights up at once when it appears under a resting pointer.
  rows.list.SetTemplateSubitemVisibility(11, false);
  Mouse(rows.h, WM_MOUSEMOVE, first, 5);
  REQUIRE(row.GetHoverSubItem() == 0);
  rows.list.SetTemplateSubitemVisibility(11, true);
  REQUIRE(row.GetHoverSubItem() == 11);
  return true;
}
bool CheckBoxReattach() {
  Host host;
  auto first = host.child(5), second = host.child(6);
  SetWindowTextW(second, L"second");
  CheckBox box;
  REQUIRE(box.Attach(first) && box.Attach(host.h, 6));
  REQUIRE(box.Pieces().size() == 1 && box.Pieces()[0].text == L"second");
  REQUIRE(box.Detach() && box.Attach(first));
  REQUIRE(box.Pieces().size() == 1 && box.Pieces()[0].text == L"sample");
  box.AddPiece(L"help", 11);
  REQUIRE(box.Attach(second));
  REQUIRE(box.Pieces().size() == 2 && box.Pieces()[0].text == L"second" && box.Pieces()[1].message == 11);
  box.ClearPieces();
  box.AddPiece(L"custom", 12);
  REQUIRE(box.Attach(first));
  REQUIRE(box.Pieces().size() == 1 && box.Pieces()[0].message == 12);
  return true;
}
// A caption set through Windows must reach the text that is drawn.
bool WindowCaption() {
  Screen screen;
  CheckBox box;
  const HWND h = screen.child(300, 30);
  REQUIRE(box.Attach(h));
  UpdateWindow(h);
  box.AddPiece(L"help", 11);
  UpdateWindow(h);
  const auto left = box.ActionBounds(1).left;
  SetWindowTextW(h, L"a much longer caption");
  UpdateWindow(h);
  REQUIRE(box.GetText() == L"a much longer caption" && box.Pieces()[0].text == box.GetText());
  REQUIRE(box.Pieces().size() == 2 && box.Pieces()[1].text == L"help" && box.ActionBounds(1).left > left);
  RichLink rich;
  const HWND other = screen.child(300, 30);
  REQUIRE(rich.Attach(other));
  rich.SetText(L"first");
  SetWindowTextW(other, L"second");
  REQUIRE(rich.Pieces().size() == 1 && rich.Pieces()[0].text == L"second");
  // Pieces that the application supplied stay as they are.
  rich.ClearPieces();
  rich.AddPiece(L"custom");
  SetWindowTextW(other, L"third");
  REQUIRE(rich.Pieces().size() == 1 && rich.Pieces()[0].text == L"custom");
  return true;
}
// The native combo box borrows a font that its caption replaces at a new scale.
bool StyleLabFont() {
  Screen screen;
  gallery::StyleLabPage page;
  REQUIRE(page.Open(screen.h, Style::Light(), [](const std::wstring&) {}));
  const HWND caption = FindWindowExW(page.GetWindow(), nullptr, L"STATIC", L"Font weight");
  const HWND combo = FindWindowExW(page.GetWindow(), nullptr, L"COMBOBOX", nullptr);
  REQUIRE(caption && combo);
  // Windows does not promise which child hears about the new scale first.
  for (const auto& order : {std::pair(caption, combo), std::pair(combo, caption)}) {
    SendMessageW(caption, USER_DPI_CHANGED, 0, 144);
    SendMessageW(order.first, WM_DPICHANGED_AFTERPARENT, 0, 0);
    SendMessageW(order.second, WM_DPICHANGED_AFTERPARENT, 0, 0);
    const auto font = reinterpret_cast<HGDIOBJ>(SendMessageW(combo, WM_GETFONT, 0, 0));
    REQUIRE(GetObjectType(font) == OBJ_FONT);
  }
  return true;
}
// Custom symbols follow the style and the enabled state, unless the application chose a color.
bool CheckBoxSymbolColors() {
  Screen screen;
  CheckBox box;
  const HWND h = screen.child(200, 40);
  SetWindowTextW(h, L"");
  REQUIRE(box.Attach(h));
  for (auto symbol : {CheckBox::CHECK_UNCHECKED, CheckBox::CHECK_CHECKED})
    box.SetCheckSymbol(symbol, L'\u25a0');
  const auto style = Style::Dark();
  box.SetStyle(style);
  REQUIRE(Shot(h).Count(style.text, 40) > 20);
  box.SetEnabled(false);
  REQUIRE(Shot(h).Count(style.disabledText, 40) > 20 && Shot(h).Count(style.text, 40) == 0);
  box.SetEnabled(true);
  const auto own = RGB(10, 200, 30);
  box.SetCheckFrontColor(own);
  REQUIRE(Shot(h).Count(own, 40) > 20);
  box.SetStyle(Style::Light());
  REQUIRE(Shot(h).Count(own, 40) > 20);
  return true;
}
bool CheckBoxMargin() {
  Screen screen;
  CheckBox box;
  const HWND h = screen.child(200, 40);
  REQUIRE(box.Attach(h));
  UpdateWindow(h);
  const auto size = box.CheckboxSize();
  box.SetCheckboxMargin(20, 0);
  UpdateWindow(h);
  REQUIRE(box.CheckboxSize() == size + box.Px(20));
  box.SetCheckSymbol(CheckBox::CHECK_CHECKED, L'W');
  UpdateWindow(h);
  const auto wide = box.CheckboxSize();
  box.SetCheckboxMargin(0, 0);
  UpdateWindow(h);
  REQUIRE(box.CheckboxSize() == wide - box.Px(20));
  return true;
}
// A font handed over with WM_SETFONT must also reach the underlined hover text.
bool HandedOverFont() {
  Screen screen;
  Link link;
  RichLink rich;
  const HWND h = screen.child(300, 80), other = screen.child(300, 80);
  SetWindowPos(other, nullptr, 0, 100, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
  rich.AddPiece(L"Hdg", 1);
  REQUIRE(link.Attach(h) && rich.Attach(other));
  LOGFONTW spec{};
  spec.lfHeight = -40;
  wcscpy_s(spec.lfFaceName, L"Segoe UI");
  const HFONT font = CreateFontIndirectW(&spec);
  auto extent = [](HWND window) {
    const Shot shot(window);
    const auto background = shot.At(shot.width - 1, 0);
    int first = -1, last = -1;
    for (int y = 0; y < shot.height; ++y)
      for (int x = 0; x < shot.width; ++x)
        if (shot.At(x, y) != background) {
          first = first < 0 ? y : first;
          last = y;
        }
    return last - first;
  };
  bool ok = true;
  for (HWND window : {h, other}) {
    SendMessageW(window, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    const int normal = extent(window);
    Mouse(window, WM_MOUSEMOVE, 5, 40);
    const int hovered = extent(window);
    ok = ok && normal > 25 && hovered >= normal - 2;
  }
  link.Detach();
  rich.Detach();
  DeleteObject(font);
  REQUIRE(ok);
  return true;
}
bool CheckBoxFont() {
  Screen screen;
  CheckBox box;
  auto h = screen.child(300, 90);
  REQUIRE(box.Attach(h));
  box.SetCheckSymbol(CheckBox::CHECK_CHECKED, L'W');
  box.SetCheckSymbol(CheckBox::CHECK_UNCHECKED, L'i');
  UpdateWindow(h);
  const auto original = box.CheckboxSize();
  LOGFONTW spec{};
  spec.lfHeight = -48;
  wcscpy_s(spec.lfFaceName, L"Segoe UI");
  box.SetCheckFont(&spec);
  UpdateWindow(h);
  auto dc = GetDC(h);
  auto font = CreateFontIndirectW(&spec);
  auto old = SelectObject(dc, font);
  SIZE width{};
  GetTextExtentPoint32W(dc, L"W ", 2, &width);
  SelectObject(dc, old);
  DeleteObject(font);
  ReleaseDC(h, dc);
  REQUIRE(width.cx > 0 && box.CheckboxSize() >= width.cx);
  box.SetCheckSymbol(CheckBox::CHECK_CHECKED, L'i');
  box.SetCheckSymbol(CheckBox::CHECK_UNCHECKED, L'W');
  UpdateWindow(h);
  REQUIRE(box.CheckboxSize() >= width.cx);
  box.DestroyCheckFont();
  UpdateWindow(h);
  REQUIRE(box.CheckboxSize() == original);
  return true;
}
bool EditDrag() {
  Screen screen;
  Edit edit;
  const DWORD style = WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL;
  auto h = CreateWindowW(L"EDIT", L"abcdefghijk", style, 0, 0, 300, 48, screen.h, nullptr, nullptr, nullptr);
  REQUIRE(edit.Attach(h));
  SetFocus(h);
  auto start = SendMessageW(h, EM_POSFROMCHAR, 1, 0);
  auto end = SendMessageW(h, EM_POSFROMCHAR, 8, 0);
  REQUIRE(start != -1 && end != -1);
  Mouse(h, WM_LBUTTONDOWN, LOWORD(start), 6);
  SendMessageW(h, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(LOWORD(end), 6));
  const auto selection = SendMessageW(h, EM_GETSEL, 0, 0);
  Mouse(h, WM_LBUTTONUP, LOWORD(end), 6);
  REQUIRE(selection == MAKELONG(1, 8) && SendMessageW(h, EM_GETSEL, 0, 0) == selection);
  return true;
}
bool EditDetach() {
  Screen screen;
  Edit edit;
  const std::wstring longHint(350, L'x');
  for (auto hint : {L"Original hint", L"", longHint.c_str()}) {
    auto h = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE, 0, 0, 240, 40, screen.h, nullptr, nullptr, nullptr);
    SendMessageW(h, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(5, 7));
    SendMessageW(h, EM_SETCUEBANNER, FALSE, reinterpret_cast<LPARAM>(hint));
    REQUIRE(edit.Attach(h));
    edit.SetHintText(L"Search");
    edit.SetStyle(Style::Dark());
    REQUIRE(edit.Detach());
    wchar_t restored[512]{};
    SendMessageW(h, EM_GETCUEBANNER, reinterpret_cast<WPARAM>(restored), std::size(restored));
    REQUIRE(std::wstring_view(restored) == hint);
    REQUIRE(SendMessageW(h, EM_GETMARGINS, 0, 0) == MAKELONG(5, 7));
  }
  return true;
}
bool EditBackground() {
  Screen screen;
  Edit edit;
  HWND h = CreateWindowExW(
      0, L"EDIT", L"", WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 0, 0, 200, 60, screen.h, nullptr, nullptr, nullptr);
  REQUIRE(edit.Attach(h));
  edit.SetHintText(L"Filter controls...");
  auto painted = [&](COLORREF expected) {
    // Let the control repaint only what it invalidated. The padding is outside the client.
    UpdateWindow(h);
    HDC dc = GetWindowDC(h);
    const auto top = GetPixel(dc, 2, 1);
    const auto middle = GetPixel(dc, 2, 30);
    const auto bottom = GetPixel(dc, 2, 58);
    ReleaseDC(h, dc);
    return top == expected && middle == expected && bottom == expected;
  };
  REQUIRE(painted(Style::Light().field));
  edit.SetStyle(Style::Dark());
  REQUIRE(painted(Style::Dark().field));
  edit.SetStyle(Style::Light());
  REQUIRE(painted(Style::Light().field));
  edit.SetBackgroundColor(RGB(42, 80, 120));
  REQUIRE(painted(RGB(42, 80, 120)));
  return true;
}
bool EditFont() {
  Screen screen;
  Edit edit;
  HWND h = CreateWindowExW(
      0, L"EDIT", L"text", WS_VISIBLE | WS_CHILD | ES_AUTOHSCROLL, 0, 0, 200, 60, screen.h, nullptr, nullptr, nullptr);
  const auto original = SendMessageW(h, WM_GETFONT, 0, 0);
  REQUIRE(edit.Attach(h));
  const auto margins = SendMessageW(h, EM_GETMARGINS, 0, 0);
  RECT before{}, after{};
  GetClientRect(h, &before);
  LOGFONTW spec{};
  spec.lfHeight = -30;
  wcscpy_s(spec.lfFaceName, L"Segoe UI");
  edit.SetFont(&spec);
  auto font = reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0));
  LOGFONTW used{};
  REQUIRE(font == edit.GetFont() && GetObjectW(font, sizeof(used), &used) && used.lfHeight == -30);
  // The centered text area follows the font. The margins stay.
  GetClientRect(h, &after);
  REQUIRE(after.bottom > before.bottom && SendMessageW(h, EM_GETMARGINS, 0, 0) == margins);
  edit.SetStyle(Style::Dark());
  font = reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0));
  REQUIRE(font == edit.GetFont() && GetObjectW(font, sizeof(used), &used) && used.lfHeight != -30);
  REQUIRE(edit.Detach() && SendMessageW(h, WM_GETFONT, 0, 0) == original);
  return true;
}
// Pixels that differ from the top right corner, which is always background here.
int Ink(HWND h, int left = 0) {
  UpdateWindow(h);
  GdiFlush();
  RECT r{};
  GetClientRect(h, &r);
  HDC window = GetDC(h), copy = CreateCompatibleDC(window);
  auto bitmap = CreateCompatibleBitmap(window, r.right, r.bottom);
  auto old = SelectObject(copy, bitmap);
  BitBlt(copy, 0, 0, r.right, r.bottom, window, 0, 0, SRCCOPY);
  const auto background = GetPixel(copy, r.right - 1, 0);
  int ink = 0;
  for (int y = 0; y < r.bottom; ++y)
    for (int x = left; x < r.right; ++x)
      ink += GetPixel(copy, x, y) != background;
  SelectObject(copy, old);
  DeleteObject(bitmap);
  DeleteDC(copy);
  ReleaseDC(h, window);
  return ink;
}
// Row text follows the alignment of the STATIC style, like a label does.
bool RowTextAlignment() {
  struct Row : ListItem {
    using ListItem::DrawStaticText;
  } row;
  constexpr int width = 300, height = 40;
  const HDC screen = GetDC(nullptr);
  detail::BitmapSurface surface;
  const bool created = surface.Create(screen, width, height);
  ReleaseDC(nullptr, screen);
  REQUIRE(created);
  const HDC dc = surface.DC();
  // Returns the free space on both sides of the text.
  auto margins = [&](DWORD style) {
    const RECT area{0, 0, width, height};
    FillRect(dc, &area, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    row.DrawStaticText(L"text", dc, area, RGB(0, 0, 0), static_cast<HFONT>(nullptr), style);
    int first = width, last = -1;
    for (int x = 0; x < width; ++x)
      for (int y = 0; y < height; ++y)
        if (GetPixel(dc, x, y) != RGB(255, 255, 255)) {
          first = (std::min)(first, x);
          last = x;
        }
    return std::pair{first, width - 1 - last};
  };
  const auto left = margins(SS_LEFT), center = margins(SS_CENTER), right = margins(SS_RIGHT);
  REQUIRE(left.first < 5 && left.second > 200);
  REQUIRE(right.second < 5 && right.first > 200);
  REQUIRE(center.first > 100 && std::abs(center.first - center.second) < 5);
  return true;
}
bool Ampersand() {
  Screen screen;
  Label label;
  REQUIRE(label.Attach(screen.child(60, 30)));
  label.SetText(L"&");
  REQUIRE(Ink(label.GetWindow()) > 0);
  LayeredLabel layers;
  REQUIRE(layers.Attach(screen.child(60, 30)));
  layers.AddLayer(L"&", RGB(0, 0, 0));
  REQUIRE(Ink(layers.GetWindow()) > 0);
  CheckBox box;
  REQUIRE(box.Attach(screen.child(60, 30)));
  box.SetText(L"&");
  REQUIRE(Ink(box.GetWindow(), box.Px(box.GetStyle().checkSize + 6)) > 0);
  // The measured width must match, or the following pieces and their hit areas shift.
  RichLink rich;
  rich.AddPiece(L"R&D", 1);
  rich.AddPiece(L"RD", 2);
  REQUIRE(rich.Attach(screen.child(200, 30)));
  REQUIRE(Ink(rich.GetWindow()) > 0);
  const auto joined = rich.ActionBounds(1), plain = rich.ActionBounds(2);
  REQUIRE(joined.right - joined.left > plain.right - plain.left);
  SubitemList rows(screen, 1);
  rows.Paint();
  REQUIRE(Ink(rows.h) > 0);
  return true;
}
// Losing the focus, the capture or the enabled state cancels a press. The host may destroy the control then.
template <class T>
bool DestroyedByCancel() {
  for (int cause = 0; cause < 3; ++cause) {
    Screen screen;
    Doomed<T> doomed;
    const HWND h = screen.child(200, 90);
    REQUIRE(doomed.control->Attach(h));
    UpdateWindow(h);
    Hook hook(h, [&](UINT m, WPARAM) {
      if (m == WM_CAPTURECHANGED)
        doomed.Destroy();
    });
    Mouse(h, WM_LBUTTONDOWN, 5, 5);
    REQUIRE(GetCapture() == h);
    if (cause == 2)
      EnableWindow(h, FALSE);
    else
      SendMessageW(h, cause ? WM_CANCELMODE : WM_KILLFOCUS, 0, 0);
    REQUIRE(doomed.Untouched());
  }
  return true;
}
bool DestroyDuringCancel() {
  return DestroyedByCancel<Button>() && DestroyedByCancel<RichLink>() && DestroyedByCancel<CheckBox>();
}
// Disabling a control while it releases the mouse withdraws the click.
bool DisabledByRelease() {
  Screen screen;
  Button button;
  RichLink rich;
  CheckBox box;
  rich.AddPiece(L"a long link", 7);
  for (Control* control : std::initializer_list<Control*>{&button, &rich, &box}) {
    const HWND h = screen.child(120, 40);
    REQUIRE(control->Attach(h));
    UpdateWindow(h);
    Hook hook(h, [&](UINT m, WPARAM) {
      if (m == WM_CAPTURECHANGED)
        EnableWindow(h, FALSE);
    });
    Click(h, 10, 20);
    Pump(20);
    REQUIRE(!control->IsEnabled());
    DestroyWindow(h);
  }
  REQUIRE(screen.clicks == 0 && screen.items == 0 && !box.IsChecked());
  return true;
}
void Resize(HWND h, int width, int height) {
  SetWindowPos(h, nullptr, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  UpdateWindow(h);
}
// A focused row that was only partly in view must not vanish when the list shrinks.
bool PartlyVisibleFocus() {
  Screen screen;
  Rows rows(screen, 50, 119);
  SetFocus(rows.h);
  Click(rows.h, 20, 110);
  UpdateWindow(rows.h);
  REQUIRE(GetFocus() == rows.h && rows.list.GetFocusedIndex() == 3 && rows.Offset() == 0);
  // Restyling does not hide more of the row, so nothing moves.
  rows.list.SetStyle(Style::Dark());
  UpdateWindow(rows.h);
  REQUIRE(rows.Offset() == 0);
  Resize(rows.h, 300, 102);
  const auto row = rows.list.ItemBounds(3);
  REQUIRE(row.top >= 0 && row.bottom <= 102);
  return true;
}
// Deleting a row and shrinking the list before the next paint must not hide the focused row.
bool DeleteThenShrink() {
  for (size_t removed : {size_t(40), size_t(0)}) {
    Screen screen;
    Rows rows(screen, 50);
    SetFocus(rows.h);
    REQUIRE(GetFocus() == rows.h && rows.list.FocusItem(4));
    UpdateWindow(rows.h);
    rows.list.DeleteItem(removed);
    Resize(rows.h, 300, 102);
    const auto row = rows.list.ItemBounds(rows.list.GetFocusedIndex());
    REQUIRE(row.top >= 0 && row.bottom <= 102);
  }
  return true;
}
// Rows that move under a resting pointer hand over the hover at once.
bool KeyboardScrollHover() {
  Screen screen;
  Rows rows(screen, 50);
  rows.list.FocusItem(4);
  Mouse(rows.h, WM_MOUSEMOVE, 20, 85);
  REQUIRE(rows.Hovered() == 1);
  SendMessageW(rows.h, WM_KEYDOWN, VK_DOWN, 0);
  auto hot = [&] {
    return rows.Hovered() == 1 && rows.items[size_t((rows.Offset() + 85) / 34)].IsHoverState();
  };
  REQUIRE(rows.Offset() == 34 && hot());
  SendMessageW(rows.h, WM_VSCROLL, SB_PAGEDOWN, 0);
  REQUIRE(rows.Offset() == 204 && hot());
  return true;
}
// Row content ends where the scrollbar begins, also when the bar appears later.
bool ScrollbarRoom() {
  Screen screen;
  Rows rows(screen, 3);
  auto style = rows.list.GetStyle();
  style.scrollWidth = 40;
  style.padding = 5;
  rows.list.SetStyle(style);
  rows.items[0].text = std::wstring(200, L'M');
  rows.list.RepaintItems();
  auto ink = [&](int from, int to) {
    const Shot shot(rows.h);
    int n = 0;
    for (int y = 0; y < 34; ++y)
      for (int x = from; x < to; ++x)
        n += shot.At(x, y) != style.surface;
    return n;
  };
  REQUIRE(ink(255, 295) > 0 && ink(295, 300) == 0);
  std::deque<TextItem> more;
  for (int i = 0; i < 20; ++i) {
    more.emplace_back(L"more");
    rows.list.AddItem(&more.back());
  }
  UpdateWindow(rows.h);
  const int end = rows.list.ItemBounds(0).right;
  REQUIRE(end == 260 && ink(200, 255) > 0 && ink(255, 260) == 0);
  while (rows.list.GetItemCount() > 3)
    rows.list.DeleteItem(size_t(3));
  REQUIRE(ink(255, 295) > 0);
  // Subitems of a template are laid out in the same room.
  SubitemList table(screen, 40);
  SetWindowPos(table.h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  REQUIRE(table.list.SetTemplate(201));
  table.list.SetStyle(style);
  table.Paint();
  const auto part = table.items[0].parts[0];
  const auto bounds = table.list.ItemBounds(0);
  REQUIRE(bounds.right == 350 && part.right <= bounds.right && part.right > bounds.right - 40);
  return true;
}
bool ClickModeHover() {
  Screen screen;
  Rows rows(screen, 3);
  Mouse(rows.h, WM_MOUSEMOVE, 20, 10);
  REQUIRE(rows.Hovered() == 1);
  rows.list.SetSubitemClickMode(true);
  Mouse(rows.h, WM_MOUSEMOVE, 25, 12);
  REQUIRE(rows.Hovered() == 0);
  return true;
}
LOGFONTW LargeFont() {
  LOGFONTW spec{};
  spec.lfHeight = -26;
  wcscpy_s(spec.lfFaceName, L"Segoe UI");
  return spec;
}
bool FontRepaints() {
  Screen screen;
  Label label;
  Link link;
  Button button;
  CheckBox box;
  RichLink rich;
  rich.AddPiece(L"link", 1);
  auto spec = LargeFont();
  for (Control* control : std::initializer_list<Control*>{&label, &link, &button, &box, &rich}) {
    const HWND h = screen.child(200, 40);
    REQUIRE(control->Attach(h));
    const Shot before(h);
    control->SetFont(&spec);
    REQUIRE(!(Shot(h) == before));
    DestroyWindow(h);
  }
  return true;
}
// WM_SETFONT reaches the text of list rows, and WM_GETFONT returns the font in use.
bool WindowFont() {
  Screen screen;
  Rows rows(screen, 3);
  const auto spec = LargeFont();
  const HFONT font = CreateFontIndirectW(&spec);
  const Shot before(rows.h);
  SendMessageW(rows.h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
  const bool rowsChanged = !(Shot(rows.h) == before);
  Label label;
  Link link;
  bool same = SendMessageW(rows.h, WM_GETFONT, 0, 0) == reinterpret_cast<LRESULT>(font);
  for (Control* control : std::initializer_list<Control*>{&label, &link}) {
    const HWND h = screen.child(200, 40);
    REQUIRE(control->Attach(h));
    same = same && SendMessageW(h, WM_GETFONT, 0, 0) == reinterpret_cast<LRESULT>(control->GetFont());
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    same = same && SendMessageW(h, WM_GETFONT, 0, 0) == reinterpret_cast<LRESULT>(font);
    control->Detach();
  }
  rows.list.Detach();
  DeleteObject(font);
  REQUIRE(rowsChanged);
  REQUIRE(same);
  return true;
}
bool ButtonStateColors() {
  Screen screen;
  Button button;
  const HWND h = screen.child(120, 40);
  REQUIRE(button.Attach(h));
  const auto hover = RGB(1, 2, 200), pressed = RGB(200, 2, 1), disabled = RGB(2, 200, 1);
  button.SetHoverColor(hover);
  button.SetPressedColor(pressed);
  button.SetDisabledForegroundColor(disabled);
  SetWindowTextW(h, L"\u2588\u2588");
  Mouse(h, WM_MOUSEMOVE, 5, 5);
  REQUIRE(Shot(h).At(60, 3) == hover);
  Mouse(h, WM_LBUTTONDOWN, 5, 5);
  REQUIRE(Shot(h).At(60, 3) == pressed);
  Mouse(h, WM_LBUTTONUP, 5, 5);
  button.SetEnabled(false);
  REQUIRE(Shot(h).Count(disabled, 120) > 20);
  return true;
}
bool CheckBoxWithoutCaption() {
  Screen screen;
  CheckBox box;
  const HWND h = screen.child(120, 40);
  REQUIRE(box.Attach(h));
  box.SetChecked(true);
  const int marked = Shot(h).Count(box.GetStyle().accent, 30);
  box.ClearPieces();
  REQUIRE(marked > 0 && Shot(h).Count(box.GetStyle().accent, 30) == marked);
  box.SetChecked(false);
  REQUIRE(Shot(h).Count(box.GetStyle().accent, 30) == 0 && Shot(h).Count(box.GetStyle().border, 30) > 0);
  return true;
}
// A label that keeps the picture behind it must still know that picture after printing.
bool PrintKeepsBackground() {
  Screen screen;
  Label label;
  const HWND h = screen.child(200, 40);
  REQUIRE(label.Attach(h));
  label.DoEraseBackground(false);
  const auto backdrop = RGB(250, 240, 200);
  const HDC dc = GetDC(h);
  const HBRUSH brush = CreateSolidBrush(backdrop);
  const RECT all{0, 0, 200, 40};
  FillRect(dc, &all, brush);
  DeleteObject(brush);
  ReleaseDC(h, dc);
  label.SetText(L"A long caption");
  REQUIRE(Shot(h).Count(backdrop, 200) < 200 * 40);
  const Shot printed(h, true);
  label.SetText(L"");
  REQUIRE(Shot(h).Count(backdrop, 200) == 200 * 40);
  return true;
}
bool LinkColorRepaints() {
  Screen screen;
  RichLink rich;
  rich.AddPiece(L"\u2588\u2588", 1);
  const HWND h = screen.child(120, 40);
  REQUIRE(rich.Attach(h));
  UpdateWindow(h);
  const auto color = RGB(250, 10, 20);
  rich.SetLinkColor(color);
  REQUIRE(Shot(h).Count(color, 120) > 20);
  return true;
}
// The vertical margin moves a symbol as far as it moves the standard mark.
bool CheckBoxVerticalMargin() {
  Screen screen;
  for (bool symbol : {false, true}) {
    CheckBox box;
    const HWND h = screen.child(60, 60);
    SetWindowTextW(h, L"");
    REQUIRE(box.Attach(h));
    if (symbol)
      box.SetCheckSymbol(CheckBox::CHECK_UNCHECKED, L'\u25a0');
    auto top = [&] {
      const Shot shot(h);
      for (int y = 0; y < shot.height; ++y)
        for (int x = 0; x < 30; ++x)
          if (shot.At(x, y) != box.GetStyle().surface)
            return y;
      return -1;
    };
    const int before = top();
    box.SetCheckboxMargin(0, 10);
    REQUIRE(before > 0 && top() - before == box.Px(10));
    DestroyWindow(h);
  }
  return true;
}
// Replacing the text of a pressed link releases the mouse, and the host may destroy the link then.
template <class T>
bool DestroyedByReplacement() {
  for (bool text : {false, true}) {
    Screen screen;
    Doomed<T> doomed;
    const HWND h = screen.child(200, 40);
    REQUIRE(doomed.control->Attach(h));
    UpdateWindow(h);
    Hook hook(h, [&](UINT m, WPARAM) {
      if (m == WM_CAPTURECHANGED)
        doomed.Destroy();
    });
    Mouse(h, WM_LBUTTONDOWN, 5, 5);
    REQUIRE(GetCapture() == h);
    if (text)
      doomed.control->SetText(L"replacement");
    else
      doomed.control->ClearPieces();
    REQUIRE(doomed.Untouched());
  }
  return true;
}
bool DestroyDuringReplacement() {
  return DestroyedByReplacement<RichLink>() && DestroyedByReplacement<CheckBox>();
}
// A link that appears while the mouse is released was never pressed.
bool ReplacedDuringRelease() {
  Screen screen;
  RichLink rich;
  rich.AddPiece(L"first link", 7);
  const HWND h = screen.child(200, 40);
  REQUIRE(rich.Attach(h));
  UpdateWindow(h);
  bool replace = true;
  Hook hook(h, [&](UINT m, WPARAM) {
    if (m == WM_CAPTURECHANGED && std::exchange(replace, false)) {
      rich.ClearPieces();
      rich.AddPiece(L"other link", 99);
      UpdateWindow(h);
    }
  });
  Click(h, 5, 20);
  REQUIRE(!replace && screen.items == 0);
  Click(h, 5, 20);
  REQUIRE(screen.items == 1 && screen.action == 99);
  // New text beside a check box does not withdraw a click on the box.
  CheckBox box;
  const HWND other = screen.child(200, 40);
  REQUIRE(box.Attach(other));
  UpdateWindow(other);
  Hook caption(other, [&](UINT m, WPARAM) {
    if (m == WM_CAPTURECHANGED)
      box.SetText(L"new caption");
  });
  Click(other, 5, 20);
  REQUIRE(box.IsChecked());
  return true;
}
// A press ends when the host passes the focus on.
bool FocusMovedByPress() {
  Screen screen;
  const HWND edit =
      CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE, 0, 200, 80, 30, screen.h, nullptr, nullptr, nullptr);
  Button button;
  RichLink rich;
  CheckBox box;
  List list;
  TextItem item(L"row");
  rich.AddPiece(L"a long link", 7);
  for (Control* control : std::initializer_list<Control*>{&button, &rich, &box, &list}) {
    const HWND h = screen.child(120, 40);
    REQUIRE(control->Attach(h));
    if (control == &list)
      list.AddItem(&item);
    UpdateWindow(h);
    {
      Hook hook(h, [&](UINT m, WPARAM) {
        if (m == WM_SETFOCUS)
          SetFocus(edit);
      });
      Click(h, 10, 20);
      Pump(20);
      REQUIRE(GetFocus() == edit && GetCapture() == nullptr);
      REQUIRE(screen.clicks == 0 && screen.items == 0 && !box.IsChecked());
    }
    // The next click works again.
    Click(h, 10, 20);
    Pump(20);
    REQUIRE(screen.clicks + screen.items + box.IsChecked() == 1);
    screen.clicks = screen.items = 0;
    box.SetChecked(false);
    Pump(5);
    control->Detach();
    DestroyWindow(h);
  }
  return true;
}
// A custom painter need not clear its structure first.
bool PlainPaintStructure() {
  struct Painter : Label {
    bool printed = false;
    LRESULT OnPaint(WPARAM, LPARAM) override {
      PAINTSTRUCTEX paint;
      std::memset(&paint, 0xCC, sizeof(paint));
      if (Prepaint(paint)) {
        SetPixel(paint.memoryContext, 5, 5, RGB(200, 10, 20));
        Postpaint(paint);
        printed = true;
      }
      return 0;
    }
  } label;
  Screen screen;
  const HWND h = screen.child(60, 30);
  REQUIRE(label.Attach(h));
  REQUIRE(Shot(h).At(5, 5) == RGB(200, 10, 20));
  label.printed = false;
  const Shot print(h, true);
  REQUIRE(label.printed && print.At(5, 5) == RGB(200, 10, 20));
  return true;
}
// Rows can become smaller than the part of the focused row that was hidden.
bool SmallerFocusedRow() {
  Screen screen;
  Rows rows(screen, 50, 160);
  rows.list.SetRowHeight(50);
  UpdateWindow(rows.h);
  SetFocus(rows.h);
  Click(rows.h, 20, 155);
  UpdateWindow(rows.h);
  REQUIRE(GetFocus() == rows.h && rows.list.GetFocusedIndex() == 3 && rows.Offset() == 0);
  rows.list.SetRowHeight(30);
  Resize(rows.h, 300, 90);
  const auto row = rows.list.ItemBounds(3);
  REQUIRE(row.top >= 0 && row.bottom <= 90);
  return true;
}
// Row positions have to be right before the list paints again.
bool PositionsBeforePaint() {
  Screen screen;
  Rows rows(screen, 100);
  for (bool focused : {false, true}) {
    if (focused)
      SetFocus(rows.h);
    REQUIRE((GetFocus() == rows.h) == focused && rows.list.FocusItem(60));
    UpdateWindow(rows.h);
    auto settled = [&] {
      const auto before = rows.list.ItemBounds(60);
      UpdateWindow(rows.h);
      const auto after = rows.list.ItemBounds(60);
      return before.top == after.top && before.bottom == after.bottom && after.top > -500 && after.top < 500;
    };
    rows.list.SetStyle(focused ? Style::Dark() : Style::Light());
    REQUIRE(settled());
    SetWindowPos(rows.h, nullptr, 0, 0, 300, 90, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    REQUIRE(settled());
    rows.list.SetRowHeight(50);
    REQUIRE(settled());
    rows.list.DeleteItem(size_t(0));
    REQUIRE(settled());
    Resize(rows.h, 300, 170);
    rows.list.SetRowHeight(34);
    UpdateWindow(rows.h);
  }
  return true;
}
// A key that interrupts a wheel scroll must not lose the row under a resting pointer.
bool InterruptedScrollHover() {
  UINT lines = 3;
  SystemParametersInfoW(SPI_GETWHEELSCROLLLINES, 0, &lines, 0);
  POINT pointer{};
  Screen screen;
  Rows rows(screen, 100);
  if (GetCursorPos(&pointer))
    SetWindowPos(screen.h, HWND_TOPMOST, pointer.x - 100, pointer.y - 80, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
  Pump(50);
  if (!lines || WindowFromPoint(pointer) != rows.h) {
    std::printf("interrupted scroll hover skipped, the pointer or the wheel is not available\n");
    return true;
  }
  Mouse(rows.h, WM_MOUSEMOVE, 100, 80);
  REQUIRE(rows.Hovered() == 1);
  SendMessageW(rows.h, WM_MOUSEWHEEL, MAKEWPARAM(0, WORD(-WHEEL_DELTA)), 0);
  REQUIRE(rows.Hovered() == 0);
  REQUIRE(rows.list.FocusItem(2));
  Pump(100);
  REQUIRE(rows.Hovered() == 1);
  // Restyling rebuilds the rows under the pointer.
  rows.list.SetStyle(Style::Dark());
  Pump(100);
  REQUIRE(rows.Hovered() == 1);
  return true;
}
// Keeping the focused row in view moves another row under the pointer.
bool ResizeHover() {
  Screen screen;
  Rows rows(screen, 50);
  SetFocus(rows.h);
  REQUIRE(GetFocus() == rows.h && rows.list.FocusItem(4));
  Mouse(rows.h, WM_MOUSEMOVE, 20, 10);
  REQUIRE(rows.items[0].IsHoverState());
  Resize(rows.h, 300, 102);
  REQUIRE(rows.Offset() == 68 && !rows.items[0].IsHoverState());
  return true;
}
// A new caption can move a link away from a resting pointer, or under it.
bool CaptionMovesLink() {
  Screen screen;
  CheckBox box;
  const HWND h = screen.child(390, 40);
  SetWindowTextW(h, L"ab");
  REQUIRE(box.Attach(h));
  box.AddPiece(L"link", 7);
  UpdateWindow(h);
  const int x = box.ActionBounds(1).left + 3;
  Mouse(h, WM_MOUSEMOVE, x, 20);
  REQUIRE(box.Pieces()[1].state == Control::HOVER);
  SetWindowTextW(h, L"a very much longer caption");
  UpdateWindow(h);
  REQUIRE(box.ActionBounds(1).left > x && box.Pieces()[1].state == Control::NORMAL);
  SetWindowTextW(h, L"ab");
  UpdateWindow(h);
  REQUIRE(box.Pieces()[1].state == Control::HOVER);
  SendMessageW(h, WM_MOUSELEAVE, 0, 0);
  SetWindowTextW(h, L"abc");
  UpdateWindow(h);
  REQUIRE(box.Pieces()[1].state == Control::NORMAL);
  return true;
}
LONG FontHeight(HFONT font) {
  LOGFONTW spec{};
  return GetObjectW(font, sizeof(spec), &spec) ? spec.lfHeight : 0;
}
// Colors and fonts set directly survive a new scale. Only SetStyle resets them.
bool ScaleKeepsOverrides() {
  Screen screen;
  Label label;
  LayeredLabel layers;
  Link link;
  Button button;
  RichLink rich;
  CheckBox box;
  List list;
  Edit edit;
  Progress progress;
  Frame frame;
  Image image;
  const COLORREF own[] = {RGB(1, 2, 3), RGB(4, 5, 6), RGB(7, 8, 9), RGB(10, 11, 12), RGB(13, 14, 15)};
  for (Control* control : std::initializer_list<Control*>{
           &label, &layers, &link, &button, &rich, &box, &list, &edit, &progress, &frame, &image}) {
    const HWND h = CreateWindowExW(0,
                                   control == &edit ? L"EDIT" : L"STATIC",
                                   L"sample",
                                   WS_CHILD | WS_VISIBLE,
                                   0,
                                   0,
                                   200,
                                   60,
                                   screen.h,
                                   nullptr,
                                   nullptr,
                                   nullptr);
    REQUIRE(control->Attach(h));
    control->UpdateDpi(96);
    auto colors = [&] {
      return std::vector<COLORREF>{control->GetForegroundColor(),
                                   control->GetBackgroundColor(),
                                   control->GetHoverColor(),
                                   control->GetPressedColor(),
                                   control->GetDisabledForegroundColor()};
    };
    auto height = [&] {
      return FontHeight(reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0)));
    };
    const auto styled = colors();
    const LONG styledHeight = height();
    control->SetForegroundColor(own[0]);
    control->SetBackgroundColor(own[1]);
    control->SetHoverColor(own[2]);
    control->SetPressedColor(own[3]);
    control->SetDisabledForegroundColor(own[4]);
    const std::vector<COLORREF> expected(std::begin(own), std::end(own));
    // First the colors alone: the font still belongs to the style and follows it.
    control->UpdateDpi(192);
    REQUIRE(colors() == expected && height() == -MulDiv(control->GetStyle().pointSize, 192, 72));
    control->UpdateDpi(96);
    auto spec = LargeFont();
    control->SetFont(&spec);
    // Many changes must not add up rounding errors.
    for (UINT dpi : {120, 144, 168, 120, 192, 144}) {
      control->UpdateDpi(dpi);
      REQUIRE(colors() == expected && height() == MulDiv(-26, dpi, 96));
    }
    control->UpdateDpi(96);
    REQUIRE(height() == -26);
    control->SetStyle(control->GetStyle());
    REQUIRE(colors() == styled && height() == styledHeight);
    // A font from the application, which may delete it once the control has made its own.
    const HFONT font = CreateFontIndirectW(&spec);
    SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    control->UpdateDpi(192);
    DeleteObject(font);
    REQUIRE(height() == -52);
    control->Detach();
    DestroyWindow(h);
  }
  return true;
}
// The same for colors and fonts that only one kind of control has.
bool ScaleKeepsSpecialOverrides() {
  Screen screen;
  const auto color = RGB(250, 10, 20);
  auto spec = LargeFont();
  struct Probe : List {
    LONG Height(LIST_FONT font) const { return FontHeight(paintInfo.fonts[font]); }
    COLORREF Color(LIST_COLOR index) const { return paintInfo.colors[index]; }
  } list;
  const HWND rows = screen.child(200, 80);
  REQUIRE(list.Attach(rows));
  list.UpdateDpi(96);
  const LONG secondary = list.Height(SECONDARY_FONT);
  list.SetColor(NORMAL_BACKGROUND, color);
  list.List::SetFont(BOLD_FONT, &spec);
  list.UpdateDpi(144);
  REQUIRE(list.Color(NORMAL_BACKGROUND) == color && list.Height(BOLD_FONT) == -39);
  REQUIRE(list.Height(NORMAL_FONT) == -MulDiv(list.GetStyle().pointSize, 144, 72));
  list.UpdateDpi(96);
  REQUIRE(list.Height(BOLD_FONT) == -26 && list.Height(SECONDARY_FONT) == secondary);
  // A font for the whole list replaces the single one. The second line stays one point smaller.
  spec.lfHeight = -40;
  list.Control::SetFont(&spec);
  list.UpdateDpi(144);
  REQUIRE(list.Height(BOLD_FONT) == -60 && list.Height(SECONDARY_FONT) == -58);
  list.SetStyle(Style::Dark());
  REQUIRE(list.Color(NORMAL_BACKGROUND) == Style::Dark().surface && list.Height(BOLD_FONT) != -60);
  list.Detach();

  RichLink rich;
  rich.AddPiece(L"\u2588\u2588", 1);
  const HWND caption = screen.child(200, 60);
  REQUIRE(rich.Attach(caption));
  rich.UpdateDpi(96);
  rich.SetLinkColor(color);
  rich.UpdateDpi(144);
  REQUIRE(Shot(caption).Count(color, 200) > 20);
  rich.Detach();

  struct Mark : CheckBox {
    LONG Height() const { return FontHeight(checkFont); }
  } box;
  const HWND check = screen.child(200, 60);
  spec.lfHeight = -26;
  // Set before attachment, the size is taken as it is.
  box.SetCheckFont(&spec);
  REQUIRE(box.Attach(check) && box.Height() == -26);
  const UINT dpi = box.GetDpi();
  box.UpdateDpi(dpi * 2);
  REQUIRE(box.Height() == -52);
  box.SetStyle(Style::Dark());
  REQUIRE(box.Height() == -52);
  box.UpdateDpi(dpi);
  REQUIRE(box.Height() == -26);
  box.Detach();
  return true;
}
// Changes made while drawing is off show as soon as it is on again.
bool RedrawAfterPause() {
  Screen screen;
  Label label;
  LayeredLabel layers;
  Link link;
  Button button;
  RichLink rich;
  CheckBox box;
  List list;
  Edit edit;
  Progress progress;
  Frame frame;
  Image image;
  for (Control* control : std::initializer_list<Control*>{
           &label, &layers, &link, &button, &rich, &box, &list, &edit, &progress, &frame, &image}) {
    const HWND h = CreateWindowExW(0,
                                   control == &edit ? L"EDIT" : L"STATIC",
                                   L"sample",
                                   WS_CHILD | WS_VISIBLE,
                                   0,
                                   0,
                                   200,
                                   60,
                                   screen.h,
                                   nullptr,
                                   nullptr,
                                   nullptr);
    REQUIRE(control->Attach(h));
    const Shot before(h);
    control->SetRedraw(false);
    control->SetStyle(Style::Dark());
    REQUIRE(Shot(h) == before);
    control->SetRedraw(true);
    REQUIRE(!(Shot(h) == before));
    control->Detach();
    DestroyWindow(h);
  }
  return true;
}
// WM_SETFONT can ask a control not to repaint yet. The next paint uses the new font.
bool FontWithoutRedraw() {
  Screen screen;
  Rows rows(screen, 3);
  const auto spec = LargeFont();
  const HFONT font = CreateFontIndirectW(&spec);
  const Shot before(rows.h);
  SendMessageW(rows.h, WM_SETFONT, reinterpret_cast<WPARAM>(font), FALSE);
  const bool pending = GetUpdateRect(rows.h, nullptr, FALSE) != FALSE;
  InvalidateRect(rows.h, nullptr, FALSE);
  const bool changed = !(Shot(rows.h) == before);
  rows.list.Detach();
  DeleteObject(font);
  REQUIRE(!pending);
  REQUIRE(changed);
  return true;
}
// Native sliders keep their old background unless the page tells them about new colors.
bool StyleLabTheme() {
  Screen screen;
  gallery::StyleLabPage page;
  REQUIRE(page.Open(screen.h, Style::Light(), [](const std::wstring&) {}));
  SetWindowPos(page.GetWindow(), HWND_TOP, 0, 0, 400, 240, SWP_SHOWWINDOW | SWP_NOACTIVATE);
  page.Layout();
  HWND slider = nullptr;
  int sliders = 0;
  while ((slider = FindWindowExW(page.GetWindow(), slider, TRACKBAR_CLASSW, nullptr)) != nullptr) {
    ++sliders;
    page.SetTheme(Style::Light());
    Pump(20);
    REQUIRE(Shot(slider).At(1, 1) == Style::Light().surface);
    page.SetTheme(Style::Dark());
    Pump(20);
    REQUIRE(Shot(slider).At(1, 1) == Style::Dark().surface);
  }
  REQUIRE(sliders == 2);
  return true;
}
// Focus, capture, text and state changes all reach application code, which may destroy the control or its
// window. Each control does everything it can do while that happens inside every one of those notifications.
template <class T>
bool SurvivesHandlers(const char* name) {
  using Step = void (*)(T&, HWND);
  constexpr bool painted = !std::is_same_v<T, Edit>;
  std::deque<TextItem> rows;
  for (int i = 0; i < 40; ++i)
    rows.emplace_back(L"row");
  const std::vector<std::vector<Step>> actions = {
      {[](T&, HWND h) {
         Mouse(h, WM_LBUTTONDOWN, 5, 5);
       },
       [](T&, HWND h) {
         Mouse(h, WM_LBUTTONUP, 5, 5);
       }},
      {[](T&, HWND h) {
         Mouse(h, WM_LBUTTONDOWN, 197, 5);
       },
       [](T&, HWND h) {
         SetWindowPos(h, nullptr, 0, 0, 180, 70, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
       }},
      {[](T&, HWND h) {
         Mouse(h, WM_LBUTTONDOWN, 5, 5);
       },
       [](T&, HWND h) {
         SendMessageW(h, WM_CANCELMODE, 0, 0);
       }},
      {[](T&, HWND h) {
         Mouse(h, WM_LBUTTONDOWN, 5, 5);
       },
       [](T& c, HWND) {
         c.SetEnabled(false);
       }},
      {[](T&, HWND h) {
         Mouse(h, WM_LBUTTONDOWN, 5, 5);
       },
       [](T& c, HWND) {
         c.SetText(L"pressed");
       }},
      {[](T&, HWND h) {
         Mouse(h, WM_LBUTTONDOWN, 5, 5);
       },
       [](T& c, HWND) {
         c.Detach();
       }},
      {[](T&, HWND h) {
         Mouse(h, WM_LBUTTONDOWN, 5, 5);
       },
       [](T&, HWND h) {
         SendMessageW(h, WM_KEYDOWN, VK_RIGHT, 0);
       }},
      {[](T&, HWND h) {
        Press(h, VK_SPACE);
      }},
      {[](T& c, HWND) {
        c.SetText(L"text");
      }},
      {[](T&, HWND h) {
        SetWindowTextW(h, L"text");
      }},
      {[](T& c, HWND) {
         c.SetEnabled(false);
       },
       [](T& c, HWND) {
         c.SetEnabled(true);
       }},
      {[](T&, HWND h) {
         Mouse(h, WM_LBUTTONDOWN, 5, 5);
       },
       [](T& c, HWND) {
         if constexpr (std::is_base_of_v<RichLink, T>)
           c.ClearPieces();
         if constexpr (std::is_same_v<T, List>)
           c.SetSubitemClickMode(true);
       }},
  };
  // Zero only records which of the others an action causes.
  constexpr UINT notices[] = {
      0, WM_SETFOCUS, WM_KILLFOCUS, WM_CAPTURECHANGED, WM_ENABLE, WM_SETTEXT, WM_COMMAND, WM_NOTIFY};
  Screen screen;
  int covered = 0;
  for (size_t action = 0; action < actions.size(); ++action) {
    std::vector<UINT> seen{0};
    for (UINT notice : notices) {
      for (bool window : {false, true}) {
        // Windows does not allow a native edit to disappear while it handles a message.
        if (std::find(seen.begin(), seen.end(), notice) == seen.end() || (window && (!painted || !notice)))
          continue;
        SetFocus(nullptr);
        Doomed<T> doomed;
        const HWND h = CreateWindowExW(0,
                                       painted ? L"STATIC" : L"EDIT",
                                       L"sample",
                                       WS_VISIBLE | WS_CHILD | (painted ? SS_NOTIFY : ES_AUTOHSCROLL),
                                       0,
                                       0,
                                       200,
                                       90,
                                       screen.h,
                                       nullptr,
                                       nullptr,
                                       nullptr);
        if constexpr (std::is_same_v<T, RichLink>)
          doomed.control->AddPiece(L"a link", 1), doomed.control->AddPiece(L"another", 2);
        REQUIRE(doomed.control->Attach(h));
        if constexpr (std::is_same_v<T, List>)
          for (auto& row : rows)
            doomed.control->AddItem(&row);
        UpdateWindow(h);
        bool fired = false;
        auto handler = [&](UINT m, WPARAM) {
          if (!notice)
            seen.push_back(m);
          if (!notice || m != notice || std::exchange(fired, true))
            return;
          if (window)
            DestroyWindow(h);
          else
            doomed.Destroy();
        };
        {
          Hook parent(screen.h, handler), child(h, handler);
          for (Step step : actions[action])
            if (!fired)
              step(*doomed.control, h);
        }
        if (fired && !window && !doomed.Untouched()) {
          std::printf("%s was used after action %zu, message %x\n", name, action, notice);
          return false;
        }
        REQUIRE(!fired || !window || !doomed.control->IsAttached());
        covered += fired;
        if (IsWindow(h))
          DestroyWindow(h);
      }
    }
  }
  // Text and enabled state reach every control.
  REQUIRE(covered >= 4);
  return true;
}
bool DestroyedByHandlers() {
  bool ok = SurvivesHandlers<Label>("Label");
  ok = SurvivesHandlers<LayeredLabel>("LayeredLabel") && ok;
  ok = SurvivesHandlers<Link>("Link") && ok;
  ok = SurvivesHandlers<Button>("Button") && ok;
  ok = SurvivesHandlers<RichLink>("RichLink") && ok;
  ok = SurvivesHandlers<CheckBox>("CheckBox") && ok;
  ok = SurvivesHandlers<List>("List") && ok;
  ok = SurvivesHandlers<Edit>("Edit") && ok;
  ok = SurvivesHandlers<Progress>("Progress") && ok;
  ok = SurvivesHandlers<Frame>("Frame") && ok;
  return SurvivesHandlers<Image>("Image") && ok;
}
// The highlight follows the pointer without waiting for it to move.
bool RestingPointer() {
  Screen screen;
  StateButton button;
  const HWND h = screen.child(120, 40);
  REQUIRE(button.Attach(h));
  Mouse(h, WM_MOUSEMOVE, 5, 5);
  REQUIRE(button.State() == Control::HOVER);
  button.SetEnabled(false);
  REQUIRE(button.State() == Control::NORMAL);
  button.SetEnabled(true);
  REQUIRE(button.State() == Control::HOVER);
  Mouse(h, WM_LBUTTONDOWN, 5, 5);
  SendMessageW(h, WM_CANCELMODE, 0, 0);
  REQUIRE(button.State() == Control::HOVER);
  Mouse(h, WM_LBUTTONDOWN, 5, 5);
  Mouse(h, WM_MOUSEMOVE, 500, 5);
  SendMessageW(h, WM_CANCELMODE, 0, 0);
  REQUIRE(button.State() == Control::NORMAL);
  Rows rows(screen, 50);
  auto hot = [&](size_t index) {
    return rows.Hovered() == 1 && rows.items[index].IsHoverState();
  };
  Mouse(rows.h, WM_MOUSEMOVE, 20, 10);
  REQUIRE(hot(0));
  rows.list.FocusItem(20);
  REQUIRE(hot(size_t((rows.Offset() + 10) / 34)));
  rows.list.DeleteItem(size_t(0));
  UpdateWindow(rows.h);
  REQUIRE(hot(size_t((rows.Offset() + 10) / 34) + 1));
  rows.list.SetStyle(Style::Dark());
  UpdateWindow(rows.h);
  REQUIRE(rows.Hovered() == 1);
  return true;
}
// A release can arrive at a new position without an intervening mouse move.
bool ReleasePosition() {
  Screen screen;
  StateButton button;
  auto h = screen.child(120, 35);
  REQUIRE(button.Attach(h));
  Mouse(h, WM_LBUTTONDOWN, 5, 5);
  Mouse(h, WM_LBUTTONUP, 150, 5);
  button.SetEnabled(false);
  button.SetEnabled(true);
  REQUIRE(button.State() == Control::NORMAL);
  RichLink rich;
  rich.AddPiece(L"First", 1);
  rich.AddPiece(L"Second", 2);
  h = screen.child(200, 35);
  REQUIRE(rich.Attach(h));
  UpdateWindow(h);
  Mouse(h, WM_LBUTTONDOWN, 5, 5);
  Mouse(h, WM_LBUTTONUP, rich.ActionBounds(2).left + 3, 5);
  rich.SetEnabled(false);
  rich.SetEnabled(true);
  REQUIRE(screen.items == 0 && rich.Pieces()[1].state == Control::HOVER);
  Rows rows(screen, 5);
  Mouse(rows.h, WM_LBUTTONDOWN, 5, 5);
  Mouse(rows.h, WM_LBUTTONUP, 5, rows.list.ItemBounds(1).top + 2);
  REQUIRE(screen.items == 0 && rows.Hovered() == 1 && rows.items[1].IsHoverState());
  return true;
}
bool HoverLifetime() {
  Screen screen;
  Rows rows(screen, 5);
  Mouse(rows.h, WM_MOUSEMOVE, 5, 5);
  REQUIRE(rows.Hovered() == 1);
  rows.list.SetEnabled(false);
  REQUIRE(rows.Hovered() == 0);
  rows.list.SetEnabled(true);
  REQUIRE(rows.Hovered() == 1);
  REQUIRE(rows.list.Detach() && rows.Hovered() == 0);
  RichLink rich;
  rich.AddPiece(L"Link", 1);
  auto h = screen.child(200, 35);
  REQUIRE(rich.Attach(h));
  UpdateWindow(h);
  Mouse(h, WM_MOUSEMOVE, 5, 5);
  REQUIRE(rich.Pieces()[0].state == Control::HOVER);
  REQUIRE(rich.Detach() && rich.Pieces()[0].state == Control::NORMAL);
  return true;
}
// Space activates the link on which it went down.
bool LinkChangedDuringKey() {
  Screen screen;
  RichLink rich;
  rich.AddPiece(L"first", 1);
  rich.AddPiece(L"second", 2);
  const HWND h = screen.child(200, 40);
  REQUIRE(rich.Attach(h));
  SendMessageW(h, WM_KEYDOWN, VK_SPACE, 0);
  SendMessageW(h, WM_KEYDOWN, VK_RIGHT, 0);
  SendMessageW(h, WM_KEYUP, VK_SPACE, 0);
  REQUIRE(screen.items == 0 && rich.FocusChild() == 2);
  Press(h, VK_SPACE);
  REQUIRE(screen.items == 1 && screen.action == 2);
  return true;
}
bool Lifetime() {
  Host host;
  REQUIRE(host.h);
  Button b;
  REQUIRE(!b.Attach(nullptr));
  auto child = host.child();
  REQUIRE(b.Attach(host.h, 5));
  REQUIRE(b.Attach(child));
  REQUIRE(b.GetWindow() == child && b.GetText() == L"sample");
  b.SetText(L"Next");
  wchar_t buf[20]{};
  GetWindowTextW(child, buf, 20);
  REQUIRE(std::wstring_view(buf) == L"Next");
  b.SetEnabled(false);
  REQUIRE(!IsWindowEnabled(child));
  EnableWindow(child, TRUE);
  REQUIRE(b.IsEnabled());
  b.SetBounds(1, 2, 140, 33);
  RECT r{};
  GetClientRect(child, &r);
  REQUIRE(r.right == 140 && r.bottom == 33);
  b.SetBackgroundProgress(130);
  REQUIRE(b.GetBackgroundProgress() == 100);
  Press(child, VK_SPACE);
  MSG message{};
  REQUIRE(PeekMessageW(&message, host.h, WM_COMMAND, WM_COMMAND, PM_REMOVE));
  REQUIRE(LOWORD(message.wParam) == 5 && message.lParam == reinterpret_cast<LPARAM>(child));
  REQUIRE(DestroyWindow(child) && !b.IsAttached());
  REQUIRE(b.Attach(host.child(6)) && b.Detach() && b.Detach());
  return true;
}
bool Styling() {
  Host host;
  Label label;
  Style s = Style::Dark();
  s.face.assign(80, L'X');
  s.pointSize = -8;
  s.radius = 22;
  s.padding = 12;
  label.SetStyle(s);
  REQUIRE(label.Attach(host.child()));
  REQUIRE(label.GetStyle().pointSize == 1 && label.GetStyle().face.size() < LF_FACESIZE);
  REQUIRE(label.GetBackgroundColor() == s.surface && label.GetForegroundColor() == s.text);
  label.SetStyle(Style::System());
  REQUIRE(label.GetBackgroundColor() == GetSysColor(COLOR_WINDOW));
  auto editH = host.child(7, L"EDIT");
  auto original = SendMessageW(editH, WM_GETFONT, 0, 0);
  {
    Edit edit;
    REQUIRE(edit.Attach(editH));
    edit.SetStyle(s);
    edit.SetHintText(L"placeholder");
    edit.ClearText();
    REQUIRE(edit.GetText().empty());
    edit.SetText(L"\u03b1\u03b2");
    REQUIRE(edit.GetText() == L"\u03b1\u03b2");
    HDC dc = GetDC(editH);
    SendMessageW(host.h, WM_CTLCOLOREDIT, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(editH));
    auto bg = GetBkColor(dc);
    ReleaseDC(editH, dc);
    REQUIRE(bg == s.field);
    s = Style::Light();
    edit.SetStyle(s);
    SendMessageW(editH, EM_SETSEL, 0, 1);
    for (UINT dpi : {96u, 120u, 144u, 192u}) {
      edit.UpdateDpi(dpi);
      for (int height : {48, 59}) {
        edit.SetBounds(0, 0, 220, height);
        RECT client{}, outer{};
        GetClientRect(editH, &client);
        GetWindowRect(editH, &outer);
        MapWindowPoints(editH, nullptr, reinterpret_cast<POINT*>(&client), 2);
        REQUIRE(abs((client.top - outer.top) - (outer.bottom - client.bottom)) <= 1);
        auto context = GetDC(editH);
        auto font = SelectObject(context, reinterpret_cast<HFONT>(SendMessageW(editH, WM_GETFONT, 0, 0)));
        TEXTMETRICW metrics{};
        GetTextMetricsW(context, &metrics);
        SelectObject(context, font);
        ReleaseDC(editH, context);
        REQUIRE(client.bottom - client.top == metrics.tmHeight);
        REQUIRE(SendMessageW(editH, EM_GETSEL, 0, 0) == MAKELONG(0, 1));
      }
    }
  }
  REQUIRE(SendMessageW(editH, WM_GETFONT, 0, 0) == original);
  RECT restored{};
  GetClientRect(editH, &restored);
  REQUIRE(restored.bottom == 59);
  auto multi = CreateWindowW(L"EDIT", L"", WS_CHILD | ES_MULTILINE, 0, 0, 220, 80, host.h, nullptr, nullptr, nullptr);
  Edit multiline;
  REQUIRE(multiline.Attach(multi));
  GetClientRect(multi, &restored);
  REQUIRE(restored.bottom == 80);
  return true;
}
bool Selection() {
  Host host;
  std::deque<TextItem> items;
  List list;
  REQUIRE(list.Attach(host.child()));
  for (auto name : {L"Red", L"Green", L"Blue"}) {
    items.emplace_back(name);
    REQUIRE(list.AddItem(&items.back()) != NOT_AN_INDEX);
  }
  REQUIRE(list.AddItem(nullptr) == NOT_AN_INDEX);
  REQUIRE(list.AddItem(&items.front()) == NOT_AN_INDEX);
  list.FilterResults(L"RE");
  REQUIRE(list.GetItemCount() == 2);
  list.SetChecked(1, true);
  REQUIRE(items[1].IsChecked());
  list.FilterResults(L"blue");
  REQUIRE(list.GetItemCount() == 1);
  REQUIRE(list.DeleteItem(&items[1]) == 1);
  list.FilterResults(L"");
  REQUIRE(list.GetItemCount() == 2 && list.GetItemByIndex(1) == &items[2]);
  REQUIRE(list.GetItemByIndex(100) == nullptr);
  items.emplace_back(L"Night", L"Dark blue");
  REQUIRE(list.AddItem(&items.back()) != NOT_AN_INDEX);
  REQUIRE(items.front().AccessibleName() == L"Red");
  REQUIRE(items.back().AccessibleName() == L"Night, Dark blue");
  list.FilterResults(L"DARK");
  REQUIRE(list.GetItemCount() == 1 && list.GetItemByIndex(0) == &items.back());
  list.SetChecked(0, true);
  list.FilterResults(L"night");
  REQUIRE(list.GetItemCount() == 1 && list.GetItemByIndex(0)->IsChecked());
  list.FilterResults(L"");
  REQUIRE(list.GetItemCount() == 3);
  CheckBox box;
  REQUIRE(box.Attach(host.child(8)));
  Press(box.GetWindow(), VK_SPACE);
  REQUIRE(box.IsChecked());
  box.SetEnabled(false);
  Press(box.GetWindow(), VK_SPACE);
  REQUIRE(box.IsChecked());
  Progress p;
  DWORD total, value;
  p.SetValue(10, 40);
  p.GetValue(total, value);
  REQUIRE(total == 10 && value == 10);
  p.SetValue(0, 0);
  p.GetValue(total, value);
  REQUIRE(total == 0);
  return true;
}
bool BackgroundTransition() {
  Screen screen;
  Label label;
  HWND h = screen.child(200, 40);
  REQUIRE(label.Attach(h));
  label.SetText(L"A long caption");
  const auto color = label.GetBackgroundColor();
  REQUIRE(Shot(h).Count(color, 200) < 8000);
  label.DoEraseBackground(false);
  label.SetText(L"");
  REQUIRE(Shot(h).Count(color, 200) == 8000);
  return true;
}

bool NestedPrint() {
  struct Nested : Label {
    HDC inner{};
    bool restored = false;
    LRESULT OnPaint(WPARAM, LPARAM) override {
      PaintScope p(*this);
      if (!p.hdc || !IsPrinting())
        return 0;
      SetTextColor(p.hdc, RGB(4, 5, 6));
      if (p.hdc != inner) {
        SendMessageW(GetWindow(), WM_PRINTCLIENT, reinterpret_cast<WPARAM>(inner), PRF_CLIENT);
        restored = IsPrinting();
      }
      return 0;
    }
  } label;
  Screen screen;
  HWND h = screen.child(100, 40);
  REQUIRE(label.Attach(h));
  Shot outer(h), inner(h);
  label.inner = inner.dc;
  SetTextColor(outer.dc, RGB(1, 2, 3));
  SetTextColor(inner.dc, RGB(7, 8, 9));
  SendMessageW(h, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(outer.dc), PRF_CLIENT);
  REQUIRE(label.restored && GetTextColor(outer.dc) == RGB(1, 2, 3));
  REQUIRE(GetTextColor(inner.dc) == RGB(7, 8, 9));
  return true;
}

bool FocusDuringKey() {
  Screen screen;
  RichLink rich;
  HWND h = screen.child(200, 40);
  rich.AddPiece(L"one", 1);
  rich.AddPiece(L"two", 2);
  REQUIRE(rich.Attach(h) && rich.FocusAction(1));
  SendMessageW(h, WM_KEYDOWN, VK_SPACE, 0);
  REQUIRE(rich.FocusAction(2));
  SendMessageW(h, WM_KEYUP, VK_SPACE, 0);
  REQUIRE(screen.items == 0);
  Press(h, VK_RETURN);
  REQUIRE(screen.items == 1 && screen.action == 2);
  return true;
}

bool MarkReattachment() {
  Host host;
  struct Mark : CheckBox {
    LONG Height() const { return FontHeight(checkFont); }
  } box;
  REQUIRE(box.Attach(host.child()));
  const auto dpi = box.GetDpi();
  box.UpdateDpi(2 * dpi);
  auto spec = LargeFont();
  box.SetCheckFont(&spec);
  REQUIRE(box.Detach() && box.Attach(host.child(6)));
  REQUIRE(box.GetDpi() == dpi && box.Height() == spec.lfHeight / 2);
  box.UpdateDpi(2 * dpi);
  REQUIRE(box.Height() == spec.lfHeight);
  return true;
}

bool LayoutBeforePaint() {
  Screen screen;
  RichLink rich;
  HWND h = screen.child(200, 40);
  SetWindowLongPtrW(h, GWL_STYLE, GetWindowLongPtrW(h, GWL_STYLE) | SS_RIGHT);
  REQUIRE(rich.Attach(h));
  rich.UpdateDpi(96);
  rich.AddPiece(L"guide", 42);
  auto before = rich.ActionBounds(1);
  REQUIRE(before.right == 200 && before.left < before.right);
  UpdateWindow(h);
  SetWindowPos(h, nullptr, 0, 0, 300, 40, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  auto after = rich.ActionBounds(1);
  REQUIRE(after.left == before.left + 100 && after.right == 300);
  auto spec = LargeFont();
  rich.SetFont(&spec);
  auto large = rich.ActionBounds(1);
  REQUIRE(large.left < after.left);
  Click(h, large.left + 1, 10);
  REQUIRE(screen.items == 1 && screen.action == 42);
  UpdateWindow(h);
  auto painted = rich.ActionBounds(1);
  REQUIRE(EqualRect(&large, &painted));
  return true;
}

bool InvalidListFont() {
  struct Probe : List {
    HFONT Normal() const { return paintInfo.fonts[NORMAL_FONT]; }
    HFONT Bold() const { return paintInfo.fonts[BOLD_FONT]; }
  } list;
  Host host;
  REQUIRE(list.Attach(host.child()));
  list.UpdateDpi(96);
  auto spec = LargeFont();
  list.SetFont(BOLD_FONT, &spec);
  const auto original = list.Bold();
  REQUIRE(FontHeight(original) == spec.lfHeight);
  list.SetFont(BOLD_FONT, nullptr);
  list.SetFont(TOTAL_FONTS, &spec);
  REQUIRE(list.Bold() == original);
  const auto normal = list.Normal();
  REQUIRE(GetObjectType(normal) == OBJ_FONT);
  list.SetColor(TOTAL_COLORS, RGB(1, 2, 3));
  REQUIRE(list.Normal() == normal && GetObjectType(normal) == OBJ_FONT);
  list.UpdateDpi(192);
  REQUIRE(FontHeight(list.Bold()) == 2 * spec.lfHeight);
  list.Detach();
  return true;
}

// Nothing may throw across a window procedure, so it is a promise that the compiler enforces.
static_assert(noexcept(Control::SubclassProc(nullptr, 0, 0, 0, 0, 0)));

bool RowsDestroyedFirst() {
  Screen screen;
  const HWND h = screen.child(200, 60);
  auto list = std::make_unique<List>();
  REQUIRE(list->Attach(h));
  // Any access to the row after its storage is gone ends the test program.
  void* page = VirtualAlloc(nullptr, sizeof(TextItem), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  REQUIRE(page);
  auto* row = new (page) TextItem(L"row");
  list->AddItem(row);
  UpdateWindow(h);
  SendMessageW(h, WM_MOUSEMOVE, 0, MAKELPARAM(5, 5));
  REQUIRE(row->IsHoverState());
  row->~TextItem();
  REQUIRE(VirtualFree(page, 0, MEM_RELEASE));
  list.reset();
  // A row that outlives its list starts fresh in the next one.
  TextItem kept(L"kept");
  list = std::make_unique<List>();
  REQUIRE(list->Attach(h) && list->AddItem(&kept) == 0);
  UpdateWindow(h);
  SendMessageW(h, WM_MOUSEMOVE, 0, MAKELPARAM(5, 5));
  REQUIRE(kept.IsHoverState());
  list = std::make_unique<List>();
  REQUIRE(list->Attach(h) && list->AddItem(&kept) == 0 && !kept.IsHoverState());
  return true;
}

bool BulkRemoval() {
  Screen screen;
  std::deque<TextItem> items;
  List list;
  REQUIRE(list.Attach(screen.child(200, 60)));
  for (int i = 0; i < 20000; ++i) {
    items.emplace_back(L"Row " + std::to_wstring(i));
    REQUIRE(list.AddItem(&items.back(), false) == size_t(i));
  }
  const auto start = GetTickCount64();
  list.FilterResults(L"Row 1");
  const size_t shown = list.GetItemCount();
  // Rows hidden by the filter go too.
  REQUIRE(list.RemoveItems([&](const ListItem& item) {
    return &item == &items[0] || &item == &items[10];
  }) == 2);
  REQUIRE(list.GetItemCount() == shown - 1 && list.GetItemIndexByPtr(&items[10]) == NOT_AN_INDEX);
  REQUIRE(list.GetItemByIndex(1) == &items[11] && list.GetItemIndexByPtr(&items[11]) == 1);
  bool thrown = false;
  try {
    list.RemoveItems([&](const ListItem& item) -> bool {
      if (&item == &items[500])
        throw 1;
      return true;
    });
  } catch (int) {
    thrown = true;
  }
  REQUIRE(thrown && list.GetItemCount() == shown - 1);
  list.ClearItems();
  REQUIRE(list.GetItemCount() == 0 && list.GetFocusedIndex() == NOT_AN_INDEX);
  // The filter still applies.
  REQUIRE(list.AddItem(&items[2]) == 0 && list.GetItemCount() == 0);
  REQUIRE(list.AddItem(&items[2]) == NOT_AN_INDEX);
  REQUIRE(list.AddItem(&items[1]) == 1 && list.GetItemCount() == 1);
  list.FilterResults(L"");
  REQUIRE(list.GetItemCount() == 2);
  // One pass takes milliseconds. Deleting the rows one by one took half a minute.
  REQUIRE(GetTickCount64() - start < 5000);
  return true;
}

bool DeleteKeepsIndices() {
  Screen screen;
  Rows rows(screen, 30);
  auto consistent = [&] {
    for (size_t i = 0; i < rows.list.GetItemCount(); ++i)
      if (rows.list.GetItemIndexByPtr(rows.list.GetItemByIndex(i)) != i)
        return false;
    return true;
  };
  REQUIRE(rows.list.DeleteItem(size_t(7)) == 29 && consistent());
  REQUIRE(rows.list.GetItemIndexByPtr(&rows.items[7]) == NOT_AN_INDEX);
  REQUIRE(rows.list.DeleteItem(size_t(28)) == 28 && consistent());
  rows.list.FilterResults(L"Row 1");
  REQUIRE(rows.list.DeleteItem(&rows.items[20]) == 11 && consistent());
  REQUIRE(rows.list.DeleteItem(&rows.items[1]) == 10 && consistent());
  REQUIRE(rows.list.GetItemByIndex(0) == &rows.items[10]);
  return true;
}

bool ContextMenu() {
  Screen screen;
  List list;
  Label label;
  Button button;
  int menus = 0;
  Hook hook(screen.h, [&](UINT m, WPARAM) {
    menus += m == WM_CONTEXTMENU;
  });
  for (Control* control : std::initializer_list<Control*>{&list, &label, &button}) {
    const HWND h = screen.child(200, 40);
    REQUIRE(control->Attach(h));
    menus = 0;
    SendMessageW(h, WM_RBUTTONDOWN, MK_RBUTTON, MAKELPARAM(5, 5));
    SendMessageW(h, WM_RBUTTONUP, 0, MAKELPARAM(5, 5));
    REQUIRE(menus == 1);
    control->Detach();
    DestroyWindow(h);
  }
  return true;
}

// Windows lets a host move a child to another parent without telling the child.
bool NewParent() {
  Screen first, second;
  Button button;
  List list;
  TextItem row(L"row");
  const HWND buttonWindow = first.child(100, 30), listWindow = first.child(100, 30);
  REQUIRE(button.Attach(buttonWindow) && list.Attach(listWindow));
  list.AddItem(&row);
  for (HWND h : {buttonWindow, listWindow}) {
    SetParent(h, second.h);
    UpdateWindow(h);
    Click(h, 5, 5);
  }
  Pump(20);
  REQUIRE(first.clicks == 0 && second.clicks == 1);
  REQUIRE(first.items == 0 && second.items == 1);
  Edit edit;
  const HWND editWindow =
      CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE, 0, 60, 100, 30, first.h, nullptr, nullptr, nullptr);
  REQUIRE(edit.Attach(editWindow));
  const auto field = RGB(12, 34, 56);
  edit.SetBackgroundColor(field);
  auto color = [&](HWND parent) {
    HDC dc = GetDC(editWindow);
    LOGBRUSH brush{};
    GetObjectW(reinterpret_cast<HBRUSH>(SendMessageW(
                   parent, WM_CTLCOLOREDIT, reinterpret_cast<WPARAM>(dc), reinterpret_cast<LPARAM>(editWindow))),
               sizeof(brush),
               &brush);
    ReleaseDC(editWindow, dc);
    return brush.lbColor;
  };
  REQUIRE(color(first.h) == field);
  SetParent(editWindow, second.h);
  UpdateWindow(editWindow);
  REQUIRE(color(second.h) == field && color(first.h) != field);
  edit.Detach();
  REQUIRE(color(second.h) != field);
  return true;
}

// The native edit must not keep a font that the wrapper deleted, whatever its parent is.
bool EditFontWithoutParentHook() {
  Screen screen;
  auto font = [](LONG height) {
    LOGFONTW spec{};
    spec.lfHeight = height;
    wcscpy_s(spec.lfFaceName, L"Segoe UI");
    return spec;
  };
  // Zero when the font was deleted.
  auto height = [](HWND h) {
    LOGFONTW used{};
    GetObjectW(reinterpret_cast<HFONT>(SendMessageW(h, WM_GETFONT, 0, 0)), sizeof(used), &used);
    return used.lfHeight;
  };
  auto create = [](DWORD style, HWND parent) {
    return CreateWindowExW(0, L"EDIT", L"text", style, 0, 0, 200, 60, parent, nullptr, nullptr, nullptr);
  };
  auto first = font(-30), second = font(-20);
  {
    Edit edit;
    const HWND h = create(WS_VISIBLE | WS_CHILD, screen.h);
    REQUIRE(edit.Attach(h));
    SetParent(h, HWND_MESSAGE);
    RECT before{}, after{};
    GetClientRect(h, &before);
    edit.SetFont(&first);
    REQUIRE(height(h) == -30);
    // The centered text area follows the font here too.
    GetClientRect(h, &after);
    REQUIRE(after.bottom > before.bottom);
    SetParent(h, screen.h);
    UpdateWindow(h);
    REQUIRE(height(h) == -30);
    edit.SetFont(&second);
    REQUIRE(height(h) == -20);
  }
  {
    const HWND h = create(WS_POPUP, nullptr);
    Edit edit;
    REQUIRE(edit.Attach(h));
    edit.SetFont(&first);
    edit.SetFont(&second);
    REQUIRE(height(h) == -20);
    edit.Detach();
    DestroyWindow(h);
  }
  HWND foreign = nullptr;
  const HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr), stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  std::thread owner([&] {
    foreign = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 50, 50, nullptr, nullptr, nullptr, nullptr);
    SetEvent(ready);
    while (MsgWaitForMultipleObjects(1, &stop, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0) {
      MSG m{};
      while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
        DispatchMessageW(&m);
    }
    DestroyWindow(foreign);
  });
  WaitForSingleObject(ready, INFINITE);
  LONG used = 0;
  {
    const HWND h = create(WS_CHILD, foreign);
    Edit edit;
    if (edit.Attach(h)) {
      edit.SetFont(&first);
      edit.SetFont(&second);
      used = height(h);
    }
    edit.Detach();
    DestroyWindow(h);
  }
  SetEvent(stop);
  owner.join();
  CloseHandle(ready);
  CloseHandle(stop);
  REQUIRE(used == -20);
  return true;
}

bool RemovalKeepsPlace() {
  struct Probe : List {
    int Offset() const { return scrollbar().offset; }
  } list;
  Screen screen;
  const HWND h = screen.child(200, 100);
  REQUIRE(list.Attach(h));
  std::deque<TextItem> items;
  for (int i = 0; i < 200; ++i)
    list.AddItem(&items.emplace_back(L"Row " + std::to_wstring(i)), false);
  UpdateWindow(h);
  REQUIRE(list.FocusItem(150));
  UpdateWindow(h);
  const int offset = list.Offset();
  const auto row = list.ItemBounds(150);
  REQUIRE(offset > 0);
  auto remove = [&](std::initializer_list<int> rows) {
    const size_t count = list.RemoveItems([&](const ListItem& item) {
      return std::any_of(rows.begin(), rows.end(), [&](int i) {
        return &item == &items[i];
      });
    });
    UpdateWindow(h);
    return count;
  };
  // Nothing matches, so nothing moves.
  REQUIRE(remove({}) == 0 && list.Offset() == offset && list.GetFocusedIndex() == 150);
  // Rows below the view.
  REQUIRE(remove({199, 198}) == 2 && list.Offset() == offset && list.GetFocusedIndex() == 150);
  // Rows above the view. The focused row stays where it is on the screen.
  REQUIRE(remove({0, 5, 9}) == 3 && list.GetFocusedIndex() == 147);
  REQUIRE(list.GetItemByIndex(147) == &items[150] && list.ItemBounds(147).top == row.top);
  // The focused row itself. Its neighbor takes over.
  REQUIRE(remove({150}) == 1 && list.GetItemByIndex(list.GetFocusedIndex()) == &items[151]);
  // An emptied list starts at the top.
  list.ClearItems();
  for (auto& item : items)
    list.AddItem(&item, false);
  UpdateWindow(h);
  REQUIRE(list.Offset() == 0 && list.GetFocusedIndex() == 0);
  return true;
}

bool ThrowingOverrides() {
  struct Row : TextItem {
    using TextItem::TextItem;
    bool fail = false;
    bool Match(const std::wstring& query) override {
      if (fail)
        throw 1;
      return TextItem::Match(query);
    }
  };
  struct Styled : Button {
    bool fail = false;
    void ApplyStyle(const Style& s, const LOGFONTW& f) override {
      if (fail)
        throw 1;
      Button::ApplyStyle(s, f);
    }
  };
  auto throws = [](const std::function<void()>& call) {
    try {
      call();
    } catch (int) {
      return true;
    }
    return false;
  };
  Screen screen;
  List list;
  REQUIRE(list.Attach(screen.child(200, 60)));
  Row one(L"one"), two(L"two");
  list.AddItem(&one);
  list.FilterResults(L"one");
  two.fail = true;
  REQUIRE(throws([&] {
    list.AddItem(&two);
  }));
  two.fail = false;
  // The list did not borrow the row, so the caller could have destroyed it.
  list.FilterResults(L"");
  REQUIRE(list.GetItemCount() == 1 && list.AddItem(&two) == 1);
  two.fail = true;
  REQUIRE(throws([&] {
    list.FilterResults(L"two");
  }));
  two.fail = false;
  REQUIRE(list.GetItemCount() == 2 && list.GetItemIndexByPtr(&two) == 1);
  // The same filter can be tried again.
  list.FilterResults(L"two");
  REQUIRE(list.GetItemCount() == 1 && list.GetItemByIndex(0) == &two);

  Styled button;
  REQUIRE(button.Attach(screen.child(100, 30)));
  button.UpdateDpi(96);
  button.fail = true;
  REQUIRE(throws([&] {
    button.SetStyle(Style::Dark());
  }));
  button.fail = false;
  // A font set afterwards is still recognized as a direct one, and rescaled.
  auto spec = LargeFont();
  button.SetFont(&spec);
  button.UpdateDpi(192);
  REQUIRE(FontHeight(button.GetFont()) == 2 * spec.lfHeight);
  return true;
}

std::vector<uint8_t> Encode(Gdiplus::Bitmap& bitmap, const wchar_t* encoder) {
  CLSID id{};
  IStream* stream = nullptr;
  std::vector<uint8_t> bytes;
  if (FAILED(CLSIDFromString(encoder, &id)) || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)))
    return bytes;
  STATSTG stat{};
  if (bitmap.Save(stream, &id) == Gdiplus::Ok && SUCCEEDED(stream->Stat(&stat, STATFLAG_NONAME))) {
    bytes.resize(size_t(stat.cbSize.QuadPart));
    ULONG read = 0;
    stream->Seek({}, STREAM_SEEK_SET, nullptr);
    stream->Read(bytes.data(), ULONG(bytes.size()), &read);
  }
  stream->Release();
  return bytes;
}
bool PictureLimits() {
  constexpr wchar_t png[] = L"{557CF406-1A04-11D3-9A73-0000F81EF32E}";
  constexpr wchar_t bmp[] = L"{557CF400-1A04-11D3-9A73-0000F81EF32E}";
  Gdiplus::Bitmap little(4, 4, PixelFormat32bppARGB);
  const auto good = Encode(little, png), other = Encode(little, bmp);
  // One bit per pixel, so the picture is small until it is decoded.
  Gdiplus::Bitmap large(8200, 8200, PixelFormat1bppIndexed);
  const auto huge = Encode(large, png);
  REQUIRE(!good.empty() && !other.empty() && !huge.empty());
  REQUIRE(huge.size() < 1024 * 1024);
  Image image;
  REQUIRE(image.SetImage(good.data(), good.size()));
  REQUIRE(!image.SetImage(other.data(), other.size()));
  REQUIRE(!image.SetImage(huge.data(), huge.size()));
  for (size_t size = 0; size < 40; ++size)
    REQUIRE(!image.SetImage(good.data(), size));
  return true;
}

bool CheckMarkHeight() {
  Host host;
  struct Mark : CheckBox {
    LONG Height() const { return FontHeight(checkboxFont); }
  } box;
  REQUIRE(box.Attach(host.child()));
  box.UpdateDpi(96);
  auto spec = LargeFont();
  for (auto [text, mark] : {std::pair(-20L, -24L), std::pair(20L, 24L), std::pair(4L, 8L), std::pair(0L, 0L)}) {
    spec.lfHeight = text;
    box.SetFont(&spec);
    REQUIRE(box.Height() == mark);
  }
  return true;
}

bool SharedResources() {
  detail::BitmapSurface surface;
  HDC screen = GetDC(nullptr);
  const bool created = surface.Create(screen, 32, 24);
  ReleaseDC(nullptr, screen);
  REQUIRE(created && GetCurrentObject(surface.DC(), OBJ_BITMAP) == surface.Bitmap());
  REQUIRE(!surface.Create(nullptr, 32, 24));
  REQUIRE(!surface.DC() && !surface.Bitmap() && !surface.Previous());
  surface.Reset();

  auto spec = LargeFont();
  detail::OwnedFont font;
  REQUIRE(font.Replace(&spec));
  HFONT first = font;
  REQUIRE(!font.Replace(nullptr) && font == first && FontHeight(font) == spec.lfHeight);
  spec.lfHeight = -17;
  REQUIRE(font.Replace(&spec) && font != first && FontHeight(font) == -17);
  // Measure live objects across replacements rather than querying a retired handle.
  DWORD warm = 0;
  for (int i = 0; i < 64; ++i) {
    {
      detail::BitmapSurface temporary;
      spec.lfHeight = -10 - i % 8;
      REQUIRE(font.Replace(&spec));
      HDC dc = GetDC(nullptr);
      const bool ok = temporary.Create(dc, 32 + i, 32);
      ReleaseDC(nullptr, dc);
      REQUIRE(ok);
    }
    if (i == 7) {
      GdiFlush();
      warm = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    }
  }
  GdiFlush();
  DWORD end = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
  std::printf("Surface and font handles after warmup %lu, after replacements %lu\n", warm, end);
  REQUIRE(warm > 0 && end <= warm + 2);
  return true;
}

bool PaintingScopes() {
  struct EarlyReturn : Label {
    bool buffered = false;
    LRESULT OnPaint(WPARAM, LPARAM) override {
      if (buffered) {
        BufferedPaint paint(*this);
        if (paint.memoryContext)
          SetTextColor(paint.memoryContext, RGB(1, 2, 3));
        return 0;
      }
      PaintScope paint(*this);
      if (paint.hdc)
        SetTextColor(paint.hdc, RGB(4, 5, 6));
      return 0;
    }
  };
  Screen screen;
  EarlyReturn label;
  HWND h = screen.child(100, 40);
  REQUIRE(label.Attach(h));
  Shot target(h);
  const COLORREF original = RGB(12, 34, 56);
  SetTextColor(target.dc, original);
  for (bool buffered : {false, true}) {
    label.buffered = buffered;
    InvalidateRect(h, nullptr, FALSE);
    UpdateWindow(h);
    REQUIRE(!GetUpdateRect(h, nullptr, FALSE));
    SendMessageW(h, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(target.dc), PRF_CLIENT);
    REQUIRE(GetTextColor(target.dc) == original);
  }
  return true;
}

bool ScaleKeepsBackgroundAndRows() {
  struct Probe : Label {
    bool Cached() const { return background_.DC() != nullptr; }
    bool Erases() const { return eraseBackground; }
  };
  Screen screen;
  Probe label;
  HWND h = screen.child(100, 40);
  REQUIRE(label.Attach(h));
  UpdateWindow(h);
  REQUIRE(label.Erases() && !label.Cached());
  label.DoEraseBackground(false);
  label.UpdateDpi(label.GetDpi() == 144 ? 96 : 144);
  UpdateWindow(h);
  REQUIRE(!label.Erases() && label.Cached());
  label.SetStyle(Style::Dark());
  UpdateWindow(h);
  REQUIRE(label.Erases() && !label.Cached());
  Rows rows(screen, 10);
  rows.list.UpdateDpi(96);
  rows.list.SetRowHeight(42);
  for (UINT dpi : {144u, 192u, 96u}) {
    rows.list.UpdateDpi(dpi);
    UpdateWindow(rows.h);
    RECT item = rows.list.ItemBounds(0);
    REQUIRE(item.bottom - item.top == MulDiv(42, dpi, 96));
  }
  return true;
}

bool InteractionColors() {
  Screen screen;
  Button button;
  HWND h = screen.child(150, 50);
  REQUIRE(button.Attach(h));
  auto style = Style::Dark();
  button.SetStyle(style);
  button.SetHoverColor(RGB(12, 34, 56));
  button.SetPressedColor(RGB(65, 43, 21));
  Mouse(h, WM_MOUSEMOVE, 30, 20);
  REQUIRE(Shot(h, true).At(30, 20) == button.GetHoverColor());
  Mouse(h, WM_LBUTTONDOWN, 30, 20);
  REQUIRE(Shot(h, true).At(30, 20) == button.GetPressedColor());
  button.SetEnabled(false);
  REQUIRE(Shot(h, true).At(30, 20) == style.disabled);
  return true;
}

bool ResourceCycle() {
  Host host;
  DWORD baseline = 0;
  for (int i = 0; i < 45; ++i) {
    {
      Button b;
      List list;
      Image img;
      Edit edit;
      LayeredLabel layers;
      RichLink rich;
      Frame frame;
      auto win = host.child();
      REQUIRE(b.Attach(win));
      b.SetStyle(Style::Dark());
      b.SetStyle(Style::Light());
      REQUIRE(list.Attach(host.child(6)));
      list.SetStyle(Style::Dark());
      REQUIRE(edit.Attach(host.child(7, L"EDIT")));
      edit.SetStyle(Style::Light());
      layers.AddLayer(L"x", RGB(1, 2, 3));
      layers.ClearLayers();
      rich.AddPiece(L"link", 1);
      rich.ClearPieces();
      Gdiplus::Bitmap picture(24, 24);
      REQUIRE(img.SetImage(&picture));
      REQUIRE(!img.SetImage(nullptr, 0));
      while (auto child = GetWindow(host.h, GW_CHILD)) {
        REQUIRE(DestroyWindow(child));
      }
    }
    if (i == 4)
      baseline = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
  }
  auto end = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
  std::printf("GDI handles after warmup %lu, after cycles %lu\n", baseline, end);
  REQUIRE(end <= baseline + 2);
  return true;
}
}  // namespace
int main() {
  INITCOMMONCONTROLSEX init{sizeof(init), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
  if (!InitCommonControlsEx(&init))
    return 2;
  if (!gallery::Page::Register())
    return 2;
  ULONG_PTR token{};
  Gdiplus::GdiplusStartupInput args;
  if (Gdiplus::GdiplusStartup(&token, &args, nullptr) != Gdiplus::Ok)
    return 3;
  struct {
    const char* name;
    bool (*run)();
  } tests[] = {{"lifetime", Lifetime},
               {"styling", Styling},
               {"selection", Selection},
               {"key release without a press", KeyRelease},
               {"quick clicks", QuickClicks},
               {"mouse release without a press", ForeignMouseRelease},
               {"wheel distance", Wheel},
               {"native painting", NativePainting},
               {"list hover", ListHover},
               {"button hover", ButtonHover},
               {"link hover", LinkHover},
               {"page scroll", PageScroll},
               {"scrollbar update", ScrollbarUpdate},
               {"delete the focused last row", DeleteFocusedLast},
               {"delete keeps position", DeleteKeepsPosition},
               {"delete after a restyle", DeleteAfterRestyle},
               {"scroll keeps its place", ScrollKeepsPlace},
               {"printing", Printing},
               {"list colors and fonts", ListColors},
               {"check box symbol colors", CheckBoxSymbolColors},
               {"check box margin", CheckBoxMargin},
               {"handed over font", HandedOverFont},
               {"narrow list scroll", NarrowScroll},
               {"reversed scroll hover", ReversedScrollHover},
               {"filter during release", FilterDuringRelease},
               {"destroy during a click", DestroyDuringClick},
               {"destroy during a cancelled press", DestroyDuringCancel},
               {"disabled during release", DisabledByRelease},
               {"partly visible focus", PartlyVisibleFocus},
               {"delete then shrink", DeleteThenShrink},
               {"keyboard scroll hover", KeyboardScrollHover},
               {"scrollbar room", ScrollbarRoom},
               {"click mode hover", ClickModeHover},
               {"font repaints", FontRepaints},
               {"window font", WindowFont},
               {"button state colors", ButtonStateColors},
               {"check box without a caption", CheckBoxWithoutCaption},
               {"print keeps the background", PrintKeepsBackground},
               {"link color repaints", LinkColorRepaints},
               {"check box vertical margin", CheckBoxVerticalMargin},
               {"destroy during replacement", DestroyDuringReplacement},
               {"replaced during release", ReplacedDuringRelease},
               {"focus moved by a press", FocusMovedByPress},
               {"plain paint structure", PlainPaintStructure},
               {"smaller focused row", SmallerFocusedRow},
               {"positions before paint", PositionsBeforePaint},
               {"interrupted scroll hover", InterruptedScrollHover},
               {"resize hover", ResizeHover},
               {"caption moves a link", CaptionMovesLink},
               {"font without redraw", FontWithoutRedraw},
               {"redraw after a pause", RedrawAfterPause},
               {"scale keeps overrides", ScaleKeepsOverrides},
               {"scale keeps special overrides", ScaleKeepsSpecialOverrides},
               {"destroyed by handlers", DestroyedByHandlers},
               {"resting pointer", RestingPointer},
               {"release position", ReleasePosition},
               {"hover lifetime", HoverLifetime},
               {"link changed during a key", LinkChangedDuringKey},
               {"replaced template", ReplacedTemplate},
               {"window caption", WindowCaption},
               {"style lab font", StyleLabFont},
               {"style lab theme", StyleLabTheme},
               {"subitem drag", SubitemDrag},
               {"subitem edges", SubitemEdges},
               {"subitem clicks", SubitemClicks},
               {"subitem hiding", SubitemHiding},
               {"subitem hover", SubitemHover},
               {"check box reattach", CheckBoxReattach},
               {"check box font", CheckBoxFont},
               {"edit drag", EditDrag},
               {"edit detach", EditDetach},
               {"edit background", EditBackground},
               {"edit font", EditFont},
               {"ampersand", Ampersand},
               {"row text alignment", RowTextAlignment},
               {"background transition", BackgroundTransition},
               {"nested print", NestedPrint},
               {"focus during key", FocusDuringKey},
               {"mark reattachment", MarkReattachment},
               {"layout before paint", LayoutBeforePaint},
               {"invalid list font", InvalidListFont},
               {"rows destroyed first", RowsDestroyedFirst},
               {"bulk removal", BulkRemoval},
               {"delete keeps indices", DeleteKeepsIndices},
               {"context menu", ContextMenu},
               {"new parent", NewParent},
               {"edit font without parent hook", EditFontWithoutParentHook},
               {"removal keeps place", RemovalKeepsPlace},
               {"throwing overrides", ThrowingOverrides},
               {"picture limits", PictureLimits},
               {"check mark height", CheckMarkHeight},
               {"shared resources", SharedResources},
               {"painting scopes", PaintingScopes},
               {"scale keeps background and rows", ScaleKeepsBackgroundAndRows},
               {"interaction colors", InteractionColors},
               {"resource cycle", ResourceCycle}};
  bool ok = true;
  for (auto& test : tests) {
    const bool passed = test.run();
    std::printf("%s: %s\n", passed ? "ok" : "FAILED", test.name);
    ok = ok && passed;
  }
  Gdiplus::GdiplusShutdown(token);
  return ok ? 0 : 1;
}
