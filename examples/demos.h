#pragma once
// One page per control. Each page owns its wrappers and receives their notifications,
// so a page can be read, or copied, without the rest of the gallery.
#include <gdi/controls.h>
#include <commctrl.h>
#include <objidl.h>
#include <gdiplus.h>
#include <uxtheme.h>
#include <shellapi.h>
#include <array>
#include <deque>
#include <functional>
#include <type_traits>

namespace gallery {
using namespace gdi;

// Create a child window and attach its wrapper. Interactive controls join the tab order.
// Only they get SS_NOTIFY, because STN_CLICKED from a caption has the same value as BN_CLICKED.
template <class T>
bool AddControl(HWND parent, T& control, LPCWSTR text = L"", int id = 0, DWORD flags = SS_CENTERIMAGE) {
  constexpr bool edit = std::is_base_of_v<Edit, T>;
  constexpr bool interactive = edit || std::is_base_of_v<Link, T> || std::is_base_of_v<RowView, T>;
  if constexpr (edit)
    if (flags == SS_CENTERIMAGE)
      flags = ES_AUTOHSCROLL;
  HWND child = CreateWindowExW(0,
                               edit ? L"EDIT" : L"STATIC",
                               text,
                               WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | flags | (interactive ? WS_TABSTOP : 0) |
                                   (interactive && !edit ? SS_NOTIFY : 0),
                               0,
                               0,
                               1,
                               1,
                               parent,
                               reinterpret_cast<HMENU>(INT_PTR(id)),
                               GetModuleHandleW(nullptr),
                               nullptr);
  return child && control.Attach(child);
}
inline Style Text(Style s, COLORREF ink, int points = 10, int weight = FW_NORMAL) {
  s.text = ink;
  s.pointSize = points;
  s.weight = weight;
  return s;
}
// A quiet button. The system palette has no separate field color, so fall back to the row color.
inline Style Secondary(Style s) {
  s.accent = s.field == s.surface ? s.rowHover : s.field;
  s.onAccent = s.text;
  s.hover = s.pressed = s.rowHover;
  return s;
}
inline void Fill(HDC dc, const RECT& r, COLORREF color) {
  SetDCBrushColor(dc, color);
  FillRect(dc, &r, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
}

// The library draws no focus frames. This pair marks the keyboard position with a small bar beside the row's text.
class MarkedList : public List {
  size_t row_ = NOT_AN_INDEX;
  bool focused_ = false;

 public:
  LRESULT OnPaint(WPARAM w, LPARAM l) override {
    // Rows are cached, so redraw the old and the new one when the position or the focus changes.
    const bool focused = GetFocus() == GetWindow();
    if (row_ != GetFocusedIndex() || focused_ != focused) {
      const size_t previous = row_;
      row_ = GetFocusedIndex();
      focused_ = focused;
      RepaintItem(previous, false);
      RepaintItem(row_, false);
    }
    return List::OnPaint(w, l);
  }
};
class MarkedRow : public TextItem {
  List& list_;

 public:
  MarkedRow(List& list, std::wstring label, std::wstring detail)
      : TextItem(std::move(label), std::move(detail)), list_(list) {}
  void Draw(ITEM_DRAW_STRUCT* d) override {
    TextItem::Draw(d);
    if (GetFocus() != list_.GetWindow() || list_.GetItemByIndex(list_.GetFocusedIndex()) != this)
      return;
    RECT bar = d->paintCoords;
    InflateRect(&bar, -list_.Px(3), -list_.Px(8));
    bar.right = bar.left + list_.Px(3);
    Fill(d->deviceContext, bar, d->paintData.colors[IsChecked() ? SELECTED_FOREGROUND : LINK_FOREGROUND]);
  }
};

class Page {
 public:
  using Log = std::function<void(const std::wstring&)>;
  Page() = default;
  Page(const Page&) = delete;
  Page& operator=(const Page&) = delete;
  // Derived members detach first, then the window and its children go.
  virtual ~Page() {
    if (window) {
      SetWindowLongPtrW(window, GWLP_USERDATA, 0);
      DestroyWindow(window);
    }
  }
  static bool Register() {
    WNDCLASSW wc{};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpfnWndProc = Proc;
    wc.lpszClassName = L"GdiGalleryPage";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    return RegisterClassW(&wc) != 0;
  }
  bool Open(HWND parent, const Style& style, Log sink) {
    log = std::move(sink);
    theme = style;
    // WS_EX_CONTROLPARENT lets GetNextDlgTabItem walk into the page.
    window = CreateWindowExW(WS_EX_CONTROLPARENT,
                             L"GdiGalleryPage",
                             L"",
                             WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                             0,
                             0,
                             1,
                             1,
                             parent,
                             nullptr,
                             GetModuleHandleW(nullptr),
                             nullptr);
    if (!window)
      return false;
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    if (!Create())
      return false;
    Apply();
    ready = true;
    return true;
  }
  void SetTheme(const Style& style) {
    theme = style;
    Apply();
    InvalidateRect(window, nullptr, FALSE);
  }
  void Layout() {
    RECT r{};
    GetClientRect(window, &r);
    Arrange(MulDiv(r.right, 96, GetDpiForWindow(window)), MulDiv(r.bottom, 96, GetDpiForWindow(window)));
  }
  HWND GetWindow() const { return window; }

 protected:
  virtual bool Create() { return true; }
  virtual void Apply() {}                                 // Use the current theme.
  virtual void Arrange(int /*width*/, int /*height*/) {}  // Logical pixels.
  virtual void OnCommand(int /*id*/, int /*code*/) {}
  virtual void OnItem(int /*id*/, const ItemEvent&) {}
  virtual void OnTimer() {}
  virtual void OnSlider() {}

  template <class T>
  bool Add(T& control, LPCWSTR text = L"", int id = 0, DWORD flags = SS_CENTERIMAGE) {
    return AddControl(window, control, text, id, flags);
  }
  int px(int v) const { return MulDiv(v, GetDpiForWindow(window), 96); }
  void Put(Control& c, int x, int y, int w, int h) const {
    c.SetBounds(px(x), px(y), px(x + w) - px(x), px(y + h) - px(y));
  }
  void Muted(std::initializer_list<Label*> labels) const {
    for (Label* label : labels)
      label->SetStyle(Text(theme, theme.muted));
  }

  HWND window{};
  Style theme;
  Log log;
  bool ready = false;

 private:
  static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    auto* page = reinterpret_cast<Page*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (!page)
      return DefWindowProcW(h, msg, w, l);
    switch (msg) {
      case WM_COMMAND:
        // Controls that a page does not listen to have no ID.
        if (page->ready && LOWORD(w) != 0)
          page->OnCommand(LOWORD(w), HIWORD(w));
        return 0;
      case WM_NOTIFY: {
        auto* header = reinterpret_cast<const NMHDR*>(l);
        if (page->ready && header->code == ItemEvent::Activated)
          page->OnItem(int(header->idFrom), *reinterpret_cast<const ItemEvent*>(l));
        return 0;
      }
      case WM_TIMER:
        page->OnTimer();
        return 0;
      case WM_HSCROLL:
        page->OnSlider();
        return 0;
      case WM_CTLCOLORSTATIC:  // Native trackbars. Painted controls never ask.
        SetDCBrushColor(HDC(w), page->theme.surface);
        return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
      case WM_ERASEBKGND:
        return 1;
      case WM_PAINT: {
        PAINTSTRUCT p{};
        if (auto dc = BeginPaint(h, &p)) {
          Fill(dc, p.rcPaint, page->theme.surface);
          EndPaint(h, &p);
        }
        return 0;
      }
    }
    return DefWindowProcW(h, msg, w, l);
  }
};

// Several controls working together.
class FormPage : public Page {
  enum { Name = 1, Check, Run, Reset };
  Label caption, status, percent;
  Edit name;
  CheckBox check;
  Button run;
  Link reset;
  Progress progress;
  int value = 65;

