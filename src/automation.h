#pragma once
#include "controls.h"
#include <ole2.h>  // Missing from windows.h when the host defines WIN32_LEAN_AND_MEAN.
#include <UIAutomation.h>
#include <atomic>
#include <new>
#include <cmath>
#include <memory>
#include <utility>
namespace gdi {
namespace {
VARIANT integer(LONG value) {
  VARIANT v{};
  v.vt = VT_I4;
  v.lVal = value;
  return v;
}
VARIANT boolean(bool value) {
  VARIANT v{};
  v.vt = VT_BOOL;
  v.boolVal = value ? VARIANT_TRUE : VARIANT_FALSE;
  return v;
}
}  // namespace
// Paint and accessibility use the same UI-thread model. A retained row must
// never silently target another item after the list is filtered or reordered.
class Automation final : public IRawElementProviderSimple,
                         public IRawElementProviderFragment,
                         public IRawElementProviderFragmentRoot,
                         public IInvokeProvider,
                         public IToggleProvider,
                         public IExpandCollapseProvider,
                         public IValueProvider,
                         public IRangeValueProvider {
  std::atomic<ULONG> refs{1};
  Automation* root;
  IAccessible* source;
  HWND hwnd;
  LONG id = 0;
  unsigned revision = 1;
  LONG role = 0;
  const RowView* list = nullptr;
  bool invokeRow = false;
  bool enabled = true;  // As last reported by the root.
  bool valid() const { return root->source && revision == root->revision; }
  bool toggle() const { return role == ROLE_SYSTEM_CHECKBUTTON || (role == ROLE_SYSTEM_LISTITEM && !invokeRow); }
  bool invoke() const { return role == ROLE_SYSTEM_PUSHBUTTON || role == ROLE_SYSTEM_LINK || invokeRow; }
  bool outline() const { return role == ROLE_SYSTEM_OUTLINEITEM; }
  LONG count() const {
    LONG n = 0;
    if (valid())
      source->get_accChildCount(&n);
    return n;
  }
  LONG state() const {
    VARIANT v{};
    if (valid())
      source->get_accState(integer(id), &v);
    return v.lVal;
  }
  void ReadRole() {
    VARIANT v{};
    source->get_accRole(integer(id), &v);
    role = v.lVal;
  }
  explicit Automation(Automation* owner, LONG child)
      : root(owner), source(owner->source), hwnd(owner->hwnd), id(child), revision(owner->revision) {
    root->AddRef();
    ReadRole();
    // Keep a fragment's interfaces stable. A mode change invalidates the old rows.
    invokeRow = outline() || (owner->list && owner->list->IsSubitemClickMode());
  }
  HRESULT fragment(LONG child, IRawElementProviderFragment** out) {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    if (!child) {
      root->AddRef();
      *out = root;
      return S_OK;
    }
    if (child < 1 || child > count())
      return S_OK;
    *out = new (std::nothrow) Automation(root, child);
    return *out ? S_OK : E_OUTOFMEMORY;
  }
  CONTROLTYPEID type() const {
    switch (role) {
      case ROLE_SYSTEM_TEXT:
        return UIA_EditControlTypeId;
      case ROLE_SYSTEM_OUTLINE:
        return UIA_TreeControlTypeId;
      case ROLE_SYSTEM_OUTLINEITEM:
        return UIA_TreeItemControlTypeId;
      case ROLE_SYSTEM_LIST:
        return UIA_ListControlTypeId;
      case ROLE_SYSTEM_LISTITEM:
        return UIA_ListItemControlTypeId;
      case ROLE_SYSTEM_CHECKBUTTON:
        return UIA_CheckBoxControlTypeId;
      case ROLE_SYSTEM_PUSHBUTTON:
        return UIA_ButtonControlTypeId;
      case ROLE_SYSTEM_LINK:
        return UIA_HyperlinkControlTypeId;
      case ROLE_SYSTEM_PROGRESSBAR:
        return UIA_ProgressBarControlTypeId;
      case ROLE_SYSTEM_GROUPING:
        return UIA_GroupControlTypeId;
      case ROLE_SYSTEM_GRAPHIC:
        return UIA_ImageControlTypeId;
      default:
        return UIA_TextControlTypeId;
    }
  }

 public:
  Automation(HWND window, IAccessible* provider, const RowView* rows)
      : root(this), source(provider), hwnd(window), list(rows), enabled(IsWindowEnabled(window) != FALSE) {
    source->AddRef();
    ReadRole();
  }
  ~Automation() {
    if (id)
      root->Release();
    else if (source)
      source->Release();
  }
  void Disconnect() {
    auto* old = source;
    source = nullptr;
    list = nullptr;
    old->Release();
    UiaReturnRawElementProvider(hwnd, 0, 0, nullptr);
    Release();
  }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (iid == IID_IUnknown || iid == __uuidof(IRawElementProviderSimple))
      *out = static_cast<IRawElementProviderSimple*>(this);
    else if (iid == __uuidof(IRawElementProviderFragment))
      *out = static_cast<IRawElementProviderFragment*>(this);
    else if (!id && iid == __uuidof(IRawElementProviderFragmentRoot))
      *out = static_cast<IRawElementProviderFragmentRoot*>(this);
    else if (role == ROLE_SYSTEM_TEXT && iid == __uuidof(IValueProvider))
      *out = static_cast<IValueProvider*>(this);
    else if (invoke() && iid == __uuidof(IInvokeProvider))
      *out = static_cast<IInvokeProvider*>(this);
    else if (outline() && iid == __uuidof(IExpandCollapseProvider))
      *out = static_cast<IExpandCollapseProvider*>(this);
    else if (toggle() && iid == __uuidof(IToggleProvider))
      *out = static_cast<IToggleProvider*>(this);
    else if (role == ROLE_SYSTEM_PROGRESSBAR && iid == __uuidof(IRangeValueProvider))
      *out = static_cast<IRangeValueProvider*>(this);
    else
      return E_NOINTERFACE;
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
  HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* out) override {
    if (!out)
      return E_POINTER;
    *out = ProviderOptions(ProviderOptions_ServerSideProvider | ProviderOptions_UseComThreading |
                           ProviderOptions_HasNativeIAccessible);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    return id ? S_OK : UiaHostProviderFromHwnd(hwnd, out);
  }
  HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern, IUnknown** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    if ((pattern == UIA_ValuePatternId && role == ROLE_SYSTEM_TEXT) || (pattern == UIA_InvokePatternId && invoke()) ||
        (pattern == UIA_TogglePatternId && toggle()) || (pattern == UIA_ExpandCollapsePatternId && outline()) ||
        (pattern == UIA_RangeValuePatternId && role == ROLE_SYSTEM_PROGRESSBAR && !(state() & STATE_SYSTEM_BUSY))) {
      *out = static_cast<IRawElementProviderSimple*>(this);
      AddRef();
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID prop, VARIANT* out) override {
    if (!out)
      return E_POINTER;
    VariantInit(out);
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    switch (prop) {
      case UIA_IsPasswordPropertyId:
        if (role == ROLE_SYSTEM_TEXT)
          *out = boolean(ProtectedEdit());
        break;
      case UIA_ValueValuePropertyId:
        if (role == ROLE_SYSTEM_TEXT && !ProtectedEdit()) {
          out->vt = VT_BSTR;
          return get_Value(&out->bstrVal);
        }
        break;
      case UIA_ControlTypePropertyId:
        *out = integer(type());
        break;
      case UIA_NamePropertyId: {
        BSTR name = nullptr;
        auto hr = source->get_accName(integer(id), &name);
        if (FAILED(hr))
          return hr;
        out->vt = VT_BSTR;
        out->bstrVal = name;
        break;
      }
      case UIA_IsKeyboardFocusablePropertyId:
        *out = boolean((state() & STATE_SYSTEM_FOCUSABLE) != 0);
        break;
      case UIA_HasKeyboardFocusPropertyId:
        *out = boolean((state() & STATE_SYSTEM_FOCUSED) != 0);
        break;
      case UIA_IsOffscreenPropertyId:
        *out = boolean((state() & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_OFFSCREEN)) != 0);
        break;
      case UIA_IsEnabledPropertyId:
        *out = boolean(!(state() & STATE_SYSTEM_UNAVAILABLE));
        break;
      case UIA_IsContentElementPropertyId:
      case UIA_IsControlElementPropertyId:
        *out = boolean(true);
        break;
      case UIA_ExpandCollapseExpandCollapseStatePropertyId:
        if (outline()) {
          ExpandCollapseState value{};
          get_ExpandCollapseState(&value);
          *out = integer(value);
        }
        break;
      case UIA_LevelPropertyId:
        if (outline()) {
          BSTR level = nullptr;
          const auto hr = source->get_accValue(integer(id), &level);
          if (FAILED(hr))
            return hr;
          *out = integer((level ? _wtol(level) : 0) + 1);
          SysFreeString(level);
        }
        break;
      case UIA_ToggleToggleStatePropertyId:
        if (toggle())
          *out = integer((state() & STATE_SYSTEM_CHECKED) ? 1 : 0);
        break;
      case UIA_RangeValueValuePropertyId:
        if (role == ROLE_SYSTEM_PROGRESSBAR && !(state() & STATE_SYSTEM_BUSY)) {
          out->vt = VT_R8;
          return get_Value(&out->dblVal);
        }
        break;
      case UIA_ItemStatusPropertyId:
        if (role == ROLE_SYSTEM_PROGRESSBAR) {
          out->vt = VT_BSTR;
          return source->get_accValue(integer(0), &out->bstrVal);
        }
        break;
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection dir, IRawElementProviderFragment** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    if (const auto* tree = dynamic_cast<const TreeControl*>(root->list)) {
      const auto node = id ? tree->NodeAt(id - 1) : NOT_AN_INDEX;
      const auto parent = tree->ParentNode(node);
      if (id && dir == NavigateDirection_Parent)
        return fragment(parent == NOT_AN_INDEX ? 0 : LONG(tree->VisibleIndex(parent) + 1), out);
      if (dir == NavigateDirection_FirstChild || dir == NavigateDirection_LastChild) {
        if (!count() || (id && !tree->IsExpanded(node)))
          return S_OK;
        LONG child = id + 1;
        if (dir == NavigateDirection_LastChild)
          for (LONG i = child + 1; i <= count(); ++i) {
            auto ancestor = tree->ParentNode(tree->NodeAt(i - 1));
            if (ancestor == node)
              child = i;
            else if (id && ancestor < node)
              break;
          }
        return fragment(child, out);
      }
      if (id && (dir == NavigateDirection_NextSibling || dir == NavigateDirection_PreviousSibling)) {
        const LONG step = dir == NavigateDirection_NextSibling ? 1 : -1;
        for (LONG i = id + step; i > 0 && i <= count(); i += step) {
          const auto sibling = tree->NodeAt(i - 1);
          const auto ancestor = tree->ParentNode(sibling);
          if (ancestor == parent)
            return fragment(i, out);
          if (parent != NOT_AN_INDEX && (sibling <= parent || ancestor == NOT_AN_INDEX || ancestor < parent))
            break;
        }
      }
      return S_OK;
    }
    if (id && dir == NavigateDirection_Parent)
      return fragment(0, out);
    if (id && dir == NavigateDirection_NextSibling)
      return fragment(id + 1, out);
    if (id > 1 && dir == NavigateDirection_PreviousSibling)
      return fragment(id - 1, out);
    if (!id && count() && (dir == NavigateDirection_FirstChild || dir == NavigateDirection_LastChild))
      return fragment(dir == NavigateDirection_FirstChild ? 1 : count(), out);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    if (id) {
      auto a = SafeArrayCreateVector(VT_I4, 0, 3);
      if (!a)
        return E_OUTOFMEMORY;
      LONG values[] = {UiaAppendRuntimeId, LONG(revision), id};
      for (LONG i = 0; i < 3; ++i)
        SafeArrayPutElement(a, &i, &values[i]);
      *out = a;
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* out) override {
    if (!out)
      return E_POINTER;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    LONG x, y, w, h;
    auto hr = source->accLocation(&x, &y, &w, &h, integer(id));
    if (FAILED(hr))
      return hr;
    *out = {double(x), double(y), double(w), double(h)};
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetFocus() override {
    return valid() ? source->accSelect(SELFLAG_TAKEFOCUS, integer(id)) : UIA_E_ELEMENTNOTAVAILABLE;
  }
  HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** out) override {
    if (!out)
      return E_POINTER;
    root->AddRef();
    *out = root;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y, IRawElementProviderFragment** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    VARIANT hit{};
    if (source->accHitTest(LONG(x), LONG(y), &hit) != S_OK)
      return S_OK;
    return fragment(hit.lVal, out);
  }
  HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    VARIANT focus{};
    if (source->get_accFocus(&focus) != S_OK)
      return S_OK;
    return fragment(focus.lVal, out);
  }
  HRESULT STDMETHODCALLTYPE Invoke() override {
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    if (state() & STATE_SYSTEM_UNAVAILABLE)
      return UIA_E_ELEMENTNOTENABLED;
    return source->accDoDefaultAction(integer(id));
  }
  HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* out) override {
    if (!out)
      return E_POINTER;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    const auto flags = state();
    *out = flags & STATE_SYSTEM_EXPANDED    ? ExpandCollapseState_Expanded
           : flags & STATE_SYSTEM_COLLAPSED ? ExpandCollapseState_Collapsed
                                            : ExpandCollapseState_LeafNode;
    return S_OK;
  }
  HRESULT ChangeExpansion(ExpandCollapseState desired) {
    ExpandCollapseState current{};
    auto hr = get_ExpandCollapseState(&current);
    if (FAILED(hr))
      return hr;
    if (current == ExpandCollapseState_LeafNode)
      return UIA_E_INVALIDOPERATION;
    return current == desired ? S_OK : Invoke();
  }
  HRESULT STDMETHODCALLTYPE Expand() override { return ChangeExpansion(ExpandCollapseState_Expanded); }
  HRESULT STDMETHODCALLTYPE Collapse() override { return ChangeExpansion(ExpandCollapseState_Collapsed); }
  HRESULT STDMETHODCALLTYPE Toggle() override { return Invoke(); }
  HRESULT STDMETHODCALLTYPE get_ToggleState(ToggleState* out) override {
    if (!out)
      return E_POINTER;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    *out = state() & STATE_SYSTEM_CHECKED ? ToggleState_On : ToggleState_Off;
    return S_OK;
  }
  bool ProtectedEdit() const {
    return (GetWindowLongW(hwnd, GWL_STYLE) & ES_PASSWORD) != 0 || SendMessageW(hwnd, EM_GETPASSWORDCHAR, 0, 0) != 0;
  }
  HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR value) override {
    if (!value)
      return E_INVALIDARG;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    if (!IsWindowEnabled(hwnd))
      return UIA_E_ELEMENTNOTENABLED;
    if (GetWindowLongW(hwnd, GWL_STYLE) & ES_READONLY)
      return UIA_E_INVALIDOPERATION;
    return SetWindowTextW(hwnd, value) ? S_OK : E_FAIL;
  }
  HRESULT STDMETHODCALLTYPE get_Value(BSTR* out) override {
    if (!out)
      return E_POINTER;
    *out = nullptr;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    if (ProtectedEdit())
      return E_ACCESSDENIED;
    // The reported length is an upper bound. Hand out only what was copied.
    const int length = GetWindowTextLengthW(hwnd);
    const std::unique_ptr<wchar_t[]> text(new (std::nothrow) wchar_t[size_t(length) + 1]);
    if (!text)
      return E_OUTOFMEMORY;
    *out = SysAllocStringLen(text.get(), UINT(GetWindowTextW(hwnd, text.get(), length + 1)));
    return *out ? S_OK : E_OUTOFMEMORY;
  }
  HRESULT STDMETHODCALLTYPE SetValue(double) override { return UIA_E_NOTSUPPORTED; }
  HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* out) override {
    if (!out)
      return E_POINTER;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    *out = role != ROLE_SYSTEM_TEXT || (GetWindowLongW(hwnd, GWL_STYLE) & ES_READONLY) != 0;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_Value(double* out) override {
    if (!out)
      return E_POINTER;
    if (!valid())
      return UIA_E_ELEMENTNOTAVAILABLE;
    // A client may keep this pattern while the operation loses its known length.
    if (state() & STATE_SYSTEM_BUSY)
      return UIA_E_NOTSUPPORTED;
    BSTR s = nullptr;
    auto hr = source->get_accValue(integer(0), &s);
    if (FAILED(hr))
      return hr;
    *out = s ? wcstod(s, nullptr) : 0;
    SysFreeString(s);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_Minimum(double* out) override {
    if (!out)
      return E_POINTER;
    *out = 0;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_Maximum(double* out) override {
    if (!out)
      return E_POINTER;
    *out = 100;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_SmallChange(double* out) override {
    if (!out)
      return E_POINTER;
    *out = NAN;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_LargeChange(double* out) override { return get_SmallChange(out); }
  void Event(DWORD event, LONG child) {
    if (event == EVENT_OBJECT_REORDER)
      ++revision;
    // Checking and enabling share one MSAA event.
    bool enabledChanged = false;
    if (event == EVENT_OBJECT_STATECHANGE && !id && !child) {
      const bool now = IsWindowEnabled(hwnd) != FALSE;
      enabledChanged = std::exchange(enabled, now) != now;
    }
    // Tree selection follows the focus, which UI Automation hears about separately.
    if (event == EVENT_OBJECT_SELECTION || !UiaClientsAreListening() || !valid())
      return;
    if (child && child <= count()) {
      auto p = new (std::nothrow) Automation(this, child);
      if (p) {
        p->Event(event, 0);
        p->Release();
      }
      return;
    }
    if (event == EVENT_OBJECT_FOCUS)
      UiaRaiseAutomationEvent(this, UIA_AutomationFocusChangedEventId);
    else if (event == EVENT_OBJECT_REORDER)
      UiaRaiseStructureChangedEvent(this, StructureChangeType_ChildrenInvalidated, nullptr, 0);
    else {
      // Rows in subitem mode expose no check state, and a row is never disabled on its own.
      if (event == EVENT_OBJECT_STATECHANGE && id && !toggle() && !outline())
        return;
      PROPERTYID prop = event == EVENT_OBJECT_VALUECHANGE
                            ? (role == ROLE_SYSTEM_TEXT ? UIA_ValueValuePropertyId
                                                        : (state() & STATE_SYSTEM_BUSY ? UIA_ItemStatusPropertyId
                                                                                       : UIA_RangeValueValuePropertyId))
                        : event == EVENT_OBJECT_NAMECHANGE ? UIA_NamePropertyId
                        : outline()                        ? UIA_ExpandCollapseExpandCollapseStatePropertyId
                        : toggle() && !enabledChanged      ? UIA_ToggleToggleStatePropertyId
                                                           : UIA_IsEnabledPropertyId;
      VARIANT before{}, now{};
      if (SUCCEEDED(GetPropertyValue(prop, &now)))
        UiaRaiseAutomationPropertyChangedEvent(this, prop, before, now);
      VariantClear(&now);
    }
  }
};
}  // namespace gdi
