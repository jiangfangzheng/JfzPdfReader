#include "frame.h"

#include <commdlg.h>
#include <cstdlib>
#include <shellapi.h>

#include "dialogs.h"
#include "messages.h"
#include "ui.h"

namespace {

const wchar_t* kFrameClass = L"JfzPdfFrame";

enum : int {
  ID_OPEN = 1001,
  ID_SAVEAS,
  ID_PRINT,
  ID_PROPERTIES,
  ID_EXIT,
  ID_RECENT_BASE = 1100,
  ID_COPY = 1201,
  ID_SELECTALL,
  ID_FIND,
  ID_FIND_NEXT,
  ID_FIND_PREV,
  ID_FIND_CLOSE,
  ID_ZOOM_IN = 1301,
  ID_ZOOM_OUT,
  ID_ZOOM_ACTUAL,
  ID_FIT_WIDTH,
  ID_FIT_PAGE,
  ID_ROTATE_CW,
  ID_ROTATE_CCW,
  ID_TOGGLE_CONTINUOUS,
  ID_TOGGLE_SIDEBAR,
  ID_FULLSCREEN,
  ID_ZOOM_MENU,
  ID_ABOUT,
  ID_PAGE_PREV,
  ID_PAGE_NEXT,
  ID_FIND_EDIT = 1401,
  ID_PAGE_EDIT,
};

constexpr int kToolbarHeightDip = 46;
constexpr int kTabBarHeightDip = 34;
constexpr int kStatusHeightDip = 26;
constexpr int kFindHeightDip = 42;
constexpr int kSidebarWidthDip = 236;
constexpr UINT_PTR kFindTimer = 2;

}  // namespace

Frame::Frame(HINSTANCE instance) : instance_(instance) {}

Frame::~Frame() = default;

ATOM Frame::RegisterClass(HINSTANCE instance) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = &Frame::WndProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.hbrBackground = nullptr;
  wc.lpszClassName = kFrameClass;
  wc.hIcon = LoadIconW(instance, L"APPICON");
  wc.hIconSm = wc.hIcon;
  return RegisterClassExW(&wc);
}

bool Frame::Create(const std::wstring& initialPath) {
  hwnd_ = CreateWindowExW(
      WS_EX_ACCEPTFILES, kFrameClass, L"JfzPdfReader",
      WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
      ui::D(1280), ui::D(860), nullptr, nullptr, instance_, this);
  if (!hwnd_) return false;
  ShowWindow(hwnd_, SW_SHOW);
  UpdateWindow(hwnd_);
  if (!initialPath.empty()) OpenDocument(initialPath);
  viewObj_.FocusView();
  return true;
}

int Frame::Run() {
  MSG msg{};
  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    if (!accel_ || !TranslateAcceleratorW(hwnd_, accel_, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }
  return (int)msg.wParam;
}

LRESULT CALLBACK Frame::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  Frame* self = reinterpret_cast<Frame*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    self = reinterpret_cast<Frame*>(cs->lpCreateParams);
    if (self) {
      self->hwnd_ = hwnd;
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    }
  }
  if (self) return self->HandleMessage(msg, wp, lp);
  return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------- creation
void Frame::BuildAccelerators() {
  ACCEL accels[] = {
      {FVIRTKEY | FCONTROL, 'O', ID_OPEN},
      {FVIRTKEY | FCONTROL, 'S', ID_SAVEAS},
      {FVIRTKEY | FCONTROL, 'P', ID_PRINT},
      {FVIRTKEY | FCONTROL, 'F', ID_FIND},
      {FVIRTKEY | FCONTROL, 'D', ID_PROPERTIES},
      {FVIRTKEY | FCONTROL, '0', ID_ZOOM_ACTUAL},
      {FVIRTKEY | FCONTROL, '1', ID_FIT_WIDTH},
      {FVIRTKEY | FCONTROL, '2', ID_FIT_PAGE},
      {FVIRTKEY, VK_F11, ID_FULLSCREEN},
      {FVIRTKEY, VK_F3, ID_FIND_NEXT},
      {FVIRTKEY | FSHIFT, VK_F3, ID_FIND_PREV},
  };
  accel_ = CreateAcceleratorTableW(accels, _countof(accels));
}

void Frame::RefreshRecentList() {
  recentFiles_ = LoadRecentFiles(8);
  viewObj_.SetRecentFiles(recentFiles_);
}

// ---------------------------------------------------------------- layout
void Frame::BuildToolbarButtons(HDC dc) {
  buttons_.clear();
  separators_.clear();
  int x = ui::D(10);
  int h = ui::D(30);
  int y = (ui::D(kToolbarHeightDip) - h) / 2;

  auto add = [&](int id, const std::wstring& text) -> RECT {
    int w = ui::Measure(dc, text, ui::g.fontUI).cx + ui::D(22);
    if (w < ui::D(34)) w = ui::D(34);
    TbButton b;
    b.id = id;
    b.text = text;
    b.rect = RECT{x, y, x + w, y + h};
    buttons_.push_back(b);
    x += w;
    return b.rect;
  };
  auto gap = [&](int px) { x += px; };
  auto sep = [&]() {
    gap(ui::D(7));
    separators_.push_back(x);
    gap(ui::D(7));
  };

  add(ID_OPEN, L"打开");
  add(ID_SAVEAS, L"另存");
  add(ID_PRINT, L"打印");
  add(ID_PROPERTIES, L"属性");
  sep();

  add(ID_PAGE_PREV, L"◀");
  gap(ui::D(4));
  pageEditRect_ = RECT{x, y + ui::D(2), x + ui::D(48), y + h - ui::D(2)};
  x = pageEditRect_.right;
  pageCountRect_ = RECT{x, y, x + ui::D(74), y + h};
  x = pageCountRect_.right;
  add(ID_PAGE_NEXT, L"▶");
  sep();

  add(ID_ZOOM_OUT, L"−");
  gap(ui::D(2));
  zoomRect_ = RECT{x, y, x + ui::D(68), y + h};
  {
    TbButton b;
    b.id = ID_ZOOM_MENU;
    b.text = L"100%";
    b.rect = zoomRect_;
    buttons_.push_back(b);
  }
  x = zoomRect_.right;
  gap(ui::D(2));
  add(ID_ZOOM_IN, L"+");
  add(ID_FIT_WIDTH, L"适合宽度");
  add(ID_FIT_PAGE, L"适合页面");
  sep();

  add(ID_ROTATE_CCW, L"左旋");
  add(ID_ROTATE_CW, L"右旋");
  sep();

  add(ID_TOGGLE_CONTINUOUS, L"连续");
  add(ID_TOGGLE_SIDEBAR, L"侧栏");
  add(ID_FIND, L"查找");
  sep();
  add(ID_ABOUT, L"关于");
  toolbarWidth_ = x + ui::D(10);
}

