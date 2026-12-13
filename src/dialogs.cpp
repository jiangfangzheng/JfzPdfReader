#include "dialogs.h"

#include <commdlg.h>

#include "ui.h"

namespace {

const wchar_t* kPasswordClass = L"JfzPasswordDlg";
constexpr int kPasswordEditId = 1001;

struct PasswordContext {
  HWND hwnd = nullptr;
  HWND edit = nullptr;
  HWND label = nullptr;
  HWND ok = nullptr;
  HWND cancel = nullptr;
  bool accepted = false;
  std::wstring text;
};

LRESULT CALLBACK PasswordProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  PasswordContext* ctx =
      reinterpret_cast<PasswordContext*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  switch (msg) {
    case WM_NCCREATE: {
      CREATESTRUCTW* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
      return TRUE;
    }
    case WM_CREATE: {
      ctx = reinterpret_cast<PasswordContext*>(
          GetWindowLongPtrW(hwnd, GWLP_USERDATA));
      if (!ctx) return -1;
      HINSTANCE inst = (HINSTANCE)GetWindowLongPtrW(hwnd, GWLP_HINSTANCE);
      ctx->hwnd = hwnd;
      RECT rc;
      GetClientRect(hwnd, &rc);
      int w = rc.right, h = rc.bottom;
      int pad = ui::D(18);

      ctx->label = CreateWindowExW(
          0, L"STATIC", L"此 PDF 文件已加密，请输入打开密码：",
          WS_CHILD | WS_VISIBLE | SS_LEFT, pad, pad, w - pad * 2, ui::D(22),
          hwnd, nullptr, inst, nullptr);
      ctx->edit = CreateWindowExW(
          WS_EX_CLIENTEDGE, L"EDIT", L"",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
          pad, pad + ui::D(30), w - pad * 2, ui::D(32), hwnd,
          (HMENU)(INT_PTR)kPasswordEditId, inst, nullptr);
      int btnW = ui::D(88), btnH = ui::D(32);
      int btnY = h - pad - btnH;
      ctx->ok = CreateWindowExW(0, L"BUTTON", L"确定",
                                WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                    BS_DEFPUSHBUTTON,
                                w - pad - btnW * 2 - ui::D(10), btnY, btnW,
                                btnH, hwnd, (HMENU)IDOK, inst, nullptr);
      ctx->cancel = CreateWindowExW(0, L"BUTTON", L"取消",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                    w - pad - btnW, btnY, btnW, btnH, hwnd,
                                    (HMENU)IDCANCEL, inst, nullptr);
      SendMessageW(ctx->label, WM_SETFONT, (WPARAM)ui::g.fontUI, TRUE);
      SendMessageW(ctx->edit, WM_SETFONT, (WPARAM)ui::g.fontTitle, TRUE);
      SendMessageW(ctx->ok, WM_SETFONT, (WPARAM)ui::g.fontUI, TRUE);
      SendMessageW(ctx->cancel, WM_SETFONT, (WPARAM)ui::g.fontUI, TRUE);
      return 0;
    }
    case WM_COMMAND: {
      if (!ctx) return 0;
      int id = LOWORD(wp);
      if (id == IDOK) {
        wchar_t buf[512]{};
        GetWindowTextW(ctx->edit, buf, 511);
        ctx->text = buf;
        ctx->accepted = true;
        DestroyWindow(hwnd);
        return 0;
      }
      if (id == IDCANCEL) {
        ctx->accepted = false;
        DestroyWindow(hwnd);
        return 0;
      }
      return 0;
    }
    case WM_CLOSE:
      if (ctx) ctx->accepted = false;
      DestroyWindow(hwnd);
      return 0;
    case WM_CTLCOLORSTATIC: {
      HDC dc = (HDC)wp;
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, ui::kText);
      return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    }
    default:
      break;
  }
  return DefWindowProcW(hwnd, msg, wp, lp);
}

void CenterOnOwner(HWND hwnd, HWND owner) {
  RECT rc{}, orc{};
  GetWindowRect(hwnd, &rc);
  if (owner && IsWindow(owner))
    GetWindowRect(owner, &orc);
  else
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &orc, 0);
  int w = rc.right - rc.left, h = rc.bottom - rc.top;
  int x = orc.left + ((orc.right - orc.left) - w) / 2;
  int y = orc.top + ((orc.bottom - orc.top) - h) / 2;
  SetWindowPos(hwnd, HWND_TOP, x, y, 0, 0, SWP_NOSIZE);
}

}  // namespace

bool PromptPassword(HWND owner, std::wstring* password) {
  static bool registered = false;
  HINSTANCE inst = GetModuleHandleW(nullptr);
  if (!registered) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = PasswordProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = kPasswordClass;
    RegisterClassExW(&wc);
    registered = true;
  }

  int w = ui::D(430), h = ui::D(232);
  PasswordContext ctx;
  HWND hwnd = CreateWindowExW(
      WS_EX_DLGMODALFRAME, kPasswordClass, L"需要密码",
      WS_POPUP | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT, w, h,
      owner, nullptr, inst, &ctx);
  if (!hwnd) return false;
  ctx.hwnd = hwnd;
  CenterOnOwner(hwnd, owner);
  if (owner) EnableWindow(owner, FALSE);
  ShowWindow(hwnd, SW_SHOW);
  SetForegroundWindow(hwnd);
  SetFocus(ctx.edit);

  MSG msg;
  while (IsWindow(hwnd)) {
    if (GetMessageW(&msg, nullptr, 0, 0) <= 0) break;
    if (!IsDialogMessageW(hwnd, &msg)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
  }

  if (owner) {
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
  }
  if (ctx.accepted) {
    if (password) *password = ctx.text;
    return true;
  }
  return false;
}

