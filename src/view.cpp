#include "view.h"

#include <cstdio>
#include <functional>

#include "messages.h"

namespace {

const wchar_t* kViewClass = L"JfzPdfView";
const UINT_PTR kZoomTimer = 1;

int ClientWidth(HWND hwnd) {
  RECT rc;
  GetClientRect(hwnd, &rc);
  return rc.right - rc.left;
}

int ClientHeight(HWND hwnd) {
  RECT rc;
  GetClientRect(hwnd, &rc);
  return rc.bottom - rc.top;
}

std::wstring NormalizeClipboardText(const std::wstring& in) {
  std::wstring out;
  out.reserve(in.size() + 16);
  for (size_t i = 0; i < in.size(); ++i) {
    wchar_t c = in[i];
    if (c == L'\r') {
      if (i + 1 < in.size() && in[i + 1] == L'\n') ++i;
      out += L"\r\n";
    } else if (c == L'\n') {
      out += L"\r\n";
    } else if (c == L'\t') {
      out += L"    ";
    } else {
      out += c;
    }
  }
  return out;
}

}  // namespace

PdfView::PdfView() = default;

PdfView::~PdfView() {
  StopSearch();
  if (fontBig_) DeleteObject(fontBig_);
}

ATOM PdfView::RegisterClass(HINSTANCE instance) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
  wc.lpfnWndProc = &PdfView::WndProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kViewClass;
  wc.hIcon = nullptr;
  return RegisterClassExW(&wc);
}

HWND PdfView::Create(HWND parent, int id) {
  parent_ = parent;
  hwnd_ = CreateWindowExW(
      0, kViewClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN |
                               WS_VSCROLL | WS_HSCROLL,
      0, 0, 100, 100, parent, (HMENU)(INT_PTR)id,
      (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE), this);
  if (hwnd_) {
    cursorHand_ = LoadCursorW(nullptr, IDC_HAND);
    cursorArrow_ = LoadCursorW(nullptr, IDC_ARROW);
    cursorIBeam_ = LoadCursorW(nullptr, IDC_IBEAM);
  }
  return hwnd_;
}

LRESULT CALLBACK PdfView::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  PdfView* self = reinterpret_cast<PdfView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    self = reinterpret_cast<PdfView*>(cs->lpCreateParams);
    if (self) {
      self->hwnd_ = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    }
  }
  if (self) return self->HandleMessage(msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void PdfView::SetDocument(PdfDocument* doc, PageRenderer* renderer) {
  StopSearch();
  doc_ = doc;
  renderer_ = renderer;
  layoutDirty_ = true;
  selPage_ = -1;
  selAnchor_ = selCaret_ = -1;
  hoverPage_ = -1;
  hoverLink_ = -1;
  hoverLinks_.clear();
  {
    std::lock_guard<std::mutex> lock(searchMutex_);
    matches_.clear();
    matchIndex_ = -1;
    query_.clear();
  }
}

void PdfView::OnDocumentOpened() {
  currentPage_ = 0;
  rotation_ = 0;
  continuous_ = true;
  scrollX_ = scrollY_ = 0;
  selPage_ = -1;
  selAnchor_ = selCaret_ = -1;
  hoverPage_ = -1;
  hoverLink_ = -1;
  layoutDirty_ = true;
  FitWidth();
  GoToPage(0, false);
}

void PdfView::OnDocumentClosed() {
  StopSearch();
  layout_.clear();
  contentW_ = contentH_ = 0;
  selPage_ = -1;
  currentPage_ = 0;
  scrollX_ = scrollY_ = 0;
  layoutDirty_ = true;
  Invalidate();
  NotifyState();
}

PdfView::ViewSnapshot PdfView::CaptureState() const {
  ViewSnapshot s;
  s.zoom = zoom_;
  s.rotation = rotation_;
  s.continuous = continuous_;
  s.page = HasDocument() ? CurrentPage() : currentPage_;
  s.scrollX = scrollX_;
  s.scrollY = scrollY_;
  return s;
}

void PdfView::ApplyState(const ViewSnapshot& state) {
  if (!HasDocument()) return;
  zoom_ = ClampDouble(state.zoom, 0.10, 8.0);
  rotation_ = ((state.rotation % 360) + 360) % 360;
  continuous_ = state.continuous;
  currentPage_ = ClampInt(state.page, 0, std::max(0, PageCount() - 1));
  scrollX_ = state.scrollX;
  scrollY_ = state.scrollY;
  selPage_ = -1;
  selAnchor_ = selCaret_ = -1;
  layoutDirty_ = true;
  ComputeLayout();
  UpdateScrollBars();
  lastZoomTick_ = GetTickCount();
  SetTimer(hwnd_, kZoomTimer, 180, nullptr);
  Invalidate();
}

void PdfView::SetRecentFiles(const std::vector<std::wstring>& files) {
  recentFiles_ = files;
  recentRects_.clear();
  hoverRecent_ = -1;
  if (!HasDocument()) Invalidate();
}

void PdfView::OnDpiChanged() {
  if (fontBig_) {
    DeleteObject(fontBig_);
    fontBig_ = nullptr;
  }
  layoutDirty_ = true;
  ComputeLayout();
  UpdateScrollBars();
  Invalidate();
}

int PdfView::PageCount() const {
  return (doc_ && doc_->IsOpen()) ? doc_->PageCount() : 0;
}

int PdfView::PageWidthPx(int page) const {
  PdfPageSize ps = doc_->PageSize(page);
  bool swap = (rotation_ % 180) != 0;
  double w = swap ? ps.h : ps.w;
  int px = (int)std::lround(w * Scale());
  return std::max(1, px);
}

int PdfView::PageHeightPx(int page) const {
  PdfPageSize ps = doc_->PageSize(page);
  bool swap = (rotation_ % 180) != 0;
  double h = swap ? ps.w : ps.h;
  int py = (int)std::lround(h * Scale());
  return std::max(1, py);
}

void PdfView::ComputeLayout() {
  layout_.clear();
  int n = PageCount();
  offsetX_ = 0;
  offsetY_ = 0;
  if (n == 0) {
    contentW_ = contentH_ = 0;
    layoutDirty_ = false;
    return;
  }

  const int margin = ui::D(16);
  const int gap = ui::D(16);
  layout_.assign((size_t)n, PageLayout{});

  if (continuous_) {
    int y = margin;
    int maxW = 0;
    for (int i = 0; i < n; ++i) {
      int w = PageWidthPx(i);
      int h = PageHeightPx(i);
      layout_[i].x = 0;
      layout_[i].y = y;
      layout_[i].w = w;
      layout_[i].h = h;
      maxW = std::max(maxW, w);
      y += h + gap;
    }
    for (int i = 0; i < n; ++i) layout_[i].x = (maxW - layout_[i].w) / 2;
    contentW_ = maxW + margin * 2;
    contentH_ = y - gap + margin;
  } else {
    int page = ClampInt(currentPage_, 0, n - 1);
    currentPage_ = page;
    int w = PageWidthPx(page);
    int h = PageHeightPx(page);
    layout_[page].x = 0;
    layout_[page].y = margin;
    layout_[page].w = w;
    layout_[page].h = h;
    contentW_ = w + margin * 2;
    contentH_ = h + margin * 2;
  }

  int cw = ClientWidth(hwnd_);
  if (cw > contentW_) offsetX_ = (cw - contentW_) / 2;
  layoutDirty_ = false;

  int maxScrollX = std::max(0, contentW_ - cw);
  int maxScrollY = std::max(0, contentH_ - ClientHeight(hwnd_));
  scrollX_ = ClampInt(scrollX_, 0, maxScrollX);
  scrollY_ = ClampInt(scrollY_, 0, maxScrollY);
}

void PdfView::UpdateScrollBars() {
  if (!hwnd_) return;
  int cw = ClientWidth(hwnd_);
  int ch = ClientHeight(hwnd_);
  bool needV = contentH_ > ch + 1;
  bool needH = contentW_ > cw + 1;
  for (int pass = 0; pass < 2; ++pass) {
    // ShowScrollBar() is expensive and can redraw the non-client frame; only
    // call it when the visibility actually changes.
    if (needV != vScrollShown_) {
      ShowScrollBar(hwnd_, SB_VERT, needV);
      vScrollShown_ = needV;
    }
    if (needH != hScrollShown_) {
      ShowScrollBar(hwnd_, SB_HORZ, needH);
      hScrollShown_ = needH;
    }
    cw = ClientWidth(hwnd_);
    ch = ClientHeight(hwnd_);
    bool nv = contentH_ > ch + 1;
    bool nh = contentW_ > cw + 1;
    if (nv == needV && nh == needH) break;
    needV = nv;
    needH = nh;
  }
  scrollX_ = ClampInt(scrollX_, 0, std::max(0, contentW_ - cw));
  scrollY_ = ClampInt(scrollY_, 0, std::max(0, contentH_ - ch));

  SCROLLINFO si{};
  si.cbSize = sizeof(si);
  si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
  si.nMin = 0;
  si.nMax = std::max(0, contentH_ - 1);
  si.nPage = (UINT)std::max(1, ch);
  si.nPos = scrollY_;
  SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);

  SCROLLINFO sh{};
  sh.cbSize = sizeof(sh);
  sh.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
  sh.nMin = 0;
  sh.nMax = std::max(0, contentW_ - 1);
  sh.nPage = (UINT)std::max(1, cw);
  sh.nPos = scrollX_;
  SetScrollInfo(hwnd_, SB_HORZ, &sh, TRUE);

  if (contentW_ <= cw) offsetX_ = (cw - contentW_) / 2;
}