  bool Create() override {
    check.SetChecked(true);
    if (!(Add(caption, L"Project name") && Add(name, L"Northwind", Name) && Add(check, L"Enable build action", Check) &&
          Add(run, L"Run build", Run) && Add(reset, L"Reset", Reset) && Add(status) &&
          Add(percent, L"", 0, SS_CENTERIMAGE | SS_RIGHT) && Add(progress)))
      return false;
    name.SetAccessibleName(L"Project name");
    name.SetHintText(L"Give your project a name");
    progress.SetAccessibleName(L"Build progress");
    Update();
    return true;
  }
  void Apply() override {
    for (Control* c : std::array<Control*, 5>{&name, &check, &run, &reset, &progress})
      c->SetStyle(theme);
    Muted({&caption, &status});
    percent.SetStyle(Text(theme, theme.accent, 10, FW_SEMIBOLD));
  }
  void Arrange(int w, int) override {
    Put(caption, 0, 0, w, 23);
    Put(name, 0, 27, w, 28);
    Put(check, 0, 68, w, 30);
    Put(run, 0, 112, 130, 38);
    Put(reset, 153, 114, 76, 34);
    Put(status, 0, 176, w - 56, 24);
    Put(percent, w - 56, 176, 56, 24);
    Put(progress, 0, 206, w, 10);
  }
  void Update() {
    progress.SetValue(100, value);
    percent.SetText(std::to_wstring(value) + L"%");
    status.SetText(value == 100 ? L"Build complete" : L"Build progress");
  }
  void OnCommand(int id, int code) override {
    if (id == Check && code == CheckBox::CheckChanged) {
      run.SetEnabled(check.IsChecked());
      log(check.IsChecked() ? L"CheckBox::CheckChanged, build enabled" : L"CheckBox::CheckChanged, build disabled");
    } else if (id == Name && code == EN_CHANGE) {
      log(L"EN_CHANGE from the project name");
    } else if (id == Run && code == BN_CLICKED) {
      value = value >= 100 ? 0 : (std::min)(100, value + 15);
      log(L"BN_CLICKED from Run build");
      Update();
    } else if (id == Reset && code == BN_CLICKED) {
      value = 0;
      name.SetText(L"Northwind");
      check.SetChecked(true);
      log(L"BN_CLICKED from Reset");
      Update();
    }
  }
};

class ButtonPage : public Page {
  enum { Primary = 1, Quiet, Off, Upload, Pill, Square };
  Button primary, quiet, off, upload, pill, square;
  Label progressCaption, shapeCaption;
  unsigned percent = 100;

