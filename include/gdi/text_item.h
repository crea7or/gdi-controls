#pragma once
#include "list_item.h"
namespace gdi {
// Like custom rows, these are borrowed by List. Keep their addresses stable.
class TextItem : public ListItem {
 public:
  explicit TextItem(std::wstring label, std::wstring detail = {})
      : text(std::move(label)), description(std::move(detail)) {}
  std::wstring text, description;
  std::wstring AccessibleName() const override {
    if (description.empty())
      return text;
    return text.empty() ? description : text + L", " + description;
  }
  bool Match(const std::wstring& query) override {
    auto contains = [&](const std::wstring& value) {
      return !value.empty() && FindStringOrdinal(FIND_FROMSTART, value.c_str(), -1, query.c_str(), -1, TRUE) >= 0;
    };
    return query.empty() || contains(text) || contains(description);
  }
  void Draw(ITEM_DRAW_STRUCT* draw) override;

 protected:
  void DrawTextLines(ITEM_DRAW_STRUCT* draw, RECT bounds, bool bold);
};
}  // namespace gdi
