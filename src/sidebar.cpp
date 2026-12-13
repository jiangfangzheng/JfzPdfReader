#include "sidebar.h"

#include <functional>
#include <unordered_set>

namespace {
const wchar_t* kSidebarClass = L"JfzPdfSidebar";
const int kTabThumbs = 0;
const int kTabOutline = 1;

int ClampScroll(int value, int contentHeight, int viewHeight) {
  int maxScroll = std::max(0, contentHeight - viewHeight);
  return ClampInt(value, 0, maxScroll);
}
}  // namespace

Sidebar::~Sidebar() = default;

ATOM Sidebar::RegisterClass(HINSTANCE instance) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = &Sidebar::WndProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kSidebarClass;
  return RegisterClassExW(&wc);
}

HWND Sidebar::Create(HWND parent, int id) {
  hwnd_ = CreateWindowExW(
      0, kSidebarClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
      0, 0, 100, 100, parent, (HMENU)(INT_PTR)id,
      (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE), this);
  return hwnd_;
}

void Sidebar::SetDocument(PdfDocument* doc, PageRenderer* renderer) {
  doc_ = doc;
  renderer_ = renderer;
  currentPage_ = 0;
  scrollY_ = 0;
  hoverThumb_ = -1;
  hoverOutline_ = -1;
  thumbs_.clear();
  outline_.clear();
  visibleOutline_.clear();
  expanded_.clear();
  contentHeight_ = 0;
  OnDocumentChanged();
}