  bool Create() override {
    if (!(Add(primary, L"Save", Primary) && Add(quiet, L"Cancel", Quiet) && Add(off, L"Disabled", Off) &&
          Add(progressCaption, L"SetBackgroundProgress fills part of the button") &&
          Add(upload, L"Start upload", Upload) && Add(shapeCaption, L"Style sets the color and the corner radius") &&
          Add(pill, L"Rounded", Pill) && Add(square, L"Square", Square)))
      return false;
    off.SetEnabled(false);
    return true;
  }
  void Apply() override {
    for (Button* b : {&primary, &off, &upload})
      b->SetStyle(theme);
    quiet.SetStyle(Secondary(theme));
    Muted({&progressCaption, &shapeCaption});
    auto s = theme;
    s.radius = 19;
    pill.SetStyle(s);
    s = Secondary(theme);
    s.radius = 0;
    square.SetStyle(s);
  }
  void Arrange(int, int) override {
    Put(primary, 0, 0, 110, 38);
    Put(quiet, 124, 0, 110, 38);
    Put(off, 248, 0, 110, 38);
    Put(progressCaption, 0, 62, 340, 22);
    Put(upload, 0, 90, 234, 38);
    Put(shapeCaption, 0, 152, 340, 22);
    Put(pill, 0, 180, 110, 38);
    Put(square, 124, 180, 110, 38);
  }
  void OnCommand(int id, int code) override {
    if (code != BN_CLICKED)
      return;
    if (id == Upload && percent == 100) {
      percent = 0;
      upload.SetBackgroundProgress(0);
      upload.SetText(L"Uploading");
      SetTimer(window, 1, 25, nullptr);
    }
    const wchar_t* names[] = {L"Save", L"Cancel", L"Disabled", L"Start upload", L"Rounded", L"Square"};
    log(std::wstring(L"BN_CLICKED from ") + names[id - 1]);
  }
  void OnTimer() override {
    upload.SetBackgroundProgress(++percent);
    if (percent == 100) {
      KillTimer(window, 1);
      upload.SetText(L"Start upload");
      log(L"Upload finished");
    }
  }
};

class CheckBoxPage : public Page {
  enum { Reports = 1, Terms, Star };
  CheckBox reports, terms, star, managed;
  Label hint;

  bool Create() override {
    // Pieces added before Attach replace the window caption.
    terms.AddPiece(L"I accept the ");
    terms.AddPiece(L"license", 1);
    terms.AddPiece(L" and the ");
    terms.AddPiece(L"privacy notes", 2);
    managed.SetChecked(true);
    star.SetCheckSymbol(CheckBox::CHECK_UNCHECKED, L'\u2606');
    star.SetCheckSymbol(CheckBox::CHECK_CHECKED, L'\u2605');
    if (!(Add(reports, L"Send anonymous reports", Reports) && Add(terms, L"", Terms) &&
          Add(star, L"Custom check symbol", Star) && Add(managed, L"Managed by your administrator") &&
          Add(hint, L"Tab to the license line, then press Right to reach its links.")))
      return false;
    managed.SetEnabled(false);
    return true;
  }
  void Apply() override {
    for (CheckBox* c : {&reports, &terms, &star, &managed})
      c->SetStyle(theme);
    star.SetCheckFrontColor(theme.muted);
    star.SetCheckFrontSelectedColor(theme.accent);
    Muted({&hint});
  }
  void Arrange(int w, int) override {
    Put(reports, 0, 0, w, 30);
    Put(terms, 0, 40, w, 30);
    Put(star, 0, 80, w, 30);
    Put(managed, 0, 120, w, 30);
    Put(hint, 0, 174, w, 24);
  }
  void OnCommand(int id, int code) override {
    if (code != CheckBox::CheckChanged)
      return;
    CheckBox* boxes[] = {&reports, &terms, &star};
    log(boxes[id - 1]->IsChecked() ? L"CheckBox::CheckChanged, now checked" : L"CheckBox::CheckChanged, now clear");
  }
  void OnItem(int, const ItemEvent& e) override {
    log(L"ItemEvent::Activated, action " + std::to_wstring(e.action) + L", check mark unchanged");
  }
};

class EditPage : public Page {
  enum { Search = 1, Password, Notes };
  Label searchCaption, passwordCaption, fixedCaption, notesCaption;
  Edit search, password, fixed, notes;

  bool Create() override {
    if (!(Add(searchCaption, L"Placeholder") && Add(search, L"", Search) && Add(passwordCaption, L"Password") &&
          Add(password, L"", Password, ES_AUTOHSCROLL | ES_PASSWORD) && Add(fixedCaption, L"Read-only") &&
          Add(fixed, L"gdi::Edit wraps a native EDIT", 0, ES_AUTOHSCROLL | ES_READONLY) &&
          Add(notesCaption, L"Multiline") &&
          Add(notes, L"Undo, selection and the clipboard stay native.", Notes, ES_MULTILINE | ES_WANTRETURN)))
      return false;
    search.SetHintText(L"Type to search...");
    password.SetHintText(L"Never shown in the event line");
    search.SetAccessibleName(L"Placeholder");
    password.SetAccessibleName(L"Password");
    fixed.SetAccessibleName(L"Read-only");
    notes.SetAccessibleName(L"Multiline");
    return true;
  }
  void Apply() override {
    for (Edit* e : {&search, &password, &fixed, &notes})
      e->SetStyle(theme);
    Muted({&searchCaption, &passwordCaption, &fixedCaption, &notesCaption});
  }
  void Arrange(int w, int h) override {
    const int half = (w - 20) / 2;
    Put(searchCaption, 0, 0, half, 22);
    Put(search, 0, 25, half, 28);
    Put(passwordCaption, half + 20, 0, half, 22);
    Put(password, half + 20, 25, half, 28);
    Put(fixedCaption, 0, 66, w, 22);
    Put(fixed, 0, 91, w, 28);
    Put(notesCaption, 0, 132, w, 22);
    Put(notes, 0, 157, w, (std::max)(40, (std::min)(100, h - 157)));
  }
  void OnCommand(int id, int code) override {
    if (code != EN_CHANGE)
      return;
    Edit* edits[] = {&search, &password, &notes};
    log(L"EN_CHANGE, " + std::to_wstring(edits[id - 1]->GetText().size()) + L" characters");
  }
};

class FramePage : public Page {
  Label text[3], tip;
  Frame frames[3], group;

