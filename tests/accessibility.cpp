#include <gdi/controls.h>
#include <commctrl.h>
#include <oleacc.h>
#include <gdiplus.h>
#include <wrl/client.h>
#include <UIAutomation.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>
#include "../src/automation.h"
#pragma comment( \
    linker,      \
    "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
namespace {
thread_local int allocationsUntilFailure = -1;
}

void* operator new(size_t size) {
  if (allocationsUntilFailure == 0) {
    allocationsUntilFailure = -1;
    throw std::bad_alloc();
  }
  if (allocationsUntilFailure > 0)
    --allocationsUntilFailure;
  if (auto p = std::malloc(size ? size : 1))
    return p;
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept {
  std::free(p);
}
void operator delete(void* p, size_t) noexcept {
  std::free(p);
}

#define CHECK(x)                                                                        \
  do {                                                                                  \
    if (!(x)) {                                                                         \
      std::fprintf(stderr, "line %d: %s failed (%lu)\n", __LINE__, #x, GetLastError()); \
      return false;                                                                     \
    }                                                                                   \
  } while (0)
namespace {
using namespace gdi;
using Provider = Microsoft::WRL::ComPtr<IAccessible>;
UINT lastAction = 0;
size_t lastIndex = 0;
int lastCommand = 0;
LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_COMMAND && HIWORD(w) == BN_CLICKED)
    lastCommand = LOWORD(w);
  if (m == WM_NOTIFY && reinterpret_cast<NMHDR*>(l)->code == ItemEvent::Activated) {
    lastAction = reinterpret_cast<ItemEvent*>(l)->action;
    lastIndex = reinterpret_cast<ItemEvent*>(l)->index;
  }
  return DefWindowProcW(h, m, w, l);
}
// An invoked item reaches the host from the message queue, after the client was answered.
void Deliver(HWND h) {
  MSG m{};
  while (PeekMessageW(&m, h, ITEM_INVOKED, ITEM_INVOKED, PM_REMOVE))
    DispatchMessageW(&m);
}
VARIANT Child(long id = 0) {
  VARIANT v{};
  v.vt = VT_I4;
  v.lVal = id;
  return v;
}
Provider Query(HWND h) {
  Provider p;
  auto hr = AccessibleObjectFromWindow(h, OBJID_CLIENT, IID_IAccessible, reinterpret_cast<void**>(p.GetAddressOf()));
  if (FAILED(hr))
    std::fprintf(stderr, "MSAA lookup %08lx\n", hr);
  return p;
}
std::wstring Text(IAccessible* p, long child = 0, bool value = false) {
  BSTR b = nullptr;
  auto hr = value ? p->get_accValue(Child(child), &b) : p->get_accName(Child(child), &b);
  std::wstring result = b ? b : L"";
  SysFreeString(b);
  if (FAILED(hr))
    std::fprintf(stderr, "MSAA text %08lx\n", hr);
  return result;
}
long State(IAccessible* p, long child = 0) {
  VARIANT v{};
  return p->get_accState(Child(child), &v) == S_OK && v.vt == VT_I4 ? v.lVal : 0;
}
// What an MSAA client hears about the rows of one tree.
std::vector<std::pair<DWORD, LONG>> heard;
HWND heardWindow = nullptr;
void CALLBACK Hear(HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
  if (window == heardWindow && object == OBJID_CLIENT)
    heard.emplace_back(event, child);
}
// MSAA sees a flat list, so a client relies on the level of each row and on the events of the tree.
bool VerifyTreeEvents(HWND h) {
  TreeControl tree;
  HWND child = CreateWindowW(
      L"STATIC", L"Files", WS_CHILD | WS_VISIBLE | SS_NOTIFY, 0, 0, 300, 180, h, nullptr, nullptr, nullptr);
  CHECK(child && tree.Attach(child));
  CHECK(tree.SetNodes({{0, L"Root"}, {1, L"Source"}, {2, L"main.cpp"}, {0, L"Other"}}));
  auto provider = Query(child);
  CHECK(provider);
  heardWindow = child;
  const auto hook = SetWinEventHook(EVENT_OBJECT_REORDER,
                                    EVENT_OBJECT_STATECHANGE,
                                    nullptr,
                                    Hear,
                                    GetCurrentProcessId(),
                                    GetCurrentThreadId(),
                                    WINEVENT_OUTOFCONTEXT);
  CHECK(hook);
  // Events arrive in order, so the marker shows when all earlier ones have been delivered.
  auto take = [&] {
    constexpr LONG marker = 9999;
    NotifyWinEvent(EVENT_OBJECT_STATECHANGE, child, OBJID_CLIENT, marker);
    const auto limit = GetTickCount64() + 3000;
    while (GetTickCount64() < limit && (heard.empty() || heard.back().second != marker)) {
      MsgWaitForMultipleObjects(0, nullptr, FALSE, 20, QS_ALLINPUT);
      MSG m{};
      while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
        DispatchMessageW(&m);
    }
    return std::exchange(heard, {});
  };
  auto has = [](const auto& events, DWORD event, LONG row) {
    return std::count(events.begin(), events.end(), std::pair{event, row}) == 1;
  };
  take();
  tree.ExpandAll();
  take();
  const auto level = [&](LONG row) {
    return Text(provider.Get(), row, true);
  };
  const bool levels = level(1) == L"0" && level(2) == L"1" && level(3) == L"2" && level(4) == L"0";
  tree.FocusItem(2);
  const auto moved = take();
  tree.SetExpanded(1, false);
  const auto collapsed = take();
  tree.SetExpanded(1, true);
  const auto expanded = take();
  tree.SetExpanded(1, true);
  const auto repeated = take();
  UnhookWinEvent(hook);
  CHECK(levels);
  CHECK(has(moved, EVENT_OBJECT_SELECTION, 3));
  CHECK(has(collapsed, EVENT_OBJECT_STATECHANGE, 2) && has(collapsed, EVENT_OBJECT_SELECTION, 2));
  CHECK(has(expanded, EVENT_OBJECT_STATECHANGE, 2));
  CHECK(repeated.size() == 1);
  Microsoft::WRL::ComPtr<Automation> root;
  root.Attach(new Automation(child, provider.Get(), &tree));
  Microsoft::WRL::ComPtr<IRawElementProviderFragment> row, nested;
  Microsoft::WRL::ComPtr<IRawElementProviderSimple> simple;
  VARIANT value{};
  CHECK(root->Navigate(NavigateDirection_FirstChild, &row) == S_OK && row);
  CHECK(row->Navigate(NavigateDirection_FirstChild, &nested) == S_OK && nested);
  CHECK(nested.As(&simple) == S_OK && simple->GetPropertyValue(UIA_LevelPropertyId, &value) == S_OK);
  CHECK(value.vt == VT_I4 && value.lVal == 2);
  DestroyWindow(child);
  return true;
}
// The notification of an invoked row arrives later. By then another row can have its address.
bool VerifyReplacedRows(HWND h) {
  auto child = [&] {
    return CreateWindowW(
        L"STATIC", L"Rows", WS_CHILD | WS_VISIBLE | SS_NOTIFY, 0, 0, 300, 180, h, nullptr, nullptr, nullptr);
  };
  constexpr size_t none = 999;
  const HWND listWindow = child(), treeWindow = child();
  std::optional<TextItem> row(L"Old");
  List list;
  CHECK(list.Attach(listWindow) && list.AddItem(&*row) == 0);
  auto rows = Query(listWindow);
  CHECK(rows && rows->accDoDefaultAction(Child(1)) == S_OK);
  list.ClearItems();
  row.reset();
  row.emplace(L"New");
  CHECK(list.AddItem(&*row) == 0);
  lastIndex = none;
  Deliver(listWindow);
  CHECK(lastIndex == none);
  CHECK(rows->accDoDefaultAction(Child(1)) == S_OK);
  Deliver(listWindow);
  CHECK(lastIndex == 0);
  TreeControl tree;
  CHECK(tree.Attach(treeWindow));
  auto nodes = Query(treeWindow);
  CHECK(nodes);
  for (int i = 0; i < 50; ++i) {
    CHECK(tree.SetNodes({{0, L"Old"}, {0, L"Other"}}) && nodes->accDoDefaultAction(Child(1)) == S_OK);
    CHECK(tree.SetNodes({}) && tree.SetNodes({{0, L"New"}, {0, L"Other"}}));
    lastIndex = none;
    Deliver(treeWindow);
    CHECK(lastIndex == none);
  }
  DestroyWindow(listWindow);
  DestroyWindow(treeWindow);
  return true;
}
struct ReplaceOnRelease {
  List& list;
  TextItem& row;
  HDC dc;
  bool replaced = false;

  static LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    auto& state = *reinterpret_cast<ReplaceOnRelease*>(data);
    if (msg == WM_CAPTURECHANGED && !state.replaced) {
      state.replaced = true;
      state.list.DeleteItem(&state.row);
      state.row.SetChecked(false);
      state.list.AddItem(&state.row);
      SendMessageW(h, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(state.dc), PRF_CLIENT);
    }
    return DefSubclassProc(h, msg, w, l);
  }
};

