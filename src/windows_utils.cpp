#include "windows_utils.h"

#include <objidl.h>
#include <gdiplus.h>
#include <cstring>
#include <memory>

namespace gdi::WindowsUtils {
namespace {
bool SkipTemplateField(const BYTE* data, size_t size, size_t& offset, bool acceptsOrdinal) {
  while (offset <= size && size - offset >= sizeof(WORD)) {
    const WORD value = *reinterpret_cast<const WORD*>(data + offset);
    offset += sizeof(WORD);
    if (value == 0) {
      return true;
    }
    if (acceptsOrdinal && value == 0xFFFF) {
      if (size - offset < sizeof(WORD)) {
        return false;
      }
      offset += sizeof(WORD);
      return true;
    }
    acceptsOrdinal = false;
  }
  return false;
}

bool IsCompleteDialogTemplate(const DLGTEMPLATEEX* dialog, size_t size) {
  const BYTE* data = reinterpret_cast<const BYTE*>(dialog);
  size_t offset = sizeof(*dialog);
  if (!SkipTemplateField(data, size, offset, true) || !SkipTemplateField(data, size, offset, true) ||
      !SkipTemplateField(data, size, offset, false)) {
    return false;
  }
  if ((dialog->style & DS_SETFONT) != 0) {
    offset += 3 * sizeof(WORD);
    if (!SkipTemplateField(data, size, offset, false)) {
      return false;
    }
  }
  for (WORD item = 0; item < dialog->cDlgItems; ++item) {
    offset = (offset + 3) & ~size_t(3);
    if (offset > size || size - offset < sizeof(DLGITEMTEMPLATEEX)) {
      return false;
    }
    offset += sizeof(DLGITEMTEMPLATEEX);
    if (!SkipTemplateField(data, size, offset, true) || !SkipTemplateField(data, size, offset, true) ||
        size - offset < sizeof(WORD)) {
      return false;
    }
    const WORD extraBytes = *reinterpret_cast<const WORD*>(data + offset);
    offset += sizeof(WORD);
    if (size - offset < extraBytes) {
      return false;
    }
    offset += extraBytes;
  }
  return true;
}

// Reads the size from the header, because GDI+ accepts other formats and allocates before it can be asked.
bool IsAcceptablePng(const uint8_t* data, size_t size) {
  // The signature, then the length and the type of the header chunk.
  constexpr uint8_t start[] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R'};
  if (size < sizeof(start) + 8 || memcmp(data, start, sizeof(start)) != 0) {
    return false;
  }
  const auto read = [&](size_t at) {
    return uint64_t(data[at]) << 24 | uint64_t(data[at + 1]) << 16 | uint64_t(data[at + 2]) << 8 | data[at + 3];
  };
  const uint64_t width = read(sizeof(start)), height = read(sizeof(start) + 4);
  return width != 0 && height != 0 && width <= MAXLONG && height <= MAXLONG && width * height <= MaxPngPixels;
}

}  // namespace

// RectHolder
RectHolder::RectHolder() {
  Reset();
}

RectHolder::RectHolder(LONG x, LONG y, LONG width, LONG height) {
  left = x;
  right = width + x;
  top = y;
  bottom = height + y;
}

RectHolder::RectHolder(LONG width, LONG height) {
  left = 0;
  right = width;
  top = 0;
  bottom = height;
}

RectHolder::RectHolder(const RECT data) {
  left = data.left;
  right = data.right;
  top = data.top;
  bottom = data.bottom;
}

void RectHolder::Reset() {
  right = 0;
  left = 0;
  bottom = 0;
  top = 0;
}

LONG RectHolder::Width() const {
  return right - left;
}

LONG RectHolder::Height() const {
  return bottom - top;
}

void RectHolder::AddOffset(LONG leftOffset, LONG topOffset) {
  right += leftOffset;
  left += leftOffset;
  bottom += topOffset;
  top += topOffset;
}

void RectHolder::Expand(LONG hor, LONG vert) {
  right += hor;
  left -= hor;
  bottom += vert;
  top -= vert;
}

void RectHolder::Contract(LONG hor, LONG vert) {
  right -= hor;
  left += hor;
  bottom -= vert;
  top += vert;
}

void RectHolder::Move(LONG newLeft, LONG newTop) {
  right = (right - left + newLeft);
  left = newLeft;
  // bottom += ( newTop - top );
  bottom = (bottom - top + newTop);
  top = newTop;
}

void RectHolder::Scale(LONG multiplicator, LONG denominator) {
  if (multiplicator != denominator) {
    ScaleX(multiplicator, denominator);
    ScaleY(multiplicator, denominator);
  }
}

void RectHolder::ScaleX(LONG multiplicator, LONG denominator) {
  left = MultiplyThenDivide(left, multiplicator, denominator);
  right = MultiplyThenDivide(right, multiplicator, denominator);
}

void RectHolder::ScaleY(LONG multiplicator, LONG denominator) {
  top = MultiplyThenDivide(top, multiplicator, denominator);
  bottom = MultiplyThenDivide(bottom, multiplicator, denominator);
}

bool RectHolder::operator==(const RectHolder& compareWith) const {
  return (right == compareWith.right) && (bottom == compareWith.bottom) && (left == compareWith.left) &&
         (top == compareWith.top);
}

bool RectHolder::operator!=(const RectHolder& compareWith) const {
  return (right != compareWith.right) || (bottom != compareWith.bottom) || (left != compareWith.left) ||
         (top != compareWith.top);
}
// RectHolder

Gdiplus::Image* LoadPngFromMemory(const uint8_t* dataPtr, size_t size) {
  if (dataPtr == NULL || size > MAXDWORD || !IsAcceptablePng(dataPtr, size)) {
    return NULL;
  }
  IStream* rawStream = NULL;
  if (FAILED(CreateStreamOnHGlobal(NULL, TRUE, &rawStream))) {
    return NULL;
  }
  auto release = [](IStream* stream) {
    stream->Release();
  };
  std::unique_ptr<IStream, decltype(release)> stream(rawStream, release);
  ULONG written = 0;
  LARGE_INTEGER beginning = {};
  if (FAILED(stream->Write(dataPtr, static_cast<ULONG>(size), &written)) || written != size ||
      FAILED(stream->Seek(beginning, STREAM_SEEK_SET, NULL))) {
    return NULL;
  }

  Gdiplus::Image source(stream.get());
  if (source.GetLastStatus() != Gdiplus::Ok) {
    return NULL;
  }
  const UINT width = source.GetWidth();
  const UINT height = source.GetHeight();
  if (width == 0 || height == 0 || width > MAXLONG || height > MAXLONG) {
    return NULL;
  }

  // Render into an independent bitmap while the decoder's stream is alive.
  std::unique_ptr<Gdiplus::Bitmap> bitmap(new Gdiplus::Bitmap(width, height, PixelFormat32bppARGB));
  if (bitmap->GetLastStatus() != Gdiplus::Ok) {
    return NULL;
  }
  Gdiplus::Graphics graphics(bitmap.get());
  if (graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy) != Gdiplus::Ok ||
      graphics.DrawImage(&source, Gdiplus::Rect(0, 0, width, height), 0, 0, width, height, Gdiplus::UnitPixel) !=
          Gdiplus::Ok) {
    return NULL;
  }
  return bitmap.release();
}