void Frame::Layout() {
  if (!hwnd_ || !view_ || !sidebar_) return;
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int W = rc.right, H = rc.bottom;
  int tbH = ui::D(kToolbarHeightDip);
  int tabH = tabs_.empty() ? 0 : ui::D(kTabBarHeightDip);
  int statusH = ui::D(kStatusHeightDip);
  int findH = findVisible_ ? ui::D(kFindHeightDip) : 0;

  HDC dc = GetDC(hwnd_);
  BuildToolbarButtons(dc);
  ReleaseDC(hwnd_, dc);
  ComputeTabRects();

  if (sidebarWidth_ <= 0) sidebarWidth_ = ui::D(kSidebarWidthDip);
  sidebarWidth_ = ClampInt(sidebarWidth_, ui::D(160), std::max(ui::D(160), W / 2));
  bool showSidebar = sidebarVisible_ && HasDoc();
  int sideW = showSidebar ? sidebarWidth_ : 0;

  int top = tbH + tabH + findH;
  int contentH = std::max(ui::D(60), H - top - statusH);

  SetWindowPos(view_, nullptr, sideW, top, std::max(0, W - sideW), contentH,
               SWP_NOZORDER | SWP_NOACTIVATE);
  if (showSidebar) {
    ShowWindow(sidebar_, SW_SHOWNA);
    SetWindowPos(sidebar_, nullptr, 0, top, sideW, contentH,
                 SWP_NOZORDER | SWP_NOACTIVATE);
  } else {
    ShowWindow(sidebar_, SW_HIDE);
  }

  if (pageEdit_) {
    SetWindowPos(pageEdit_, nullptr, pageEditRect_.left, pageEditRect_.top,
                 pageEditRect_.right - pageEditRect_.left,
                 pageEditRect_.bottom - pageEditRect_.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(pageEdit_, HasDoc() ? SW_SHOWNA : SW_HIDE);
  }

  int findTop = tbH + tabH;
  int findEditX = ui::D(60);
  findLabelRect_ = RECT{ui::D(16), findTop, ui::D(56), findTop + findH};
  findEditRect_ = RECT{findEditX, findTop + ui::D(7),
                       findEditX + ui::D(250), findTop + findH - ui::D(8)};
  int bx = findEditRect_.right + ui::D(8);
  findPrevRect_ = RECT{bx, findTop + ui::D(7), bx + ui::D(70),
                       findTop + findH - ui::D(8)};
  bx = findPrevRect_.right + ui::D(4);
  findNextRect_ = RECT{bx, findTop + ui::D(7), bx + ui::D(70),
                       findTop + findH - ui::D(8)};
  bx = findNextRect_.right + ui::D(12);
  findStatusRect_ = RECT{bx, findTop, bx + ui::D(180), findTop + findH};
  findCloseRect_ = RECT{W - ui::D(44), findTop + ui::D(7), W - ui::D(16),
                        findTop + findH - ui::D(8)};

  if (findEdit_) {
    if (findVisible_) {
      ShowWindow(findEdit_, SW_SHOWNA);
      SetWindowPos(findEdit_, nullptr, findEditRect_.left, findEditRect_.top,
                   findEditRect_.right - findEditRect_.left,
                   findEditRect_.bottom - findEditRect_.top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
      ShowWindow(findEdit_, SW_HIDE);
    }
  }

  statusRect_ = RECT{0, H - statusH, W, H};
  toolbarRect_ = RECT{0, 0, W, tbH};
  tabBarRect_ = RECT{0, tbH, W, tbH + tabH};
  findBarRect_ = findVisible_ ? RECT{0, tbH + tabH, W, tbH + tabH + findH}
                             : RECT{0, 0, 0, 0};
  layoutReady_ = true;
  SyncControls();
  InvalidateRect(hwnd_, nullptr, FALSE);
}

int Frame::HitTestToolbar(POINT pt) const {
  for (const auto& b : buttons_) {
    if (PtInRect(&b.rect, pt)) return b.id;
  }
  return 0;
}

int Frame::HitTestFindBar(POINT pt) const {
  if (!findVisible_) return 0;
  if (PtInRect(&findPrevRect_, pt)) return 1;
  if (PtInRect(&findNextRect_, pt)) return 2;
  if (PtInRect(&findCloseRect_, pt)) return 3;
  return 0;
}

// ---------------------------------------------------------------- painting
void Frame::PaintChrome() {
  PAINTSTRUCT ps{};
  HDC dc = BeginPaint(hwnd_, &ps);
  RECT rc;
  GetClientRect(hwnd_, &rc);
  if (rc.right <= 0 || rc.bottom <= 0 || IsRectEmpty(&ps.rcPaint)) {
    EndPaint(hwnd_, &ps);
    return;
  }
  HDC mem = chromeBuffer_.Begin(hwnd_, rc.right, rc.bottom);
  // The buffer always receives the complete chrome, but only the actually
  // invalidated strip is copied to the window. Combined with WS_CLIPCHILDREN
  // this keeps hover / scroll repaints local and flicker free.
  ui::Fill(mem, rc, ui::kCanvas);
  PaintToolbar(mem);
  PaintTabBar(mem);
  if (findVisible_) PaintFindBar(mem);
  PaintStatusBar(mem);
  chromeBuffer_.EndRect(dc, ps.rcPaint);
  EndPaint(hwnd_, &ps);
}

void Frame::PaintTabBar(HDC dc) {
  if (tabs_.empty()) return;
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int top = ui::D(kToolbarHeightDip);
  int h = ui::D(kTabBarHeightDip);
  RECT bar{0, top, rc.right, top + h};
  ui::Fill(dc, bar, RGB(0xEE, 0xF0, 0xF4));
  ui::HLine(dc, 0, rc.right, bar.bottom - 1, ui::kBorder);

  for (size_t i = 0; i < tabRects_.size(); ++i) {
    if (i >= tabs_.size()) break;
    RECT r = tabRects_[i];
    bool active = ((int)i == activeTab_);
    bool hover = ((int)i == hoverTab_) || ((int)i == pressedTab_);
    RECT tab = r;
    InflateRect(&tab, -1, 0);
    tab.bottom = bar.bottom - 1;

    COLORREF fill = active ? ui::kPanel : (hover ? ui::kHover : CLR_INVALID);
    if (fill != CLR_INVALID) {
      ui::RoundRect(dc, tab, ui::D(5), fill, ui::kBorder);
      // Square off the bottom corners so the active tab merges with the page.
      RECT bottomFill{tab.left + 1, tab.bottom - ui::D(4), tab.right - 1,
                      tab.bottom};
      ui::Fill(dc, bottomFill, fill);
      if (active) ui::VLine(dc, tab.left, tab.top, tab.bottom, ui::kBorder);
    }
    if (active) {
      RECT accent{tab.left + ui::D(6), tab.top, tab.right - ui::D(6),
                  tab.top + ui::D(2)};
      ui::Fill(dc, accent, ui::kAccent);
    }

    RECT textRc = tab;
    textRc.left += ui::D(10);
    textRc.right -= ui::D(10);
    std::wstring title = FileNameOf(tabs_[i]->path);
    ui::Text(dc, textRc, title,
             active ? ui::kText : (hover ? ui::kText : ui::kTextDim),
             active ? ui::g.fontBold : ui::g.fontUI,
             DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
  }
}

void Frame::PaintToolbar(HDC dc) {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int h = ui::D(kToolbarHeightDip);
  RECT tb{0, 0, rc.right, h};
  ui::Fill(dc, tb, ui::kToolbar);
  ui::HLine(dc, 0, rc.right, h - 1, ui::kBorder);

  for (const auto& b : buttons_) {
    bool disabled = !HasDoc() && b.id != ID_OPEN && b.id != ID_ABOUT;
    bool pressed = (pressedButton_ == b.id) && !disabled;
    bool hover = (hoverButton_ == b.id) && b.id != ID_ZOOM_MENU && !disabled;
    bool zoomHover = (hoverButton_ == ID_ZOOM_MENU) && b.id == ID_ZOOM_MENU &&
                     !disabled;
    COLORREF fill = CLR_INVALID;
    // A checked toggle (e.g. "连续") keeps a hover-like background so the
    // current mode is visible without moving the mouse.
    if (b.toggle && b.checked && !disabled)
      fill = ui::Blend(ui::kHover, ui::kAccentLight, 0.45);
    if (hover || zoomHover)
      fill = pressed ? ui::kPressed : ui::Blend(ui::kHover, ui::kAccentLight, 0.25);
    if (pressed) fill = ui::kPressed;
    if (fill != CLR_INVALID)
      ui::RoundRect(dc, b.rect, ui::D(5), fill, CLR_INVALID);
    COLORREF color = disabled ? ui::kTextFaint
                    : (b.toggle && b.checked) ? ui::kAccent
                                              : ui::kText;
    ui::Text(dc, b.rect, b.text, color, ui::g.fontUI,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (b.id == ID_ZOOM_MENU) {
      // Little dropdown arrow.
      int ax = b.rect.right - ui::D(12);
      int ay = (b.rect.top + b.rect.bottom) / 2;
      POINT pts[3] = {{ax - ui::D(4), ay - ui::D(2)},
                      {ax + ui::D(4), ay - ui::D(2)},
                      {ax, ay + ui::D(3)}};
      HBRUSH br = CreateSolidBrush(ui::kTextDim);
      HGDIOBJ oldBr = SelectObject(dc, br);
      HGDIOBJ oldPen = SelectObject(dc, GetStockObject(NULL_PEN));
      Polygon(dc, pts, 3);
      SelectObject(dc, oldPen);
      SelectObject(dc, oldBr);
      DeleteObject(br);
    }
  }

  for (int x : separators_) ui::VLine(dc, x, ui::D(12), h - ui::D(12), ui::kBorder);

  std::wstring total =
      HasDoc() ? FormatW(L"/ %d 页", Doc()->PageCount()) : L"";
  ui::Text(dc, pageCountRect_, total, ui::kTextDim, ui::g.fontUI,
           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void Frame::PaintFindBar(HDC dc) {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int top = ui::D(kToolbarHeightDip);
  if (!tabs_.empty()) top += ui::D(kTabBarHeightDip);
  int h = ui::D(kFindHeightDip);
  RECT bar{0, top, rc.right, top + h};
  ui::Fill(dc, bar, RGB(0xF2, 0xF4, 0xF7));
  ui::HLine(dc, 0, rc.right, bar.bottom - 1, ui::kBorder);

  ui::Text(dc, findLabelRect_, L"查找", ui::kTextDim, ui::g.fontUI,
           DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  struct BtnInfo {
    RECT rc;
    const wchar_t* text;
    int id;
  };
  BtnInfo btns[3] = {{findPrevRect_, L"上一个", 1},
                     {findNextRect_, L"下一个", 2},
                     {findCloseRect_, L"×", 3}};
  for (const auto& b : btns) {
    bool hover = (hoverFindButton_ == b.id);
    bool pressed = (pressedFindButton_ == b.id);
    if (hover || pressed) {
      ui::RoundRect(dc, b.rc, ui::D(5),
                    pressed ? ui::kPressed : ui::kHover, CLR_INVALID);
    }
    ui::Text(dc, b.rc, b.text, ui::kText, b.id == 3 ? ui::g.fontTitle : ui::g.fontUI,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  ui::Text(dc, findStatusRect_, FindStatusText(), ui::kTextDim, ui::g.fontSmall,
           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

std::wstring Frame::FindStatusText() const {
  if (!HasDoc()) return L"";
  if (findQuery_.empty()) return L"输入关键词，回车查找";
  if (viewObj_.Searching()) return L"搜索中…";
  if (viewObj_.MatchCount() == 0) return L"无结果";
  return FormatW(L"%d / %d", viewObj_.MatchIndex() + 1, viewObj_.MatchCount());
}

void Frame::PaintStatusBar(HDC dc) {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  if (statusRect_.bottom <= statusRect_.top) return;
  ui::Fill(dc, statusRect_, ui::kToolbar);
  ui::HLine(dc, 0, rc.right, statusRect_.top, ui::kBorder);

  bool open = HasDoc();
  std::wstring left =
      open ? FormatW(L"第 %d 页 / 共 %d 页", viewObj_.CurrentPage() + 1,
                     Doc()->PageCount())
           : L"未打开文档";
  RECT leftRc{ui::D(16), statusRect_.top, rc.right / 2, statusRect_.bottom};
  ui::Text(dc, leftRc, left, ui::kTextDim, ui::g.fontSmall,
           DT_LEFT | DT_VCENTER | DT_SINGLELINE);

  if (open) {
    std::wstring zoom = FormatPercent(viewObj_.Zoom() * 100.0);
    RECT zoomRc{rc.right / 2 - ui::D(60), statusRect_.top,
                rc.right / 2 + ui::D(60), statusRect_.bottom};
    ui::Text(dc, zoomRc, zoom, ui::kTextDim, ui::g.fontSmall,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
  }

  const std::wstring pdfiumLabel = PdfiumVersionLabel();
  std::wstring right;
  if (open) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    uint64_t bytes = 0;
    if (GetFileAttributesExW(ActivePath().c_str(), GetFileExInfoStandard,
                             &fad)) {
      bytes = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    }
    right = FormatFileSize(bytes) + L"   ·   " + pdfiumLabel;
  } else {
    right = pdfiumLabel;
  }
  RECT rightRc{rc.right / 2, statusRect_.top, rc.right - ui::D(16),
               statusRect_.bottom};
  ui::Text(dc, rightRc, right, ui::kTextFaint, ui::g.fontSmall,
           DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

// ---------------------------------------------------------------- commands
void Frame::Execute(int id) {
  if (!HasDoc() && id != ID_OPEN && id != ID_EXIT && id != ID_ABOUT) {
    return;
  }
  switch (id) {
    case ID_OPEN: {
      std::wstring path;
      if (PromptOpenFile(hwnd_, &path)) OpenDocument(path);
      return;
    }
    case ID_SAVEAS:
      SaveAs();
      return;
    case ID_PRINT:
      PrintDocument();
      return;
    case ID_PROPERTIES:
      if (HasDoc()) ShowDocumentProperties(hwnd_, *Doc(), ActivePath());
      return;
    case ID_EXIT:
      PostMessageW(hwnd_, WM_CLOSE, 0, 0);
      return;
    case ID_COPY:
      viewObj_.CopySelection();
      return;
    case ID_SELECTALL:
      viewObj_.SelectAll();
      return;
    case ID_FIND:
      ShowFindBar(true);
      return;
    case ID_FIND_NEXT:
      viewObj_.FindNext();
      UpdateFindStatus();
      return;
    case ID_FIND_PREV:
      viewObj_.FindPrev();
      UpdateFindStatus();
      return;
    case ID_FIND_CLOSE:
      ShowFindBar(false);
      return;
    case ID_ZOOM_IN:
      viewObj_.ZoomIn();
      return;
    case ID_ZOOM_OUT:
      viewObj_.ZoomOut();
      return;
    case ID_ZOOM_ACTUAL:
      viewObj_.ActualSize();
      return;
    case ID_FIT_WIDTH:
      viewObj_.FitWidth();
      return;
    case ID_FIT_PAGE:
      viewObj_.FitPage();
      return;
    case ID_ZOOM_MENU:
      ShowZoomMenu();
      return;
    case ID_ROTATE_CW:
      viewObj_.RotateCW();
      return;
    case ID_ROTATE_CCW:
      viewObj_.RotateCCW();
      return;
    case ID_TOGGLE_CONTINUOUS:
      viewObj_.SetContinuous(!viewObj_.Continuous());
      SyncControls();
      return;
    case ID_TOGGLE_SIDEBAR:
      SetSidebarVisible(!sidebarVisible_);
      return;
    case ID_FULLSCREEN:
      ToggleFullScreen();
      return;
    case ID_ABOUT:
      ShowAboutDialog(hwnd_);
      return;
    case ID_PAGE_PREV:
      viewObj_.PrevPage();
      return;
    case ID_PAGE_NEXT:
      viewObj_.NextPage();
      return;
    default:
      break;
  }
  if (id >= ID_RECENT_BASE && id < ID_RECENT_BASE + 10) {
    auto files = LoadRecentFiles(10);
    int index = id - ID_RECENT_BASE;
    if (index >= 0 && index < (int)files.size()) OpenDocument(files[index]);
  }
}

void Frame::ShowZoomMenu() {
  HMENU menu = CreatePopupMenu();
  const int presets[] = {50, 75, 100, 125, 150, 200, 300, 400};
  for (int i = 0; i < 8; ++i) {
    std::wstring label = FormatW(L"%d%%", presets[i]);
    AppendMenuW(menu, MF_STRING, 2001 + i, label.c_str());
  }
  AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(menu, MF_STRING, 2101, L"适合宽度");
  AppendMenuW(menu, MF_STRING, 2102, L"适合页面");
  AppendMenuW(menu, MF_STRING, 2103, L"实际大小");
  POINT pt{zoomRect_.left, zoomRect_.bottom};
  ClientToScreen(hwnd_, &pt);
  int cmd = (int)TrackPopupMenu(
      menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hwnd_,
      nullptr);
  DestroyMenu(menu);
  if (cmd >= 2001 && cmd <= 2008)
    viewObj_.SetZoom(presets[cmd - 2001] / 100.0);
  else if (cmd == 2101)
    viewObj_.FitWidth();
  else if (cmd == 2102)
    viewObj_.FitPage();
  else if (cmd == 2103)
    viewObj_.ActualSize();
}

void Frame::OpenUri(const std::wstring& uri) {
  if (uri.empty()) return;
  ShellExecuteW(hwnd_, L"open", uri.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------- tabs / docs
Frame::Tab* Frame::ActiveTab() {
  if (activeTab_ < 0 || activeTab_ >= (int)tabs_.size()) return nullptr;
  return tabs_[activeTab_].get();
}

const Frame::Tab* Frame::ActiveTab() const {
  if (activeTab_ < 0 || activeTab_ >= (int)tabs_.size()) return nullptr;
  return tabs_[activeTab_].get();
}

bool Frame::HasDoc() const {
  const Tab* tab = ActiveTab();
  return tab && tab->doc && tab->doc->IsOpen();
}

PdfDocument* Frame::Doc() {
  Tab* tab = ActiveTab();
  return tab ? tab->doc.get() : nullptr;
}

PageRenderer* Frame::Renderer() {
  Tab* tab = ActiveTab();
  return tab ? tab->renderer.get() : nullptr;
}

std::wstring Frame::ActivePath() const {
  const Tab* tab = ActiveTab();
  return tab ? tab->path : std::wstring();
}

void Frame::SaveTabViewState() {
  if (activeTab_ < 0 || activeTab_ >= (int)tabs_.size()) return;
  Tab* tab = tabs_[activeTab_].get();
  if (!tab->doc || !tab->doc->IsOpen()) return;
  tab->view = viewObj_.CaptureState();
  tab->hasView = true;
}

void Frame::ComputeTabRects() {
  tabRects_.clear();
  tabWidths_.clear();
  if (!hwnd_) return;
  RECT rc;
  GetClientRect(hwnd_, &rc);

  HDC dc = GetDC(hwnd_);
  for (const auto& tab : tabs_) {
    int textW = ui::Measure(dc, FileNameOf(tab->path), ui::g.fontUI).cx;
    tabWidths_.push_back(ClampInt(textW + ui::D(30), ui::D(110), ui::D(240)));
  }
  ReleaseDC(hwnd_, dc);

  int gap = ui::D(2);
  int avail = std::max<int>(ui::D(80), (int)rc.right - ui::D(16));
  int total = 0;
  for (int w : tabWidths_) total += w + gap;
  if (total > avail) {
    // Compress tabs so a reasonable number still fits without scrolling.
    int excess = total - avail;
    const int minW = ui::D(80);
    for (int pass = 0; pass < 8 && excess > 0; ++pass) {
      for (int i = 0; i < (int)tabWidths_.size() && excess > 0; ++i) {
        int reducible = tabWidths_[i] - minW;
        if (reducible <= 0) continue;
        int cut = std::min(reducible, (excess + 1) / 2);
        tabWidths_[i] -= cut;
        excess -= cut;
      }
    }
    total = 0;
    for (int w : tabWidths_) total += w + gap;
  }
  tabScroll_ = ClampInt(tabScroll_, 0, std::max(0, total - avail));

  int left = ui::D(8) - tabScroll_;
  int top = ui::D(kToolbarHeightDip);
  int h = ui::D(kTabBarHeightDip);
  for (int w : tabWidths_) {
    tabRects_.push_back(
        RECT{left, top + ui::D(5), left + w, top + h - ui::D(1)});
    left += w + gap;
  }
}

int Frame::TabIndexAt(POINT pt) const {
  for (size_t i = 0; i < tabRects_.size(); ++i) {
    if (PtInRect(&tabRects_[i], pt)) return (int)i;
  }
  return -1;
}

void Frame::EnsureActiveTabVisible() {
  if (activeTab_ < 0 || activeTab_ >= (int)tabRects_.size()) return;
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int leftLimit = ui::D(8);
  int rightLimit = rc.right - ui::D(8);
  RECT r = tabRects_[activeTab_];
  if (r.left < leftLimit) {
    tabScroll_ -= (leftLimit - r.left);
    ComputeTabRects();
  } else if (r.right > rightLimit) {
    tabScroll_ += (r.right - rightLimit);
    ComputeTabRects();
  }
}

void Frame::InvalidateTabBar() {
  if (!hwnd_ || tabBarRect_.bottom <= tabBarRect_.top) return;
  InvalidateRect(hwnd_, &tabBarRect_, FALSE);
}

void Frame::UpdateTabBar() {
  ComputeTabRects();
  InvalidateTabBar();
}

void Frame::ActivateTab(int index) {
  if (index < 0 || index >= (int)tabs_.size()) return;
  if (index == activeTab_) {
    EnsureActiveTabVisible();
    InvalidateTabBar();
    return;
  }
  SaveTabViewState();
  activeTab_ = index;
  Tab* tab = tabs_[index].get();

  viewObj_.SetDocument(tab->doc.get(), tab->renderer.get());
  sidebarObj_.SetDocument(tab->doc.get(), tab->renderer.get());

  // Layout first: fit-width (for a brand new tab) must use the final viewport.
  lastDocOpen_ = true;
  Layout();
  if (tab->hasView) {
    viewObj_.ApplyState(tab->view);
  } else {
    viewObj_.OnDocumentOpened();
    tab->hasView = true;
    tab->view = viewObj_.CaptureState();
  }
  sidebarObj_.SetCurrentPage(viewObj_.CurrentPage());
  EnsureActiveTabVisible();
  InvalidateTabBar();

  if (findVisible_) {
    viewObj_.StartSearch(findQuery_.empty() ? L"" : findQuery_);
  }
  OnViewStateChanged();
}

void Frame::CloseTab(int index, bool confirm) {
  if (index < 0 || index >= (int)tabs_.size()) return;
  Tab* tab = tabs_[index].get();
  if (confirm) {
    std::wstring msg =
        L"确定要关闭标签“" + FileNameOf(tab->path) + L"”吗？";
    if (MessageBoxW(hwnd_, msg.c_str(), L"关闭标签",
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
      return;
  }

  bool wasActive = (index == activeTab_);
  if (wasActive) {
    if (findVisible_) ShowFindBar(false);
    // Drop the active document first so any notification the view sends sees
    // "no document" and the UI does not flash a half-open state.
    activeTab_ = -1;
    viewObj_.SetDocument(nullptr, nullptr);
    viewObj_.OnDocumentClosed();
    sidebarObj_.SetDocument(nullptr, nullptr);
    Layout();
  }
  tab->renderer->Stop();
  tab->doc->Close();
  tabs_.erase(tabs_.begin() + index);

  if (tabs_.empty()) {
    activeTab_ = -1;
    lastDocOpen_ = false;
    Layout();
    OnViewStateChanged();
    InvalidateTabBar();
    return;
  }

  if (wasActive) {
    ActivateTab(std::min(index, (int)tabs_.size() - 1));
  } else {
    if (index < activeTab_) --activeTab_;
    UpdateTabBar();
    OnViewStateChanged();
  }
}

void Frame::OpenDocument(const std::wstring& path) {
  if (path.empty()) return;
  wchar_t full[MAX_PATH * 2]{};
  if (!GetFullPathNameW(path.c_str(), MAX_PATH * 2, full, nullptr))
    wcscpy_s(full, path.c_str());
  std::wstring fullPath = full;

  // Already open? Just activate that tab instead of duplicating it.
  for (size_t i = 0; i < tabs_.size(); ++i) {
    if (EqualsNoCase(tabs_[i]->path, fullPath)) {
      ActivateTab((int)i);
      viewObj_.FocusView();
      return;
    }
  }

  auto tab = std::make_unique<Tab>();
  tab->doc = std::make_unique<PdfDocument>();

  std::wstring password;
  if (!initialPassword_.empty()) {
    password = initialPassword_;
    initialPassword_.clear();
  }
  int attempts = 0;
  for (;;) {
    if (tab->doc->Open(fullPath, password)) break;

    if (tab->doc->LastErrorCode() == FPDF_ERR_PASSWORD && attempts < 3) {
      ++attempts;
      std::wstring input;
      if (!PromptPassword(hwnd_, &input)) return;  // discard the new tab
      password = input;
      continue;
    }
    std::wstring msg =
        L"无法打开文件：\n" + fullPath + L"\n\n" + tab->doc->LastError();
    MessageBoxW(hwnd_, msg.c_str(), L"JfzPdfReader", MB_OK | MB_ICONERROR);
    return;
  }

  tab->path = fullPath;
  tab->renderer = std::make_unique<PageRenderer>();
  tab->renderer->Start(hwnd_, WM_APP_RENDER_DONE, tab->doc.get());
  tab->renderer->SetDocument(tab->doc.get());

  tabs_.push_back(std::move(tab));
  AddRecentFile(fullPath);
  RefreshRecentList();
  ActivateTab((int)tabs_.size() - 1);
  viewObj_.FocusView();

  if (!saveCopyFile_.empty()) {
    bool ok = Doc() && Doc()->SaveCopy(saveCopyFile_);
    PostQuitMessage(ok ? 0 : 2);
    return;
  }

  if (!dumpFile_.empty()) {
    std::wstring dump = Doc() ? Doc()->DumpStructure(10) : L"";
    FILE* fp = _wfopen(dumpFile_.c_str(), L"wb");
    if (fp) {
      std::string utf8 = WideToUtf8(dump);
      fwrite(utf8.data(), 1, utf8.size(), fp);
      fclose(fp);
    }
    PostMessageW(hwnd_, WM_CLOSE, 0, 0);
  }
}

void Frame::SaveAs() {
  if (!HasDoc()) return;
  std::wstring suggested = ActivePath();
  size_t dot = suggested.find_last_of(L'.');
  if (dot != std::wstring::npos) suggested = suggested.substr(0, dot);
  suggested += L"_副本.pdf";
  std::wstring target;
  if (!PromptSaveFile(hwnd_, suggested, &target)) return;
  if (Doc()->SaveCopy(target)) {
    MessageBoxW(hwnd_, L"已保存副本。", L"JfzPdfReader",
                MB_OK | MB_ICONINFORMATION);
  } else {
    MessageBoxW(hwnd_, L"保存失败：文档可能禁止另存，或目标路径不可写。",
                L"JfzPdfReader", MB_OK | MB_ICONWARNING);
  }
}

void Frame::PrintDocument() {
  if (!HasDoc()) return;
  PRINTDLGW pd{};
  pd.lStructSize = sizeof(pd);
  pd.hwndOwner = hwnd_;
  pd.Flags = PD_RETURNDC | PD_NOSELECTION | PD_NOPAGENUMS |
             PD_USEDEVMODECOPIESANDCOLLATE;
  pd.nCopies = 1;
  if (!PrintDlgW(&pd) || !pd.hDC) {
    if (pd.hDevMode) GlobalFree(pd.hDevMode);
    if (pd.hDevNames) GlobalFree(pd.hDevNames);
    return;
  }
  HDC dc = pd.hDC;
  int dpiX = GetDeviceCaps(dc, LOGPIXELSX);
  int dpiY = GetDeviceCaps(dc, LOGPIXELSY);
  int printableW = GetDeviceCaps(dc, HORZRES);
  int printableH = GetDeviceCaps(dc, VERTRES);
  if (dpiX <= 0) dpiX = 300;
  if (dpiY <= 0) dpiY = 300;

  std::wstring docName = FileNameOf(ActivePath());
  DOCINFOW di{};
  di.cbSize = sizeof(di);
  di.lpszDocName = docName.c_str();
  di.lpszOutput = nullptr;

  if (StartDocW(dc, &di) <= 0) {
    DeleteDC(dc);
    if (pd.hDevMode) GlobalFree(pd.hDevMode);
    if (pd.hDevNames) GlobalFree(pd.hDevNames);
    return;
  }

  HCURSOR oldCursor = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
  int rotation = viewObj_.Rotation();
  int pages = Doc()->PageCount();
  for (int i = 0; i < pages; ++i) {
    if (StartPage(dc) <= 0) break;
    PdfPageSize ps = Doc()->PageSize(i);
    bool swap = (rotation % 180) != 0;
    double wpt = swap ? ps.h : ps.w;
    double hpt = swap ? ps.w : ps.h;
    double pxW = wpt * dpiX / 72.0;
    double pxH = hpt * dpiY / 72.0;
    double scale = std::min((double)printableW / std::max(1.0, pxW),
                            (double)printableH / std::max(1.0, pxH));
    int w = (int)std::lround(pxW * scale);
    int h = (int)std::lround(pxH * scale);
    int x = (printableW - w) / 2;
    int y = (printableH - h) / 2;
    Doc()->PrintPage(i, dc, x, y, w, h, rotation);
    EndPage(dc);
  }
  EndDoc(dc);
  SetCursor(oldCursor);
  DeleteDC(dc);
  if (pd.hDevMode) GlobalFree(pd.hDevMode);
  if (pd.hDevNames) GlobalFree(pd.hDevNames);
}

void Frame::ShowFindBar(bool show) {
  if (findVisible_ == show) {
    if (show && findEdit_) {
      SetForegroundWindow(findEdit_);
      SetFocus(findEdit_);
      SendMessageW(findEdit_, EM_SETSEL, 0, -1);
    }
    return;
  }
  findVisible_ = show;
  Layout();
  if (show && findEdit_) {
    SetWindowTextW(findEdit_, findQuery_.c_str());
    SetFocus(findEdit_);
    SendMessageW(findEdit_, EM_SETSEL, 0, -1);
  } else if (!show) {
    viewObj_.StartSearch(L"");
    findQuery_.clear();
    viewObj_.FocusView();
  }
}

void Frame::UpdateFindStatus() {
  if (!findVisible_) return;
  std::wstring text = FindStatusText();
  if (text == lastFindStatus_) return;
  lastFindStatus_ = text;
  InvalidateFindBar();
}

void Frame::StartFindFromEdit() {
  if (!findEdit_) return;
  wchar_t buf[512]{};
  GetWindowTextW(findEdit_, buf, 511);
  std::wstring text = buf;
  if (text == findQuery_) {
    UpdateFindStatus();
    return;
  }
  findQuery_ = text;
  viewObj_.StartSearch(text);
  if (!text.empty() && !viewObj_.Searching()) viewObj_.FindNext();
  UpdateFindStatus();
}

void Frame::SetSidebarVisible(bool visible) {
  if (sidebarVisible_ == visible) return;
  sidebarVisible_ = visible;
  Layout();
  SyncControls();
}

void Frame::ToggleFullScreen() {
  if (!fullScreen_) {
    savedPlacement_.length = sizeof(savedPlacement_);
    GetWindowPlacement(hwnd_, &savedPlacement_);
    savedStyle_ = GetWindowLongPtrW(hwnd_, GWL_STYLE);
    MONITORINFO mi{sizeof(mi)};
    HMONITOR mon = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
    GetMonitorInfoW(mon, &mi);
    SetWindowLongPtrW(hwnd_, GWL_STYLE, (LONG_PTR)(WS_POPUP | WS_VISIBLE));
    SetWindowPos(hwnd_, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                 mi.rcMonitor.right - mi.rcMonitor.left,
                 mi.rcMonitor.bottom - mi.rcMonitor.top,
                 SWP_FRAMECHANGED | SWP_NOACTIVATE);
    fullScreen_ = true;
  } else {
    SetWindowLongPtrW(hwnd_, GWL_STYLE, savedStyle_);
    SetWindowPlacement(hwnd_, &savedPlacement_);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                 SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_NOACTIVATE);
    fullScreen_ = false;
  }
  Layout();
}

void Frame::HandleDrop(HDROP drop) {
  UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
  if (count > 0) {
    wchar_t file[MAX_PATH * 2]{};
    if (DragQueryFileW(drop, 0, file, MAX_PATH * 2) > 0) {
      DragFinish(drop);
      OpenDocument(file);
      return;
    }
  }
  DragFinish(drop);
}

void Frame::CommitPageEdit() {
  if (!pageEdit_) return;
  wchar_t buf[64]{};
  GetWindowTextW(pageEdit_, buf, 63);
  int page = _wtoi(buf);
  if (page > 0) viewObj_.GoToPage(page - 1);
  SyncControls();
  viewObj_.FocusView();
}

// ---------------------------------------------------------------- state
void Frame::SyncControls() {
  if (syncing_) return;
  syncing_ = true;
  bool open = HasDoc();
  bool toolbarChanged = false;
  for (auto& b : buttons_) {
    if (b.id == ID_TOGGLE_CONTINUOUS) {
      bool checked = viewObj_.Continuous();
      if (b.checked != checked) {
        b.checked = checked;
        toolbarChanged = true;
      }
    } else if (b.id == ID_TOGGLE_SIDEBAR) {
      if (b.checked != sidebarVisible_) {
        b.checked = sidebarVisible_;
        toolbarChanged = true;
      }
    } else if (b.id == ID_ZOOM_MENU) {
      std::wstring text = open ? FormatPercent(viewObj_.Zoom() * 100.0) : L"100%";
      if (b.text != text) {
        b.text = text;
        toolbarChanged = true;
      }
    }
  }
  if (pageEdit_) {
    if (GetFocus() != pageEdit_) {
      std::wstring text = open ? FormatInt(viewObj_.CurrentPage() + 1) : L"";
      wchar_t current[64]{};
      GetWindowTextW(pageEdit_, current, 63);
      if (text != current) SetWindowTextW(pageEdit_, text.c_str());
    }
    // Only touch the child window state when it really changes: calling
    // ShowWindow/EnableWindow on every scroll tick makes the edit box (and the
    // area around it) blink.
    if ((IsWindowEnabled(pageEdit_) != FALSE) != open)
      EnableWindow(pageEdit_, open);
    if ((IsWindowVisible(pageEdit_) != FALSE) != open)
      ShowWindow(pageEdit_, open ? SW_SHOWNA : SW_HIDE);
  }
  if (findEdit_ && (IsWindowEnabled(findEdit_) != FALSE) != open)
    EnableWindow(findEdit_, open);
  syncing_ = false;
  // Repaint just the toolbar strip, and only when something actually changed:
  // repainting on every scroll tick is what made the window look like it was
  // flashing.
  if (toolbarChanged && layoutReady_) InvalidateToolbar();
}

void Frame::UpdateTitle() {
  std::wstring title = L"JfzPdfReader";
  if (HasDoc()) title = FileNameOf(ActivePath()) + L" - " + title;
  if (title == lastTitle_) return;
  lastTitle_ = title;
  SetWindowTextW(hwnd_, title.c_str());
}

void Frame::UpdateStatus() {
  int page = HasDoc() ? viewObj_.CurrentPage() : -1;
  int zoom = HasDoc() ? (int)lround(viewObj_.Zoom() * 100.0) : -1;
  if (page == lastStatusPage_ && zoom == lastStatusZoom_ &&
      ActivePath() == lastStatusPath_)
    return;
  lastStatusPage_ = page;
  lastStatusZoom_ = zoom;
  lastStatusPath_ = ActivePath();
  InvalidateStatus();
}

void Frame::InvalidateStatus() {
  if (!hwnd_) return;
  if (statusRect_.bottom <= statusRect_.top) return;
  InvalidateRect(hwnd_, &statusRect_, FALSE);
}

void Frame::InvalidateFindBar() {
  if (!hwnd_ || !findVisible_) return;
  if (findBarRect_.bottom <= findBarRect_.top) return;
  InvalidateRect(hwnd_, &findBarRect_, FALSE);
}

void Frame::InvalidateToolbar() {
  if (!hwnd_) return;
  if (toolbarRect_.bottom <= toolbarRect_.top) return;
  InvalidateRect(hwnd_, &toolbarRect_, FALSE);
}

void Frame::InvalidateChrome() {
  InvalidateToolbar();
  InvalidateFindBar();
}

void Frame::OnViewStateChanged() {
  if (!layoutReady_ || syncing_) return;
  bool open = HasDoc();
  if (open != lastDocOpen_) {
    lastDocOpen_ = open;
    Layout();
  }
  SyncControls();
  UpdateStatus();
  UpdateTitle();
  if (sidebarObj_.hwnd()) sidebarObj_.SetCurrentPage(viewObj_.CurrentPage());
  UpdateFindStatus();
}

// ---------------------------------------------------------------- subclass
LRESULT CALLBACK Frame::PageEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                     UINT_PTR id, DWORD_PTR ref) {
  Frame* self = reinterpret_cast<Frame*>(ref);
  if (msg == WM_KEYDOWN) {
    if (wp == VK_RETURN) {
      if (self) self->CommitPageEdit();
      return 0;
    }
    if (wp == VK_ESCAPE) {
      if (self) self->viewObj_.FocusView();
      return 0;
    }
  }
  if (msg == WM_CHAR && wp == VK_RETURN) return 0;
  if (msg == WM_KILLFOCUS) {
    if (self) self->SyncControls();
  }
  return DefSubclassProc(hwnd, msg, wp, lp);
}

LRESULT CALLBACK Frame::FindEditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                     UINT_PTR id, DWORD_PTR ref) {
  Frame* self = reinterpret_cast<Frame*>(ref);
  if (msg == WM_KEYDOWN) {
    if (wp == VK_RETURN) {
      bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
      if (self) {
        if (shift)
          self->viewObj_.FindPrev();
        else
          self->viewObj_.FindNext();
        self->UpdateFindStatus();
      }
      return 0;
    }
    if (wp == VK_ESCAPE) {
      if (self) self->ShowFindBar(false);
      return 0;
    }
  }
  if (msg == WM_CHAR && wp == VK_RETURN) return 0;
  return DefSubclassProc(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------- messages
LRESULT Frame::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_CREATE: {
      ui::InitCommonControlsOnce();
      view_ = viewObj_.Create(hwnd_, 101);
      sidebar_ = sidebarObj_.Create(hwnd_, 102);
      DragAcceptFiles(hwnd_, TRUE);
      if (view_) DragAcceptFiles(view_, TRUE);

      pageEdit_ = CreateWindowExW(
          WS_EX_CLIENTEDGE, L"EDIT", L"",
          WS_CHILD | WS_VISIBLE | ES_CENTER | ES_NUMBER | ES_AUTOHSCROLL, 0, 0,
          10, 10, hwnd_, (HMENU)ID_PAGE_EDIT, instance_, nullptr);
      findEdit_ = CreateWindowExW(
          WS_EX_CLIENTEDGE, L"EDIT", L"",
          WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hwnd_,
          (HMENU)ID_FIND_EDIT, instance_, nullptr);
      SendMessageW(pageEdit_, WM_SETFONT, (WPARAM)ui::g.fontUI, TRUE);
      SendMessageW(findEdit_, WM_SETFONT, (WPARAM)ui::g.fontUI, TRUE);
      SetWindowSubclass(pageEdit_, PageEditProc, 1, (DWORD_PTR)this);
      SetWindowSubclass(findEdit_, FindEditProc, 1, (DWORD_PTR)this);

      viewObj_.onStateChanged = [this]() { OnViewStateChanged(); };
      viewObj_.onOpenRequest = [this]() {
        std::wstring path;
        if (PromptOpenFile(hwnd_, &path)) OpenDocument(path);
      };
      viewObj_.onOpenUri = [this](const std::wstring& uri) { OpenUri(uri); };
      viewObj_.onOpenRecent = [this](int index) {
        if (index >= 0 && index < (int)recentFiles_.size())
          OpenDocument(recentFiles_[index]);
      };
      sidebarObj_.onJumpPage = [this](int page) {
        viewObj_.GoToPage(page);
        viewObj_.FocusView();
      };
      sidebarObj_.onOpenUri = [this](const std::wstring& uri) { OpenUri(uri); };

      BuildAccelerators();
      RefreshRecentList();

      sidebarWidth_ = ui::D(kSidebarWidthDip);
      viewObj_.SetDocument(nullptr, nullptr);
      sidebarObj_.SetDocument(nullptr, nullptr);

      WINDOWPLACEMENT wp{};
      if (LoadWindowPlacement(&wp)) {
        wp.length = sizeof(wp);
        // Never restore a minimized/hidden window, and keep it on a monitor if
        // the saved position is off-screen (e.g. second monitor unplugged).
        if (wp.showCmd != SW_SHOWMAXIMIZED) wp.showCmd = SW_SHOWNORMAL;
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        RECT& r = wp.rcNormalPosition;
        bool visible = r.right > work.left + ui::D(40) &&
                       r.left < work.right - ui::D(40) &&
                       r.bottom > work.top + ui::D(40) &&
                       r.top < work.bottom - ui::D(40);
        if (!visible || r.right - r.left < ui::D(400) ||
            r.bottom - r.top < ui::D(300)) {
          int w = std::min<int>(ui::D(1280), work.right - work.left - ui::D(40));
          int h = std::min<int>(ui::D(860), work.bottom - work.top - ui::D(40));
          r.left = work.left + ((work.right - work.left) - w) / 2;
          r.top = work.top + ((work.bottom - work.top) - h) / 2;
          r.right = r.left + w;
          r.bottom = r.top + h;
          wp.showCmd = SW_SHOWNORMAL;
        }
        SetWindowPlacement(hwnd_, &wp);
      } else {
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int w = std::min<int>(ui::D(1280), work.right - work.left - ui::D(40));
        int h = std::min<int>(ui::D(860), work.bottom - work.top - ui::D(40));
        int x = work.left + ((work.right - work.left) - w) / 2;
        int y = work.top + ((work.bottom - work.top) - h) / 2;
        SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
      }

      Layout();
      SyncControls();
      return 0;
    }
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT:
      PaintChrome();
      return 0;
    case WM_SIZE:
      Layout();
      return 0;
    case WM_GETMINMAXINFO: {
      MINMAXINFO* mmi = reinterpret_cast<MINMAXINFO*>(lp);
      int minW = std::max(ui::D(980), toolbarWidth_ + ui::D(16));
      RECT work{};
      if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) {
        minW = std::min<int>(minW, work.right - work.left - ui::D(20));
      }
      mmi->ptMinTrackSize.x = minW;
      mmi->ptMinTrackSize.y = ui::D(560);
      return 0;
    }
    case WM_SETFOCUS:
      if (viewObj_.hwnd()) viewObj_.FocusView();
      return 0;
    case WM_COMMAND: {
      int id = LOWORD(wp);
      if (id == ID_FIND_EDIT && HIWORD(wp) == EN_CHANGE) {
        SetTimer(hwnd_, kFindTimer, 300, nullptr);
        return 0;
      }
      if (id == ID_PAGE_EDIT && HIWORD(wp) == EN_CHANGE) return 0;
      if (id >= ID_OPEN && id <= ID_ABOUT) {
        Execute(id);
        return 0;
      }
      return 0;
    }
    case WM_TIMER:
      if (wp == kFindTimer) {
        KillTimer(hwnd_, kFindTimer);
        StartFindFromEdit();
      }
      return 0;
    case WM_DROPFILES:
      HandleDrop((HDROP)wp);
      return 0;
    case WM_APP_RENDER_DONE: {
      int page = (int)wp - 1;
      int scaleMilli = (int)lp;
      if (page >= 0 && viewObj_.ScaleMilliMatches(scaleMilli)) {
        // A page bitmap at the current zoom: repaint just that page instead of
        // the whole view (this is what made fast scrolling look like it was
        // flashing).
        viewObj_.InvalidatePage(page);
      } else {
        sidebarObj_.Refresh();
      }
      return 0;
    }
    case WM_LBUTTONDOWN: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      int tab = TabIndexAt(pt);
      if (tab >= 0) {
        pressedTab_ = tab;
        SetCapture(hwnd_);
        InvalidateTabBar();
        return 0;
      }
      int id = HitTestToolbar(pt);
      if (id) {
        pressedButton_ = id;
        SetCapture(hwnd_);
        InvalidateToolbar();
        return 0;
      }
      int find = HitTestFindBar(pt);
      if (find) {
        pressedFindButton_ = find;
        SetCapture(hwnd_);
        InvalidateFindBar();
        return 0;
      }
      return 0;
    }
    case WM_MBUTTONDOWN: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      int tab = TabIndexAt(pt);
      if (tab >= 0) {
        CloseTab(tab, true);
        return 0;
      }
      return 0;
    }
    case WM_LBUTTONUP: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      if (pressedTab_ >= 0) {
        int tab = TabIndexAt(pt);
        int pressed = pressedTab_;
        pressedTab_ = -1;
        ReleaseCapture();
        InvalidateTabBar();
        if (tab == pressed && tab >= 0) {
          ActivateTab(tab);
          viewObj_.FocusView();
        }
        return 0;
      }
      if (pressedButton_) {
        int id = HitTestToolbar(pt);
        int pressed = pressedButton_;
        pressedButton_ = 0;
        ReleaseCapture();
        InvalidateToolbar();
        if (id == pressed) Execute(id);
        return 0;
      }
      if (pressedFindButton_) {
        int hit = HitTestFindBar(pt);
        int pressed = pressedFindButton_;
        pressedFindButton_ = 0;
        ReleaseCapture();
        InvalidateFindBar();
        if (hit == pressed) {
          if (pressed == 1) {
            viewObj_.FindPrev();
            UpdateFindStatus();
          } else if (pressed == 2) {
            viewObj_.FindNext();
            UpdateFindStatus();
          } else if (pressed == 3) {
            ShowFindBar(false);
          }
        }
        return 0;
      }
      return 0;
    }
    case WM_MOUSEMOVE: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      int tab = TabIndexAt(pt);
      int id = HitTestToolbar(pt);
      int find = HitTestFindBar(pt);
      bool tabChanged = (tab != hoverTab_);
      bool toolbarChanged = (id != hoverButton_);
      bool findChanged = (find != hoverFindButton_);
      hoverTab_ = tab;
      hoverButton_ = id;
      hoverFindButton_ = find;
      if (tabChanged) InvalidateTabBar();
      if (toolbarChanged) InvalidateToolbar();
      if (findChanged) InvalidateFindBar();
      if (!trackingLeave_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
        trackingLeave_ = true;
      }
      return 0;
    }
    case WM_MOUSELEAVE:
      trackingLeave_ = false;
      if (hoverButton_ || hoverFindButton_ || hoverTab_ >= 0) {
        hoverButton_ = 0;
        hoverFindButton_ = 0;
        hoverTab_ = -1;
        InvalidateChrome();
      }
      return 0;
    case WM_MOUSEWHEEL: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd_, &pt);
      if (PtInRect(&tabBarRect_, pt) && tabRects_.size() > 1) {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        tabScroll_ -= delta / 120 * ui::D(60);
        tabScroll_ = std::max(0, tabScroll_);
        ComputeTabRects();
        InvalidateTabBar();
        return 0;
      }
      // Give the view a chance to handle wheel input even when the pointer is
      // over chrome.
      return SendMessageW(view_, msg, wp, lp);
    }
    case WM_DPICHANGED: {
      int dpi = HIWORD(wp);
      ui::UpdateDpi(dpi);
      RECT* prc = reinterpret_cast<RECT*>(lp);
      SetWindowPos(hwnd_, nullptr, prc->left, prc->top, prc->right - prc->left,
                   prc->bottom - prc->top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
      sidebarWidth_ = ui::D(kSidebarWidthDip);
      if (pageEdit_)
        SendMessageW(pageEdit_, WM_SETFONT, (WPARAM)ui::g.fontUI, TRUE);
      if (findEdit_)
        SendMessageW(findEdit_, WM_SETFONT, (WPARAM)ui::g.fontUI, TRUE);
      viewObj_.OnDpiChanged();
      Layout();
      sidebarObj_.Refresh();
      return 0;
    }
    case WM_CLOSE: {
      WINDOWPLACEMENT wp{};
      wp.length = sizeof(wp);
      if (!fullScreen_ && GetWindowPlacement(hwnd_, &wp)) {
        SaveWindowPlacement(&wp);
      }
      DestroyWindow(hwnd_);
      return 0;
    }
    case WM_DESTROY: {
      viewObj_.SetDocument(nullptr, nullptr);
      sidebarObj_.SetDocument(nullptr, nullptr);
      for (auto& tab : tabs_) {
        if (tab->renderer) tab->renderer->Stop();
        if (tab->doc) tab->doc->Close();
      }
      tabs_.clear();
      activeTab_ = -1;
      if (accel_) {
        DestroyAcceleratorTable(accel_);
        accel_ = nullptr;
      }
      PostQuitMessage(0);
      return 0;
    }
    default:
      break;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}
