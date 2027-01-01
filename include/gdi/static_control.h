#pragma once

#include <cstdint>

#include "base_control.h"
#include "dc_buffer.h"

namespace gdi {

struct PAINTSTRUCTEX : public PAINTSTRUCT {
  int savedDC;
  HDC memoryContext;
  RECT windowRectangle;
};

class Label : public Control {
 public:
  Label();
  virtual ~Label();

  bool Detach() override;

  virtual LRESULT OnNcMouseMove(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnNcMouseLeave(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnPaint(WPARAM wParam, LPARAM lParam) override;
  virtual LRESULT OnEraseBackground(HDC deviceContext) override;
  virtual LRESULT OnUserDpiChanged(WPARAM wParam, LPARAM lParam) override;

  void SetIcon(HICON icon) { iconToDraw = icon; }

  virtual void SetBackgroundColor(const COLORREF color) override;

  void DoEraseBackground(bool erase) { eraseBackground = erase; }

  virtual void SetText(const std::wstring& text) override;
  virtual std::wstring GetText() override;

 protected:
  bool PaintsItself() const override { return true; }
  DWORD GetControlStyles(const DWORD initialStyle) const;
  COLORREF GetControlTextColor() const;

  bool Prepaint(PAINTSTRUCTEX& paintStruct);
  void Postpaint(PAINTSTRUCTEX& paintStruct);
  class BufferedPaint : public PAINTSTRUCTEX {
   public:
    explicit BufferedPaint(Label& owner) : PAINTSTRUCTEX{}, owner_(owner) {
      if (!owner_.Prepaint(*this))
        memoryContext = nullptr;
    }
    ~BufferedPaint() {
      if (memoryContext)
        owner_.Postpaint(*this);
    }
    BufferedPaint(const BufferedPaint&) = delete;
    BufferedPaint& operator=(const BufferedPaint&) = delete;

   private:
    Label& owner_;
  };
  void DestroyBackground();

  DcBuffer paintBuffer;

  HICON iconToDraw;

  bool eraseBackground;
  bool paintedOpaque_ = false;

  detail::BitmapSurface background_;
  SIZE backgroundSize{};
};
}  // namespace gdi
