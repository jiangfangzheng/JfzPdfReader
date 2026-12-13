// Main application window: toolbar, tab bar, find bar, status bar, commands.
#pragma once

#include "common.h"
#include "pdf_doc.h"
#include "render.h"
#include "sidebar.h"
#include "view.h"

class Frame {
 public:
  static ATOM RegisterClass(HINSTANCE instance);

  explicit Frame(HINSTANCE instance);
  ~Frame();

  bool Create(const std::wstring& initialPath);
  int Run();

  // Password supplied on the command line (used for the first open attempt).
  void SetInitialPassword(const std::wstring& password) {
    initialPassword_ = password;
  }
  // Development helper: dump the parsed page/link/text structure to a file
  // and exit right after opening the document.
  void SetDumpFile(const std::wstring& path) { dumpFile_ = path; }
  // Development helper: save a copy to `path` and exit (0 = success).
  void SetSaveCopyFile(const std::wstring& path) { saveCopyFile_ = path; }

 private:
  struct TbButton {
    int id = 0;
    std::wstring text;
    RECT rect{};
    bool toggle = false;
    bool checked = false;
  };

  // One open PDF: its own document, renderer (so switching tabs keeps page
  // bitmaps cached), title, and the view snapshot to restore on activation.
  struct Tab {
    std::unique_ptr<PdfDocument> doc;
    std::unique_ptr<PageRenderer> renderer;
    std::wstring path;
    PdfView::ViewSnapshot view;
    bool hasView = false;
  };

  static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
  LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

  void BuildAccelerators();

  void Layout();
  void BuildToolbarButtons(HDC dc);
  void PaintChrome();
  void PaintToolbar(HDC dc);
  void PaintTabBar(HDC dc);
  void PaintFindBar(HDC dc);
  void PaintStatusBar(HDC dc);

  void Execute(int id);
  void ShowZoomMenu();
  void OpenUri(const std::wstring& uri);
  void OpenDocument(const std::wstring& path);

  // ---- tabs ----
  Tab* ActiveTab();
  const Tab* ActiveTab() const;
  bool HasDoc() const;
  PdfDocument* Doc();
  PageRenderer* Renderer();
  std::wstring ActivePath() const;
  void ActivateTab(int index);
  void CloseTab(int index, bool confirm);
  void SaveTabViewState();
  void ComputeTabRects();
  int TabIndexAt(POINT pt) const;
  void EnsureActiveTabVisible();
  void InvalidateTabBar();
  void UpdateTabBar();
  void RefreshRecentList();

  void SaveAs();
  void PrintDocument();
  void ShowFindBar(bool show);
  void UpdateFindStatus();
  void SetSidebarVisible(bool visible);
  void ToggleFullScreen();
  void HandleDrop(HDROP drop);
  void CommitPageEdit();
  void StartFindFromEdit();

  void SyncControls();
  void UpdateTitle();
  void UpdateStatus();
  void OnViewStateChanged();

  int HitTestToolbar(POINT pt) const;
  int HitTestFindBar(POINT pt) const;
  void InvalidateStatus();
  void InvalidateFindBar();
  void InvalidateToolbar();
  void InvalidateChrome();
  std::wstring FindStatusText() const;

  static LRESULT CALLBACK PageEditProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR,
                                       DWORD_PTR);
  static LRESULT CALLBACK FindEditProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR,
                                       DWORD_PTR);

  HINSTANCE instance_ = nullptr;
  HWND hwnd_ = nullptr;
  HWND view_ = nullptr;
  HWND sidebar_ = nullptr;
  HWND pageEdit_ = nullptr;
  HWND findEdit_ = nullptr;

  std::vector<std::unique_ptr<Tab>> tabs_;
  int activeTab_ = -1;

  PdfView viewObj_;
  Sidebar sidebarObj_;

  std::wstring findQuery_;
  std::wstring initialPassword_;
  std::wstring dumpFile_;
  std::wstring saveCopyFile_;
  std::vector<std::wstring> recentFiles_;
  bool sidebarVisible_ = true;
  int sidebarWidth_ = 0;
  bool findVisible_ = false;
  bool fullScreen_ = false;
  LONG_PTR savedStyle_ = 0;
  WINDOWPLACEMENT savedPlacement_{};

  HACCEL accel_ = nullptr;

  std::vector<TbButton> buttons_;
  std::vector<int> separators_;
  int toolbarWidth_ = 0;
  RECT pageEditRect_{};
  RECT pageCountRect_{};
  RECT zoomRect_{};
  RECT findLabelRect_{};
  RECT findEditRect_{};
  RECT findPrevRect_{};
  RECT findNextRect_{};
  RECT findCloseRect_{};
  RECT findStatusRect_{};
  RECT toolbarRect_{};
  RECT tabBarRect_{};
  RECT findBarRect_{};
  RECT statusRect_{};

  // Tab strip layout / interaction.
  std::vector<RECT> tabRects_;
  std::vector<int> tabWidths_;
  int tabScroll_ = 0;
  int hoverTab_ = -1;
  int pressedTab_ = -1;

  // Cached presentation state, used to skip needless repaints (and flicker).
  int lastStatusPage_ = -1;
  int lastStatusZoom_ = -1;
  std::wstring lastStatusPath_;
  std::wstring lastFindStatus_;
  std::wstring lastTitle_;

  int hoverButton_ = -1;
  int pressedButton_ = -1;
  int hoverFindButton_ = -1;
  int pressedFindButton_ = -1;
  bool syncing_ = false;
  bool layoutReady_ = false;
  bool lastDocOpen_ = false;
  bool trackingLeave_ = false;

  ui::Buffer chromeBuffer_;
};
