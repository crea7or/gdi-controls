#pragma once

#include <windows.h>

namespace gdi::GdiUtils {
void BlurBitmap(HDC context, HBITMAP bitmap, HBITMAP previousBitmap, LONG width, LONG height, DWORD passes);
};
