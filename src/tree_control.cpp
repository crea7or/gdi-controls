#include "tree_control.h"
#include "text_item.h"
#include <algorithm>

namespace gdi {

struct TreeControl::Row final : TextItem {
  TreeControl& tree;
  size_t id, depth, parent;
  HICON icon, openIcon;
  bool branch = false, expanded;

  Row(TreeControl& owner, size_t index, size_t ancestor, TreeNode&& n)
      : TextItem(std::move(n.title), std::move(n.detail)),
        tree(owner),
        id(index),
        depth(n.depth),
        parent(ancestor),
        icon(n.icon),
        openIcon(n.expandedIcon),
        expanded(n.expanded) {}

  void Draw(ITEM_DRAW_STRUCT* d) override {
    BeforeDraw(d);
    RECT r = d->paintCoords;
    const auto dc = d->deviceContext;
    const int save = SaveDC(dc);
    if (!save)
      return;
    IntersectClipRect(dc, r.left, r.top, r.right, r.bottom);
    const int mid = (r.top + r.bottom) / 2;
    const int step = tree.Px(20);
    // Keep the disclosure and label reachable even in a deeply nested, narrow tree.
    const int indent = (std::max)(0L, r.right - r.left - tree.Px(130));
    r.left += tree.Px(6) + int((std::min)(depth * size_t(step), size_t(indent)));
    if (branch) {
      const int x = r.left + step / 2, a = tree.Px(4), b = tree.Px(2);
      const auto color = d->paintData.colors[IsChecked() ? SELECTED_FOREGROUND : NORMAL_FOREGROUND];
      HPEN pen = CreatePen(PS_SOLID, tree.Px(2), color);
      if (pen) {
        auto old = SelectObject(dc, pen);
        POINT down[] = {{x - a, mid - b}, {x, mid + b}, {x + a, mid - b}};
        POINT right[] = {{x - b, mid - a}, {x + b, mid}, {x - b, mid + a}};
        Polyline(dc, expanded ? down : right, 3);
        SelectObject(dc, old);
        DeleteObject(pen);
      }
    }
    r.left += step + tree.Px(4);
    const auto image = expanded && branch && openIcon ? openIcon : icon;
    if (image) {
      const int side = (std::min)(tree.Px(36), int(r.bottom - r.top));
      if (side > 0)
        DrawIconEx(dc, r.left, mid - side / 2, image, side, side, 0, nullptr, DI_NORMAL);
      r.left += side;
    }
    if (r.left < r.right)
      DrawTextLines(d, r, true);
    RestoreDC(dc, save);
  }
};

TreeControl::TreeControl() {
  auto style = GetStyle();
  style.rowHeight = 54;
  SetStyle(style);
}
TreeControl::~TreeControl() = default;

bool TreeControl::SetNodes(std::vector<TreeNode> nodes) {
  decltype(rows_) rows;
  decltype(displayedIndices) indices;
  decltype(registrations_) registrations;
  ITEMS_ARRAY visible;
  std::vector<size_t> path;
  rows.reserve(nodes.size());
  visible.reserve(nodes.size());
  indices.reserve(nodes.size());
  registrations.reserve(nodes.size());
  for (auto& n : nodes) {
    if (n.depth > path.size())
      return false;
    path.resize(n.depth);
    const size_t parent = path.empty() ? NOT_AN_INDEX : path.back();
    if (parent != NOT_AN_INDEX)
      rows[parent]->branch = true;
    path.push_back(rows.size());
    rows.push_back(std::make_unique<Row>(*this, rows.size(), parent, std::move(n)));
    registrations.emplace(rows.back().get(), ++lastRegistration_);
    indices.emplace(rows.back().get(), NOT_AN_INDEX);
  }
  ResetViewport();
  rows_.swap(rows);
  allItems.swap(visible);
  displayedIndices.swap(indices);
  registrations_.swap(registrations);
  Rebuild(0, {});
  return true;
}

size_t TreeControl::NodeAt(size_t index) const {
  auto* row = dynamic_cast<const Row*>(GetItemByIndex(index));
  return row ? row->id : NOT_AN_INDEX;
}
size_t TreeControl::VisibleIndex(size_t node) const {
  return node < rows_.size() ? GetItemIndexByPtr(rows_[node].get()) : NOT_AN_INDEX;
}
size_t TreeControl::ParentNode(size_t node) const {
  return node < rows_.size() ? rows_[node]->parent : NOT_AN_INDEX;
}
bool TreeControl::HasChildren(size_t node) const {
  return node < rows_.size() && rows_[node]->branch;
}
bool TreeControl::IsExpanded(size_t node) const {
  return HasChildren(node) && rows_[node]->expanded;
}

void TreeControl::Rebuild(size_t focus, Place place) {
  // Reset hover against the old indices. Reuse storage allocated by SetNodes on every toggle.
  ResetHoverState(NOT_AN_INDEX);
  allItems.clear();
  for (auto& row : rows_) {
    const size_t parent = row->parent;
    const bool visible = parent == NOT_AN_INDEX || (rows_[parent]->expanded && VisibleIndex(parent) != NOT_AN_INDEX);
    row->SetChecked(false);
    displayedIndices[row.get()] = visible ? allItems.size() : NOT_AN_INDEX;
    if (visible)
      allItems.push_back(row.get());
  }
  const auto previous = focus;
  while (focus < rows_.size() && VisibleIndex(focus) == NOT_AN_INDEX)
    focus = rows_[focus]->parent;
  place.focus = focus < rows_.size() ? VisibleIndex(focus) : 0;
  if (focus < rows_.size()) {
    rows_[focus]->SetChecked(true);
    // A toolbar command can collapse the selected branch while another HWND has focus.
    // Bring its surviving ancestor into view even without keyboard focus here.
    if (focus != previous || (place.hidden >= 0 && place.focus != focused_)) {
      RECT client{};
      const int64_t height = itemTemplate.GetItemHeight();
      if (height && GetClientRect(GetWindow(), &client)) {
        const auto top = int64_t(place.focus) * height;
        const auto first = (std::max)(int64_t(0), top - (std::max)(int64_t(0), client.bottom - height));
        const auto offset = place.exact ? place.offset : int64_t(place.top) * height;
        place.offset = int((std::min)(int64_t(INT_MAX), std::clamp(offset, first, top)));
        place.exact = true;
      }
      place.hidden = 0;
    }
  }
  RestorePlace(place);
  paintedFocus_ = NOT_AN_INDEX;
  RedrawControl();
  AccessibilityEvent(EVENT_OBJECT_REORDER);
  if (focus < rows_.size() && focus != previous)
    AccessibilityEvent(EVENT_OBJECT_SELECTION, LONG(focused_ + 1));
  if (GetWindow() && GetFocus() == GetWindow())
    AccessibilityEvent(EVENT_OBJECT_FOCUS, FocusChild());
}

bool TreeControl::SetExpanded(size_t node, bool expanded) {
  if (!HasChildren(node))
    return false;
  if (rows_[node]->expanded != expanded) {
    rows_[node]->expanded = expanded;
    Rebuild(NodeAt(GetFocusedIndex()), CapturePlace());
    // After the reorder, so that clients ask about the new row.
    const size_t index = VisibleIndex(node);
    if (index != NOT_AN_INDEX)
      AccessibilityEvent(EVENT_OBJECT_STATECHANGE, LONG(index + 1));
  }
  return true;
}
void TreeControl::ExpandAll(bool expanded) {
  for (auto& row : rows_)
    if (row->branch)
      row->expanded = expanded;
  Rebuild(NodeAt(GetFocusedIndex()), CapturePlace());
}
void TreeControl::SetFocusedIndex(size_t index) {
  if (index == focused_)
    return;
  if (auto* previous = MutableItem(focused_))
    previous->SetChecked(false);
  focused_ = index;
  MutableItem(index)->SetChecked(true);
  AccessibilityEvent(EVENT_OBJECT_SELECTION, LONG(index + 1));
}

void TreeControl::ApplyItemAction(size_t index) {
  const size_t node = NodeAt(index);
  SetExpanded(node, !IsExpanded(node));
}

LRESULT TreeControl::OnKeyDown(WPARAM key, LPARAM flags) {
  if (!IsEnabled())
    return 0;
  const auto index = GetFocusedIndex(), node = NodeAt(index);
  if (node == NOT_AN_INDEX)
    return 0;
  if (key == VK_RIGHT || key == VK_ADD) {
    if (!IsExpanded(node))
      SetExpanded(node, true);
    else if (key == VK_RIGHT)
      FocusItem(index + 1);
  } else if (key == VK_LEFT || key == VK_SUBTRACT) {
    if (IsExpanded(node))
      SetExpanded(node, false);
    else if (key == VK_LEFT)
      FocusItem(VisibleIndex(rows_[node]->parent));
  } else {
    return RowView::OnKeyDown(key, flags);
  }
  return 0;
}
LRESULT TreeControl::OnPaint(WPARAM w, LPARAM l) {
  const auto index = GetFocusedIndex();
  if (index != paintedFocus_) {
    RepaintItem(paintedFocus_, false);
    paintedFocus_ = index;
    RepaintItem(index, false);
  }
  return RowView::OnPaint(w, l);
}
}  // namespace gdi