bool VerifyActivationIdentity(HWND h) {
  constexpr size_t none = 999;
  const HWND child = CreateWindowW(
      L"STATIC", L"Rows", WS_CHILD | WS_VISIBLE | SS_NOTIFY, 0, 0, 220, 120, h, nullptr, nullptr, nullptr);
  CHECK(child);
  TextItem row(L"Row"), other(L"Other");
  List list, second, replacement;
  CHECK(list.Attach(child) && list.AddItem(&row) == 0);
  auto provider = Query(child);
  CHECK(provider && provider->accDoDefaultAction(Child(1)) == S_OK);
  CHECK(second.AddItem(&other) == 0 && second.AddItem(&row) == 1);
  lastIndex = none;
  Deliver(child);
  CHECK(lastIndex == 0);
  second.ClearItems();

  CHECK(provider->accDoDefaultAction(Child(1)) == S_OK && list.Detach());
  CHECK(list.Attach(child));
  lastIndex = none;
  Deliver(child);
  CHECK(lastIndex == none);
  provider = Query(child);
  CHECK(provider && provider->accDoDefaultAction(Child(1)) == S_OK && list.Detach());
  list.ClearItems();
  CHECK(replacement.Attach(child) && replacement.AddItem(&row) == 0);
  Deliver(child);
  CHECK(lastIndex == none);

  const HDC dc = CreateCompatibleDC(nullptr);
  const HBITMAP bitmap = CreateBitmap(220, 120, 1, 32, nullptr);
  const auto oldBitmap = SelectObject(dc, bitmap);
  CHECK(dc && bitmap && oldBitmap);
  SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
  ReplaceOnRelease state{replacement, row, dc};
  CHECK(SetWindowSubclass(child, ReplaceOnRelease::Proc, 1, reinterpret_cast<DWORD_PTR>(&state)));
  SendMessageW(child, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(10, 10));
  const bool captured = GetCapture() == child;
  SendMessageW(child, WM_LBUTTONUP, 0, MAKELPARAM(10, 10));
  RemoveWindowSubclass(child, ReplaceOnRelease::Proc, 1);
  SelectObject(dc, oldBitmap);
  DeleteObject(bitmap);
  DeleteDC(dc);
  CHECK(captured && state.replaced && !row.IsChecked() && lastIndex == none);

  CHECK(replacement.Detach());
  RichLink rich;
  CHECK(rich.Attach(child));
  rich.AddPiece(L"Old", 42);
  provider = Query(child);
  CHECK(provider && provider->accDoDefaultAction(Child(1)) == S_OK);
  rich.ClearPieces();
  rich.AddPiece(L"New", 42);
  Deliver(child);
  CHECK(lastIndex == none);
  CHECK(provider->accDoDefaultAction(Child(1)) == S_OK);
  rich.AddPiece(L"Appended", 99);
  Deliver(child);
  CHECK(lastIndex == 0 && lastAction == 42);
  DestroyWindow(child);
  return true;
}

