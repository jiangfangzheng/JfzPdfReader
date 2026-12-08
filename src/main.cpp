// JfzPdfReader - a clean, self-contained PDF reader built on PDFium.
//
// This program is an independent implementation: it uses only the public
// PDFium C API (BSD-3-Clause) and the Windows SDK. It does not load, link or
// redistribute any component of the commercial 2345 reader.

#include "common.h"
#include "frame.h"
#include "pdf_doc.h"
#include "sidebar.h"
#include "ui.h"
#include "view.h"

#include "fpdfview.h"

namespace {

FILE* g_log = nullptr;

void LogLine(const char* text) {
  if (!g_log) {
    wchar_t path[MAX_PATH]{};
    GetTempPathW(MAX_PATH, path);
    std::wstring file = std::wstring(path) + L"jfz_exit.log";
    g_log = _wfopen(file.c_str(), L"a");
  }
  if (g_log) {
    fprintf(g_log, "%s\n", text);
    fflush(g_log);
  }
}

void EnableHighDpi() {
  HMODULE user32 = GetModuleHandleW(L"user32.dll");
  if (user32) {
    using SetCtxFn = BOOL(WINAPI*)(HANDLE);
    auto setCtx = reinterpret_cast<SetCtxFn>(
        GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    if (setCtx) {
      // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
      if (setCtx((HANDLE)-4)) return;
    }
    using SetAwareFn = BOOL(WINAPI*)();
    auto setAware =
        reinterpret_cast<SetAwareFn>(GetProcAddress(user32, "SetProcessDPIAware"));
    if (setAware) {
      setAware();
      return;
    }
  }
  SetProcessDPIAware();
}

int GetSystemDpi() {
  HDC dc = GetDC(nullptr);
  int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
  if (dc) ReleaseDC(nullptr, dc);
  if (dpi <= 0) dpi = 96;
  return dpi;
}

}  // namespace

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE previous, LPWSTR commandLine,
                      int showCommand) {
  (void)previous;
  (void)commandLine;
  (void)showCommand;

  EnableHighDpi();
  FPDF_InitLibrary();
  ui::InitCommonControlsOnce();
  ui::Init();
  ui::UpdateDpi(GetSystemDpi());

  Frame::RegisterClass(instance);
  PdfView::RegisterClass(instance);
  Sidebar::RegisterClass(instance);

  std::wstring initial;
  std::wstring initialPassword;
  std::wstring dumpFile;
  std::wstring saveCopyFile;
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argv) {
    for (int i = 1; i < argc; ++i) {
      std::wstring arg = argv[i];
      if (StartsWithNoCase(arg, L"--password=")) {
        initialPassword = arg.substr(11);
      } else if (StartsWithNoCase(arg, L"--dump-links=")) {
        dumpFile = arg.substr(13);
      } else if (StartsWithNoCase(arg, L"--save-copy=")) {
        saveCopyFile = arg.substr(12);
      } else if (!arg.empty() && arg[0] != L'-' && initial.empty()) {
        initial = arg;
      }
    }
    LocalFree(argv);
  }

  int result = 0;
  {
    Frame frame(instance);
    frame.SetInitialPassword(initialPassword);
    frame.SetDumpFile(dumpFile);
    frame.SetSaveCopyFile(saveCopyFile);
    if (!frame.Create(initial)) {
      MessageBoxW(nullptr, L"无法创建主窗口。", L"JfzPdfReader",
                  MB_OK | MB_ICONERROR);
      FPDF_DestroyLibrary();
      ui::Shutdown();
      return 1;
    }
    LogLine("before Run");
    result = frame.Run();
    LogLine("after Run");
  }

  LogLine("after frame dtor");
  ui::Shutdown();
  LogLine("after ui shutdown");
  FPDF_DestroyLibrary();
  LogLine("after pdfium destroy");
  return result;
}
