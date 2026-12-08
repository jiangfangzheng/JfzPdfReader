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
void Frame::BuildMenu() {
  HMENU bar = CreateMenu();

  HMENU file = CreatePopupMenu();
  AppendMenuW(file, MF_STRING, ID_OPEN, L"打开(&O)...\tCtrl+O");
  AppendMenuW(file, MF_STRING, ID_SAVEAS, L"另存为(&A)...\tCtrl+S");
  AppendMenuW(file, MF_STRING, ID_PRINT, L"打印(&P)...\tCtrl+P");
  AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  recentMenu_ = CreatePopupMenu();
  AppendMenuW(file, MF_POPUP, (UINT_PTR)recentMenu_, L"最近打开(&R)");
  AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file, MF_STRING, ID_PROPERTIES, L"文档属性(&D)");
  AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(file, MF_STRING, ID_EXIT, L"退出(&X)");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, L"文件(&F)");

  HMENU edit = CreatePopupMenu();
  AppendMenuW(edit, MF_STRING, ID_COPY, L"复制(&C)\tCtrl+C");
  AppendMenuW(edit, MF_STRING, ID_SELECTALL, L"全选(&A)\tCtrl+A");
  AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(edit, MF_STRING, ID_FIND, L"查找(&F)...\tCtrl+F");
  AppendMenuW(edit, MF_STRING, ID_FIND_NEXT, L"查找下一个\tF3");
  AppendMenuW(edit, MF_STRING, ID_FIND_PREV, L"查找上一个\tShift+F3");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)edit, L"编辑(&E)");

  HMENU view = CreatePopupMenu();
  AppendMenuW(view, MF_STRING, ID_ZOOM_IN, L"放大\t+");
  AppendMenuW(view, MF_STRING, ID_ZOOM_OUT, L"缩小\t-");
  AppendMenuW(view, MF_STRING, ID_ZOOM_ACTUAL, L"实际大小(100%)\tCtrl+0");
  AppendMenuW(view, MF_STRING, ID_FIT_WIDTH, L"适合宽度\tCtrl+1");
  AppendMenuW(view, MF_STRING, ID_FIT_PAGE, L"适合页面\tCtrl+2");
  AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(view, MF_STRING, ID_ROTATE_CCW, L"向左旋转 90°");
  AppendMenuW(view, MF_STRING, ID_ROTATE_CW, L"向右旋转 90°");
  AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(view, MF_STRING, ID_TOGGLE_CONTINUOUS, L"连续滚动");
  AppendMenuW(view, MF_STRING, ID_TOGGLE_SIDEBAR, L"显示侧栏");
  AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(view, MF_STRING, ID_FULLSCREEN, L"全屏\tF11");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)view, L"查看(&V)");

  HMENU help = CreatePopupMenu();
  AppendMenuW(help, MF_STRING, ID_ABOUT, L"关于 JfzPdfReader(&A)");
  AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, L"帮助(&H)");

  SetMenu(hwnd_, bar);
  RebuildRecentMenu();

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

void Frame::RebuildRecentMenu() {
  if (!recentMenu_) return;
  while (GetMenuItemCount(recentMenu_) > 0)
    DeleteMenu(recentMenu_, 0, MF_BYPOSITION);
  auto files = LoadRecentFiles(10);
  if (files.empty()) {
    AppendMenuW(recentMenu_, MF_STRING | MF_GRAYED, 0, L"（无记录）");
    return;
  }
  for (size_t i = 0; i < files.size(); ++i) {
    std::wstring label = FormatW(L"%d  %s", (int)i + 1, files[i].c_str());
    AppendMenuW(recentMenu_, MF_STRING, ID_RECENT_BASE + (int)i, label.c_str());
  }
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
  toolbarWidth_ = x + ui::D(10);
}

void Frame::Layout() {
  if (!hwnd_ || !view_ || !sidebar_) return;
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int W = rc.right, H = rc.bottom;
  int tbH = ui::D(kToolbarHeightDip);
  int statusH = ui::D(kStatusHeightDip);
  int findH = findVisible_ ? ui::D(kFindHeightDip) : 0;

  HDC dc = GetDC(hwnd_);
  BuildToolbarButtons(dc);
  ReleaseDC(hwnd_, dc);

  if (sidebarWidth_ <= 0) sidebarWidth_ = ui::D(kSidebarWidthDip);
  sidebarWidth_ = ClampInt(sidebarWidth_, ui::D(160), std::max(ui::D(160), W / 2));
  bool showSidebar = sidebarVisible_ && doc_.IsOpen();
  int sideW = showSidebar ? sidebarWidth_ : 0;

  int top = tbH + findH;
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
    ShowWindow(pageEdit_, doc_.IsOpen() ? SW_SHOWNA : SW_HIDE);
  }

  int findTop = tbH;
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
  findBarRect_ = findVisible_ ? RECT{0, tbH, W, tbH + findH} : RECT{0, 0, 0, 0};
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
  if (findVisible_) PaintFindBar(mem);
  PaintStatusBar(mem);
  chromeBuffer_.EndRect(dc, ps.rcPaint);
  EndPaint(hwnd_, &ps);
}

