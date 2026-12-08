#include "ui.h"

#include <vsstyle.h>

namespace ui {

Theme g;

static HFONT MakeFont(int pixelSize, int weight) {
  LOGFONTW lf{};
  lf.lfHeight = -pixelSize;
  lf.lfWeight = weight;
  lf.lfCharSet = DEFAULT_CHARSET;
  lf.lfQuality = CLEARTYPE_QUALITY;
  lf.lfOutPrecision = OUT_TT_PRECIS;
  wcscpy_s(lf.lfFaceName, L"Microsoft YaHei UI");
  HFONT f = CreateFontIndirectW(&lf);
  if (!f) {
    wcscpy_s(lf.lfFaceName, L"Microsoft YaHei");
    f = CreateFontIndirectW(&lf);
  }
  return f;
}

void Init() {
  g.dpi = 96;
  g.scale = 1.0f;
  UpdateDpi(96);
}

void UpdateDpi(int dpi) {
  if (dpi < 72) dpi = 72;
  if (dpi > 480) dpi = 480;
  g.dpi = dpi;
  g.scale = dpi / 96.0f;
  if (g.fontUI) DeleteObject(g.fontUI);
  if (g.fontSmall) DeleteObject(g.fontSmall);
  if (g.fontBold) DeleteObject(g.fontBold);
  if (g.fontTitle) DeleteObject(g.fontTitle);
  g.fontUI = MakeFont(D(13), FW_NORMAL);
  g.fontSmall = MakeFont(D(12), FW_NORMAL);
  g.fontBold = MakeFont(D(13), FW_SEMIBOLD);
  g.fontTitle = MakeFont(D(14), FW_SEMIBOLD);
}

void Shutdown() {
  if (g.fontUI) DeleteObject(g.fontUI);
  if (g.fontSmall) DeleteObject(g.fontSmall);
  if (g.fontBold) DeleteObject(g.fontBold);
  if (g.fontTitle) DeleteObject(g.fontTitle);
  g.fontUI = g.fontSmall = g.fontBold = g.fontTitle = nullptr;
}

COLORREF Blend(COLORREF a, COLORREF b, double t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  auto mix = [&](int x, int y) { return (int)lround(x + (y - x) * t); };
  return RGB(mix(GetRValue(a), GetRValue(b)), mix(GetGValue(a), GetGValue(b)),
             mix(GetBValue(a), GetBValue(b)));
}

void Fill(HDC dc, const RECT& rc, COLORREF color) {
  Fill(dc, rc.left, rc.top, rc.right, rc.bottom, color);
}

void Fill(HDC dc, int l, int t, int r, int b, COLORREF color) {
  if (r <= l || b <= t) return;
  HBRUSH br = CreateSolidBrush(color);
  RECT rc{l, t, r, b};
  ::FillRect(dc, &rc, br);
  DeleteObject(br);
}

void FillCircle(HDC dc, int cx, int cy, int radius, COLORREF color) {
  HBRUSH br = CreateSolidBrush(color);
  HGDIOBJ oldBr = SelectObject(dc, br);
  HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
  Ellipse(dc, cx - radius, cy - radius, cx + radius, cy + radius);
  SelectObject(dc, oldPen);
  SelectObject(dc, oldBr);
  DeleteObject(br);
}

void Frame(HDC dc, const RECT& rc, COLORREF color, int width) {
  HBRUSH br = CreateSolidBrush(color);
  RECT r = rc;
  for (int i = 0; i < width; ++i) {
    ::FrameRect(dc, &r, br);
    InflateRect(&r, -1, -1);
    if (r.right <= r.left || r.bottom <= r.top) break;
  }
  DeleteObject(br);
}

void HLine(HDC dc, int x1, int x2, int y, COLORREF color) {
  Fill(dc, x1, y, x2, y + 1, color);
}

void VLine(HDC dc, int x, int y1, int y2, COLORREF color) {
  Fill(dc, x, y1, x + 1, y2, color);
}

static HRGN MakeRoundRegion(const RECT& rc, int radius) {
  int w = rc.right - rc.left, h = rc.bottom - rc.top;
  int d = radius * 2;
  if (d > w) d = w;
  if (d > h) d = h;
  return CreateRoundRectRgn(rc.left, rc.top, rc.right + 1, rc.bottom + 1, d, d);
}

void RoundRect(HDC dc, const RECT& rc, int radius, COLORREF fill,
               COLORREF border, int borderWidth) {
  HRGN rgn = MakeRoundRegion(rc, radius);
  HBRUSH br = CreateSolidBrush(fill);
  FillRgn(dc, rgn, br);
  DeleteObject(br);
  if (border != CLR_INVALID && borderWidth > 0) {
    HBRUSH bbr = CreateSolidBrush(border);
    FrameRgn(dc, rgn, bbr, borderWidth, borderWidth);
    DeleteObject(bbr);
  }
  DeleteObject(rgn);
}

void RoundRectOutline(HDC dc, const RECT& rc, int radius, COLORREF border,
                      int borderWidth) {
  HRGN rgn = MakeRoundRegion(rc, radius);
  HBRUSH bbr = CreateSolidBrush(border);
  FrameRgn(dc, rgn, bbr, borderWidth, borderWidth);
  DeleteObject(bbr);
  DeleteObject(rgn);
}

void Text(HDC dc, const RECT& rc, const std::wstring& s, COLORREF color,
          HFONT font, UINT flags) {
  HGDIOBJ oldFont = SelectObject(dc, font ? font : g.fontUI);
  SetTextColor(dc, color);
  SetBkMode(dc, TRANSPARENT);
  RECT r = rc;
  DrawTextW(dc, s.c_str(), (int)s.size(), &r, flags | DT_NOPREFIX);
  SelectObject(dc, oldFont);
}

void TextAt(HDC dc, int x, int y, const std::wstring& s, COLORREF color,
            HFONT font) {
  HGDIOBJ oldFont = SelectObject(dc, font ? font : g.fontUI);
  SetTextColor(dc, color);
  SetBkMode(dc, TRANSPARENT);
  TextOutW(dc, x, y, s.c_str(), (int)s.size());
  SelectObject(dc, oldFont);
}

SIZE Measure(HDC dc, const std::wstring& s, HFONT font) {
  HGDIOBJ oldFont = SelectObject(dc, font ? font : g.fontUI);
  SIZE sz{};
  GetTextExtentPoint32W(dc, s.c_str(), (int)s.size(), &sz);
  SelectObject(dc, oldFont);
  return sz;
}

void AlphaFill(HDC dc, const RECT& rc, COLORREF color, BYTE alpha) {
  if (rc.right <= rc.left || rc.bottom <= rc.top || alpha == 0) return;
  // Cache a tiny 32bpp premultiplied source so repeated highlight rectangles
  // are cheap.
  static HBITMAP s_bmp = nullptr;
  static HDC s_dc = nullptr;
  static HGDIOBJ s_old = nullptr;
  static COLORREF s_color = CLR_INVALID;
  static BYTE s_alpha = 0;
  if (!s_bmp) {
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = 8;
    bi.bmiHeader.biHeight = -8;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    s_bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    s_dc = CreateCompatibleDC(nullptr);
    s_old = SelectObject(s_dc, s_bmp);
    s_color = CLR_INVALID;
  }
  if (s_color != color || s_alpha != alpha) {
    BITMAP bm{};
    GetObjectW(s_bmp, sizeof(bm), &bm);
    BYTE* p = (BYTE*)bm.bmBits;
    BYTE r = (BYTE)(GetRValue(color) * alpha / 255);
    BYTE gch = (BYTE)(GetGValue(color) * alpha / 255);
    BYTE b = (BYTE)(GetBValue(color) * alpha / 255);
    for (int i = 0; i < 8 * 8; ++i) {
      p[i * 4 + 0] = b;
      p[i * 4 + 1] = gch;
      p[i * 4 + 2] = r;
      p[i * 4 + 3] = alpha;
    }
    s_color = color;
    s_alpha = alpha;
  }
  BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
  AlphaBlend(dc, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, s_dc,
             0, 0, 8, 8, bf);
}

void DrawDropShadow(HDC dc, const RECT& page, int spread, BYTE baseAlpha) {
  for (int i = spread; i >= 1; --i) {
    RECT r = page;
    InflateRect(&r, i, i);
    r.top += 2;
    BYTE a = (BYTE)(baseAlpha * (double)(spread - i + 1) / (spread * 2.0));
    ui::AlphaFill(dc, r, RGB(0x5A, 0x62, 0x70), (BYTE)std::max<int>(6, a));
  }
}

HDC Buffer::Begin(HWND hwnd, int width, int height) {
  if (width <= 0) width = 1;
  if (height <= 0) height = 1;
  if (w_ != width || h_ != height || !mem_) {
    Release();
    HDC wdc = GetDC(hwnd);
    mem_ = CreateCompatibleDC(wdc);
    bmp_ = CreateCompatibleBitmap(wdc, width, height);
    old_ = SelectObject(mem_, bmp_);
    ReleaseDC(hwnd, wdc);
    w_ = width;
    h_ = height;
  }
  SetBkMode(mem_, TRANSPARENT);
  return mem_;
}

void Buffer::End(HDC target, int width, int height) {
  if (mem_ && target) BitBlt(target, 0, 0, width, height, mem_, 0, 0, SRCCOPY);
}

void Buffer::EndRect(HDC target, const RECT& rc) {
  if (!mem_ || !target) return;
  int w = rc.right - rc.left;
  int h = rc.bottom - rc.top;
  if (w <= 0 || h <= 0) return;
  BitBlt(target, rc.left, rc.top, w, h, mem_, rc.left, rc.top, SRCCOPY);
}

void Buffer::Release() {
  if (mem_) {
    if (old_) SelectObject(mem_, old_);
    if (bmp_) DeleteObject(bmp_);
    DeleteDC(mem_);
    mem_ = nullptr;
    bmp_ = nullptr;
    old_ = nullptr;
    w_ = h_ = 0;
  }
}

void InitCommonControlsOnce() {
  static bool done = false;
  if (done) return;
  INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES |
                                             ICC_WIN95_CLASSES};
  InitCommonControlsEx(&icc);
  done = true;
}

void AddTooltip(HWND owner, HWND tool, const std::wstring& text) {
  static HWND s_tip = nullptr;
  if (!s_tip) {
    s_tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                            WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                            CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                            CW_USEDEFAULT, owner, nullptr,
                            (HINSTANCE)GetWindowLongPtrW(owner, GWLP_HINSTANCE),
                            nullptr);
    if (!s_tip) return;
    SetWindowPos(s_tip, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  }
  TOOLINFOW ti{};
  ti.cbSize = sizeof(ti);
  ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
  ti.hwnd = owner;
  ti.uId = (UINT_PTR)tool;
  ti.lpszText = (LPWSTR)text.c_str();
  SendMessageW(s_tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
}

}  // namespace ui
