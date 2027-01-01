#pragma once

#include <cstdint>

#include "static_control.h"

#include <vector>

namespace gdi {

struct StaticLayer {
  std::wstring text;
  COLORREF color;
};

class LayeredLabel : public Label {
  friend class Accessible;

 public:
  virtual LRESULT OnPaint(WPARAM wParam, LPARAM lParam) override;

  std::wstring LayerText() const {
    std::wstring text;
    for (auto& layer : layers)
      if (layer.text.size() > text.size())
        text = layer.text;
    return text;
  }
  void ClearLayers() {
    layers.clear();
    AccessibilityEvent(EVENT_OBJECT_NAMECHANGE);
    RedrawControl(true);
  }
  void AddLayer(const std::wstring& text, const COLORREF color);

 protected:
  std::vector<StaticLayer> layers;
};
}  // namespace gdi
