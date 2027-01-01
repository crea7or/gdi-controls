// Copyright 2018 CEZEO software Ltd. ( http://www.cezeo.com ). All rights reserved.
// Use of this source code is governed by the MIT License in LICENSE.

#pragma once

#include "base_control.h"

namespace gdi {
class Progress : public Control {
 public:
  LRESULT OnPaint(WPARAM, LPARAM) override;
  LRESULT OnEraseBackground(HDC) override { return TRUE; }

  // A zero total advances stripes once per call, without an internal timer.
  void SetValue(DWORD total, DWORD current);
  void GetValue(DWORD& total, DWORD& current) const;

 protected:
  bool PaintsItself() const override { return true; }
  void ApplyStyle(const Style& s, const LOGFONTW&) override {
    SetForegroundColor(s.accent);
    SetBackgroundColor(s.field);
  }

 private:
  DWORD totalPosition{0};
  DWORD currentPosition{0};
  DWORD phase{0};
};
}  // namespace gdi
