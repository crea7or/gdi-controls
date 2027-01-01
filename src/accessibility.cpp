#include "controls.h"
#include <initguid.h>
#include <oleacc.h>
#include "automation.h"
#include <oleauto.h>
#include <atomic>
#include <new>
#include <string_view>
namespace gdi {
namespace {
HRESULT stringResult(BSTR* out, std::wstring_view text) {
  if (!out)
    return E_POINTER;
  *out = nullptr;
  if (text.empty())
    return S_FALSE;
  *out = SysAllocStringLen(text.data(), UINT(text.size()));
  return *out ? S_OK : E_OUTOFMEMORY;
}
HRESULT number(VARIANT* out, LONG n) {
  if (!out)
    return E_POINTER;
  VariantInit(out);
  out->vt = VT_I4;
  out->lVal = n;
  return S_OK;
}
}  // namespace
// One STA object per HWND attachment. Clients may retain it beyond WM_NCDESTROY.
class Accessible final : public IAccessible {
  std::atomic<ULONG> refs{1};
  Control* c;
  HWND hwnd;
  RowView* list;
  TreeControl* tree;
  RichLink* rich;
  CheckBox* box;
  Progress* progress;
  LONG count() const { return list ? LONG(list->GetItemCount()) : rich ? LONG(rich->ActionCount()) : 0; }
  LONG role(LONG id) const {
    if (tree)
      return id ? ROLE_SYSTEM_OUTLINEITEM : ROLE_SYSTEM_OUTLINE;
    if (id)
      return list ? ROLE_SYSTEM_LISTITEM : ROLE_SYSTEM_LINK;
    if (dynamic_cast<Edit*>(c))
      return ROLE_SYSTEM_TEXT;
    if (box)
      return ROLE_SYSTEM_CHECKBUTTON;
    if (list)
      return ROLE_SYSTEM_LIST;
    if (progress)
      return ROLE_SYSTEM_PROGRESSBAR;
    if (dynamic_cast<Button*>(c))
      return ROLE_SYSTEM_PUSHBUTTON;
    if (dynamic_cast<Link*>(c))
      return ROLE_SYSTEM_LINK;
    if (dynamic_cast<Image*>(c))
      return ROLE_SYSTEM_GRAPHIC;
    if (dynamic_cast<Frame*>(c))
      return ROLE_SYSTEM_GROUPING;
    return ROLE_SYSTEM_STATICTEXT;
  }
  RECT bounds(LONG id) const {
    RECT r{};
    GetClientRect(hwnd, &r);
    if (id) {
      RECT child = list ? list->ItemBounds(id - 1) : rich->ActionBounds(id);
      if (!IntersectRect(&r, &r, &child))
        return {};
    }
    MapWindowPoints(hwnd, nullptr, reinterpret_cast<POINT*>(&r), 2);
    return r;
  }
  HRESULT validate(VARIANT v) const {
    if (!c)
      return CO_E_OBJNOTCONNECTED;
    return v.vt == VT_I4 && v.lVal >= 0 && v.lVal <= count() ? S_OK : E_INVALIDARG;
  }
  bool actionable(LONG id) const { return id || box || (rich ? count() > 0 : dynamic_cast<Link*>(c) != nullptr); }