void PdfView::NotifyState() {
  if (onStateChanged) onStateChanged();
}

void PdfView::InvalidatePage(int page) {
  if (!hwnd_ || page < 0 || page >= (int)layout_.size()) return;
  if (layoutDirty_) return;  // a full repaint is pending anyway
  RECT r = PageRectOnScreen(page);
  if (r.right <= r.left || r.bottom <= r.top) return;
  RECT client;
  GetClientRect(hwnd_, &client);
  InflateRect(&r, ui::D(6), ui::D(6));
  if (!IntersectRect(&r, &r, &client)) return;
  InvalidateRect(hwnd_, &r, FALSE);
}

bool PdfView::ScaleMilliMatches(int scaleMilli) const {
  int current = (int)std::lround(Scale() * 1000.0);
  return std::abs(current - scaleMilli) <= 2;
}

void PdfView::RefreshLayout() {
  layoutDirty_ = true;
  ComputeLayout();
  UpdateScrollBars();
  Invalidate();
}

// ---------------------------------------------------------------- commands
void PdfView::GoToPage(int page, bool center) {
  int n = PageCount();
  if (n <= 0) return;
  page = ClampInt(page, 0, n - 1);
  currentPage_ = page;
  if (!continuous_) layoutDirty_ = true;
  if (layoutDirty_) ComputeLayout();
  if (page < (int)layout_.size()) {
    const PageLayout& l = layout_[page];
    int target;
    if (center && l.h < ClientHeight(hwnd_))
      target = l.y - (ClientHeight(hwnd_) - l.h) / 2;
    else
      target = l.y - ui::D(10);
    scrollY_ = std::max(0, target);
  }
  UpdateScrollBars();
  Invalidate();
  NotifyState();
}

void PdfView::NextPage() {
  if (!HasDocument()) return;
  GoToPage(CurrentPage() + 1);
}

void PdfView::PrevPage() {
  if (!HasDocument()) return;
  GoToPage(CurrentPage() - 1);
}

void PdfView::FirstPage() {
  if (!HasDocument()) return;
  GoToPage(0);
}

void PdfView::LastPage() {
  if (!HasDocument()) return;
  GoToPage(PageCount() - 1);
}

void PdfView::SetZoom(double zoom, bool keepCenter) {
  POINT pt{ClientWidth(hwnd_) / 2, ClientHeight(hwnd_) / 2};
  ZoomAtPoint(zoom, pt);
}