  bool Create() override {
    const wchar_t* names[] = {L"1 px", L"3 px", L"Accent, 6 px"};
    // Children of a frame are its siblings. Create them first to keep them above it.
    for (int i = 0; i < 3; ++i)
      if (!Add(text[i], names[i], 0, SS_CENTERIMAGE | SS_CENTER) || !Add(frames[i]))
        return false;
    group.SetAccessibleName(L"Note");
    return Add(tip,
               L"A frame draws a background and a border. Create the controls inside it first, as its siblings, so "
               L"that they stay on top.",
               0,
               0) &&
           Add(group);
  }
  void Apply() override {
    const int widths[] = {1, 3, 6};
    for (int i = 0; i < 3; ++i) {
      auto s = theme;
      s.borderWidth = widths[i];
      if (i == 2)
        s.border = s.accent;
      frames[i].SetStyle(s);
      text[i].SetStyle(theme);
    }
    auto s = theme;
    s.surface = s.field;
    group.SetStyle(s);
    tip.SetStyle(Text(s, s.muted));
  }
  void Arrange(int w, int) override {
    const int column = (w - 32) / 3;
    for (int i = 0; i < 3; ++i) {
      Put(frames[i], i * (column + 16), 0, column, 96);
      Put(text[i], i * (column + 16) + 10, 34, column - 20, 28);
    }
    Put(group, 0, 116, w, 92);
    Put(tip, 16, 130, w - 32, 66);
  }
};

class ImagePage : public Page {
  Image png[3], onAccent, drawn;
  Label pngCaption, accentCaption, drawnCaption;

  bool Create() override {
    // Encoded PNG bytes from the executable's resources.
    const auto resource = FindResourceW(nullptr, L"SAMPLE_PNG", MAKEINTRESOURCEW(10) /* RT_RCDATA */);
    const auto data = resource ? LoadResource(nullptr, resource) : nullptr;
    const auto* bytes = data ? static_cast<const uint8_t*>(LockResource(data)) : nullptr;
    if (!bytes)
      return false;
    for (Image* image : {&png[0], &png[1], &png[2], &onAccent}) {
      image->SetAccessibleName(L"Sample PNG");
      if (!Add(*image) || !image->SetImage(bytes, SizeofResource(nullptr, resource)))
        return false;
    }
    drawn.SetAccessibleName(L"Bar chart drawn with GDI+");
    return Add(drawn) && Add(pngCaption, L"One PNG resource at three sizes") &&
           Add(accentCaption, L"Alpha over accent") && Add(drawnCaption, L"Gdiplus::Bitmap");
  }
  void Apply() override {
    for (auto& image : png)
      image.SetStyle(theme);
    auto s = theme;
    s.surface = s.accent;
    onAccent.SetStyle(s);
    drawn.SetStyle(theme);
    Muted({&pngCaption, &accentCaption, &drawnCaption});
    // SetImage clones the bitmap, so a temporary is enough.
    Gdiplus::Bitmap bitmap(160, 160);
    {
      Gdiplus::Graphics g(&bitmap);
      Gdiplus::Color color;
      color.SetFromCOLORREF(theme.accent);
      Gdiplus::SolidBrush brush(color);
      const int bars[] = {50, 90, 70, 130};
      for (int i = 0; i < 4; ++i)
        g.FillRectangle(&brush, 8 + i * 38, 150 - bars[i], 28, bars[i]);
    }
    drawn.SetImage(&bitmap);
  }
  void Arrange(int, int) override {
    Put(pngCaption, 0, 0, 340, 22);
    Put(png[0], 0, 60, 32, 32);
    Put(png[1], 48, 44, 48, 48);
    Put(png[2], 112, 28, 64, 64);
    Put(accentCaption, 0, 116, 150, 22);
    Put(onAccent, 0, 144, 80, 80);
    Put(drawnCaption, 170, 116, 170, 22);
    Put(drawn, 170, 144, 80, 80);
  }
};

class LabelPage : public Page {
  Label left, center, right, wrapped, icon, iconText;

