#pragma once
#include "list_control.h"

namespace gdi {

// Nodes are supplied in display order, with children immediately after their parent.
// Text is owned by the control. Icons are borrowed until SetNodes or destruction.
struct TreeNode {
  size_t depth;
  std::wstring title, detail;
  HICON icon = nullptr;
  bool expanded = false;
  HICON expandedIcon = nullptr;
};

class TreeControl final : public RowView {
 public:
  TreeControl();
  ~TreeControl() override;

  // Reject a missing parent without replacing the existing tree.
  bool SetNodes(std::vector<TreeNode> nodes);
  // Node IDs are positions in SetNodes, independent of the visible row indices.
  size_t NodeAt(size_t visibleIndex) const;
  size_t VisibleIndex(size_t node) const;
  size_t ParentNode(size_t node) const;
  bool HasChildren(size_t node) const;
  bool IsExpanded(size_t node) const;
  bool SetExpanded(size_t node, bool expanded);
  void ExpandAll(bool expanded = true);
  LRESULT OnKeyDown(WPARAM key, LPARAM flags) override;
  LRESULT OnPaint(WPARAM w, LPARAM l) override;

 private:
  struct Row;
  std::vector<std::unique_ptr<Row>> rows_;
  size_t paintedFocus_ = NOT_AN_INDEX;
  void Rebuild(size_t focus, Place place);
  void ApplyItemAction(size_t index) override;

  void SetFocusedIndex(size_t index) override;
};
}  // namespace gdi
