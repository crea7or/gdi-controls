#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace Gdiplus {
class Image;
}

namespace gdi {
inline constexpr UINT DefaultDpi = 96;
// A decoded pixel takes four bytes, so this is 256 MiB. Larger pictures are rejected before decoding.
inline constexpr uint64_t MaxPngPixels = 64ULL * 1024 * 1024;
inline constexpr size_t NOT_AN_INDEX = (std::numeric_limits<size_t>::max)();

namespace WindowsUtils {
#pragma pack(push, 1)
typedef struct {
  WORD dlgVer;
  WORD signature;
  DWORD helpID;
  DWORD exStyle;
  DWORD style;
  WORD cDlgItems;
  short x;
  short y;
  short cx;
  short cy;
  // WORD menu[]; if [0] == 0x0000 = no other elements, if [0] == 0xFFFF = one additional element
  // WORD windowClass[]; if [0] == 0x0000 = no other elements, if [0] == 0xFFFF = one additional element, else LPWSTR
  // WCHAR title[]; if [0] == 0x0000 = no other elements, else LPWSTR
  //
  // other members is present only if the style member specifies DS_SETFONT or DS_SHELLFONT.
  // WORD pointsize;
  // WORD weight;
  // BYTE italic;
  // BYTE charset;
  // WCHAR typeface[];
} DLGTEMPLATEEX, *LPDLGTEMPLATEEX;

// Each DLGITEMTEMPLATEEX structure in the template must be aligned on a DWORD boundary.
// If the style member specifies the DS_SETFONT or DS_SHELLFONT style, the first DLGITEMTEMPLATEEX structure begins on
// the first DWORD boundary after the typeface string. If these styles are not specified, the first structure begins on
// the first DWORD boundary after the title string.
//
// The menu, windowClass, title, and typeface arrays must be aligned on WORD boundaries.

typedef struct {
  DWORD helpID;
  DWORD exStyle;
  DWORD style;
  short x;
  short y;
  short cx;
  short cy;
  DWORD id;
  // WORD windowClass[]; if [0] == 0xFFFF - one additional element, else LPWSTR
  // WORD title[]; if [0] == 0xFFFF - one additional element, else LPWSTR
  // WORD extraCount; The number of bytes of creation data after this member
} DLGITEMTEMPLATEEX, *LPDLGITEMTEMPLATEEX;
#pragma pack(pop)

struct RectHolder : public RECT {
  RectHolder();
  RectHolder(LONG x, LONG y, LONG width, LONG height);
  RectHolder(LONG width, LONG height);
  RectHolder(const RECT);
  RectHolder(const RectHolder&) = default;

  LONG Width() const;
  LONG Height() const;

  void Reset();
  void AddOffset(LONG leftOffset, LONG topOffset);
  void Move(LONG newLeft, LONG newTop);
  void Scale(LONG multiplicator, LONG denominator);
  void ScaleX(LONG multiplicator, LONG denominator);
  void ScaleY(LONG multiplicator, LONG denominator);
  void Expand(LONG hor, LONG vert);
  void Contract(LONG hor, LONG vert);

  bool operator==(const RectHolder& compareWith) const;
  bool operator!=(const RectHolder& compareWith) const;
};
// RectHolder


UINT GetWindowDpi(HWND window);
void FillLogFont(LOGFONTW& font,
                 LONG pointSize,
                 HWND window = nullptr,
                 const wchar_t* faceName = nullptr,
                 BYTE quality = CLEARTYPE_QUALITY);
LONG MultiplyThenDivide(LONG number, LONG multiplier, LONG denominator);
Gdiplus::Image* LoadPngFromMemory(const uint8_t* data, size_t size);
const DLGTEMPLATEEX* GetDialogTemplate(HINSTANCE module, UINT templateId);
const DLGITEMTEMPLATEEX* GetFirstItemTemplateEx(const DLGTEMPLATEEX* dialogTemplate);
const DLGITEMTEMPLATEEX* GetNextItemTemplateEx(const DLGITEMTEMPLATEEX* itemTemplate);
void ConvertDLUToPixels(RectHolder& rect);
void ConvertPixelsToDLU(RectHolder& rect);
}  // namespace WindowsUtils
}  // namespace gdi