  bool Create() override {
    if (!(Add(left, L"Left") && Add(center, L"SS_CENTER", 0, SS_CENTERIMAGE | SS_CENTER) &&
          Add(right, L"SS_RIGHT", 0, SS_CENTERIMAGE | SS_RIGHT) &&
          Add(wrapped,
              L"Without SS_CENTERIMAGE a label wraps. Resize the window to see this paragraph reflow inside its "
              L"bounds.",
              0,
              0) &&
          Add(icon) && Add(iconText, L"SetIcon draws a borrowed HICON")))
      return false;
    icon.SetAccessibleName(L"Information");
    icon.SetIcon(LoadIcon(nullptr, IDI_INFORMATION));
    return true;
  }
  void Apply() override {
    auto s = theme;
    s.surface = s.field;
    for (Label* l : {&left, &center, &right})
      l->SetStyle(s);
    for (Label* l : {&wrapped, &icon})
      l->SetStyle(theme);
    Muted({&iconText});
  }
  void Arrange(int w, int) override {
    Put(left, 0, 0, w, 28);
    Put(center, 0, 36, w, 28);
    Put(right, 0, 72, w, 28);
    Put(wrapped, 0, 118, w, 60);
    Put(icon, 0, 188, 32, 32);
    Put(iconText, 44, 192, w - 44, 24);
  }
};

class LayeredPage : public Page {
  static constexpr const wchar_t* Word = L"Layered label";
  LayeredLabel word;
  Label note;
  Button next;
  size_t lit = 7;

  bool Create() override {
    return Add(word) && Add(note, L"The accent layer covers the start of the muted layer.") &&
           Add(next, L"Extend the top layer", 1);
  }
  void Apply() override {
    word.SetStyle(Text(theme, theme.text, 26, FW_SEMIBOLD));
    next.SetStyle(theme);
    Muted({&note});
    Rebuild();
  }
  // Layer colors are explicit, so rebuild them with the theme.
  void Rebuild() {
    word.ClearLayers();
    word.AddLayer(Word, theme.border);
    word.AddLayer(std::wstring(Word, lit), theme.accent);
  }
  void Arrange(int w, int) override {
    Put(word, 0, 0, w, 56);
    Put(note, 0, 70, w, 24);
    Put(next, 0, 116, 190, 38);
  }
  void OnCommand(int, int code) override {
    if (code != BN_CLICKED)
      return;
    lit = lit % wcslen(Word) + 1;
    Rebuild();
    log(L"Top layer covers " + std::to_wstring(lit) + L" characters");
  }
};

class LinkPage : public Page {
  enum { Plain = 1, Large, Off };
  Link plain, large, off;
  Label note;
  int count = 0;

  bool Create() override {
    if (!(Add(plain, L"Show release notes", Plain) && Add(large, L"A larger link", Large) &&
          Add(off, L"Unavailable link", Off) &&
          Add(note, L"A link posts BN_CLICKED. Your window decides what to open.")))
      return false;
    off.SetEnabled(false);
    return true;
  }
  void Apply() override {
    plain.SetStyle(theme);
    off.SetStyle(theme);
    large.SetStyle(Text(theme, theme.text, 15, FW_SEMIBOLD));
    Muted({&note});
  }
  void Arrange(int w, int) override {
    Put(plain, 0, 0, 130, 28);
    Put(large, 0, 42, 170, 36);
    Put(off, 0, 92, 130, 28);
    Put(note, 0, 144, w, 24);
  }
  void OnCommand(int id, int code) override {
    if (code == BN_CLICKED)
      log((id == Plain ? L"BN_CLICKED from Show release notes, " : L"BN_CLICKED from A larger link, ") +
          std::to_wstring(++count) + L" so far");
  }
};

// A custom row adds a status mark to the standard two lines.
class BuildRow : public MarkedRow {
  int state_;

 public:
  BuildRow(List& list, int number)
      : MarkedRow(list, L"Build " + std::to_wstring(number), number % 3 ? L"main branch" : L"release branch"),
        state_(number % 7 == 0   ? 2
               : number % 5 == 0 ? 1
                                 : 0) {}
  const wchar_t* State() const {
    const wchar_t* names[] = {L"Passed", L"Queued", L"Failed"};
    return names[state_];
  }
  std::wstring AccessibleName() const override { return TextItem::AccessibleName() + L", " + State(); }
  bool Match(const std::wstring& query) override { return TextItem::Match(query) || TextItem(State()).Match(query); }
  void Draw(ITEM_DRAW_STRUCT* d) override {
    MarkedRow::Draw(d);
    const HDC dc = d->deviceContext;
    const int saved = SaveDC(dc);
    RECT r = d->paintCoords;
    r.right -= 2 * d->paintData.padding;
    r.left = r.right - 7 * d->paintData.padding;
    SelectObject(dc, d->paintData.fonts[SECONDARY_FONT]);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, d->paintData.colors[IsChecked() ? SELECTED_FOREGROUND : SECONDARY_NORMAL_FOREGROUND]);
    RECT caption = r;
    caption.left += 2 * d->paintData.padding;
    DrawTextW(dc, State(), -1, &caption, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    const COLORREF marks[] = {RGB(38, 166, 91), RGB(232, 163, 23), RGB(214, 69, 65)};
    const int side = d->paintData.padding, top = (r.top + r.bottom - side) / 2;
    Fill(dc, {r.left, top, r.left + side, top + side}, marks[state_]);
    RestoreDC(dc, saved);
  }
};

class ListPage : public Page {
  enum { Filter = 1, Rows, AddRow, Remove, Clear };
  std::deque<BuildRow> rows;  // Declared before the list, which borrows the rows.
  Edit filter;
  MarkedList list;
  Button add, remove;
  Link clear;
  Label summary;

