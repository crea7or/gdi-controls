#pragma once
#include "link_control.h"
namespace gdi {
class Button : public Link {
 public:
  LRESULT OnPaint(WPARAM, LPARAM) override;
  void SetBackgroundProgress(unsigned value) {
    progress_ = value > 100 ? 100 : value;
    RedrawControl();
  }
  unsigned GetBackgroundProgress() const { return progress_; }

 protected:
  void ApplyStyle(const Style& s, const LOGFONTW&) override { SetForegroundColor(s.onAccent); }

 private:
  unsigned progress_ = 100;
};
}  // namespace gdi