bool VerifyAddItemAllocationFailure() {
  int failures = 0;
  for (int step = 0; step < 32; ++step) {
    TextItem first(L"Visible"), candidate(L"Visible too");
    List list;
    CHECK(list.AddItem(&first) == 0);
    list.FilterResults(L"Visible");
    allocationsUntilFailure = step;
    bool failed = false;
    size_t result = NOT_AN_INDEX;
    try {
      result = list.AddItem(&candidate);
    } catch (const std::bad_alloc&) {
      failed = true;
    }
    allocationsUntilFailure = -1;
    if (!failed) {
      CHECK(result == 1 && list.GetItemCount() == 2);
      break;
    }
    ++failures;
    CHECK(list.GetItemCount() == 1 && list.GetItemByIndex(0) == &first);
    CHECK(list.GetItemIndexByPtr(&candidate) == NOT_AN_INDEX);
    list.FilterResults(L"");
    CHECK(list.GetItemCount() == 1);
    CHECK(list.AddItem(&candidate) == 1 && list.GetItemIndexByPtr(&candidate) == 1);
  }
  CHECK(failures >= 4 && failures < 32);
  return true;
}

bool VerifyTree(HWND h) {
  static_assert(std::is_same_v<decltype(std::declval<TreeControl&>().GetItemByIndex(0)), const ListItem*>);
  static_assert(std::is_same_v<decltype(std::declval<RowView&>().GetItemByIndex(0)), const ListItem*>);
  static_assert(std::is_same_v<decltype(std::declval<List&>().GetItemByIndex(0)), ListItem*>);
  // A List& helper must never be able to install a filter over owned tree rows.
  static_assert(!std::is_convertible_v<TreeControl&, List&>);
  static_assert(std::is_convertible_v<TreeControl&, RowView&>);
  TreeControl tree;
  HWND child = CreateWindowW(L"STATIC",
                             L"Files",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | SS_NOTIFY,
                             0,
                             0,
                             300,
                             180,
                             h,
                             nullptr,
                             nullptr,
                             nullptr);
  CHECK(child && tree.Attach(child));
  CHECK(tree.SetNodes({{0, L"Root", L"Project", LoadIcon(nullptr, IDI_APPLICATION), true},
                       {1, L"Source", L"Files"},
                       {2, L"main.cpp", L"Entry"},
                       {0, L"Other", L""}}));
  CHECK(!tree.SetNodes({{1, L"Orphan", L""}}));
  CHECK(tree.GetItemCount() == 3 && tree.VisibleIndex(2) == NOT_AN_INDEX && tree.NodeAt(2) == 3);
  auto provider = Query(child);
  VARIANT v{};
  CHECK(provider && provider->get_accRole(Child(), &v) == S_OK && v.lVal == ROLE_SYSTEM_OUTLINE);
  CHECK(provider->get_accRole(Child(1), &v) == S_OK && v.lVal == ROLE_SYSTEM_OUTLINEITEM);
  CHECK(Text(provider.Get(), 1) == L"Root, Project" && (State(provider.Get(), 1) & STATE_SYSTEM_EXPANDED));
  CHECK(tree.IsChecked(0) && tree.GetCheckedItemsCount(true) == 1);
  SetFocus(h);
  CHECK(provider->accSelect(SELFLAG_TAKESELECTION, Child(2)) == S_OK);
  CHECK(GetFocus() == h && tree.GetFocusedIndex() == 1 && !tree.IsExpanded(1));
  CHECK(!tree.IsChecked(0) && tree.IsChecked(1) && tree.GetCheckedItemsCount(true) == 1);
  CHECK(provider->get_accSelection(&v) == S_OK && v.vt == VT_I4 && v.lVal == 2);
  CHECK(provider->accSelect(SELFLAG_TAKESELECTION, Child()) == E_INVALIDARG);
  CHECK(provider->accSelect(SELFLAG_ADDSELECTION, Child(1)) == E_INVALIDARG);
  CHECK(provider->accSelect(SELFLAG_TAKESELECTION | SELFLAG_TAKEFOCUS, Child(1)) == S_OK);
  CHECK(GetFocus() == child && tree.GetFocusedIndex() == 0 && tree.IsChecked(0) && !tree.IsChecked(1));
  auto key = [&](WPARAM k) {
    SendMessageW(child, WM_KEYDOWN, k, 0);
  };
  key(VK_RIGHT);
  CHECK(tree.GetFocusedIndex() == 1);
  key(VK_RIGHT);
  CHECK(tree.IsExpanded(1) && tree.GetItemCount() == 4);
  key(VK_RIGHT);
  CHECK(tree.GetFocusedIndex() == 2 && !tree.SetExpanded(2, true));
  key(VK_LEFT);
  CHECK(tree.GetFocusedIndex() == 1);
  key(VK_RIGHT);
  CHECK(tree.SetExpanded(0, false) && tree.GetFocusedIndex() == 0 && tree.GetItemCount() == 2);
  CHECK(provider->accDoDefaultAction(Child(1)) == S_OK);
  Deliver(child);
  CHECK(tree.GetItemCount() == 4 && lastIndex == 0);
  CHECK(tree.FocusItem(3));
  tree.ExpandAll(false);
  CHECK(tree.GetFocusedIndex() == 1 && tree.NodeAt(1) == 3);
  key(VK_HOME);
  UpdateWindow(child);
  SendMessageW(child, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(12, 12));
  SendMessageW(child, WM_LBUTTONUP, 0, MAKELPARAM(12, 12));
  CHECK(tree.IsExpanded(0) && tree.GetItemCount() == 3);
  key(VK_RETURN);
  CHECK(!tree.IsExpanded(0));
  tree.ExpandAll();
  CHECK(tree.GetItemCount() == 4);
  std::vector<TreeNode> many{{0, L"Parent", L"", nullptr, true}};
  for (int i = 0; i < 10; ++i)
    many.push_back({1, L"Child"});
  for (int i = 0; i < 20; ++i)
    many.push_back({0, L"Sibling"});
  CHECK(tree.SetNodes(many));
  UpdateWindow(child);
  CHECK(tree.FocusItem(9) && tree.IsChecked(9) && !tree.IsChecked(0));
  UpdateWindow(child);
  CHECK(tree.ItemBounds(0).bottom <= 0);
  SetFocus(h);
  tree.ExpandAll(false);
  UpdateWindow(child);
  CHECK(GetFocus() == h && tree.GetFocusedIndex() == 0 && tree.IsChecked(0));
  CHECK(tree.ItemBounds(0).top >= 0 && tree.ItemBounds(0).bottom <= 180);
  tree.ExpandAll();
  CHECK(tree.GetCheckedItemsCount(true) == 1 && !tree.IsChecked(9));
  UpdateWindow(child);
  const auto second = tree.ItemBounds(1);
  const auto point = MAKELPARAM(12, second.top + 5);
  SendMessageW(child, WM_LBUTTONDOWN, MK_LBUTTON, point);
  CHECK(tree.IsChecked(1) && !tree.IsChecked(0));
  SendMessageW(child, WM_LBUTTONUP, 0, point);
  many.insert(many.begin(), TreeNode{0, L"First"});
  CHECK(tree.SetNodes(many));
  tree.SetRowHeight(36);
  UpdateWindow(child);
  CHECK(tree.FocusItem(2));
  SetFocus(h);
  CHECK(tree.SetExpanded(1, false));
  UpdateWindow(child);
  CHECK(tree.IsChecked(1) && tree.ItemBounds(0).top == 0);
  CHECK(tree.SetNodes({}) && !tree.GetItemCount() && tree.NodeAt(0) == NOT_AN_INDEX);
  DestroyWindow(child);
  return true;
}
bool Verify(HWND h) {
  std::deque<TextItem> items;
  Label label;
  LayeredLabel layers;
  Frame frame;
  Image image;
  Button button;
  Link link;
  CheckBox box;
  RichLink rich;
  Edit edit;
  List list;
  Progress progress;
  struct Entry {
    Control* c;
    int role;
    const wchar_t* title;
    bool tab;
  };
  Entry controls[] = {{&label, ROLE_SYSTEM_STATICTEXT, L"Caption", false},
                      {&layers, ROLE_SYSTEM_STATICTEXT, L"Layers", false},
                      {&frame, ROLE_SYSTEM_GROUPING, L"Group", false},
                      {&image, ROLE_SYSTEM_GRAPHIC, L"Image", false},
                      {&button, ROLE_SYSTEM_PUSHBUTTON, L"Save", true},
                      {&link, ROLE_SYSTEM_LINK, L"Help", true},
                      {&box, ROLE_SYSTEM_CHECKBUTTON, L"Enabled", true},
                      {&rich, ROLE_SYSTEM_LINK, L"Read guide or notes", true},
                      {&edit, ROLE_SYSTEM_TEXT, L"Search", true},
                      {&list, ROLE_SYSTEM_LIST, L"Results", true},
                      {&progress, ROLE_SYSTEM_PROGRESSBAR, L"Transfer", false}};
  int id = 1;
  for (auto& [c, role, title, tab] : controls) {
    auto child = CreateWindowW(
        c == &edit ? L"EDIT" : L"STATIC",
        c == &edit ? L"typed text" : title,
        WS_CHILD | WS_VISIBLE | (tab ? WS_TABSTOP : 0) | (c == &edit ? ES_AUTOHSCROLL : SS_NOTIFY | SS_CENTERIMAGE),
        4,
        4 + (id - 1) * 34,
        300,
        c == &list ? 90 : 31,
        h,
        reinterpret_cast<HMENU>(INT_PTR(id)),
        nullptr,
        nullptr);
    CHECK(c->Attach(child));
    ++id;
    if (c == &layers)
      layers.AddLayer(L"Layers", RGB(0, 0, 0));
    if (c == &rich) {
      rich.AddPiece(L"Read ");
      rich.AddPiece(L"guide", 41);
      rich.AddPiece(L" or ");
      rich.AddPiece(L"notes", 42);
    }
    if (c == &list || c == &edit || c == &image || c == &progress || c == &frame)
      c->SetAccessibleName(title);
    auto provider = Query(child);
    CHECK(provider);
    VARIANT v{};
    CHECK(provider->get_accRole(Child(), &v) == S_OK && v.vt == VT_I4 && v.lVal == role);
    auto name = Text(provider.Get());
    if (name != title)
      std::fwprintf(stderr, L"expected %ls, got %ls\n", title, name.c_str());
    CHECK(name == title);
    CHECK(bool(State(provider.Get()) & STATE_SYSTEM_FOCUSABLE) == tab);
    for (UINT dpi : {96u, 120u, 144u, 192u, 96u}) {
      SendMessageW(child, USER_DPI_CHANGED, 0, dpi);
      c->SetLogicalBounds(3, 4, 101, 24);
      RECT r{};
      GetWindowRect(child, &r);
      CHECK(c->GetDpi() == dpi && r.right - r.left == MulDiv(104, dpi, 96) - MulDiv(3, dpi, 96));
      LOGFONTW lf{};
      CHECK(GetObjectW(c->GetFont(), sizeof(lf), &lf) && lf.lfHeight == -MulDiv(10, dpi, 72));
      if (c == &edit)
        CHECK(LOWORD(SendMessageW(child, EM_GETMARGINS, 0, 0)) == MulDiv(10, dpi, 96));
      if (c == &list)
        CHECK(list.GetStyle().rowHeight == 34);
    }
    c->UpdateDpi(GetDpiForWindow(child));
    c->SetBounds(4, 4 + (id - 2) * 34, 300, c == &list ? 90 : 31);
  }
  progress.SetBounds(4, 410, 300, 16);
  for (int i = 0; i < 18; i++) {
    items.emplace_back(L"Row " + std::to_wstring(i));
    list.AddItem(&items.back(), false);
  }
  RedrawWindow(h, nullptr, nullptr, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_UPDATENOW);
  CHECK(GetNextDlgTabItem(h, nullptr, FALSE) == button.GetWindow());
  link.SetEnabled(false);
  CHECK(GetNextDlgTabItem(h, button.GetWindow(), FALSE) == box.GetWindow());
  CHECK(GetNextDlgTabItem(h, box.GetWindow(), TRUE) == button.GetWindow());
  auto linkAcc = Query(link.GetWindow());
  CHECK(linkAcc && State(linkAcc.Get()) & STATE_SYSTEM_UNAVAILABLE);
  CHECK(linkAcc->accDoDefaultAction(Child()) == S_FALSE);
  link.SetEnabled(true);
  auto buttonAcc = Query(button.GetWindow());
  CHECK(buttonAcc && buttonAcc->accDoDefaultAction(Child()) == S_OK);
  MSG m{};
  while (PeekMessageW(&m, h, WM_COMMAND, WM_COMMAND, PM_REMOVE))
    DispatchMessageW(&m);
  CHECK(lastCommand == GetDlgCtrlID(button.GetWindow()));
  auto checkAcc = Query(box.GetWindow());
  CHECK(checkAcc && checkAcc->accDoDefaultAction(Child()) == S_OK);
  CHECK((State(checkAcc.Get()) & STATE_SYSTEM_CHECKED) != 0);
  SendMessageW(box.GetWindow(), WM_KEYDOWN, VK_SPACE, 0);
  SendMessageW(box.GetWindow(), WM_KEYUP, VK_SPACE, 0);
  CHECK(!box.IsChecked());
  auto spans = Query(rich.GetWindow());
  LONG count = 0;
  CHECK(spans && spans->get_accChildCount(&count) == S_OK && count == 2 && Text(spans.Get(), 2) == L"notes");
  CHECK(spans->accSelect(SELFLAG_TAKEFOCUS, Child(1)) == S_OK);
  SendMessageW(rich.GetWindow(), WM_KEYDOWN, VK_RIGHT, 0);
  SendMessageW(rich.GetWindow(), WM_KEYDOWN, VK_RETURN, 0);
  SendMessageW(rich.GetWindow(), WM_KEYUP, VK_RETURN, 0);
  CHECK(lastAction == 42);
  CHECK(spans->accDoDefaultAction(Child(1)) == S_OK && lastAction == 42);
  Deliver(rich.GetWindow());
  CHECK(lastAction == 41);
  // A link that was replaced before the delivery is not reported.
  lastAction = MAXDWORD;
  CHECK(spans->accDoDefaultAction(Child(1)) == S_OK);
  const auto pieces = rich.Pieces();
  rich.ClearPieces();
  Deliver(rich.GetWindow());
  CHECK(lastAction == MAXDWORD);
  for (auto& piece : pieces)
    rich.AddPiece(piece.text, piece.message);
  auto rows = Query(list.GetWindow());
  CHECK(rows && rows->get_accChildCount(&count) == S_OK && count == 18);
  auto key = [&](WPARAM k, LPARAM flags = 0) {
    SendMessageW(list.GetWindow(), WM_KEYDOWN, k, flags);
  };
  CHECK(rows->accSelect(SELFLAG_TAKEFOCUS, Child(1)) == S_OK);
  key(VK_END);
  UpdateWindow(list.GetWindow());
  CHECK(list.GetFocusedIndex() == 17);
  CHECK(State(rows.Get(), 18) & STATE_SYSTEM_FOCUSED);
  CHECK(State(rows.Get(), 1) & STATE_SYSTEM_OFFSCREEN);
  CHECK(!(State(rows.Get(), 18) & STATE_SYSTEM_OFFSCREEN));
  list.SetBounds(4, 310, 300, 55);
  UpdateWindow(list.GetWindow());
  CHECK(list.ItemBounds(17).top >= 0 && list.ItemBounds(17).bottom <= 55);
  list.SetBounds(4, 310, 300, 90);
  UpdateWindow(list.GetWindow());
  LONG x, y, w, hgt;
  CHECK(rows->accLocation(&x, &y, &w, &hgt, Child(18)) == S_OK && w > 0 && hgt > 0);
  VARIANT hit{};
  CHECK(rows->accHitTest(x + 1, y + 1, &hit) == S_OK && hit.lVal == 18);
  key(VK_SPACE);
  key(VK_SPACE, 1LL << 30);
  CHECK(list.IsChecked(17));
  CHECK(State(rows.Get(), 18) & STATE_SYSTEM_CHECKED);
  key(VK_HOME);
  key(VK_DOWN);
  CHECK(list.GetFocusedIndex() == 1);
  key(VK_NEXT);
  CHECK(list.GetFocusedIndex() > 1);
  key(VK_PRIOR);
  CHECK(list.GetFocusedIndex() == 1);
  CHECK(rows->accDoDefaultAction(Child(3)) == S_OK && list.IsChecked(2));
  list.SetSubitemClickMode(true);
  BSTR action = nullptr;
  CHECK(rows->get_accDefaultAction(Child(3), &action) == S_OK);
  const bool activate = action && std::wstring_view(action) == L"Activate";
  SysFreeString(action);
  CHECK(activate);
  lastAction = MAXDWORD;
  CHECK(rows->accDoDefaultAction(Child(3)) == S_OK && lastAction == MAXDWORD && list.IsChecked(2));
  // The row moves up before the host hears about it.
  lastIndex = NOT_AN_INDEX;
  list.DeleteItem(size_t(0));
  Deliver(list.GetWindow());
  CHECK(lastAction == 0 && lastIndex == 1);
  // A row that is gone is not reported.
  lastAction = MAXDWORD;
  CHECK(rows->accDoDefaultAction(Child(1)) == S_OK);
  list.DeleteItem(size_t(0));
  Deliver(list.GetWindow());
  CHECK(lastAction == MAXDWORD);
  list.ClearItems();
  for (auto& item : items)
    list.AddItem(&item, false);
  UpdateWindow(list.GetWindow());
  Microsoft::WRL::ComPtr<IUIAutomation> automation;
  CHECK(SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation))));
  Microsoft::WRL::ComPtr<IUIAutomationElement> root, row;
  Microsoft::WRL::ComPtr<IUIAutomationTreeWalker> walker;
  CHECK(SUCCEEDED(automation->ElementFromHandle(list.GetWindow(), &root)) && root);
  CHECK(SUCCEEDED(automation->get_RawViewWalker(&walker)));
  CHECK(SUCCEEDED(walker->GetFirstChildElement(root.Get(), &row)) && row);
  Microsoft::WRL::ComPtr<IUIAutomationInvokePattern> invoke;
  Microsoft::WRL::ComPtr<IUIAutomationTogglePattern> toggle;
  CHECK(SUCCEEDED(row->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke))) && invoke);
  row->GetCurrentPatternAs(UIA_TogglePatternId, IID_PPV_ARGS(&toggle));
  CHECK(!toggle);
  lastAction = MAXDWORD;
  CHECK(SUCCEEDED(invoke->Invoke()));
  Deliver(list.GetWindow());
  CHECK(lastAction == 0 && !list.IsChecked(0));
  list.SetSubitemClickMode(false);
  row.Reset();
  CHECK(SUCCEEDED(walker->GetFirstChildElement(root.Get(), &row)) && row);
  CHECK(SUCCEEDED(row->GetCurrentPatternAs(UIA_TogglePatternId, IID_PPV_ARGS(&toggle))) && toggle);
  CHECK(SUCCEEDED(toggle->Toggle()) && list.IsChecked(0));
  list.FilterResults(L"Row 17");
  CHECK(list.GetFocusedIndex() == 0 && Text(rows.Get(), 1) == L"Row 17");
  CHECK(rows->accDoDefaultAction(Child(2)) == E_INVALIDARG);
  list.FilterResults(L"none");
  key(VK_END);
  CHECK(list.GetFocusedIndex() == NOT_AN_INDEX);
  list.FilterResults(L"");
  list.UpdateDpi(144);
  auto r = list.ItemBounds(3);
  CHECK(r.bottom - r.top == 51);
  list.UpdateDpi(96);
  r = list.ItemBounds(3);
  CHECK(r.bottom - r.top == 34);
  auto bar = Query(progress.GetWindow());
  CHECK(bar);
  progress.SetValue(100, 37);
  CHECK(Text(bar.Get(), 0, true) == L"37%");
  progress.SetValue(0, 0);
  CHECK(State(bar.Get()) & STATE_SYSTEM_BUSY);
  CHECK(edit.GetText() == L"typed text");
  button.Detach();
  CHECK(FAILED(buttonAcc->accDoDefaultAction(Child())));
  return true;
}
// Records the property changes that a screen reader would hear.
struct Changes final : IUIAutomationPropertyChangedEventHandler {
  std::mutex lock;
  std::vector<std::pair<PROPERTYID, std::wstring>> seen, previous;
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
    if (id != IID_IUnknown && id != __uuidof(IUIAutomationPropertyChangedEventHandler)) {
      *out = nullptr;
      return E_NOINTERFACE;
    }
    *out = this;
    return S_OK;
  }
  // The object lives on the stack and outlives its registration.
  ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
  ULONG STDMETHODCALLTYPE Release() override { return 1; }
  HRESULT STDMETHODCALLTYPE HandlePropertyChangedEvent(IUIAutomationElement*, PROPERTYID id, VARIANT v) override {
    std::wstring value;
    if (v.vt == VT_BSTR && v.bstrVal)
      value = v.bstrVal;
    else if (v.vt == VT_BOOL)
      value = v.boolVal ? L"1" : L"0";
    else if (v.vt == VT_I4)
      value = std::to_wstring(v.lVal);
    std::lock_guard guard(lock);
    seen.emplace_back(id, value);
    return S_OK;
  }
  // Pump until something arrives, then a little longer for anything that follows. A repeated announcement
  // can arrive late, so skip what the previous step reported. Consecutive steps have to differ.
  auto Take() {
    const auto limit = GetTickCount64() + 3000;
    ULONGLONG settled = 0;
    while (GetTickCount64() < limit && (!settled || GetTickCount64() < settled)) {
      Pump(20);
      std::lock_guard guard(lock);
      const auto removed = std::remove_if(seen.begin(), seen.end(), [&](const auto& event) {
        return std::find(previous.begin(), previous.end(), event) != previous.end();
      });
      seen.erase(removed, seen.end());
      if (!settled && !seen.empty())
        settled = GetTickCount64() + 200;
    }
    std::lock_guard guard(lock);
    return previous = std::exchange(seen, {});
  }
  static void Pump(DWORD ms) {
    MsgWaitForMultipleObjects(0, nullptr, FALSE, ms, QS_ALLINPUT);
    MSG m{};
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
      DispatchMessageW(&m);
  }
};
// A client may keep the range pattern while the length becomes unknown. UI Automation turns a missing
// value into zero on the client side, so ask the provider itself.
bool VerifyRange(HWND h) {
  Progress progress;
  const HWND bar = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 80, 200, 30, h, nullptr, nullptr, nullptr);
  CHECK(progress.Attach(bar));
  progress.SetValue(100, 60);
  auto source = Query(bar);
  CHECK(source);
  Microsoft::WRL::ComPtr<IRangeValueProvider> range;
  range.Attach(new Automation(bar, source.Get(), nullptr));
  double value = 0;
  CHECK(range->get_Value(&value) == S_OK && value == 60);
  progress.SetValue(0, 0);
  CHECK(FAILED(range->get_Value(&value)));
  progress.SetValue(100, 25);
  CHECK(range->get_Value(&value) == S_OK && value == 25);
  return true;
}
// Windows documents the text length as an upper bound, and the rest of the value must not be stale memory.
bool VerifyEditValue(HWND h) {
  Edit edit;
  const HWND window =
      CreateWindowW(L"EDIT", L"abc", WS_CHILD | WS_VISIBLE, 0, 0, 200, 30, h, nullptr, nullptr, nullptr);
  const auto longer = [](HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) -> LRESULT {
    return DefSubclassProc(w, m, wp, lp) + (m == WM_GETTEXTLENGTH ? 20 : 0);
  };
  CHECK(edit.Attach(window) && SetWindowSubclass(window, longer, 1, 0));
  auto source = Query(window);
  CHECK(source);
  auto* value = new Automation(window, source.Get(), nullptr);
  auto read = [&] {
    BSTR text = nullptr;
    const bool ok = value->get_Value(&text) == S_OK && text;
    const std::wstring result(ok ? text : L"failed", ok ? SysStringLen(text) : 6);
    SysFreeString(text);
    return result;
  };
  const auto full = read();
  edit.ClearText();
  const auto empty = read();
  value->Release();
  CHECK(full == L"abc" && empty.empty());
  return true;
}
bool VerifyEvents(HWND h) {
  auto child = [&](const wchar_t* text, int y) {
    return CreateWindowW(
        L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_NOTIFY, 0, y, 200, 30, h, nullptr, nullptr, nullptr);
  };
  RichLink rich;
  rich.AddPiece(L"old ");
  rich.AddPiece(L"link", 1);
  CheckBox box;
  const HWND richWindow = child(L"", 0), boxWindow = child(L"box", 40);
  CHECK(rich.Attach(richWindow) && box.Attach(boxWindow));
  // A client can query the new span synchronously, before the next WM_PAINT.
  auto spans = Query(richWindow);
  CHECK(spans);
  rich.AddPiece(L" more", 2);
  LONG x, y, width, height;
  CHECK(spans->accLocation(&x, &y, &width, &height, Child(2)) == S_OK && width > 0 && height > 0);
  VARIANT hit{};
  CHECK(spans->accHitTest(x + width / 2, y + height / 2, &hit) == S_OK && hit.vt == VT_I4 && hit.lVal == 2);
  TextItem row(L"row");
  List list;
  Button button;
  const HWND buttonWindow = child(L"button", 160);
  CHECK(button.Attach(buttonWindow));
  const HWND listWindow = child(L"", 120);
  CHECK(list.Attach(listWindow) && list.AddItem(&row) == 0);
  list.SetChecked(0, true);
  TreeControl tree;
  const HWND treeWindow = child(L"", 200);
  CHECK(tree.Attach(treeWindow) && tree.SetNodes({{0, L"Root"}, {1, L"Leaf"}}));
  Changes changes;
  std::atomic<int> stage{0};
  HRESULT listening = E_FAIL;
  // The client needs a thread of its own while this one answers it.
  std::thread client([&] {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
      Microsoft::WRL::ComPtr<IUIAutomation> automation;
      Microsoft::WRL::ComPtr<IUIAutomationElement> element;
      CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&automation));
      PROPERTYID ids[] = {UIA_NamePropertyId,
                          UIA_IsEnabledPropertyId,
                          UIA_ToggleToggleStatePropertyId,
                          UIA_ExpandCollapseExpandCollapseStatePropertyId};
      for (HWND window : {richWindow, boxWindow, listWindow, buttonWindow, treeWindow}) {
        element.Reset();
        if (automation && SUCCEEDED(automation->ElementFromHandle(window, &element)))
          listening = automation->AddPropertyChangedEventHandlerNativeArray(
              element.Get(), TreeScope_Subtree, nullptr, &changes, ids, int(std::size(ids)));
      }
      stage = 1;
      while (stage < 2)
        Sleep(1);
      if (automation)
        automation->RemoveAllEventHandlers();
    }
    CoUninitialize();
    stage = 3;
  });
  auto wait = [&](int next) {
    while (stage < next)
      Changes::Pump(5);
  };
  wait(1);
  rich.SetText(L"new sentence");
  const auto renamed = changes.Take();
  button.SetText(L"Build");
  const auto captioned = changes.Take();
  SetWindowTextW(buttonWindow, L"Run");
  const auto recaptioned = changes.Take();
  box.SetEnabled(false);
  const auto disabled = changes.Take();
  box.SetEnabled(true);
  const auto enabled = changes.Take();
  box.SetChecked(true);
  const auto checked = changes.Take();
  list.SetChecked(0, false);
  const auto rowChecked = changes.Take();
  tree.SetExpanded(0, true);
  const auto branch = changes.Take();
  // Rows in subitem mode have no Toggle pattern. The check box shows when all events have arrived.
  list.SetSubitemClickMode(true);
  list.SetChecked(0, true);
  box.SetEnabled(false);
  const auto subitemRow = changes.Take();
  stage = 2;
  wait(3);
  client.join();
  auto only = [](const auto& events, PROPERTYID id, const wchar_t* expected) {
    for (auto& [property, text] : events)
      if (property != id || text != expected)
        std::fwprintf(stderr, L"property %d is %ls\n", property, text.c_str());
    return !events.empty() && std::all_of(events.begin(), events.end(), [&](auto& e) {
      return e.first == id && e.second == expected;
    });
  };
  bool ok = true;
  auto expect = [&](bool passed, const char* what) {
    if (!passed)
      std::fprintf(stderr, "FAILED: %s\n", what);
    ok = ok && passed;
  };
  CHECK(SUCCEEDED(listening));
  expect(only(renamed, UIA_NamePropertyId, L"new sentence"), "replaced text is announced");
  expect(only(captioned, UIA_NamePropertyId, L"Build"), "a new caption is announced");
  expect(only(recaptioned, UIA_NamePropertyId, L"Run"), "a caption set through Windows is announced");
  expect(only(disabled, UIA_IsEnabledPropertyId, L"0"), "disabling a check box is announced");
  expect(only(enabled, UIA_IsEnabledPropertyId, L"1"), "enabling a check box is announced");
  expect(only(checked, UIA_ToggleToggleStatePropertyId, L"1"), "checking is announced");
  expect(only(rowChecked, UIA_ToggleToggleStatePropertyId, L"0"), "unchecking a row is announced");
  expect(only(branch, UIA_ExpandCollapseExpandCollapseStatePropertyId, L"1"), "expanding a branch is announced");
  expect(only(subitemRow, UIA_IsEnabledPropertyId, L"0"), "a row in subitem mode is not announced as enabled");
  return ok;
}
}  // namespace
int main() {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  if (FAILED(OleInitialize(nullptr)))
    return 2;
  INITCOMMONCONTROLSEX common{sizeof(common), ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&common);
  ULONG_PTR token{};
  Gdiplus::GdiplusStartupInput input;
  if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
    return 3;
  WNDCLASSW wc{};
  wc.lpfnWndProc = Proc;
  wc.lpszClassName = L"GdiAccessTest";
  wc.hInstance = GetModuleHandle(nullptr);
  RegisterClassW(&wc);
  HWND h = CreateWindowW(wc.lpszClassName,
                         L"Control tests",
                         WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                         0,
                         0,
                         400,
                         500,
                         nullptr,
                         nullptr,
                         wc.hInstance,
                         nullptr);
  bool ok = h && VerifyTree(h) && VerifyTreeEvents(h) && Verify(h);
  ok = h && VerifyReplacedRows(h) && ok;
  ok = h && VerifyActivationIdentity(h) && ok;
  ok = VerifyAddItemAllocationFailure() && ok;
  ok = h && VerifyRange(h) && ok;
  ok = h && VerifyEvents(h) && ok;
  ok = h && VerifyEditValue(h) && ok;
  DestroyWindow(h);
  Gdiplus::GdiplusShutdown(token);
  OleUninitialize();
  return ok ? 0 : 1;
}
