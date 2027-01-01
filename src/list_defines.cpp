#include "list_defines.h"

#include <algorithm>

namespace gdi {

PaintData::PaintData() {
  // init colors array
  std::fill(colors.begin(), colors.end(), NULL);
  // init brushes array
  std::fill(brushes.begin(), brushes.end(), (HBRUSH)NULL);
}

PaintData::~PaintData() {
  // delete brushes
  std::for_each(brushes.begin(), brushes.end(), [](HBRUSH& brush) {
    if (brush != NULL) {
      DeleteObject(brush);
    }
  });
}

void PaintData::DestroyColor(LIST_COLOR colorIndex) {
  if (brushes[colorIndex] != NULL) {
    DeleteObject(brushes[colorIndex]);
  }
  brushes[colorIndex] = NULL;
  colors[colorIndex] = NULL;
}

bool PaintData::SetColor(const LIST_COLOR colorIndex, const COLORREF color) {
  if (static_cast<size_t>(colorIndex) >= colors.size())
    return false;
  DestroyColor(colorIndex);
  brushes[colorIndex] = CreateSolidBrush(color);
  colors[colorIndex] = color;
  return true;
}

bool PaintData::SetFont(const LIST_FONT fontIndex, const LOGFONT* fontStruct) {
  return static_cast<size_t>(fontIndex) < fonts.size() && fonts[fontIndex].Replace(fontStruct);
}
}  // namespace gdi