bool PromptOpenFile(HWND owner, std::wstring* path) {
  wchar_t file[MAX_PATH * 2]{};
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = owner;
  ofn.lpstrFilter = L"PDF 文件 (*.pdf)\0*.pdf\0所有文件 (*.*)\0*.*\0";
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH * 2;
  ofn.lpstrTitle = L"打开 PDF 文件";
  ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
              OFN_NOCHANGEDIR;
  ofn.lpstrDefExt = L"pdf";
  if (!GetOpenFileNameW(&ofn)) return false;
  if (path) *path = file;
  return true;
}

bool PromptSaveFile(HWND owner, const std::wstring& suggested,
                    std::wstring* path) {
  wchar_t file[MAX_PATH * 2]{};
  if (!suggested.empty()) wcsncpy_s(file, suggested.c_str(), _TRUNCATE);
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof(ofn);
  ofn.hwndOwner = owner;
  ofn.lpstrFilter = L"PDF 文件 (*.pdf)\0*.pdf\0";
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH * 2;
  ofn.lpstrTitle = L"另存为";
  ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST |
              OFN_NOCHANGEDIR;
  ofn.lpstrDefExt = L"pdf";
  if (!GetSaveFileNameW(&ofn)) return false;
  if (path) *path = file;
  return true;
}

void ShowAboutDialog(HWND owner) {
  // Read the version from the pdfium.dll that is actually loaded, so replacing
  // the DLL is enough to update what the UI reports.
  std::wstring text =
      L"JfzPdfReader 1.0\n\n"
      L"轻量、纯净的 PDF 阅读器。\n"
      L"PDF 解析与渲染：" + PdfiumVersionLabel() + L"（BSD-3-Clause）\n"
      L"界面：原生 Win32 / GDI，无第三方 UI 框架\n"
      L"运行时仅依赖同目录下的 pdfium.dll\n\n"
      L"功能：多标签页、连续/单页浏览、缩放、旋转、文本选择与复制、\n"
      L"查找、目录、缩略图、打印、加密文档查看。";
  MessageBoxW(owner, text.c_str(), L"关于 JfzPdfReader",
              MB_OK | MB_ICONINFORMATION);
}

static std::wstring PdfDateToText(const std::wstring& raw) {
  if (raw.size() >= 6 && raw[0] == L'D' && raw[1] == L':') {
    std::wstring s = raw.substr(2);
    if (s.size() >= 14) {
      return s.substr(0, 4) + L"-" + s.substr(4, 2) + L"-" + s.substr(6, 2) +
             L" " + s.substr(8, 2) + L":" + s.substr(10, 2) + L":" +
             s.substr(12, 2);
    }
    return s;
  }
  return raw;
}

void ShowDocumentProperties(HWND owner, PdfDocument& doc,
                            const std::wstring& path) {
  if (!doc.IsOpen()) return;
  std::wstring text;
  text += L"文件：\n  " + path + L"\n\n";
  PdfPageSize ps = doc.PageSize(0);
  text += L"页数：" + FormatInt(doc.PageCount()) + L"\n";
  text += FormatW(L"首页尺寸：%.1f × %.1f pt（%.1f × %.1f mm）\n", ps.w, ps.h,
                  ps.w * 25.4 / 72.0, ps.h * 25.4 / 72.0);

  auto add = [&](const wchar_t* label, const char* tag) {
    std::wstring v = doc.Meta(tag);
    if (!v.empty()) text += std::wstring(label) + L"：" + v + L"\n";
  };
  add(L"标题", "Title");
  add(L"作者", "Author");
  add(L"主题", "Subject");
  add(L"关键词", "Keywords");
  add(L"创建工具", "Creator");
  add(L"生成器", "Producer");
  std::wstring created = doc.Meta("CreationDate");
  if (!created.empty()) text += L"创建时间：" + PdfDateToText(created) + L"\n";
  std::wstring modified = doc.Meta("ModDate");
  if (!modified.empty()) text += L"修改时间：" + PdfDateToText(modified) + L"\n";

  int rev = doc.SecurityRevision();
  text += std::wstring(L"加密：") + (rev > 0 ? L"是" : L"否") + L"\n";
  unsigned long perms = doc.Permissions();
  text += std::wstring(L"允许打印：") +
          (((perms & 0x0004) != 0 || rev <= 0) ? L"是" : L"否") + L"\n";
  text += std::wstring(L"允许复制：") +
          (((perms & 0x0010) != 0 || rev <= 0) ? L"是" : L"否") + L"\n";

  MessageBoxW(owner, text.c_str(), L"文档属性", MB_OK | MB_ICONINFORMATION);
}