void Frame::PaintToolbar(HDC dc) {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int h = ui::D(kToolbarHeightDip);
  RECT tb{0, 0, rc.right, h};
  ui::Fill(dc, tb, ui::kToolbar);
  ui::HLine(dc, 0, rc.right, h - 1, ui::kBorder);

  for (const auto& b : buttons_) {
    bool disabled = !doc_.IsOpen() && b.id != ID_OPEN;
    bool pressed = (pressedButton_ == b.id) && !disabled;
    bool hover = (hoverButton_ == b.id) && b.id != ID_ZOOM_MENU && !disabled;
    bool zoomHover = (hoverButton_ == ID_ZOOM_MENU) && b.id == ID_ZOOM_MENU &&
                     !disabled;
    COLORREF fill = CLR_INVALID;
    if (b.toggle && b.checked && !disabled) fill = ui::kAccentLight;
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
      doc_.IsOpen() ? FormatW(L"/ %d 页", doc_.PageCount()) : L"";
  ui::Text(dc, pageCountRect_, total, ui::kTextDim, ui::g.fontUI,
           DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

void Frame::PaintFindBar(HDC dc) {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  int top = ui::D(kToolbarHeightDip);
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
  if (!doc_.IsOpen()) return L"";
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

  bool open = doc_.IsOpen();
  std::wstring left =
      open ? FormatW(L"第 %d 页 / 共 %d 页", viewObj_.CurrentPage() + 1,
                     doc_.PageCount())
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

  std::wstring right;
  if (open) {
    WIN32_FILE_ATTRIBUTE_DATA fad{};
    uint64_t bytes = 0;
    if (GetFileAttributesExW(path_.c_str(), GetFileExInfoStandard, &fad)) {
      bytes = ((uint64_t)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    }
    right = FormatFileSize(bytes) + L"   ·   PDFium";
  } else {
    right = L"PDFium 160.0.8193";
  }
  RECT rightRc{rc.right / 2, statusRect_.top, rc.right - ui::D(16),
               statusRect_.bottom};
  ui::Text(dc, rightRc, right, ui::kTextFaint, ui::g.fontSmall,
           DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

// ---------------------------------------------------------------- commands
void Frame::Execute(int id) {
  if (!doc_.IsOpen() && id != ID_OPEN && id != ID_EXIT && id != ID_ABOUT) {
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
      if (doc_.IsOpen()) ShowDocumentProperties(hwnd_, doc_, path_);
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

void Frame::ResetDocumentState() {
  // Order matters: stop the search/render threads, close the document, and
  // only then notify the UI (so layout/title see the closed document).
  viewObj_.SetDocument(nullptr, &renderer_);
  renderer_.SetDocument(nullptr);
  doc_.Close();
  sidebarObj_.SetDocument(nullptr, &renderer_);
  path_.clear();
  viewObj_.OnDocumentClosed();
}

void Frame::OpenDocument(const std::wstring& path) {
  if (path.empty()) return;
  wchar_t full[MAX_PATH * 2]{};
  if (!GetFullPathNameW(path.c_str(), MAX_PATH * 2, full, nullptr))
    wcscpy_s(full, path.c_str());
  std::wstring fullPath = full;

  std::wstring password;
  if (!initialPassword_.empty()) {
    password = initialPassword_;
    initialPassword_.clear();
  }
  int attempts = 0;
  for (;;) {
    ResetDocumentState();

    if (doc_.Open(fullPath, password)) break;

    if (doc_.LastErrorCode() == FPDF_ERR_PASSWORD && attempts < 3) {
      ++attempts;
      std::wstring input;
      if (!PromptPassword(hwnd_, &input)) {
        CloseDocument();
        return;
      }
      password = input;
      continue;
    }
    std::wstring msg =
        L"无法打开文件：\n" + fullPath + L"\n\n" + doc_.LastError();
    MessageBoxW(hwnd_, msg.c_str(), L"JfzPdfReader", MB_OK | MB_ICONERROR);
    CloseDocument();
    return;
  }

  path_ = fullPath;
  renderer_.SetDocument(&doc_);
  viewObj_.SetDocument(&doc_, &renderer_);
  sidebarObj_.SetDocument(&doc_, &renderer_);
  // Lay out first so fit-width uses the final viewport size (the sidebar is
  // only visible while a document is open).
  lastDocOpen_ = true;
  Layout();
  viewObj_.OnDocumentOpened();
  AddRecentFile(path_);
  RebuildRecentMenu();
  ShowFindBar(false);
  OnViewStateChanged();
  viewObj_.FocusView();

  if (!saveCopyFile_.empty()) {
    bool ok = doc_.SaveCopy(saveCopyFile_);
    PostQuitMessage(ok ? 0 : 2);
    return;
  }

  if (!dumpFile_.empty()) {
    std::wstring dump = doc_.DumpStructure(10);
    FILE* fp = _wfopen(dumpFile_.c_str(), L"wb");
    if (fp) {
      std::string utf8 = WideToUtf8(dump);
      fwrite(utf8.data(), 1, utf8.size(), fp);
      fclose(fp);
    }
    PostMessageW(hwnd_, WM_CLOSE, 0, 0);
  }
}

void Frame::CloseDocument() {
  if (findVisible_) ShowFindBar(false);
  ResetDocumentState();
  OnViewStateChanged();
}

void Frame::SaveAs() {
  if (!doc_.IsOpen()) return;
  std::wstring suggested = path_;
  size_t dot = suggested.find_last_of(L'.');
  if (dot != std::wstring::npos) suggested = suggested.substr(0, dot);
  suggested += L"_副本.pdf";
  std::wstring target;
  if (!PromptSaveFile(hwnd_, suggested, &target)) return;
  if (doc_.SaveCopy(target)) {
    MessageBoxW(hwnd_, L"已保存副本。", L"JfzPdfReader",
                MB_OK | MB_ICONINFORMATION);
  } else {
    MessageBoxW(hwnd_, L"保存失败：文档可能禁止另存，或目标路径不可写。",
                L"JfzPdfReader", MB_OK | MB_ICONWARNING);
  }
}

void Frame::PrintDocument() {
  if (!doc_.IsOpen()) return;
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

  std::wstring docName = FileNameOf(path_);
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
  int pages = doc_.PageCount();
  for (int i = 0; i < pages; ++i) {
    if (StartPage(dc) <= 0) break;
    PdfPageSize ps = doc_.PageSize(i);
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
    doc_.PrintPage(i, dc, x, y, w, h, rotation);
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
  bool open = doc_.IsOpen();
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
    if (IsWindowEnabled(pageEdit_) != open) EnableWindow(pageEdit_, open);
    if ((IsWindowVisible(pageEdit_) != FALSE) != open)
      ShowWindow(pageEdit_, open ? SW_SHOWNA : SW_HIDE);
  }
  if (findEdit_ && IsWindowEnabled(findEdit_) != open)
    EnableWindow(findEdit_, open);
  syncing_ = false;
  // Repaint just the toolbar strip, and only when something actually changed:
  // repainting on every scroll tick is what made the window look like it was
  // flashing.
  if (toolbarChanged && layoutReady_) InvalidateToolbar();
}

void Frame::UpdateTitle() {
  std::wstring title = L"JfzPdfReader";
  if (doc_.IsOpen()) title = FileNameOf(path_) + L" - " + title;
  if (title == lastTitle_) return;
  lastTitle_ = title;
  SetWindowTextW(hwnd_, title.c_str());
}

void Frame::UpdateStatus() {
  int page = doc_.IsOpen() ? viewObj_.CurrentPage() : -1;
  int zoom = doc_.IsOpen() ? (int)lround(viewObj_.Zoom() * 100.0) : -1;
  if (page == lastStatusPage_ && zoom == lastStatusZoom_ &&
      path_ == lastStatusPath_)
    return;
  lastStatusPage_ = page;
  lastStatusZoom_ = zoom;
  lastStatusPath_ = path_;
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
  bool open = doc_.IsOpen();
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
      sidebarObj_.onJumpPage = [this](int page) {
        viewObj_.GoToPage(page);
        viewObj_.FocusView();
      };
      sidebarObj_.onOpenUri = [this](const std::wstring& uri) { OpenUri(uri); };

      BuildMenu();

      sidebarWidth_ = ui::D(kSidebarWidthDip);
      renderer_.Start(hwnd_, WM_APP_RENDER_DONE, &doc_);
      viewObj_.SetDocument(nullptr, &renderer_);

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
    case WM_LBUTTONUP: {
      POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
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
      int id = HitTestToolbar(pt);
      int find = HitTestFindBar(pt);
      bool toolbarChanged = (id != hoverButton_);
      bool findChanged = (find != hoverFindButton_);
      hoverButton_ = id;
      hoverFindButton_ = find;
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
      if (hoverButton_ || hoverFindButton_) {
        hoverButton_ = 0;
        hoverFindButton_ = 0;
        InvalidateChrome();
      }
      return 0;
    case WM_MOUSEWHEEL:
      // Give the view a chance to handle wheel input even when the pointer is
      // over chrome.
      return SendMessageW(view_, msg, wp, lp);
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
      renderer_.Stop();
      viewObj_.SetDocument(nullptr, nullptr);
      doc_.Close();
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