void PdfView::ZoomAtPoint(double zoom, POINT clientPoint) {
  zoom = ClampDouble(zoom, 0.10, 8.0);
  if (std::fabs(zoom - zoom_) < 0.0005) return;
  double oldScale = Scale();
  double contentX = clientPoint.x - offsetX_ + scrollX_;
  double contentY = clientPoint.y + scrollY_;
  zoom_ = zoom;
  layoutDirty_ = true;
  ComputeLayout();
  double ratio = Scale() / oldScale;
  scrollX_ = (int)std::lround(contentX * ratio - clientPoint.x + offsetX_);
  scrollY_ = (int)std::lround(contentY * ratio - clientPoint.y);
  UpdateScrollBars();
  lastZoomTick_ = GetTickCount();
  SetTimer(hwnd_, kZoomTimer, 180, nullptr);
  Invalidate();
  NotifyState();
}

void PdfView::ZoomIn() { SetZoom(zoom_ * 1.25); }
void PdfView::ZoomOut() { SetZoom(zoom_ / 1.25); }

void PdfView::FitWidth() {
  int n = PageCount();
  if (n == 0) return;
  double maxW = 0;
  for (int i = 0; i < n; ++i) {
    PdfPageSize ps = doc_->PageSize(i);
    bool swap = (rotation_ % 180) != 0;
    maxW = std::max(maxW, swap ? ps.h : ps.w);
  }
  if (maxW <= 0) return;
  int avail = ClientWidth(hwnd_) - ui::D(16) * 2 - ui::D(22);
  avail = std::max(ui::D(160), avail);
  double zoom = (avail * 72.0) / (ui::g.dpi * maxW);
  zoom_ = ClampDouble(zoom, 0.10, 8.0);
  layoutDirty_ = true;
  ComputeLayout();
  scrollX_ = 0;
  UpdateScrollBars();
  SetTimer(hwnd_, kZoomTimer, 180, nullptr);
  lastZoomTick_ = GetTickCount();
  Invalidate();
  NotifyState();
}

void PdfView::FitPage() {
  int n = PageCount();
  if (n == 0) return;
  int page = ClampInt(CurrentPage(), 0, n - 1);
  PdfPageSize ps = doc_->PageSize(page);
  bool swap = (rotation_ % 180) != 0;
  double w = swap ? ps.h : ps.w;
  double h = swap ? ps.w : ps.h;
  int availW = ClientWidth(hwnd_) - ui::D(16) * 2 - ui::D(22);
  int availH = ClientHeight(hwnd_) - ui::D(16) * 2 - ui::D(8);
  availW = std::max(ui::D(120), availW);
  availH = std::max(ui::D(120), availH);
  double zoomW = (availW * 72.0) / (ui::g.dpi * w);
  double zoomH = (availH * 72.0) / (ui::g.dpi * h);
  zoom_ = ClampDouble(std::min(zoomW, zoomH), 0.10, 8.0);
  layoutDirty_ = true;
  ComputeLayout();
  scrollX_ = 0;
  UpdateScrollBars();
  GoToPage(page, true);
  SetTimer(hwnd_, kZoomTimer, 180, nullptr);
  lastZoomTick_ = GetTickCount();
  Invalidate();
  NotifyState();
}

void PdfView::ActualSize() { SetZoom(1.0); }

void PdfView::RotateCW() {
  rotation_ = (rotation_ + 90) % 360;
  layoutDirty_ = true;
  ComputeLayout();
  UpdateScrollBars();
  GoToPage(CurrentPage(), true);
  Invalidate();
  NotifyState();
}

void PdfView::RotateCCW() {
  rotation_ = (rotation_ + 270) % 360;
  layoutDirty_ = true;
  ComputeLayout();
  UpdateScrollBars();
  GoToPage(CurrentPage(), true);
  Invalidate();
  NotifyState();
}

void PdfView::SetContinuous(bool on) {
  if (continuous_ == on) return;
  int page = CurrentPage();
  continuous_ = on;
  currentPage_ = page;
  layoutDirty_ = true;
  ComputeLayout();
  GoToPage(page, true);
  Invalidate();
  NotifyState();
}

int PdfView::CurrentPage() const {
  if (!HasDocument()) return 0;
  if (!continuous_) return currentPage_;
  int n = (int)layout_.size();
  if (n == 0) return 0;
  int probe = scrollY_ + std::max(ui::D(8), ClientHeight(hwnd_) / 8);
  int best = 0;
  for (int i = 0; i < n; ++i) {
    if (layout_[i].y <= probe) best = i;
  }
  return ClampInt(best, 0, PageCount() - 1);
}

int PdfView::PageIndexAtScroll() const { return CurrentPage(); }

void PdfView::ScrollBy(int dxPx, int dyPx) {
  if (!HasDocument()) return;
  scrollX_ += dxPx;
  scrollY_ += dyPx;
  UpdateScrollBars();
  Invalidate();
  NotifyState();
}

// ---------------------------------------------------------------- rendering
RECT PdfView::PageRectOnScreen(int page) const {
  RECT rc{0, 0, 0, 0};
  if (page < 0 || page >= (int)layout_.size()) return rc;
  const PageLayout& l = layout_[page];
  rc.left = l.x - scrollX_ + offsetX_;
  rc.top = l.y - scrollY_;
  rc.right = rc.left + l.w;
  rc.bottom = rc.top + l.h;
  return rc;
}

void PdfView::Paint() {
  PAINTSTRUCT ps{};
  HDC dc = BeginPaint(hwnd_, &ps);
  RECT client;
  GetClientRect(hwnd_, &client);
  int cw = client.right, ch = client.bottom;
  if (cw <= 0 || ch <= 0) {
    EndPaint(hwnd_, &ps);
    return;
  }

  if (layoutDirty_) ComputeLayout();

  HDC mem = buffer_.Begin(hwnd_, cw, ch);
  ui::Fill(mem, client, ui::kCanvas);

  if (!HasDocument()) {
    PaintWelcome(mem, client);
    buffer_.End(dc, cw, ch);
    EndPaint(hwnd_, &ps);
    return;
  }

  int n = (int)layout_.size();
  for (int i = 0; i < n; ++i) {
    const PageLayout& l = layout_[i];
    if (l.w <= 0 || l.h <= 0) continue;
    RECT r = PageRectOnScreen(i);
    if (r.bottom < -ui::D(8) || r.top > ch + ui::D(8) || r.right < -ui::D(8) ||
        r.left > cw + ui::D(8))
      continue;
    PaintPage(mem, i, l, client);
  }

  buffer_.End(dc, cw, ch);
  EndPaint(hwnd_, &ps);

  if (GetTickCount() - lastZoomTick_ > 160) RequestVisible();
}

