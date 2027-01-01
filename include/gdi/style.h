#pragma once
#include <windows.h>
#include <string>
namespace gdi {
// Pass by value. Metrics are logical pixels at 96 DPI, except pointSize.
struct Style {
  COLORREF surface = RGB(255, 255, 255), text = RGB(28, 39, 58), muted = RGB(88, 103, 121);
  COLORREF accent = RGB(29, 90, 208), onAccent = RGB(255, 255, 255);
  COLORREF hover = RGB(19, 70, 177), pressed = RGB(12, 48, 123);
  COLORREF field = RGB(240, 244, 249), border = RGB(185, 198, 213), rowHover = RGB(225, 236, 255);
  COLORREF disabled = RGB(222, 228, 236), disabledText = RGB(105, 115, 130);
  std::wstring face = L"Segoe UI";
  int pointSize = 10, weight = FW_NORMAL, radius = 6, padding = 10, rowHeight = 34, checkSize = 15, borderWidth = 1,
      scrollWidth = 7;
  static Style Light() { return {}; }
  static Style Dark();
  static Style System();
};
}  // namespace gdi