void Sidebar::OnDocumentChanged() {
  thumbs_.clear();
  outline_.clear();
  visibleOutline_.clear();
  expanded_.clear();
  scrollY_ = 0;
  if (doc_ && doc_->IsOpen()) {
    outline_ = doc_->Outline();
    expanded_.assign(outline_.size(), true);
    ComputeOutlineVisible();
  }
  ComputeThumbLayout();
  UpdateScrollBar();
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void Sidebar::SetCurrentPage(int page) {
  if (currentPage_ == page) return;
  currentPage_ = page;
  if (tab_ == kTabThumbs) {
    // Scroll the current thumbnail into view.
    if (page >= 0 && page < (int)thumbs_.size()) {
      RECT content = ContentRect();
      RECT r = thumbs_[page].rect;
      int viewH = content.bottom - content.top;
      if (r.top - scrollY_ < 0)
        scrollY_ = r.top;
      else if (r.bottom - scrollY_ > viewH)
        scrollY_ = r.bottom - viewH;
      UpdateScrollBar();
    }
  }
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void Sidebar::SetTab(int tab) {
  if (tab < 0 || tab > 1 || tab_ == tab) return;
  tab_ = tab;
  scrollY_ = 0;
  if (tab_ == kTabThumbs)
    ComputeThumbLayout();
  else
    ComputeOutlineVisible();
  UpdateScrollBar();
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void Sidebar::Refresh() { InvalidateRect(hwnd_, nullptr, FALSE); }

RECT Sidebar::TabRect(int index) const {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int w = (rc.right - rc.left) / 2;
  int top = ui::D(10);
  int height = ui::D(30);
  return RECT{rc.left + index * w + ui::D(10), top,
              rc.left + (index + 1) * w - ui::D(10), top + height};
}

RECT Sidebar::ContentRect() const {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int top = ui::D(10) + ui::D(30) + ui::D(10);
  return RECT{rc.left, top, rc.right, rc.bottom - ui::D(8)};
}

void Sidebar::ComputeThumbLayout() {
  thumbs_.clear();
  contentHeight_ = 0;
  int pageCount = (doc_ && doc_->IsOpen()) ? doc_->PageCount() : 0;
  if (pageCount == 0) return;

  RECT content = ContentRect();
  int viewW = content.right - content.left;
  int pad = ui::D(12);
  // Natural thumbnail width, but never wider than the panel (and not tiny).
  int baseW = std::min(ui::D(184), std::max(ui::D(60), viewW - pad * 2));
  int maxH = ui::D(520);
  int y = ui::D(10);
  thumbs_.reserve(pageCount);
  for (int i = 0; i < pageCount; ++i) {
    PdfPageSize ps = doc_->PageSize(i);
    // Keep the page's real aspect ratio: thumbnail height = width * (h / w).
    double aspect = (ps.w > 1.0 && ps.h > 1.0) ? ps.h / ps.w : 1.41421356;
    int w = baseW;
    int h = (int)std::lround(w * aspect);
    if (h > maxH) {
      h = maxH;
      w = std::max(ui::D(24), (int)std::lround(h / aspect));
    }
    if (h < 2) h = 2;
    int left = content.left + (viewW - w) / 2;
    ThumbItem item;
    item.thumb = RECT{left, content.top + y, left + w, content.top + y + h};
    item.rect = RECT{content.left + ui::D(4), content.top + y - ui::D(4),
                     content.right - ui::D(4),
                     content.top + y + h + ui::D(24)};
    thumbs_.push_back(item);
    y += h + ui::D(28);
  }
  contentHeight_ = y + ui::D(8);
}

void Sidebar::ComputeOutlineVisible() {
  visibleOutline_.clear();
  hasKids_.assign(outline_.size(), false);
  children_.assign(outline_.size(), {});
  if (outline_.empty()) return;
  int n = (int)outline_.size();
  for (int i = 0; i < n; ++i) {
    int parent = outline_[i].parent;
    if (parent >= 0 && parent < n) {
      children_[parent].push_back(i);
      hasKids_[parent] = true;
    }
  }
  std::function<void(int)> walk = [&](int idx) {
    if ((int)visibleOutline_.size() > 8000) return;
    visibleOutline_.push_back(idx);
    if (idx >= (int)expanded_.size() || !expanded_[idx]) return;
    for (int child : children_[idx]) walk(child);
  };
  for (int i = 0; i < n; ++i) {
    if (outline_[i].parent < 0) walk(i);
  }
}

void Sidebar::UpdateScrollBar() {
  if (!hwnd_) return;
  RECT content = ContentRect();
  int viewH = content.bottom - content.top;
  int height = 0;
  if (tab_ == kTabThumbs)
    height = contentHeight_;
  else
    height = (int)visibleOutline_.size() * ui::D(28) + ui::D(16);

  scrollY_ = ClampScroll(scrollY_, height, viewH);
  bool need = height > viewH + 1;
  ShowScrollBar(hwnd_, SB_VERT, need);
  SCROLLINFO si{};
  si.cbSize = sizeof(si);
  si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS;
  si.nMin = 0;
  si.nMax = std::max(0, height - 1);
  si.nPage = (UINT)std::max(1, viewH);
  si.nPos = scrollY_;
  SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

void Sidebar::Paint() {
  PAINTSTRUCT ps{};
  HDC dc = BeginPaint(hwnd_, &ps);
  RECT client;
  GetClientRect(hwnd_, &client);
  int w = client.right, h = client.bottom;
  if (w <= 0 || h <= 0) {
    EndPaint(hwnd_, &ps);
    return;
  }
  HDC mem = buffer_.Begin(hwnd_, w, h);
  ui::Fill(mem, client, ui::kPanel);
  // Right border.
  ui::VLine(mem, w - 1, 0, h, ui::kBorder);

  int tabHeight = ui::D(10) + ui::D(30) + ui::D(10);
  PaintTabs(mem, client, tabHeight);

  RECT content = ContentRect();
  if (tab_ == kTabThumbs)
    PaintThumbs(mem, content);
  else
    PaintOutline(mem, content);

  buffer_.End(dc, w, h);
  EndPaint(hwnd_, &ps);

  if (tab_ == kTabThumbs) RequestThumbs();
}

void Sidebar::PaintTabs(HDC dc, const RECT& client, int tabHeight) {
  (void)client;
  ui::HLine(dc, 0, client.right, tabHeight - 1, ui::kBorder);
  const wchar_t* labels[2] = {L"缩略图", L"目录"};
  for (int i = 0; i < 2; ++i) {
    RECT r = TabRect(i);
    bool active = (tab_ == i);
    ui::Text(dc, r, labels[i], active ? ui::kAccent : ui::kTextDim,
             active ? ui::g.fontBold : ui::g.fontUI,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (active) {
      RECT line{r.left + ui::D(18), r.bottom - ui::D(3),
                r.right - ui::D(18), r.bottom};
      ui::Fill(dc, line, ui::kAccent);
    }
  }
}

void Sidebar::PaintThumbs(HDC dc, const RECT& content) {
  int pageCount = (doc_ && doc_->IsOpen()) ? doc_->PageCount() : 0;
  if (pageCount == 0) {
    ui::Text(dc, content, L"没有可显示的页面", ui::kTextFaint, ui::g.fontUI,
             DT_CENTER | DT_TOP | DT_SINGLELINE);
    return;
  }
  int viewH = content.bottom - content.top;
  int gen = renderer_ ? renderer_->Generation() : 0;

  for (int i = 0; i < pageCount; ++i) {
    if (i >= (int)thumbs_.size()) break;
    RECT item = thumbs_[i].rect;
    RECT thumb = thumbs_[i].thumb;
    OffsetRect(&item, 0, -scrollY_);
    OffsetRect(&thumb, 0, -scrollY_);
    if (item.bottom < content.top || item.top > content.bottom) continue;

    bool current = (i == currentPage_);
    bool hover = (i == hoverThumb_);
    if (current || hover) {
      RECT bg = item;
      InflateRect(&bg, ui::D(2), ui::D(2));
      ui::RoundRect(dc, bg, ui::D(6),
                    current ? ui::kAccentLight : ui::kHover, CLR_INVALID);
    }

    // Each page may have its own size/aspect, so use its own scale.
    int scaleMilli = 0;
    {
      PdfPageSize ps = doc_->PageSize(i);
      int thumbW = thumb.right - thumb.left;
      if (ps.w > 1.0) scaleMilli = (int)std::lround(thumbW * 1000.0 / ps.w);
    }
    RenderKey key;
    key.page = i;
    key.rotation = 0;
    key.scaleMilli = scaleMilli;
    key.gen = gen;
    HBITMAP bmp = nullptr;
    int bw = 0, bh = 0;
    bool have = renderer_ && renderer_->Get(key, &bmp, &bw, &bh);
    if (!have && renderer_) {
      int found = 0;
      have = renderer_->GetClosest(i, 0, scaleMilli, &bmp, &bw, &bh, &found);
    }
    RECT shadow = thumb;
    InflateRect(&shadow, ui::D(1), ui::D(1));
    ui::Frame(dc, shadow, ui::kBorder);
    if (have && bmp && bw > 0 && bh > 0) {
      HDC src = CreateCompatibleDC(dc);
      HGDIOBJ old = SelectObject(src, bmp);
      SetStretchBltMode(dc, HALFTONE);
      SetBrushOrgEx(dc, 0, 0, nullptr);
      StretchBlt(dc, thumb.left, thumb.top, thumb.right - thumb.left,
                 thumb.bottom - thumb.top, src, 0, 0, bw, bh, SRCCOPY);
      SelectObject(src, old);
      DeleteDC(src);
    } else {
      ui::Fill(dc, thumb, RGB(0xFA, 0xFA, 0xFB));
      std::wstring num = FormatInt(i + 1);
      ui::Text(dc, thumb, num, ui::kTextFaint, ui::g.fontUI,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    ui::Frame(dc, thumb, ui::kBorder);

    RECT label{thumb.left, thumb.bottom + ui::D(2), thumb.right,
               thumb.bottom + ui::D(22)};
    ui::Text(dc, label, FormatInt(i + 1),
             current ? ui::kAccent : ui::kTextDim,
             current ? ui::g.fontBold : ui::g.fontSmall,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }
}

void Sidebar::PaintOutline(HDC dc, const RECT& content) {
  if (visibleOutline_.empty()) {
    ui::Text(dc, content, L"此文档没有目录", ui::kTextFaint, ui::g.fontUI,
             DT_CENTER | DT_TOP | DT_SINGLELINE);
    return;
  }
  int rowH = ui::D(28);
  int y = content.top + ui::D(8) - scrollY_;
  for (int idx : visibleOutline_) {
    if (idx < 0 || idx >= (int)outline_.size()) continue;
    const PdfOutlineItem& item = outline_[idx];
    RECT row{content.left, y, content.right, y + rowH};
    if (row.bottom < content.top || row.top > content.bottom) {
      y += rowH;
      continue;
    }
    bool hover = (idx == hoverOutline_);
    if (hover) ui::Fill(dc, row, ui::kHover);

    int indent = ui::D(8) + item.level * ui::D(14);
    // Expand/collapse triangle.
    bool hasChildren = (idx < (int)hasKids_.size()) && hasKids_[idx];
    if (hasChildren) {
      RECT tri{content.left + indent, row.top + rowH / 2 - ui::D(4),
               content.left + indent + ui::D(8), row.top + rowH / 2 + ui::D(4)};
      POINT pts[3];
      if (expanded_[idx]) {
        pts[0] = {tri.left, tri.top};
        pts[1] = {tri.right, tri.top};
        pts[2] = {(tri.left + tri.right) / 2, tri.bottom};
      } else {
        pts[0] = {tri.left, tri.top};
        pts[1] = {tri.left, tri.bottom};
        pts[2] = {tri.right, (tri.top + tri.bottom) / 2};
      }
      HBRUSH br = CreateSolidBrush(ui::kTextDim);
      HGDIOBJ oldBr = SelectObject(dc, br);
      HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
      Polygon(dc, pts, 3);
      SelectObject(dc, oldPen);
      SelectObject(dc, oldBr);
      DeleteObject(br);
    }

    int textLeft = content.left + indent + (hasChildren ? ui::D(12) : ui::D(12));
    RECT textRc{textLeft, row.top, content.right - ui::D(8), row.bottom};
    ui::Text(dc, textRc, item.title, item.page >= 0 ? ui::kText : ui::kTextDim,
             ui::g.fontUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    y += rowH;
  }
}

void Sidebar::RequestThumbs() {
  if (!renderer_ || !doc_ || !doc_->IsOpen() || thumbs_.empty()) return;
  RECT content = ContentRect();
  int viewH = content.bottom - content.top;
  int gen = renderer_->Generation();
  std::vector<RenderKey> keys;
  for (int i = 0; i < (int)thumbs_.size(); ++i) {
    RECT item = thumbs_[i].rect;
    OffsetRect(&item, 0, -scrollY_);
    if (item.bottom < content.top - viewH || item.top > content.bottom + viewH)
      continue;
    RECT tr = thumbs_[i].thumb;
    int thumbW = tr.right - tr.left;
    PdfPageSize ps = doc_->PageSize(i);
    if (ps.w <= 1.0 || thumbW <= 0) continue;
    RenderKey k;
    k.page = i;
    k.rotation = 0;
    k.scaleMilli = (int)std::lround(thumbW * 1000.0 / ps.w);
    k.gen = gen;
    keys.push_back(k);
  }
  if (!keys.empty()) renderer_->Request(keys);
}

int Sidebar::HitTab(POINT pt) const {
  for (int i = 0; i < 2; ++i) {
    RECT r = TabRect(i);
    if (PtInRect(&r, pt)) return i;
  }
  return -1;
}

int Sidebar::HitThumb(POINT pt) const {
  for (int i = 0; i < (int)thumbs_.size(); ++i) {
    RECT r = thumbs_[i].rect;
    OffsetRect(&r, 0, -scrollY_);
    if (PtInRect(&r, pt)) return i;
  }
  return -1;
}

int Sidebar::HitOutlineRow(POINT pt) const {
  RECT content = ContentRect();
  int rowH = ui::D(28);
  int y = content.top + ui::D(8) - scrollY_;
  for (int idx : visibleOutline_) {
    RECT row{content.left, y, content.right, y + rowH};
    if (PtInRect(&row, pt)) return idx;
    y += rowH;
  }
  return -1;
}

LRESULT CALLBACK Sidebar::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  Sidebar* self =
      reinterpret_cast<Sidebar*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    self = reinterpret_cast<Sidebar*>(cs->lpCreateParams);
    if (self) {
      self->hwnd_ = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    }
  }
  if (self) return self->HandleMessage(msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT Sidebar::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT:
      Paint();
      return 0;
    case WM_SIZE:
      ComputeThumbLayout();
      UpdateScrollBar();
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_VSCROLL: {
      SCROLLINFO si{};
      si.cbSize = sizeof(si);
      si.fMask = SIF_ALL;
      GetScrollInfo(hwnd_, SB_VERT, &si);
      int pos = si.nPos;
      int line = ui::D(48);
      switch (LOWORD(wp)) {
        case SB_LINEUP:
          pos -= line;
          break;
        case SB_LINEDOWN:
          pos += line;
          break;
        case SB_PAGEUP:
          pos -= (int)si.nPage;
          break;
        case SB_PAGEDOWN:
          pos += (int)si.nPage;
          break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION:
          pos = si.nTrackPos;
          break;
        case SB_TOP:
          pos = 0;
          break;
        case SB_BOTTOM:
          pos = si.nMax;
          break;
        default:
          return 0;
      }
      scrollY_ = std::max(0, pos);
      UpdateScrollBar();
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    }
    case WM_MOUSEMOVE: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      int tab = HitTab(pt);
      int thumb = (tab_ == kTabThumbs) ? HitThumb(pt) : -1;
      int outline = (tab_ == kTabOutline) ? HitOutlineRow(pt) : -1;
      bool changed = (thumb != hoverThumb_) || (outline != hoverOutline_);
      hoverThumb_ = thumb;
      hoverOutline_ = outline;
      if (changed) InvalidateRect(hwnd_, nullptr, FALSE);
      TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
      TrackMouseEvent(&tme);
      return 0;
    }
    case WM_MOUSELEAVE:
      hoverThumb_ = -1;
      hoverOutline_ = -1;
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_LBUTTONDOWN: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      int tab = HitTab(pt);
      if (tab >= 0) {
        SetTab(tab);
        return 0;
      }
      if (tab_ == kTabThumbs) {
        int idx = HitThumb(pt);
        if (idx >= 0 && onJumpPage) onJumpPage(idx);
      } else {
        int idx = HitOutlineRow(pt);
        if (idx >= 0 && idx < (int)outline_.size()) {
          const PdfOutlineItem& item = outline_[idx];
          bool hasChildren = (idx < (int)hasKids_.size()) && hasKids_[idx];
          // The disclosure triangle toggles; clicking the title navigates.
          int indent = ui::D(8) + item.level * ui::D(14);
          RECT triangle{ui::D(4) + indent - ui::D(4), 0, ui::D(4) + indent + ui::D(14), 0};
          bool onTriangle =
              hasChildren && pt.x >= triangle.left && pt.x <= triangle.right;
          if (onTriangle) {
            expanded_[idx] = !expanded_[idx];
            ComputeOutlineVisible();
            UpdateScrollBar();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
          }
          if (item.page >= 0 && onJumpPage)
            onJumpPage(item.page);
          else if (!item.uri.empty() && onOpenUri)
            onOpenUri(item.uri);
          else if (hasChildren) {
            expanded_[idx] = !expanded_[idx];
            ComputeOutlineVisible();
            UpdateScrollBar();
            InvalidateRect(hwnd_, nullptr, FALSE);
          }
        }
      }
      return 0;
    }
    case WM_MOUSEWHEEL: {
      int delta = GET_WHEEL_DELTA_WPARAM(wp);
      scrollY_ -= delta / 120 * ui::D(84);
      UpdateScrollBar();
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    }
    case WM_SETCURSOR: {
      POINT pt;
      GetCursorPos(&pt);
      ScreenToClient(hwnd_, &pt);
      if (HitTab(pt) >= 0) {
        SetCursor(LoadCursorW(nullptr, IDC_HAND));
        return TRUE;
      }
      SetCursor(LoadCursorW(nullptr, IDC_ARROW));
      return TRUE;
    }
    case WM_DESTROY:
      buffer_.Release();
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}