  bool Create() override {
    if (!(Add(filter, L"", Filter) && Add(list, L"", Rows) && Add(add, L"Add row", AddRow) &&
          Add(remove, L"Delete row", Remove) && Add(clear, L"Clear checks", Clear) &&
          Add(summary, L"", 0, SS_CENTERIMAGE | SS_RIGHT)))
      return false;
    filter.SetHintText(L"Try failed or release");
    filter.SetAccessibleName(L"Filter builds");
    list.SetAccessibleName(L"Builds");
    list.ReserveItems(5000);
    for (int i = 5000; i > 0; --i) {
      rows.emplace_back(list, i);
      list.AddItem(&rows.back(), false);
    }
    Update();
    return true;
  }
  void Apply() override {
    filter.SetStyle(theme);
    auto s = theme;
    s.rowHeight = 46;
    list.SetStyle(s);
    add.SetStyle(theme);
    remove.SetStyle(Secondary(theme));
    clear.SetStyle(theme);
    Muted({&summary});
  }
  void Arrange(int w, int h) override {
    Put(filter, 0, 0, w - 200, 28);
    Put(summary, w - 190, 2, 190, 24);
    Put(list, 0, 38, w, h - 84);
    Put(add, 0, h - 36, 100, 34);
    Put(remove, 112, h - 36, 110, 34);
    Put(clear, 240, h - 34, 90, 30);
  }
  void Update() {
    summary.SetText(std::to_wstring(list.GetItemCount()) + L" rows, " +
                    std::to_wstring(list.GetCheckedItemsCount(true)) + L" checked");
  }
  void OnCommand(int id, int code) override {
    if (id == Filter && code == EN_CHANGE) {
      list.FilterResults(filter.GetText());
    } else if (id == AddRow && code == BN_CLICKED) {
      rows.emplace_back(list, int(rows.size()) + 1);
      list.AddItem(&rows.back());
      const auto index = list.GetItemIndexByPtr(&rows.back());
      if (index != NOT_AN_INDEX)
        list.FocusItem(index);
      log(index != NOT_AN_INDEX ? L"AddItem, then FocusItem scrolls to the row" : L"AddItem, hidden by the filter");
    } else if (id == Remove && code == BN_CLICKED) {
      // The deque keeps the storage, because erasing would move the other borrowed rows.
      if (list.DeleteItem(list.GetFocusedIndex()) != NOT_AN_INDEX)
        log(L"DeleteItem keeps the scroll position and the current row");
    } else if (id == Clear && code == BN_CLICKED) {
      list.SetCheckForAll(false);
      log(L"SetCheckForAll(false)");
    }
    Update();
  }
  void OnItem(int, const ItemEvent& e) override {
    log(L"ItemEvent::Activated, visible index " + std::to_wstring(e.index));
    Update();
  }
};

class TreePage : public Page {
  enum { Projects = 1, Expand, Collapse };
  struct Icon {
    SHSTOCKICONINFO info{sizeof(SHSTOCKICONINFO)};
    explicit Icon(SHSTOCKICONID id) { SHGetStockIconInfo(id, SHGSI_ICON | SHGSI_LARGEICON, &info); }
    ~Icon() {
      if (info.hIcon)
        DestroyIcon(info.hIcon);
    }
    operator HICON() const { return info.hIcon; }
  };
  Icon folder{SIID_FOLDER}, open{SIID_FOLDEROPEN}, file{SIID_DOCASSOC}, app{SIID_APPLICATION}, archive{SIID_ZIPFILE},
      picture{SIID_IMAGEFILES}, help{SIID_HELP};
  TreeControl tree;
  Button expand, collapse;
  Label hint;

  bool Create() override {
    if (!(Add(tree, L"", Projects) && Add(expand, L"Expand all", Expand) && Add(collapse, L"Collapse all", Collapse) &&
          Add(hint, L"Use Left and Right to explore branches")))
      return false;
    tree.SetAccessibleName(L"Project files");
    return tree.SetNodes({
        {0, L"Northwind", L"Desktop application", folder, true, open},
        {1, L"Source", L"Window and controls", folder, true, open},
        {2, L"main.cpp", L"Application entry point", file},
        {2, L"Controls", L"Shared interface components", folder, false, open},
        {3, L"tree.cpp", L"Project navigation", file},
        {3, L"list.cpp", L"Build history", file},
        {1, L"Assets", L"Images and branding", folder, false, open},
        {2, L"logo.png", L"Transparent image, 512 × 512", picture},
        {2, L"welcome.png", L"Start screen, 1280 × 720", picture},
        {1, L"README.md", L"Build instructions", help},
        {0, L"Releases", L"Windows x64", folder, true, open},
        {1, L"Northwind.exe", L"Release build", app},
        {1, L"Symbols.zip", L"Debug symbols", archive},
    });
  }
  void Apply() override {
    auto style = theme;
    style.rowHeight = 54;
    tree.SetStyle(style);
    expand.SetStyle(theme);
    collapse.SetStyle(Secondary(theme));
    Muted({&hint});
  }
  void Arrange(int w, int h) override {
    Put(hint, 0, 0, w, 24);
    Put(tree, 0, 32, w, h - 80);
    Put(expand, 0, h - 36, 116, 34);
    Put(collapse, 128, h - 36, 116, 34);
  }
  void OnCommand(int id, int code) override {
    if (code == BN_CLICKED && (id == Expand || id == Collapse)) {
      tree.ExpandAll(id == Expand);
      log(std::to_wstring(tree.GetItemCount()) + L" visible items");
    }
  }
  void OnItem(int, const ItemEvent& e) override {
    if (auto* row = tree.GetItemByIndex(e.index)) {
      const auto node = tree.NodeAt(e.index);
      log(std::wstring(!tree.HasChildren(node) ? L"Selected "
                       : tree.IsExpanded(node) ? L"Expanded "
                                               : L"Collapsed ") +
          row->AccessibleName());
    }
  }
};

class ProgressPage : public Page {
  enum { Advance = 1, Restart, Pause };
  Progress known, busy, thick;
  Label knownCaption, busyCaption, thickCaption;
  Button advance;
  Link restart, pause;
  DWORD value = 40;
  bool running = true;