void PdfView::PaintPage(HDC dc, int page, const PageLayout& layout,
                        const RECT& client) {
  (void)client;
  RECT r = PageRectOnScreen(page);
  if (r.right <= r.left || r.bottom <= r.top) return;
  int w = r.right - r.left;
  int h = r.bottom - r.top;

  RenderKey key;
  key.page = page;
  key.rotation = rotation_;
  key.scaleMilli = (int)std::lround(Scale() * 1000.0);
  key.gen = renderer_ ? renderer_->Generation() : 0;

  HBITMAP bmp = nullptr;
  int bw = 0, bh = 0;
  bool exact = false;
  if (renderer_) exact = renderer_->Get(key, &bmp, &bw, &bh);
  bool have = exact;
  if (!have && renderer_) {
    int found = 0;
    have = renderer_->GetClosest(page, rotation_, key.scaleMilli, &bmp, &bw,
                                 &bh, &found);
  }

  ui::DrawDropShadow(dc, r, ui::D(4), 70);

  if (have && bmp && bw > 0 && bh > 0) {
    HDC src = CreateCompatibleDC(dc);
    HGDIOBJ old = SelectObject(src, bmp);
    if (bw == w && bh == h) {
      BitBlt(dc, r.left, r.top, w, h, src, 0, 0, SRCCOPY);
    } else {
      SetStretchBltMode(dc, HALFTONE);
      SetBrushOrgEx(dc, 0, 0, nullptr);
      StretchBlt(dc, r.left, r.top, w, h, src, 0, 0, bw, bh, SRCCOPY);
    }
    SelectObject(src, old);
    DeleteDC(src);
    if (!exact) {
      // A stale scale is shown while the sharp version renders; no overlay.
    }
  } else {
    ui::Fill(dc, r, ui::kPage);
    ui::Frame(dc, r, ui::kBorder);
    std::wstring msg = L"正在渲染…";
    SIZE sz = ui::Measure(dc, msg, ui::g.fontUI);
    ui::Text(dc, r, msg, ui::kTextFaint, ui::g.fontUI,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    (void)sz;
  }

  ui::Frame(dc, r, ui::kBorder);

  // ---- text selection ----
  if (selPage_ == page && selAnchor_ >= 0 && selCaret_ >= 0 &&
      selAnchor_ != selCaret_) {
    int start = std::min(selAnchor_, selCaret_);
    int count = std::abs(selCaret_ - selAnchor_) + 1;
    auto rects = doc_->TextRects(page, start, count);
    for (const auto& fr : rects) {
      int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
      if (!doc_->PageToDevice(page, rotation_, w, h, fr.left, fr.top, &x1, &y1))
        continue;
      if (!doc_->PageToDevice(page, rotation_, w, h, fr.right, fr.bottom, &x2,
                              &y2))
        continue;
      RECT rc{r.left + std::min(x1, x2), r.top + std::min(y1, y2),
              r.left + std::max(x1, x2) + 1, r.top + std::max(y1, y2) + 1};
      ui::AlphaFill(dc, rc, ui::kSelectionFill, 120);
    }
  }

  // ---- find highlights ----
  std::vector<Match> snapshot;
  {
    std::lock_guard<std::mutex> lock(searchMutex_);
    if (!matches_.empty()) snapshot = matches_;
  }
  if (!snapshot.empty()) {
    int drawn = 0;
    for (size_t i = 0; i < snapshot.size() && drawn < 400; ++i) {
      const Match& m = snapshot[i];
      if (m.page != page) continue;
      auto rects = doc_->TextRects(page, m.start, m.count);
      COLORREF color = ((int)i == matchIndex_) ? ui::kFindCurrent : ui::kFindFill;
      BYTE alpha = ((int)i == matchIndex_) ? 90 : 70;
      for (const auto& fr : rects) {
        int x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        if (!doc_->PageToDevice(page, rotation_, w, h, fr.left, fr.top, &x1, &y1))
          continue;
        if (!doc_->PageToDevice(page, rotation_, w, h, fr.right, fr.bottom, &x2,
                                &y2))
          continue;
        RECT rc{r.left + std::min(x1, x2), r.top + std::min(y1, y2),
                r.left + std::max(x1, x2) + 1, r.top + std::max(y1, y2) + 1};
        ui::AlphaFill(dc, rc, color, alpha);
      }
    }
  }
}

void PdfView::RequestVisible() {
  if (!renderer_ || !HasDocument()) return;
  int n = (int)layout_.size();
  int ch = ClientHeight(hwnd_);
  int cw = ClientWidth(hwnd_);
  int scaleMilli = (int)std::lround(Scale() * 1000.0);
  int gen = renderer_->Generation();

  // Determine the range of pages that intersects the viewport, then request
  // that range plus a small margin. Prefetching both directions keeps fast
  // wheel scrolling from showing half-rendered pages ("flashing" content).
  int first = -1, last = -1;
  for (int i = 0; i < n; ++i) {
    if (layout_[i].w <= 0) continue;
    RECT r = PageRectOnScreen(i);
    if (r.bottom < -ch || r.top > ch * 2) continue;
    if (r.right < -cw || r.left > cw * 2) continue;
    if (first < 0) first = i;
    last = i;
  }
  if (first < 0) return;

  first = std::max(0, first - 1);
  last = std::min(n - 1, last + 2);

  std::vector<RenderKey> keys;
  for (int i = first; i <= last; ++i) {
    if (layout_[i].w <= 0) continue;
    RenderKey k;
    k.page = i;
    k.rotation = rotation_;
    k.scaleMilli = scaleMilli;
    k.gen = gen;
    keys.push_back(k);
  }
  if (!keys.empty()) renderer_->Request(keys);
}

void PdfView::PaintWelcome(HDC dc, const RECT& client) {
  int cx = client.right / 2;
  int cy = client.bottom / 2;
  HDC tmp = dc;
  if (!fontBig_) {
    LOGFONTW lf{};
    lf.lfHeight = -ui::D(30);
    lf.lfWeight = FW_SEMIBOLD;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcscpy_s(lf.lfFaceName, L"Microsoft YaHei UI");
    fontBig_ = CreateFontIndirectW(&lf);
  }

  int iconW = ui::D(76), iconH = ui::D(96);
  RECT icon{cx - iconW / 2, cy - ui::D(120), cx + iconW / 2,
            cy - ui::D(120) + iconH};
  ui::RoundRect(tmp, icon, ui::D(6), RGB(255, 255, 255), ui::kBorder, 1);
  RECT stripe{icon.left + ui::D(14), icon.top + ui::D(50), icon.right - ui::D(14),
              icon.top + ui::D(56)};
  ui::Fill(tmp, stripe, RGB(0xE8, 0xEC, 0xF2));
  RECT stripe2 = stripe;
  OffsetRect(&stripe2, 0, ui::D(12));
  ui::Fill(tmp, stripe2, RGB(0xE8, 0xEC, 0xF2));
  RECT stripe3 = stripe;
  OffsetRect(&stripe3, 0, ui::D(24));
  stripe3.right -= ui::D(14);
  ui::Fill(tmp, stripe3, RGB(0xE8, 0xEC, 0xF2));
  RECT badge{icon.left + ui::D(10), icon.bottom - ui::D(32),
             icon.right - ui::D(10), icon.bottom - ui::D(8)};
  ui::RoundRect(tmp, badge, ui::D(4), RGB(0xD9, 0x30, 0x2A), CLR_INVALID);
  ui::Text(tmp, badge, L"PDF", RGB(255, 255, 255), ui::g.fontBold,
           DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  RECT titleRc{cx - ui::D(300), icon.bottom + ui::D(24),
               cx + ui::D(300), icon.bottom + ui::D(24) + ui::D(44)};
  ui::Text(tmp, titleRc, L"JfzPdfReader", ui::kText, fontBig_,
           DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  RECT subRc{cx - ui::D(320), titleRc.bottom, cx + ui::D(320),
             titleRc.bottom + ui::D(26)};
  ui::Text(tmp, subRc, L"轻量 PDF 阅读器 · 基于 PDFium 渲染引擎",
           ui::kTextDim, ui::g.fontUI,
           DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  RECT btn = WelcomeButtonRect();
  COLORREF fill = welcomeHover_ ? ui::Blend(ui::kAccent, RGB(0, 0, 0), 0.08)
                                : ui::kAccent;
  ui::RoundRect(tmp, btn, ui::D(6), fill, CLR_INVALID);
  ui::Text(tmp, btn, L"打开 PDF 文件", RGB(255, 255, 255), ui::g.fontBold,
           DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  RECT hintRc{cx - ui::D(320), btn.bottom + ui::D(14), cx + ui::D(320),
              btn.bottom + ui::D(14) + ui::D(24)};
  ui::Text(tmp, hintRc, L"也可以把 PDF 文件拖到这里，或按 Ctrl+O", ui::kTextFaint,
           ui::g.fontSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

  // Recent files (the menu bar is gone, so the welcome page hosts the list).
  recentRects_.clear();
  if (!recentFiles_.empty()) {
    int availW = (int)client.right - ui::D(80);
    int rowW = std::min<int>(ui::D(460), std::max<int>(ui::D(200), availW));
    int rowH = ui::D(26);
    int y = hintRc.bottom + ui::D(16);
    RECT label{cx - rowW / 2, y, cx + rowW / 2, y + ui::D(22)};
    ui::Text(tmp, label, L"最近打开", ui::kTextFaint, ui::g.fontSmall,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    y += ui::D(24);
    int maxRows = std::max<int>(0, ((int)client.bottom - ui::D(12) - y) / rowH);
    int count = std::min<int>({static_cast<int>(recentFiles_.size()), 5, maxRows});
    for (int i = 0; i < count; ++i) {
      RECT row{cx - rowW / 2, y, cx + rowW / 2, y + rowH};
      if (i == hoverRecent_) ui::RoundRect(tmp, row, ui::D(4), ui::kHover, CLR_INVALID);
      RECT tr = row;
      tr.left += ui::D(10);
      tr.right -= ui::D(10);
      ui::Text(tmp, tr, recentFiles_[i], ui::kTextDim, ui::g.fontSmall,
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
      recentRects_.push_back(row);
      y += rowH;
    }
  }
}

RECT PdfView::WelcomeButtonRect() const {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int cx = rc.right / 2;
  int cy = rc.bottom / 2 - ui::D(120) + ui::D(96) + ui::D(24) + ui::D(44) +
           ui::D(26) + ui::D(18);
  int bw = ui::D(156), bh = ui::D(38);
  RECT btn{cx - bw / 2, cy, cx + bw / 2, cy + bh};
  return btn;
}

// ---------------------------------------------------------------- hit tests
bool PdfView::PageAtPoint(POINT pt, int* page, int* localX, int* localY) const {
  int n = (int)layout_.size();
  for (int i = 0; i < n; ++i) {
    RECT r = PageRectOnScreen(i);
    if (r.right <= r.left) continue;
    if (pt.x >= r.left && pt.x < r.right && pt.y >= r.top && pt.y < r.bottom) {
      if (page) *page = i;
      if (localX) *localX = pt.x - r.left;
      if (localY) *localY = pt.y - r.top;
      return true;
    }
  }
  return false;
}

bool PdfView::PointToPage(POINT pt, int* page, double* pageX, double* pageY,
                          int* localX, int* localY) const {
  int p = 0, lx = 0, ly = 0;
  if (!PageAtPoint(pt, &p, &lx, &ly)) return false;
  RECT r = PageRectOnScreen(p);
  int w = r.right - r.left, h = r.bottom - r.top;
  double px = 0, py = 0;
  if (!doc_->DeviceToPage(p, rotation_, w, h, pt.x - r.left, pt.y - r.top, &px,
                          &py))
    return false;
  if (page) *page = p;
  if (pageX) *pageX = px;
  if (pageY) *pageY = py;
  if (localX) *localX = lx;
  if (localY) *localY = ly;
  return true;
}

int PdfView::CharIndexAtPoint(POINT pt, int* page) {
  int p = 0;
  double px = 0, py = 0;
  if (!PointToPage(pt, &p, &px, &py, nullptr, nullptr)) return -1;
  if (page) *page = p;
  int idx = doc_->CharIndexAt(p, px, py);
  return idx;
}

// ---------------------------------------------------------------- mouse
void PdfView::OnMouseDown(UINT msg, int x, int y) {
  SetFocus(hwnd_);
  POINT pt{x, y};
  if (!HasDocument()) {
    RECT btn = WelcomeButtonRect();
    if (PtInRect(&btn, pt) && onOpenRequest) {
      onOpenRequest();
      return;
    }
    for (size_t i = 0; i < recentRects_.size(); ++i) {
      if (PtInRect(&recentRects_[i], pt)) {
        if (onOpenRecent) onOpenRecent((int)i);
        return;
      }
    }
    return;
  }

  int page = 0;
  double px = 0, py = 0;
  if (!PointToPage(pt, &page, &px, &py, nullptr, nullptr)) {
    ClearSelection();
    return;
  }

  if (msg == WM_LBUTTONDOWN && ActivateLinkAt(page, px, py)) return;

  int ci = doc_->CharIndexAt(page, px, py);
  if (ci < 0) {
    ClearSelection();
    return;
  }

  int oldPage = selPage_;
  selPage_ = page;
  if (oldPage != page) {
    selAnchor_ = ci;
    selCaret_ = ci;
  }

  if (msg == WM_LBUTTONDBLCLK) {
    selAnchor_ = ci;
    selCaret_ = ci;
    SelectWord(page, ci);
    selecting_ = false;
    Invalidate();
    return;
  }

  selAnchor_ = ci;
  selCaret_ = ci;
  selecting_ = true;
  SetCapture(hwnd_);
  Invalidate();
}

void PdfView::OnMouseMove(int x, int y, bool leftDown) {
  POINT pt{x, y};

  if (panning_) {
    scrollX_ = panScrollX_ - (x - panStart_.x);
    scrollY_ = panScrollY_ - (y - panStart_.y);
    UpdateScrollBars();
    Invalidate();
    return;
  }

  if (selecting_ && leftDown) {
    int page = 0;
    double px = 0, py = 0;
    if (!PointToPage(pt, &page, &px, &py, nullptr, nullptr)) {
      // Keep the last character when the pointer leaves the page.
      return;
    }
    if (page != selPage_) return;
    int ci = doc_->CharIndexAt(page, px, py);
    if (ci < 0) return;
    if (ci != selCaret_) {
      selCaret_ = ci;
      Invalidate();
    }
    return;
  }

  UpdateCursor(pt);
}

void PdfView::OnMouseUp(int x, int y) {
  (void)x;
  (void)y;
  if (selecting_) {
    selecting_ = false;
    ReleaseCapture();
    Invalidate();
  }
  if (panning_) {
    panning_ = false;
    ReleaseCapture();
    UpdateCursor(POINT{x, y});
  }
}

void PdfView::OnMouseWheel(int delta, int x, int y) {
  if (!HasDocument()) return;
  bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
  if (ctrl) {
    double factor = std::pow(1.15, delta / 120.0);
    ZoomAtPoint(zoom_ * factor, POINT{x, y});
    return;
  }
  int scroll = (int)std::lround(-delta / 120.0 * ui::D(84));
  scrollY_ += scroll;
  UpdateScrollBars();
  Invalidate();
  NotifyState();
}

void PdfView::OnKeyDown(WPARAM key) {
  bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
  bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
  if (ctrl) {
    if (key == 'C') {
      CopySelection();
      return;
    }
    if (key == 'A') {
      SelectAll();
      return;
    }
  }
  if (!HasDocument()) return;
  switch (key) {
    case VK_UP:
      ScrollBy(0, -ui::D(72));
      break;
    case VK_DOWN:
      ScrollBy(0, ui::D(72));
      break;
    case VK_LEFT:
      if (ctrl)
        ScrollBy(-ui::D(72), 0);
      else
        PrevPage();
      break;
    case VK_RIGHT:
      if (ctrl)
        ScrollBy(ui::D(72), 0);
      else
        NextPage();
      break;
    case VK_PRIOR:
      if (shift)
        ScrollBy(0, -ClientHeight(hwnd_) * 9 / 10);
      else
        PrevPage();
      break;
    case VK_NEXT:
      if (shift)
        ScrollBy(0, ClientHeight(hwnd_) * 9 / 10);
      else
        NextPage();
      break;
    case VK_HOME:
      FirstPage();
      break;
    case VK_END:
      LastPage();
      break;
    case VK_ADD:
    case VK_OEM_PLUS:
      ZoomIn();
      break;
    case VK_SUBTRACT:
    case VK_OEM_MINUS:
      ZoomOut();
      break;
    case VK_SPACE:
      if (shift)
        PrevPage();
      else
        NextPage();
      break;
    case VK_ESCAPE:
      ClearSelection();
      break;
    default:
      break;
  }
  (void)ctrl;
}

void PdfView::OnScroll(int bar, int code) {
  SCROLLINFO si{};
  si.cbSize = sizeof(si);
  si.fMask = SIF_ALL;
  GetScrollInfo(hwnd_, bar, &si);
  int pos = si.nPos;
  int line = ui::D(64);
  switch (code) {
    case SB_LINEUP:
      pos -= line;
      break;
    case SB_LINEDOWN:
      pos += line;
      break;
    case SB_PAGEUP:
      pos -= (int)std::max<int>(ui::D(40), si.nPage * 9 / 10);
      break;
    case SB_PAGEDOWN:
      pos += (int)std::max<int>(ui::D(40), si.nPage * 9 / 10);
      break;
    case SB_THUMBTRACK:
      pos = si.nTrackPos;
      break;
    case SB_TOP:
      pos = 0;
      break;
    case SB_BOTTOM:
      pos = si.nMax;
      break;
    default:
      return;
  }
  if (bar == SB_VERT)
    scrollY_ = pos;
  else
    scrollX_ = pos;
  UpdateScrollBars();
  Invalidate();
  NotifyState();
}

void PdfView::UpdateCursor(POINT pt) {
  if (!hwnd_) return;
  if (!HasDocument()) {
    RECT btn = WelcomeButtonRect();
    SetCursor(PtInRect(&btn, pt) ? cursorHand_ : cursorArrow_);
    return;
  }

  int page = 0;
  double px = 0, py = 0;
  if (!PointToPage(pt, &page, &px, &py, nullptr, nullptr)) {
    hoverPage_ = -1;
    hoverLink_ = -1;
    SetCursor(cursorArrow_);
    return;
  }

  if (hoverPage_ != page) {
    hoverPage_ = page;
    hoverLink_ = -1;
    hoverLinks_ = doc_->Links(page);
  }
  int found = -1;
  for (size_t i = 0; i < hoverLinks_.size(); ++i) {
    const auto& l = hoverLinks_[i];
    if (px >= l.left && px <= l.right && py >= l.top && py <= l.bottom) {
      found = (int)i;
      break;
    }
  }
  hoverLink_ = found;
  SetCursor(found >= 0 ? cursorHand_ : cursorIBeam_);
}

bool PdfView::ActivateLinkAt(int page, double pageX, double pageY) {
  auto links = doc_->Links(page);
  for (const auto& l : links) {
    if (pageX >= l.left && pageX <= l.right && pageY >= l.top &&
        pageY <= l.bottom) {
      if (l.destPage >= 0 && l.destPage < PageCount()) {
        GoToPage(l.destPage);
        return true;
      }
      if (!l.uri.empty() && onOpenUri) {
        onOpenUri(l.uri);
        return true;
      }
    }
  }
  return false;
}

// ---------------------------------------------------------------- selection
void PdfView::ClearSelection() {
  if (selPage_ < 0 && selAnchor_ < 0) return;
  selPage_ = -1;
  selAnchor_ = -1;
  selCaret_ = -1;
  Invalidate();
}

void PdfView::SelectWord(int page, int idx) {
  if (idx < 0) return;
  int total = doc_->CharCount(page);
  if (total <= 0) return;
  auto isWord = [&](int i) {
    if (i < 0 || i >= total) return false;
    std::wstring s = doc_->TextRange(page, i, 1);
    return !s.empty() && IsWordChar(s[0]);
  };
  if (!isWord(idx)) {
    selAnchor_ = idx;
    selCaret_ = idx;
    return;
  }
  int a = idx;
  int b = idx;
  int guard = 0;
  while (a > 0 && isWord(a - 1) && guard++ < 512) --a;
  guard = 0;
  while (b + 1 < total && isWord(b + 1) && guard++ < 512) ++b;
  selAnchor_ = a;
  selCaret_ = b;
  Invalidate();
}

void PdfView::SelectAll() {
  if (!HasDocument()) return;
  int page = CurrentPage();
  int total = doc_->CharCount(page);
  if (total <= 0) return;
  selPage_ = page;
  selAnchor_ = 0;
  selCaret_ = total - 1;
  Invalidate();
}

void PdfView::CopySelection() {
  if (!HasDocument()) return;
  int page = selPage_;
  int start = 0, count = 0;
  if (page >= 0 && selAnchor_ >= 0 && selCaret_ >= 0) {
    start = std::min(selAnchor_, selCaret_);
    count = std::abs(selCaret_ - selAnchor_) + 1;
  } else {
    page = CurrentPage();
    count = doc_->CharCount(page);
  }
  if (count <= 0) return;
  std::wstring text = doc_->TextRange(page, start, count);
  if (text.empty()) return;
  text = NormalizeClipboardText(text);

  if (OpenClipboard(hwnd_)) {
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
      void* dst = GlobalLock(mem);
      if (dst) {
        memcpy(dst, text.c_str(), bytes);
        GlobalUnlock(mem);
        SetClipboardData(CF_UNICODETEXT, mem);
      }
    }
    CloseClipboard();
  }
}

// ---------------------------------------------------------------- find
int PdfView::MatchCount() const {
  std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(searchMutex_));
  return (int)matches_.size();
}

int PdfView::MatchIndex() const { return matchIndex_; }

void PdfView::StartSearch(const std::wstring& text) {
  StopSearch();
  {
    std::lock_guard<std::mutex> lock(searchMutex_);
    query_ = text;
    matches_.clear();
    matchIndex_ = -1;
  }
  if (text.empty() || !HasDocument()) {
    Invalidate();
    NotifyState();
    return;
  }
  int gen = ++searchGen_;
  searching_ = true;
  std::thread old;
  if (searchThread_.joinable()) {
    old = std::move(searchThread_);
  }
  if (old.joinable()) old.join();
  searchThread_ = std::thread(&PdfView::RunSearch, this, text, gen);
  Invalidate();
}

void PdfView::StopSearch() {
  ++searchGen_;
  searching_ = false;
  if (searchThread_.joinable()) searchThread_.join();
}

void PdfView::RunSearch(std::wstring text, int gen) {
  int n = PageCount();
  for (int p = 0; p < n; ++p) {
    if (gen != searchGen_) return;
    if (!doc_ || !doc_->IsOpen()) return;
    auto hits = doc_->Search(p, text, 400);
    if (!hits.empty()) {
      {
        std::lock_guard<std::mutex> lock(searchMutex_);
        for (const auto& h : hits) {
          Match m;
          m.page = p;
          m.start = h.first;
          m.count = h.second;
          matches_.push_back(m);
        }
      }
      if (hwnd_) PostMessageW(hwnd_, WM_APP_SEARCH_PROGRESS, 0, 0);
    }
  }
  if (gen == searchGen_) {
    searching_ = false;
    if (hwnd_) PostMessageW(hwnd_, WM_APP_SEARCH_DONE, 0, 0);
  }
}

void PdfView::FindNext() {
  int total = MatchCount();
  if (total <= 0) return;
  matchIndex_ = (matchIndex_ + 1) % total;
  JumpToMatch(matchIndex_);
}

void PdfView::FindPrev() {
  int total = MatchCount();
  if (total <= 0) return;
  matchIndex_ = (matchIndex_ - 1 + total) % total;
  JumpToMatch(matchIndex_);
}

void PdfView::JumpToMatch(int index) {
  Match m;
  {
    std::lock_guard<std::mutex> lock(searchMutex_);
    if (index < 0 || index >= (int)matches_.size()) return;
    m = matches_[index];
  }
  GoToPage(m.page, false);
  auto rects = doc_->TextRects(m.page, m.start, m.count);
  if (!rects.empty()) {
    const FRect& fr = rects.front();
    CenterOnPagePoint(m.page, (fr.left + fr.right) / 2.0,
                      (fr.top + fr.bottom) / 2.0);
  }
  Invalidate();
  NotifyState();
}

void PdfView::CenterOnPagePoint(int page, double pageX, double pageY) {
  if (layoutDirty_) ComputeLayout();
  if (page < 0 || page >= (int)layout_.size()) return;
  const PageLayout& l = layout_[page];
  if (l.w <= 0) return;
  int dx = 0, dy = 0;
  if (!doc_->PageToDevice(page, rotation_, l.w, l.h, pageX, pageY, &dx, &dy))
    return;
  int contentX = l.x + dx;
  int contentY = l.y + dy;
  scrollY_ = contentY - ClientHeight(hwnd_) / 2;
  if (contentW_ > ClientWidth(hwnd_))
    scrollX_ = contentX - ClientWidth(hwnd_) / 2;
  UpdateScrollBars();
}

void PdfView::PostSearchDone() {
  int total = MatchCount();
  if (total > 0 && matchIndex_ < 0) {
    matchIndex_ = 0;
    JumpToMatch(0);
  }
  Invalidate();
  NotifyState();
}

void PdfView::FocusView() {
  if (hwnd_) SetFocus(hwnd_);
}

// ---------------------------------------------------------------- messages
LRESULT PdfView::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT:
      Paint();
      return 0;
    case WM_SIZE:
      layoutDirty_ = true;
      ComputeLayout();
      UpdateScrollBars();
      Invalidate();
      return 0;
    case WM_VSCROLL:
      OnScroll(SB_VERT, LOWORD(wp));
      return 0;
    case WM_HSCROLL:
      OnScroll(SB_HORZ, LOWORD(wp));
      return 0;
    case WM_MOUSEWHEEL: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd_, &pt);
      OnMouseWheel(GET_WHEEL_DELTA_WPARAM(wp), pt.x, pt.y);
      return 0;
    }
    case WM_LBUTTONDOWN:
      OnMouseDown(WM_LBUTTONDOWN, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
      return 0;
    case WM_LBUTTONDBLCLK:
      OnMouseDown(WM_LBUTTONDBLCLK, GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
      return 0;
    case WM_LBUTTONUP:
      OnMouseUp(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
      return 0;
    case WM_MBUTTONDOWN:
      panning_ = true;
      panStart_ = POINT{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      panScrollX_ = scrollX_;
      panScrollY_ = scrollY_;
      SetCapture(hwnd_);
      SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
      return 0;
    case WM_MBUTTONUP:
      if (panning_) {
        panning_ = false;
        ReleaseCapture();
      }
      return 0;
    case WM_MOUSEMOVE: {
      bool leftDown = (wp & MK_LBUTTON) != 0;
      if (!HasDocument()) {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        RECT btn = WelcomeButtonRect();
        bool btnHover = PtInRect(&btn, pt) != 0;
        int recent = -1;
        for (size_t i = 0; i < recentRects_.size(); ++i) {
          if (PtInRect(&recentRects_[i], pt)) {
            recent = (int)i;
            break;
          }
        }
        if (btnHover != welcomeHover_ || recent != hoverRecent_) {
          welcomeHover_ = btnHover;
          hoverRecent_ = recent;
          Invalidate();
        }
      }
      TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
      TrackMouseEvent(&tme);
      OnMouseMove(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), leftDown);
      return 0;
    }
    case WM_MOUSELEAVE:
      welcomeHover_ = false;
      hoverRecent_ = -1;
      hoverPage_ = -1;
      hoverLink_ = -1;
      Invalidate();
      return 0;
    case WM_SETCURSOR: {
      POINT pt;
      GetCursorPos(&pt);
      ScreenToClient(hwnd_, &pt);
      UpdateCursor(pt);
      return TRUE;
    }
    case WM_KEYDOWN:
      OnKeyDown(wp);
      return 0;
    case WM_GETDLGCODE:
      return DLGC_WANTARROWS | DLGC_WANTCHARS;
    case WM_TIMER:
      if (wp == kZoomTimer) {
        KillTimer(hwnd_, kZoomTimer);
        Invalidate();
        RequestVisible();
      }
      return 0;
    case WM_APP_SEARCH_PROGRESS:
      Invalidate();
      return 0;
    case WM_APP_SEARCH_DONE:
      PostSearchDone();
      return 0;
    case WM_SYSKEYDOWN:
    case WM_SYSCHAR:
      // Let the frame handle Alt+mnemonics for the menu bar.
      return SendMessageW(GetParent(hwnd_), msg, wp, lp);
    case WM_DROPFILES:
      return SendMessageW(GetParent(hwnd_), msg, wp, lp);
    case WM_DESTROY:
      StopSearch();
      buffer_.Release();
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}
