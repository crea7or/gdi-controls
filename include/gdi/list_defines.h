#pragma once

#include <cstdint>

#include "windows_utils.h"
#include "base_control.h"

#include <windows.h>
#include <string>
#include <array>

namespace gdi {

struct LIST_SUBITEM_DATA {
  LIST_SUBITEM_DATA(const WindowsUtils::DLGITEMTEMPLATEEX* itemTemplatePtr) {
    extraStyle = itemTemplatePtr->exStyle;
    style = itemTemplatePtr->style;
    subitemId = itemTemplatePtr->id;

    // fill rect
    subitemDluRect.left = itemTemplatePtr->x;
    subitemDluRect.top = itemTemplatePtr->y;
    subitemDluRect.right = itemTemplatePtr->x + itemTemplatePtr->cx;
    subitemDluRect.bottom = itemTemplatePtr->y + itemTemplatePtr->cy;
    subitemRect = subitemDluRect;
    // convert DLU to Pixels
    WindowsUtils::ConvertDLUToPixels(subitemRect);
  };

  UINT subitemId;
  WindowsUtils::RectHolder subitemRect;
  WindowsUtils::RectHolder subitemDluRect;
  DWORD style;
  DWORD extraStyle;
};

struct LIST_SUBITEM_STATE {
  LIST_SUBITEM_STATE(const LIST_SUBITEM_DATA& subitemData) {
    subitemId = subitemData.subitemId;
    style = subitemData.style;
    state = Control::STATE::NORMAL;
  };

  UINT subitemId;
  DWORD style;
  Control::STATE state;
};

enum LIST_COLOR {
  // used as indexes in array
  NORMAL_BACKGROUND,
  SELECTED_BACKGROUND,
  NORMAL_FOREGROUND,
  SECONDARY_SELECTED_FOREGROUND,
  SELECTED_FOREGROUND,
  HOVER_BACKGROUND,
  SECONDARY_NORMAL_FOREGROUND,
  CHECK_NORMAL_FOREGROUND,
  CHECK_SELECTED_FOREGROUND,
  CHECK_NORMAL_BACKGROUND,
  LINK_FOREGROUND,
  HOVER_LINK_FOREGROUND,
  PROGRESS_BACKGROUND,
  PROGRESS_FOREGROUND,
  // should be the last item in enum
  TOTAL_COLORS
};

enum LIST_FONT {
  // used as indexes in array
  NORMAL_FONT,
  BOLD_FONT,
  SECONDARY_FONT,
  SECONDARY_UNDERLINE_FONT,
  CHECK_FONT,
  // should be the last item in enum
  TOTAL_FONTS
};

typedef std::array<COLORREF, LIST_COLOR::TOTAL_COLORS> COLORS_ARRAY;
typedef std::array<HBRUSH, LIST_COLOR::TOTAL_COLORS> BRUSHES_ARRAY;
typedef std::array<detail::OwnedFont, LIST_FONT::TOTAL_FONTS> FONTS_ARRAY;

class PaintData {
 public:
  PaintData();
  ~PaintData();
  PaintData(const PaintData&) = delete;
  PaintData& operator=(const PaintData&) = delete;

  int padding = 10;
  COLORS_ARRAY colors;
  BRUSHES_ARRAY brushes;
  FONTS_ARRAY fonts;

  // False for an index out of range.
  bool SetColor(const LIST_COLOR colorIndex, const COLORREF color);
  bool SetFont(const LIST_FONT fontIndex, const LOGFONT* fontStruct);

 private:
  void DestroyColor(LIST_COLOR colorIndex);
};
}  // namespace gdi