UINT GetWindowDpi(HWND window) {
  using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
  const HMODULE user32 = GetModuleHandleW(L"user32.dll");
  const auto getDpiForWindow = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(user32, "GetDpiForWindow"));
  if (window != nullptr && getDpiForWindow != nullptr) {
    const UINT dpi = getDpiForWindow(window);
    if (dpi != 0)
      return dpi;
  }

  UINT dpi = DefaultDpi;
  if (const HDC dc = GetDC(nullptr)) {
    const int value = GetDeviceCaps(dc, LOGPIXELSY);
    if (value > 0)
      dpi = static_cast<UINT>(value);
    ReleaseDC(nullptr, dc);
  }
  return dpi;
}

void FillLogFont(LOGFONTW& font, LONG pointSize, HWND window, const wchar_t* faceName, BYTE quality) {
  font = {};
  font.lfHeight = -MulDiv(pointSize, GetWindowDpi(window), 72);
  font.lfWeight = FW_NORMAL;
  font.lfCharSet = DEFAULT_CHARSET;
  font.lfQuality = quality;
  wcscpy_s(font.lfFaceName, LF_FACESIZE, faceName == nullptr ? L"Segoe UI" : faceName);
}

LONG MultiplyThenDivide(LONG number, LONG multiplicator, LONG denominator) {
  int64_t multiply = (int64_t)number * (int64_t)multiplicator;
  if (denominator != 0) {
    return (int32_t)(multiply / denominator);
  } else {
    return -1;
  }
}

