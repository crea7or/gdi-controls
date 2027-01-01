#pragma once

#include <cstdint>

#include "static_control.h"

namespace gdi {

class Frame : public Control {
 public:
  LRESULT OnPaint(WPARAM wParam, LPARAM lParam) override;
  LRESULT OnEraseBackground(HDC dc) override;

 protected:
  bool PaintsItself() const override { return true; }
};
}  // namespace gdi