 public:
  explicit Accessible(Control* control)
      : c(control),
        hwnd(c->GetWindow()),
        list(dynamic_cast<RowView*>(c)),
        tree(dynamic_cast<TreeControl*>(c)),
        rich(dynamic_cast<RichLink*>(c)),
        box(dynamic_cast<CheckBox*>(c)),
        progress(dynamic_cast<Progress*>(c)) {}
  void Disconnect() {
    c = nullptr;
    Release();
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (id != IID_IUnknown && id != IID_IDispatch && id != IID_IAccessible)
      return E_NOINTERFACE;
    *out = static_cast<IAccessible*>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
  ULONG STDMETHODCALLTYPE Release() override {
    auto n = --refs;
    if (!n)
      delete this;
    return n;
  }
  HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* n) override {
    if (!n)
      return E_POINTER;
    *n = 1;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT i, LCID, ITypeInfo** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (i)
      return DISP_E_BADINDEX;
    ITypeLib* lib = nullptr;
    auto hr = LoadRegTypeLib(LIBID_Accessibility, 1, 1, LOCALE_SYSTEM_DEFAULT, &lib);
    if (FAILED(hr))
      return hr;
    hr = lib->GetTypeInfoOfGuid(IID_IAccessible, out);
    lib->Release();
    return hr;
  }
  HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID, LPOLESTR* names, UINT n, LCID locale, DISPID* ids) override {
    ITypeInfo* type = nullptr;
    auto hr = GetTypeInfo(0, locale, &type);
    if (FAILED(hr))
      return hr;
    hr = DispGetIDsOfNames(type, names, n, ids);
    type->Release();
    return hr;
  }
  HRESULT STDMETHODCALLTYPE Invoke(
      DISPID id, REFIID, LCID l, WORD flags, DISPPARAMS* args, VARIANT* result, EXCEPINFO* ex, UINT* error) override {
    ITypeInfo* type = nullptr;
    auto hr = GetTypeInfo(0, l, &type);
    if (FAILED(hr))
      return hr;
    hr = DispInvoke(this, type, id, flags, args, result, ex, error);
    type->Release();
    return hr;
  }
  HRESULT STDMETHODCALLTYPE get_accParent(IDispatch** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!c)
      return CO_E_OBJNOTCONNECTED;
    return AccessibleObjectFromWindow(hwnd, OBJID_WINDOW, IID_IDispatch, reinterpret_cast<void**>(out));
  }
  HRESULT STDMETHODCALLTYPE get_accChildCount(long* n) override {
    if (!n)
      return E_POINTER;
    *n = 0;
    if (!c)
      return CO_E_OBJNOTCONNECTED;
    *n = count();
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_accChild(VARIANT v, IDispatch** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    auto hr = validate(v);
    return FAILED(hr) ? hr : S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accName(VARIANT v, BSTR* out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    auto hr = validate(v);
    if (FAILED(hr))
      return hr;
    try {
      if (v.lVal) {
        if (list) {
          auto name = list->GetItemByIndex(v.lVal - 1)->AccessibleName();
          return stringResult(out, name.empty() ? L"Item " + std::to_wstring(v.lVal) : name);
        }
        return stringResult(out, rich->Pieces()[rich->ActionPiece(v.lVal)].text);
      }
      if (!c->GetAccessibleName().empty())
        return stringResult(out, c->GetAccessibleName());
      if (auto edit = dynamic_cast<Edit*>(c))
        return stringResult(out, edit->GetHintText());
      if (rich) {
        std::wstring name;
        for (auto& part : rich->Pieces())
          name += part.text;
        return stringResult(out, name);
      }
      if (auto layers = dynamic_cast<LayeredLabel*>(c))
        return stringResult(out, layers->LayerText());
      return stringResult(out, c->GetText());
    } catch (...) {
      return E_OUTOFMEMORY;
    }
  }
  HRESULT STDMETHODCALLTYPE get_accValue(VARIANT v, BSTR* out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    auto hr = validate(v);
    if (FAILED(hr))
      return hr;
    if (tree && v.lVal) {
      // MSAA children are flat. The value of an outline item is its level, and roots have level zero.
      int level = 0;
      for (auto node = tree->ParentNode(tree->NodeAt(v.lVal - 1)); node != NOT_AN_INDEX; node = tree->ParentNode(node))
        ++level;
      wchar_t digits[16]{};
      swprintf_s(digits, L"%d", level);
      *out = SysAllocString(digits);
      return *out ? S_OK : E_OUTOFMEMORY;
    }
    if (!progress)
      return S_FALSE;
    DWORD total, current;
    progress->GetValue(total, current);
    wchar_t text[32]{};
    if (total)
      swprintf_s(text, L"%llu%%", 100ULL * current / total);
    *out = SysAllocString(total ? text : L"In progress");
    return *out ? S_OK : E_OUTOFMEMORY;
  }
  HRESULT STDMETHODCALLTYPE get_accRole(VARIANT v, VARIANT* out) override {
    auto hr = validate(v);
    return FAILED(hr) ? hr : number(out, role(v.lVal));
  }
  HRESULT STDMETHODCALLTYPE get_accState(VARIANT v, VARIANT* out) override {
    auto hr = validate(v);
    if (FAILED(hr))
      return hr;
    LONG id = v.lVal;
    long state = 0;
    if (!IsWindowEnabled(hwnd))
      state |= STATE_SYSTEM_UNAVAILABLE;
    if (!IsWindowVisible(hwnd))
      state |= STATE_SYSTEM_INVISIBLE;
    if (id) {
      auto r = bounds(id);
      if (IsRectEmpty(&r))
        state |= STATE_SYSTEM_OFFSCREEN;
    }
    if ((GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_TABSTOP) || id)
      state |= STATE_SYSTEM_FOCUSABLE;
    if (GetFocus() == hwnd && id == c->FocusChild())
      state |= STATE_SYSTEM_FOCUSED;
    if (!id && box && box->IsChecked())
      state |= STATE_SYSTEM_CHECKED;
    if (tree && id) {
      const auto node = tree->NodeAt(id - 1);
      if (tree->HasChildren(node))
        state |= tree->IsExpanded(node) ? STATE_SYSTEM_EXPANDED : STATE_SYSTEM_COLLAPSED;
      state |= STATE_SYSTEM_SELECTABLE;
      if (tree->FocusChild() == id)
        state |= STATE_SYSTEM_SELECTED;
    } else if (list && id && list->IsChecked(id - 1))
      state |= STATE_SYSTEM_CHECKED;
    if (role(id) == ROLE_SYSTEM_LINK)
      state |= STATE_SYSTEM_LINKED;
    if (progress) {
      DWORD t, x;
      progress->GetValue(t, x);
      state |= STATE_SYSTEM_READONLY;
      if (!t)
        state |= STATE_SYSTEM_BUSY;
    }
    if (!id && c->currentState == Control::CLICK)
      state |= STATE_SYSTEM_PRESSED;
    return number(out, state);
  }
  HRESULT STDMETHODCALLTYPE get_accFocus(VARIANT* out) override {
    if (!out)
      return E_POINTER;
    VariantInit(out);
    if (!c)
      return CO_E_OBJNOTCONNECTED;
    return GetFocus() == hwnd ? number(out, c->FocusChild()) : S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accSelection(VARIANT* out) override {
    // A check list has independent check states, not a selection set.
    if (!out)
      return E_POINTER;
    VariantInit(out);
    if (c && tree && tree->FocusChild())
      return number(out, tree->FocusChild());
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accDefaultAction(VARIANT v, BSTR* out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    auto hr = validate(v);
    if (FAILED(hr) || !actionable(v.lVal))
      return FAILED(hr) ? hr : S_FALSE;
    if (tree) {
      const auto node = tree->NodeAt(v.lVal - 1);
      return stringResult(out,
                          !tree->HasChildren(node) ? L"Activate"
                          : tree->IsExpanded(node) ? L"Collapse"
                                                   : L"Expand");
    }
    if (list && list->IsSubitemClickMode())
      return stringResult(out, L"Activate");
    if (list || (!v.lVal && box))
      return stringResult(out, (list ? list->IsChecked(v.lVal - 1) : box->IsChecked()) ? L"Uncheck" : L"Check");
    return stringResult(out, role(v.lVal) == ROLE_SYSTEM_LINK ? L"Open" : L"Press");
  }
  HRESULT STDMETHODCALLTYPE accSelect(long flags, VARIANT v) override {
    auto hr = validate(v);
    if (FAILED(hr))
      return hr;
    const bool select =
        tree && v.lVal && (flags == SELFLAG_TAKESELECTION || flags == (SELFLAG_TAKESELECTION | SELFLAG_TAKEFOCUS));
    if ((!select && flags != SELFLAG_TAKEFOCUS) || !IsWindowEnabled(hwnd))
      return E_INVALIDARG;
    if (v.lVal && list && !list->FocusItem(v.lVal - 1))
      return E_FAIL;
    if (select && !(flags & SELFLAG_TAKEFOCUS))
      return S_OK;
    if (rich)
      rich->FocusAction(v.lVal);
    SetFocus(hwnd);
    return GetFocus() == hwnd ? S_OK : S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE accDoDefaultAction(VARIANT v) override {
    auto hr = validate(v);
    if (FAILED(hr))
      return hr;
    if (!IsWindowEnabled(hwnd) || !actionable(v.lVal))
      return S_FALSE;
    if (list) {
      size_t i = v.lVal - 1;
      list->FocusItem(i);
      return list->InvokeItem(i) ? S_OK : E_FAIL;
    } else if (box && !v.lVal)
      box->CheckboxClick();
    else if (rich)
      return rich->InvokeAction(v.lVal ? v.lVal : rich->FocusChild()) ? S_OK : E_FAIL;
    else
      static_cast<Link*>(c)->Activate();
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE accLocation(long* x, long* y, long* width, long* height, VARIANT v) override {
    if (!x || !y || !width || !height)
      return E_POINTER;
    auto hr = validate(v);
    if (FAILED(hr))
      return hr;
    auto r = bounds(v.lVal);
    *x = r.left;
    *y = r.top;
    *width = r.right - r.left;
    *height = r.bottom - r.top;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE accHitTest(long x, long y, VARIANT* out) override {
    if (!out)
      return E_POINTER;
    VariantInit(out);
    if (!c)
      return CO_E_OBJNOTCONNECTED;
    auto r = bounds(0);
    if (!PtInRect(&r, {x, y}))
      return S_FALSE;
    if (list) {
      auto i = list->GetItemUnderCursor({x - r.left, y - r.top, 0, 0});
      if (i != NOT_AN_INDEX)
        return number(out, LONG(i + 1));
    } else
      for (LONG i = 1; i <= count(); ++i) {
        r = bounds(i);
        if (PtInRect(&r, {x, y}))
          return number(out, i);
      }
    return number(out, 0);
  }
  HRESULT STDMETHODCALLTYPE accNavigate(long dir, VARIANT v, VARIANT* out) override {
    if (!out)
      return E_POINTER;
    VariantInit(out);
    auto hr = validate(v);
    if (FAILED(hr))
      return hr;
    LONG n = 0;
    if (!v.lVal) {
      if (dir == NAVDIR_FIRSTCHILD)
        n = 1;
      else if (dir == NAVDIR_LASTCHILD)
        n = count();
    } else if (dir == NAVDIR_NEXT || dir == NAVDIR_DOWN || dir == NAVDIR_RIGHT)
      n = v.lVal + 1;
    else if (dir == NAVDIR_PREVIOUS || dir == NAVDIR_UP || dir == NAVDIR_LEFT)
      n = v.lVal - 1;
    return n > 0 && n <= count() ? number(out, n) : S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accDescription(VARIANT, BSTR* b) override {
    if (!b)
      return E_POINTER;
    *b = nullptr;
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accHelp(VARIANT v, BSTR* b) override { return get_accDescription(v, b); }
  HRESULT STDMETHODCALLTYPE get_accKeyboardShortcut(VARIANT v, BSTR* b) override { return get_accDescription(v, b); }
  HRESULT STDMETHODCALLTYPE get_accHelpTopic(BSTR* b, VARIANT v, long* id) override {
    if (!id)
      return E_POINTER;
    *id = 0;
    return get_accDescription(v, b);
  }
  HRESULT STDMETHODCALLTYPE put_accName(VARIANT, BSTR) override { return E_NOTIMPL; }
  HRESULT STDMETHODCALLTYPE put_accValue(VARIANT, BSTR) override { return E_NOTIMPL; }
};
LRESULT Control::AccessibleObject(WPARAM w, LPARAM l) {
  if (!provider_)
    provider_ = new (std::nothrow) Accessible(this);
  if (provider_ && static_cast<LONG>(l) == UiaRootObjectId) {
    if (!automation_)
      automation_ = new (std::nothrow) Automation(windowHandle, provider_, dynamic_cast<RowView*>(this));
    return automation_ ? UiaReturnRawElementProvider(windowHandle, w, l, automation_) : 0;
  }
  return provider_ ? LresultFromObject(IID_IAccessible, w, provider_)
                   : DefWindowProcW(windowHandle, WM_GETOBJECT, w, l);
}
void Control::DisconnectAccessibility() {
  if (!accessibleName_.empty())
    AnnotateEdit(true);
  if (automation_) {
    auto old = automation_;
    automation_ = nullptr;
    old->Disconnect();
  }
  if (provider_) {
    provider_->Disconnect();
    provider_ = nullptr;
  }
}
void Control::AccessibilityEvent(DWORD event, LONG child) const {
  if (windowHandle)
    NotifyWinEvent(event, windowHandle, OBJID_CLIENT, child);
  if (automation_)
    automation_->Event(event, child);
}
void Control::SetAccessibleName(std::wstring name) {
  accessibleName_ = std::move(name);
  if (windowHandle) {
    AnnotateEdit(accessibleName_.empty());
    AccessibilityEvent(EVENT_OBJECT_NAMECHANGE);
  }
}
// Keep native EDIT text, selection, password and caret support.
void Control::AnnotateEdit(bool clear) {
  if (!dynamic_cast<Edit*>(this))
    return;
  IAccPropServices* props = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&props)))) {
    if (clear)
      props->ClearHwndProps(windowHandle, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, &PROPID_ACC_NAME, 1);
    else
      props->SetHwndPropStr(
          windowHandle, static_cast<DWORD>(OBJID_CLIENT), CHILDID_SELF, PROPID_ACC_NAME, accessibleName_.c_str());
    props->Release();
  }
}
}  // namespace gdi