const DLGITEMTEMPLATEEX* GetFirstItemTemplateEx(const DLGTEMPLATEEX* dialogTemplate) {
  // add default size of DLGTEMPLATEEX
  const BYTE* itemTemplate = reinterpret_cast<const BYTE*>(dialogTemplate) + sizeof(DLGTEMPLATEEX);

  // The menu and dialog class both use either an ordinal or a UTF-16 string.
  for (int field = 0; field < 2; ++field) {
    const WORD* value = reinterpret_cast<const WORD*>(itemTemplate);
    itemTemplate += (*value == 0xFFFF ? 2 : wcslen(reinterpret_cast<const WCHAR*>(value)) + 1) * sizeof(WORD);
  }

  // title
  if (((const WORD*)itemTemplate)[0] == 0) {
    itemTemplate += sizeof(WORD);
  } else {
    size_t stringSize = wcslen((const WCHAR*)itemTemplate);
    // NULL termination char
    ++stringSize;
    itemTemplate += stringSize * sizeof(WCHAR);
  }

  if ((dialogTemplate->style & DS_SETFONT) != 0) {
    // WORD pointsize;
    // WORD weight;
    // BYTE italic;
    // BYTE charset;
    itemTemplate += sizeof(WORD) + sizeof(WORD) + sizeof(BYTE) + sizeof(BYTE);

    // there is font struct
    size_t stringSize = wcslen((const WCHAR*)itemTemplate);
    // NULL termination char
    ++stringSize;
    itemTemplate += stringSize * sizeof(WCHAR);
  }
  // first DLGITEMTEMPLATEEX structure begins on the first DWORD boundary after the typeface string.
  // first DLGITEMTEMPLATEEX structure begins on the first DWORD boundary after the title string.

  size_t align = (size_t)itemTemplate & (sizeof(DWORD) - 1);
  if (align > 0) {
    itemTemplate += (sizeof(DWORD) - align);
  }
  return (const DLGITEMTEMPLATEEX*)itemTemplate;
}


// find next DLGITEMTEMPLATEEX after first DLGITEMTEMPLATEEX
// function does not know if there any structs actually
// use with caution and check cDlgItems item in DLGTEMPLATEEX
const DLGITEMTEMPLATEEX* GetNextItemTemplateEx(const DLGITEMTEMPLATEEX* itemTemplate) {
  const BYTE* nextItemTemplate = reinterpret_cast<const BYTE*>(itemTemplate) + sizeof(DLGITEMTEMPLATEEX);
  // windowClass
  if (((const WORD*)nextItemTemplate)[0] == 0xFFFF) {
    nextItemTemplate += sizeof(WORD) * 2;
  } else {
    size_t stringSize = wcslen((const WCHAR*)nextItemTemplate);
    // NULL termination char
    ++stringSize;
    nextItemTemplate += stringSize * sizeof(WCHAR);
  }

  // title
  if (((const WORD*)nextItemTemplate)[0] == 0xFFFF) {
    nextItemTemplate += sizeof(WORD) * 2;
  } else {
    size_t stringSize = wcslen((const WCHAR*)nextItemTemplate);
    // NULL termination char
    ++stringSize;
    nextItemTemplate += stringSize * sizeof(WCHAR);
  }

  nextItemTemplate += sizeof(WORD) + *reinterpret_cast<const WORD*>(nextItemTemplate);

  // next DLGITEMTEMPLATEEX structure begins on the first DWORD boundary after this
  size_t align = (size_t)nextItemTemplate & (sizeof(DWORD) - 1);
  if (align > 0) {
    nextItemTemplate += (sizeof(DWORD) - align);
  }
  return (const DLGITEMTEMPLATEEX*)nextItemTemplate;
}

const DLGTEMPLATEEX* GetDialogTemplate(HINSTANCE module, UINT templateId) {
  const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(templateId), RT_DIALOG);
  if (resource == nullptr)
    return nullptr;
  const DWORD size = SizeofResource(module, resource);
  if (size < sizeof(DLGTEMPLATEEX))
    return nullptr;
  const HGLOBAL handle = LoadResource(module, resource);
  if (handle == nullptr)
    return nullptr;
  const auto* dialog = static_cast<const DLGTEMPLATEEX*>(LockResource(handle));
  return dialog != nullptr && dialog->dlgVer == 1 && dialog->signature == 0xFFFF &&
                 IsCompleteDialogTemplate(dialog, size)
             ? dialog
             : nullptr;
}

// convert rect from DLU to pixels
void ConvertDLUToPixels(RectHolder& windowRect) {
  // convert DLU to pixels
  windowRect.ScaleX(3, 2);
  windowRect.ScaleY(13, 8);
}

// convert rect from pixels to DLU
void ConvertPixelsToDLU(RectHolder& windowRect) {
  // convert pixels to DLU
  windowRect.ScaleX(2, 3);
  windowRect.ScaleY(8, 13);
}

}  // namespace gdi::WindowsUtils
