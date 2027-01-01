#include "text_item.h"
namespace gdi {
void TextItem::Draw(ITEM_DRAW_STRUCT* d) {
  BeforeDraw(d);
  DrawTextLines(d, d->paintCoords, !description.empty() && IsChecked());
  AfterDraw(d);
}
void TextItem::DrawTextLines(ITEM_DRAW_STRUCT* d, RECT r, bool bold) {
  auto dc = d->deviceContext;
  int save = SaveDC(dc);
  r.left += d->paintData.padding;
  r.right -= d->paintData.padding;
  SetBkMode(dc, TRANSPARENT);
  const auto& data = d->paintData;
  const bool selected = IsChecked();
  constexpr UINT flags = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS;
  RECT title = r;
  const bool twoLines = !description.empty();
  HFONT titleFont = data.fonts[bold ? BOLD_FONT : NORMAL_FONT];
  SelectObject(dc, titleFont);
  if (twoLines) {
    // Center the pair using the actual DPI-scaled font metrics.
    TEXTMETRICW primary{}, secondary{};
    GetTextMetricsW(dc, &primary);
    SelectObject(dc, data.fonts[SECONDARY_FONT]);
    GetTextMetricsW(dc, &secondary);
    SelectObject(dc, titleFont);
    const LONG spare = r.bottom - r.top - primary.tmHeight - secondary.tmHeight;
    const LONG gap = (std::max)(0L, (std::min)(spare / 3, secondary.tmHeight / 8));
    title.top += (std::max)(0L, (spare - gap) / 2);
    title.bottom = (std::min)(r.bottom, title.top + primary.tmHeight);
    r.top = title.bottom + gap;
    r.bottom = (std::min)(r.bottom, r.top + secondary.tmHeight);
  }
  SetTextColor(dc, data.colors[selected ? SELECTED_FOREGROUND : NORMAL_FOREGROUND]);
  DrawTextW(dc, text.c_str(), -1, &title, flags);
  if (twoLines && r.bottom > r.top) {
    SelectObject(dc, data.fonts[SECONDARY_FONT]);
    SetTextColor(dc, data.colors[selected ? SECONDARY_SELECTED_FOREGROUND : SECONDARY_NORMAL_FOREGROUND]);
    DrawTextW(dc, description.c_str(), -1, &r, flags);
  }
  RestoreDC(dc, save);
}
}  // namespace gdi
