// Minimal GDI theme / drawing helpers.
#pragma once

#include "common.h"

namespace ui {

struct Theme {
  int dpi = 96;
  float scale = 1.0f;
  HFONT fontUI = nullptr;       // 13px @96dpi, main UI text
  HFONT fontSmall = nullptr;    // 12px, status bar / captions
  HFONT fontBold = nullptr;     // 13px semibold
  HFONT fontTitle = nullptr;    // 14px
};

extern Theme g;

void Init();
void Shutdown();
void UpdateDpi(int dpi);

inline int D(int v) { return (int)lround(v * g.scale); }

// ---- palette -------------------------------------------------------------
constexpr COLORREF kCanvas = RGB(0xEA, 0xEC, 0xF0);
constexpr COLORREF kPage = RGB(0xFF, 0xFF, 0xFF);
constexpr COLORREF kToolbar = RGB(0xF7, 0xF8, 0xFA);
constexpr COLORREF kPanel = RGB(0xFF, 0xFF, 0xFF);
constexpr COLORREF kBorder = RGB(0xDD, 0xE1, 0xE7);
constexpr COLORREF kBorderStrong = RGB(0xC6, 0xCB, 0xD4);
constexpr COLORREF kText = RGB(0x25, 0x29, 0x31);
constexpr COLORREF kTextDim = RGB(0x69, 0x70, 0x7C);
constexpr COLORREF kTextFaint = RGB(0x9A, 0xA1, 0xAC);
constexpr COLORREF kAccent = RGB(0x1A, 0x6F, 0xEB);
constexpr COLORREF kAccentLight = RGB(0xE7, 0xF0, 0xFE);
constexpr COLORREF kHover = RGB(0xEC, 0xEF, 0xF4);
constexpr COLORREF kPressed = RGB(0xDF, 0xE4, 0xEC);
constexpr COLORREF kShadow = RGB(0xC9, 0xCD, 0xD4);
constexpr COLORREF kSelectionFill = RGB(0xFF, 0xE1, 0x7A);
constexpr COLORREF kFindFill = RGB(0xFF, 0xB3, 0x3D);
constexpr COLORREF kFindCurrent = RGB(0xFF, 0x8A, 0x00);

COLORREF Blend(COLORREF a, COLORREF b, double t);

// ---- drawing ------------------------------------------------------------
void Fill(HDC dc, const RECT& rc, COLORREF color);
void Fill(HDC dc, int l, int t, int r, int b, COLORREF color);
void FillCircle(HDC dc, int cx, int cy, int radius, COLORREF color);
void Frame(HDC dc, const RECT& rc, COLORREF color, int width = 1);
void HLine(HDC dc, int x1, int x2, int y, COLORREF color);
void VLine(HDC dc, int x, int y1, int y2, COLORREF color);
void RoundRect(HDC dc, const RECT& rc, int radius, COLORREF fill,
               COLORREF border, int borderWidth = 1);
void RoundRectOutline(HDC dc, const RECT& rc, int radius, COLORREF border,
                      int borderWidth = 1);
void Text(HDC dc, const RECT& rc, const std::wstring& s, COLORREF color,
          HFONT font, UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE);
void TextAt(HDC dc, int x, int y, const std::wstring& s, COLORREF color,
            HFONT font);
SIZE Measure(HDC dc, const std::wstring& s, HFONT font);
void AlphaFill(HDC dc, const RECT& rc, COLORREF color, BYTE alpha);
void DrawDropShadow(HDC dc, const RECT& page, int spread, BYTE baseAlpha);

// Double buffering helper for custom painted windows.
class Buffer {
 public:
  ~Buffer() { Release(); }
  // Returns an HDC whose origin is the window client area.
  HDC Begin(HWND hwnd, int width, int height);
  void End(HDC target, int width, int height);
  // Blit only `rc` (in client coordinates) - used to avoid repainting the
  // whole window when only a small strip changed.
  void EndRect(HDC target, const RECT& rc);
  void Release();

 private:
  HDC mem_ = nullptr;
  HBITMAP bmp_ = nullptr;
  HGDIOBJ old_ = nullptr;
  int w_ = 0, h_ = 0;
};

// Small helper: init common controls (once).
void InitCommonControlsOnce();

// Tooltip helper.
void AddTooltip(HWND owner, HWND tool, const std::wstring& text);

}  // namespace ui
