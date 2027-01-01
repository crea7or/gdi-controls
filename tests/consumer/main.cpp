#include <gdi/controls.h>

int main() {
  gdi::Button button;
  button.SetStyle(gdi::Style::Dark());
  return button.GetStyle().surface == gdi::Style::Dark().surface ? 0 : 1;
}
