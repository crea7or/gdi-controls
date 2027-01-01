#pragma once

#include <cstdint>

#include <windows.h>
#include "windows_utils.h"
#include "list_defines.h"
#include "list_item_template.h"

namespace gdi {

struct ITEM_DRAW_STRUCT {
  ITEM_DRAW_STRUCT(HDC _deviceContext,
                   WindowsUtils::RectHolder _paintCoords,
                   const PaintData& _paintData,
                   const ListItemTemplate& _defaultTemplate)
      : deviceContext(_deviceContext),
        paintCoords(_paintCoords),
        paintData(_paintData),
        defaultTemplate(_defaultTemplate) {};

  ITEM_DRAW_STRUCT(const ITEM_DRAW_STRUCT* drawStructPtr)
      : deviceContext(drawStructPtr->deviceContext),
        paintCoords(drawStructPtr->paintCoords),
        paintData(drawStructPtr->paintData),
        defaultTemplate(drawStructPtr->defaultTemplate) {};

  ITEM_DRAW_STRUCT(const ITEM_DRAW_STRUCT& drawStruct)
      : deviceContext(drawStruct.deviceContext),
        paintCoords(drawStruct.paintCoords),
        paintData(drawStruct.paintData),
        defaultTemplate(drawStruct.defaultTemplate) {};

  HDC deviceContext;
  WindowsUtils::RectHolder paintCoords;
  const PaintData& paintData;
  const ListItemTemplate& defaultTemplate;
};
}  // namespace gdi