  bool Create() override {
    if (!(Add(knownCaption) && Add(known) && Add(advance, L"Advance", Advance) && Add(restart, L"Restart", Restart) &&
          Add(busyCaption, L"Unknown length, SetValue(0, 0) from a timer") && Add(busy) &&
          Add(pause, L"Pause", Pause) && Add(thickCaption, L"Bounds set the thickness, Style the colors") &&
          Add(thick)))
      return false;
    known.SetAccessibleName(L"Known length");
    busy.SetAccessibleName(L"Unknown length");
    thick.SetAccessibleName(L"Custom colors");
    thick.SetValue(100, 70);
    busy.SetValue(0, 0);
    Update();
    SetTimer(window, 1, 15, nullptr);
    return true;
  }
  void Apply() override {
    for (Control* c : std::array<Control*, 5>{&known, &busy, &advance, &restart, &pause})
      c->SetStyle(theme);
    auto s = theme;
    s.accent = RGB(38, 166, 91);
    thick.SetStyle(s);
    Muted({&knownCaption, &busyCaption, &thickCaption});
  }
  void Arrange(int w, int) override {
    Put(knownCaption, 0, 0, w - 200, 22);
    Put(known, 0, 28, w, 10);
    Put(advance, 0, 50, 100, 34);
    Put(restart, 116, 52, 70, 30);
    Put(busyCaption, 0, 108, w - 60, 22);
    Put(pause, w - 56, 106, 56, 26);
    Put(busy, 0, 136, w, 6);
    Put(thickCaption, 0, 168, w, 22);
    Put(thick, 0, 196, w, 24);
  }
  void Update() {
    known.SetValue(200, value);
    knownCaption.SetText(L"SetValue(200, " + std::to_wstring(value) + L")");
  }
  void OnCommand(int id, int code) override {
    if (code != BN_CLICKED)
      return;
    if (id == Advance)
      value = (std::min)(DWORD(200), value + 20);
    if (id == Restart)
      value = 0;
    if (id == Pause) {
      running = !running;
      if (running)
        SetTimer(window, 1, 15, nullptr);
      else
        KillTimer(window, 1);
      pause.SetText(running ? L"Pause" : L"Resume");
    }
    log(id == Pause ? (running ? L"Timer started" : L"Timer stopped")
                    : L"SetValue total 200, current " + std::to_wstring(value));
    Update();
  }
  void OnTimer() override {
    // Each call moves the stripes by one pixel.
    busy.SetValue(0, 0);
    busy.SetValue(0, 0);
  }
};

class RichLinkPage : public Page {
  RichLink sentence, centered;
  Label hint;

  bool Create() override {
    sentence.AddPiece(L"Read the ");
    sentence.AddPiece(L"guide", 10);
    sentence.AddPiece(L", browse the ");
    sentence.AddPiece(L"samples", 11);
    sentence.AddPiece(L" or ");
    sentence.AddPiece(L"report an issue", 12);
    sentence.AddPiece(L".");
    centered.AddPiece(L"Undo", 20);
    centered.AddPiece(L"   /   ");
    centered.AddPiece(L"Redo", 21);
    return Add(sentence, L"", 1) && Add(centered, L"", 2, SS_CENTERIMAGE | SS_CENTER) &&
           Add(hint, L"Each line is one tab stop. Arrow keys move between its actions.");
  }
  void Apply() override {
    sentence.SetStyle(theme);
    auto s = theme;
    s.surface = s.field;
    centered.SetStyle(s);
    Muted({&hint});
  }
  void Arrange(int w, int) override {
    Put(sentence, 0, 0, w, 30);
    Put(centered, 0, 48, w, 40);
    Put(hint, 0, 110, w, 24);
  }
  void OnItem(int, const ItemEvent& e) override {
    log(L"ItemEvent::Activated, piece " + std::to_wstring(e.index) + L", action " + std::to_wstring(e.action));
  }
};

// Native controls edit one Style and apply it to a button on every change.
class StyleLabPage : public Page {
  enum { Weight = 1, Size, Radius, Preview, Defaults };
  Label weightCaption, sizeCaption, radiusCaption;
  HWND weight{}, size{}, radius{};
  Button preview;
  Link defaults;
  bool customized = false;
  bool restoring = false;

