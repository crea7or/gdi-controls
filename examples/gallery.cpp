#include "demos.h"
#include "gallery_ids.h"
#include <dwmapi.h>
#include <memory>
#pragma comment( \
    linker,      \
    "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace gallery {
bool AppsUseDarkTheme() {
  // Classic system colors can stay light even when Windows apps use dark mode.
  DWORD light = 1, size = sizeof(light);
  constexpr auto key = LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)";
  const auto status =
      RegGetValueW(HKEY_CURRENT_USER, key, L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
  return status == ERROR_SUCCESS && light == 0;
}

template <class T>
std::unique_ptr<Page> Make() {
  return std::make_unique<T>();
}
struct NavRow : MarkedRow {
  std::unique_ptr<Page> (*make)();
  NavRow(List& list, const wchar_t* name, const wchar_t* detail, std::unique_ptr<Page> (*factory)())
      : MarkedRow(list, name, detail), make(factory) {}
};

struct Gallery {
  HWND host{};
  std::deque<NavRow> items;  // Rows must outlive the list.
  Image mark;
  Label title, subtitle, visible, pageTitle, pageDetail, event;
  LayeredLabel tag;
  Button light, dark, systemMode;
  Edit filter;
  MarkedList list;
  RichLink info;
  Frame left, right;
  std::unique_ptr<Page> page;
  NavRow* current = nullptr;
  Style theme;
  HWND focus{};  // The focused control while another window is active.
  bool ready = false, customAccent = false;
  int selected = SystemMode;

