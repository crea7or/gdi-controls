// Copyright 2018 CEZEO software Ltd. ( http://www.cezeo.com ). All rights reserved.
// Use of this source code is governed by the MIT License in LICENSE.

#include "progress_control.h"

#include <algorithm>

namespace gdi {
LRESULT Progress::OnPaint(WPARAM, LPARAM) {
  PaintScope paint(*this);
  if (const HDC dc = paint.hdc) {
    RECT bounds = {};
    if (GetClientRect(windowHandle, &bounds) && !IsRectEmpty(&paint.rcPaint)) {
      const auto brush = static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
      SetDCBrushColor(dc, backgroundColor);
      FillRect(dc, &paint.rcPaint, brush);
      SetDCBrushColor(dc, foregroundColor);
      const LONG width = bounds.right - bounds.left;
      if (totalPosition > 0) {
        bounds.right = bounds.left + static_cast<LONG>(uint64_t(width) * currentPosition / totalPosition);
        FillRect(dc, &bounds, brush);
      } else {
        const LONG stripe = (std::max)(1L, width / 2);
        const LONG offset = static_cast<LONG>(phase % (uint64_t(stripe) * 2));
        for (int64_t x = bounds.left + offset - int64_t(stripe) * 2; x < bounds.right; x += 2LL * stripe) {
          RECT part = {static_cast<LONG>((std::max)(int64_t(bounds.left), x)),
                       bounds.top,
                       static_cast<LONG>((std::min)(int64_t(bounds.right), x + stripe)),
                       bounds.bottom};
          if (part.left < part.right)
            FillRect(dc, &part, brush);
        }
      }
    }
  }
  return 0;
}

void Progress::SetValue(DWORD total, DWORD current) {
  current = total > 0 ? (std::min)(total, current) : current;
  if (total != 0 && totalPosition == total && currentPosition == current)
    return;
  if (total == 0)
    ++phase;
  bool changed = total != totalPosition || (total && current != currentPosition);
  totalPosition = total;
  currentPosition = current;
  if (changed)
    AccessibilityEvent(EVENT_OBJECT_VALUECHANGE);
  RedrawControl();
}

void Progress::GetValue(DWORD& total, DWORD& current) const {
  total = totalPosition;
  current = currentPosition;
}
}  // namespace gdi