  static LRESULT CALLBACK NativeProc(HWND child, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data) {
    // Keep native controls consistent with the frameless GDI controls.
    if (msg == WM_UPDATEUISTATE && LOWORD(w) == UIS_CLEAR)
      w = MAKEWPARAM(UIS_CLEAR, HIWORD(w) & ~UISF_HIDEFOCUS);
    if (msg == WM_NCDESTROY)
      RemoveWindowSubclass(child, NativeProc, id);
    auto* page = reinterpret_cast<StyleLabPage*>(data);
    const auto result = DefSubclassProc(child, msg, w, l);
    // Automation clients can set values directly without a scroll or selection notification.
    // The combo box borrows its caption's font. Whichever of the two hears about a new scale first, update both.
    if (msg == WM_DPICHANGED_AFTERPARENT && id == Weight) {
      page->weightCaption.UpdateDpi(GetDpiForWindow(child));
      SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(page->weightCaption.GetFont()), TRUE);
    }
    if (msg == UINT(id == Weight ? CB_SETCURSEL : TBM_SETPOS) && page->ready && !page->restoring)
      page->Update(true);
    return result;
  }
  bool AddNative(HWND& child, int id, LPCWSTR cls, DWORD flags) {
    child = CreateWindowExW(0,
                            cls,
                            L"",
                            WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS | WS_TABSTOP | flags,
                            0,
                            0,
                            1,
                            1,
                            window,
                            reinterpret_cast<HMENU>(INT_PTR(id)),
                            GetModuleHandleW(nullptr),
                            nullptr);
    if (!child || !SetWindowSubclass(child, NativeProc, id, reinterpret_cast<DWORD_PTR>(this)))
      return false;
    SendMessageW(child, WM_UPDATEUISTATE, MAKEWPARAM(UIS_SET, UISF_HIDEFOCUS), 0);
    return true;
  }
  bool Create() override {
    if (!(Add(weightCaption, L"Font weight") && AddNative(weight, Weight, L"COMBOBOX", CBS_DROPDOWNLIST | WS_VSCROLL) &&
          Add(sizeCaption) && AddNative(size, Size, TRACKBAR_CLASSW, TBS_NOTICKS) && Add(radiusCaption) &&
          AddNative(radius, Radius, TRACKBAR_CLASSW, TBS_NOTICKS) && Add(preview, L"Preview", Preview) &&
          Add(defaults, L"Restore defaults", Defaults)))
      return false;
    for (auto name : {L"Regular", L"Semibold", L"Bold"})
      SendMessageW(weight, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name));
    SendMessageW(size, TBM_SETRANGE, TRUE, MAKELPARAM(8, 14));
    SendMessageW(radius, TBM_SETRANGE, TRUE, MAKELPARAM(0, 19));
    return true;
  }
  void Apply() override {
    Muted({&weightCaption, &sizeCaption, &radiusCaption});
    defaults.SetStyle(theme);
    SendMessageW(weight, WM_SETFONT, reinterpret_cast<WPARAM>(weightCaption.GetFont()), TRUE);
    // Windows 10 1809 and later. Older versions ignore the unknown theme and keep a light combo box.
    SetWindowTheme(weight, GetRValue(theme.text) > GetRValue(theme.surface) ? L"DarkMode_CFD" : nullptr, nullptr);
    // A trackbar keeps the background it asked for until it hears that colors changed.
    for (HWND slider : {size, radius})
      SendMessageW(slider, WM_SYSCOLORCHANGE, 0, 0);
    Update(customized);
  }
  void Arrange(int w, int) override {
    auto place = [&](HWND child, int y, int height) {
      MoveWindow(child, px(0), px(y), px(w), px(height), TRUE);
    };
    Put(weightCaption, 0, 0, w, 22);
    place(weight, 23, 140);
    Put(sizeCaption, 0, 62, w, 22);
    place(size, 84, 28);
    Put(radiusCaption, 0, 120, w, 22);
    place(radius, 142, 28);
    Put(preview, 0, 186, 130, 38);
    Put(defaults, 150, 190, 120, 30);
  }
  void Update(bool edit) {
    customized = edit;
    auto s = theme;
    if (edit) {
      constexpr int weights[] = {FW_NORMAL, FW_SEMIBOLD, FW_BOLD};
      const auto index = SendMessageW(weight, CB_GETCURSEL, 0, 0);
      if (index >= 0 && index < 3)
        s.weight = weights[index];
      s.pointSize = int(SendMessageW(size, TBM_GETPOS, 0, 0));
      s.radius = int(SendMessageW(radius, TBM_GETPOS, 0, 0));
    } else {
      restoring = true;
      SendMessageW(weight, CB_SETCURSEL, 0, 0);
      SendMessageW(size, TBM_SETPOS, TRUE, s.pointSize);
      SendMessageW(radius, TBM_SETPOS, TRUE, s.radius);
      restoring = false;
    }
    sizeCaption.SetText(L"Font size    " + std::to_wstring(s.pointSize) + L" pt");
    radiusCaption.SetText(L"Corner radius    " + std::to_wstring(s.radius) + L" px");
    preview.SetStyle(s);
  }
  void OnSlider() override { Update(true); }
  void OnCommand(int id, int code) override {
    if (id == Weight && code == CBN_SELCHANGE)
      Update(true);
    if (id == Preview && code == BN_CLICKED)
      log(L"BN_CLICKED from Preview");
    if (id == Defaults && code == BN_CLICKED) {
      Update(false);
      log(L"SetStyle with the theme's own values");
    }
  }
};
}  // namespace gallery