  int px(int v) const { return MulDiv(v, GetDpiForWindow(host), 96); }
  bool Init(HWND h) {
    host = h;
    auto add = [h](auto& control, LPCWSTR text = L"", int id = 0, DWORD flags = SS_CENTERIMAGE) {
      return AddControl(h, control, text, id, flags);
    };
    // Creation order is the tab order. The frames come last, so they stay behind their contents.
    if (!(add(mark) && add(title, L"GDI Controls") && add(subtitle, L"Windows component gallery") &&
          add(light, L"Light", Light) && add(dark, L"Dark", Dark) && add(systemMode, L"System", SystemMode) &&
          add(filter, L"", Filter) && add(list, L"", Rows) && add(visible) && add(pageTitle, L"", PageTitle) &&
          add(pageDetail) && add(event, L"", Event) && add(info, L"", Info) &&
          add(tag, L"", 0, SS_CENTERIMAGE | SS_RIGHT) && add(left) && add(right)))
      return false;
    auto row = [this](const wchar_t* name, const wchar_t* detail, std::unique_ptr<Page> (*make)()) {
      items.emplace_back(list, name, detail, make);
      list.AddItem(&items.back(), false);
    };
    row(L"Build form", L"Combine several controls", Make<FormPage>);
    row(L"Button", L"Run an action", Make<ButtonPage>);
    row(L"Check box", L"Toggle a setting", Make<CheckBoxPage>);
    row(L"Edit", L"Enter and edit text", Make<EditPage>);
    row(L"Frame", L"Group related controls", Make<FramePage>);
    row(L"Image", L"Display a bitmap or PNG", Make<ImagePage>);
    row(L"Label", L"Show a caption", Make<LabelPage>);
    row(L"Layered label", L"Stack styled text", Make<LayeredPage>);
    row(L"Link", L"Act from plain text", Make<LinkPage>);
    row(L"List", L"Filter and select items", Make<ListPage>);
    row(L"Tree", L"Explore project folders", Make<TreePage>);
    row(L"Progress", L"Track completion", Make<ProgressPage>);
    row(L"Rich link", L"Embed actions in a sentence", Make<RichLinkPage>);
    row(L"Style lab", L"Adjust a style live", Make<StyleLabPage>);
    mark.SetAccessibleName(L"GDI Controls logo");
    filter.SetAccessibleName(L"Filter controls");
    filter.SetHintText(L"Filter controls...");
    list.SetAccessibleName(L"Controls");
    left.SetAccessibleName(L"Controls");
    info.AddPiece(L"Try the styles above or ");
    info.AddPiece(L"change accent", 1);
    ready = true;
    UseTheme();
    Count();
    return Show(0);
  }
  // Open the page for a visible row and make it the only checked one.
  bool Show(size_t index) {
    auto* row = static_cast<NavRow*>(list.GetItemByIndex(index));
    if (!row)
      return false;
    // Change only two rows. SetCheckForAll reports a new structure, which makes a screen reader lose its place.
    if (current && row != current) {
      const auto previous = list.GetItemIndexByPtr(current);
      if (previous != NOT_AN_INDEX)
        list.SetChecked(previous, false);
      else
        current->SetChecked(false);  // Hidden by the filter.
    }
    list.SetChecked(index, true);
    if (row == current)
      return true;
    if (page && IsChild(page->GetWindow(), GetFocus()))
      SetFocus(list.GetWindow());
    page = row->make();
    current = row;
    event.SetText(L"Use the demo to see its notifications here.");
    if (!page->Open(host, theme, [this](const std::wstring& text) {
          event.SetText(L"Last event: " + text);
        }))
      return false;
    // New children start at the bottom. Place the page after the list in tab order, and above the frame.
    SetWindowPos(page->GetWindow(), list.GetWindow(), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    pageTitle.SetText(row->text);
    pageDetail.SetText(row->description);
    right.SetAccessibleName(row->text);
    Layout();
    ShowWindow(page->GetWindow(), SW_SHOWNA);
    return true;
  }
  void Count() {
    const auto count = list.GetItemCount();
    visible.SetText(count ? std::to_wstring(count) + L" of " + std::to_wstring(items.size()) + L" demos"
                          : L"No matches");
  }
  void UseTheme() {
    // High contrast overrides the choice without forgetting it.
    HIGHCONTRASTW contrast{sizeof(contrast)};
    const bool high = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0) &&
                      (contrast.dwFlags & HCF_HIGHCONTRASTON);
    const int mode = high ? SystemMode : selected;
    const bool useDark = mode == Dark || (mode == SystemMode && !high && AppsUseDarkTheme());
    theme = high ? Style::System() : useDark ? Style::Dark() : Style::Light();
    if (customAccent && !high) {
      theme.accent = useDark ? RGB(194, 161, 255) : RGB(123, 66, 203);
      theme.onAccent = useDark ? RGB(32, 19, 59) : RGB(255, 255, 255);
      theme.hover = useDark ? RGB(212, 188, 255) : RGB(143, 90, 225);
      theme.pressed = useDark ? RGB(168, 130, 240) : RGB(89, 44, 154);
      theme.radius = 14;
    }
    Style window = theme;
    window.surface = theme.field;
    title.SetStyle(Text(window, window.text, 19, FW_SEMIBOLD));
    subtitle.SetStyle(Text(window, window.muted));
    pageTitle.SetStyle(Text(theme, theme.text, 14, FW_SEMIBOLD));
    for (Label* l : {&visible, &pageDetail, &event})
      l->SetStyle(Text(theme, theme.muted));
    for (Button* b : {&light, &dark, &systemMode}) {
      const bool active = GetDlgCtrlID(b->GetWindow()) == mode;
      auto s = window;
      if (!active) {
        s.field = theme.surface;
        s.surface = theme.field;
        s = Secondary(s);
        if (theme.field != theme.surface)
          s.accent = theme.surface;
      }
      s.weight = FW_SEMIBOLD;
      b->SetStyle(s);
      b->SetAccessibleName(b->GetText() + (active ? L" theme, active" : L" theme"));
    }
    auto rows = theme;
    rows.rowHeight = 51;
    list.SetStyle(rows);
    for (Control* c : std::array<Control*, 3>{&left, &right, &filter})
      c->SetStyle(theme);
    for (Control* c : std::array<Control*, 3>{&info, &mark, &tag})
      c->SetStyle(window);
    tag.ClearLayers();
    tag.AddLayer(L"WIN32   /   C++17", theme.muted);
    DrawLogo();
    if (page)
      page->SetTheme(theme);
    const BOOL darkTitle = GetRValue(theme.text) > GetRValue(theme.surface);
    DwmSetWindowAttribute(host, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &darkTitle, sizeof(darkTitle));
    InvalidateRect(host, nullptr, FALSE);
  }
  void DrawLogo() {
    Gdiplus::Bitmap icon(96, 96);
    {
      Gdiplus::Graphics g(&icon);
      g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
      Gdiplus::Color accent, edge;
      accent.SetFromCOLORREF(theme.accent);
      edge.SetFromCOLORREF(theme.field);
      Gdiplus::SolidBrush brush(accent);
      Gdiplus::Pen pen(edge, 3);
      for (int y : {53, 34, 15}) {
        Gdiplus::Point poly[] = {{48, y - 9}, {92, y + 11}, {48, y + 31}, {4, y + 11}};
        g.FillPolygon(&brush, poly, 4);
        g.DrawPolygon(&pen, poly, 4);
      }
    }
    mark.SetImage(&icon);
  }
  void Layout() {
    if (!ready)
      return;
    RECT r{};
    GetClientRect(host, &r);
    const int w = MulDiv(r.right, 96, GetDpiForWindow(host)), h = MulDiv(r.bottom, 96, GetDpiForWindow(host));
    const int nav = 264, x = 32 + nav + 20, bottom = h - 70;
    auto bounds = [&](int bx, int by, int bw, int bh) {
      return RECT{px(bx), px(by), px(bx + bw), px(by + bh)};
    };
    auto put = [&](Control& c, int bx, int by, int bw, int bh) {
      const RECT b = bounds(bx, by, bw, bh);
      c.SetBounds(b.left, b.top, b.right - b.left, b.bottom - b.top);
    };
    put(mark, 30, 31, 48, 48);
    put(title, 91, 20, 265, 38);
    put(subtitle, 92, 56, 260, 24);
    put(light, w - 296, 36, 80, 34);
    put(dark, w - 210, 36, 76, 34);
    put(systemMode, w - 128, 36, 96, 34);
    put(left, 32, 108, nav, bottom - 108);
    put(filter, 48, 124, nav - 32, 28);
    put(list, 48, 162, nav - 32, bottom - 162 - 44);
    put(visible, 58, bottom - 36, nav - 52, 24);
    put(right, x, 108, w - x - 32, bottom - 108);
    const int inner = w - x - 32 - 48;
    put(pageTitle, x + 24, 124, inner, 32);
    put(pageDetail, x + 24, 154, inner, 24);
    put(event, x + 24, bottom - 36, inner, 24);
    put(info, 32, h - 54, w - 240, 30);
    put(tag, w - 182, h - 54, 150, 30);
    if (page) {
      const RECT b = bounds(x + 24, 194, inner, bottom - 194 - 48);
      SetWindowPos(page->GetWindow(),
                   nullptr,
                   b.left,
                   b.top,
                   b.right - b.left,
                   b.bottom - b.top,
                   SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
      page->Layout();
    }
  }
  void Command(int id, int code) {
    if (!ready)
      return;
    if (id >= Light && id <= SystemMode && code == BN_CLICKED) {
      selected = id;
      customAccent = false;
      UseTheme();
    }
    if (id == Filter && code == EN_CHANGE) {
      list.FilterResults(filter.GetText());
      Count();
    }
  }
  void Activated(const ItemEvent& e) {
    if (e.header.idFrom == Rows)
      Show(e.index);
    if (e.header.idFrom == Info && e.action == 1) {
      customAccent = !customAccent;
      UseTheme();
    }
  }
};

Gallery* view;
LRESULT CALLBACK WindowProc(HWND h, UINT msg, WPARAM w, LPARAM l) {
  switch (msg) {
    case WM_CREATE:
      return view->Init(h) ? 0 : -1;
    case WM_COMMAND:
      view->Command(LOWORD(w), HIWORD(w));
      return 0;
    case WM_NOTIFY:
      if (reinterpret_cast<NMHDR*>(l)->code == ItemEvent::Activated)
        view->Activated(*reinterpret_cast<ItemEvent*>(l));
      return 0;
    case WM_GETMINMAXINFO: {
      const int dpi = GetDpiForWindow(h);
      reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize = {MulDiv(800, dpi, 96), MulDiv(600, dpi, 96)};
      return 0;
    }
    // Windows gives the focus to the top-level window when it becomes active, so pass it on.
    case WM_ACTIVATE:
      if (LOWORD(w) == WA_INACTIVE && IsChild(h, GetFocus()))
        view->focus = GetFocus();
      break;
    case WM_SETFOCUS:
      SetFocus(IsChild(h, view->focus) ? view->focus : view->list.GetWindow());
      return 0;
    case WM_SYSCOLORCHANGE:
    case WM_SETTINGCHANGE:
      if (view->ready)
        view->UseTheme();
      break;
    case WM_SIZE:
      view->Layout();
      return 0;
    case WM_DPICHANGED: {
      auto r = reinterpret_cast<RECT*>(l);
      SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
      view->UseTheme();
      view->Layout();
      return 0;
    }
    case WM_ERASEBKGND:
      return 1;  // WM_PAINT covers the entire invalid region.
    case WM_PAINT: {
      PAINTSTRUCT p{};
      if (auto dc = BeginPaint(h, &p)) {
        Fill(dc, p.rcPaint, view->theme.field);
        EndPaint(h, &p);
      }
      return 0;
    }
    case WM_DESTROY:
      view->page.reset();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(h, msg, w, l);
}
int Run(HINSTANCE instance) {
  Gallery window;
  view = &window;
  WNDCLASSW wc{};
  wc.hInstance = instance;
  wc.lpfnWndProc = WindowProc;
  wc.lpszClassName = L"GdiGallery";
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  if (!RegisterClassW(&wc) || !Page::Register())
    return 1;
  const int dpi = GetDpiForSystem();
  RECT work{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
  auto h = CreateWindowW(wc.lpszClassName,
                         L"GDI Controls Gallery",
                         WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                         CW_USEDEFAULT,
                         CW_USEDEFAULT,
                         (std::min)(MulDiv(930, dpi, 96), int(work.right - work.left)),
                         (std::min)(MulDiv(690, dpi, 96), int(work.bottom - work.top)),
                         nullptr,
                         nullptr,
                         instance,
                         nullptr);
  if (!h)
    return 2;
  ShowWindow(h, SW_SHOW);
  SetFocus(window.list.GetWindow());
  MSG m{};
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    if (m.message == WM_KEYDOWN && m.wParam == VK_TAB) {
      SetFocus(GetNextDlgTabItem(h, GetFocus(), GetKeyState(VK_SHIFT) < 0));
      continue;
    }
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  return int(m.wParam);
}
}  // namespace gallery

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  INITCOMMONCONTROLSEX common{sizeof(common), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
  if (!InitCommonControlsEx(&common))
    return 5;
  Gdiplus::GdiplusStartupInput input;
  ULONG_PTR token{};
  if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
    return 4;
  HRESULT com = OleInitialize(nullptr);
  int result = gallery::Run(instance);
  if (SUCCEEDED(com))
    OleUninitialize();
  Gdiplus::GdiplusShutdown(token);
  return result;
}
