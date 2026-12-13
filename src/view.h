// Scrollable PDF page view with text selection and find highlighting.
#pragma once

#include "common.h"
#include "pdf_doc.h"
#include "render.h"
#include "ui.h"

#include <functional>

class PdfView {
 public:
  static ATOM RegisterClass(HINSTANCE instance);

  PdfView();
  ~PdfView();

  HWND Create(HWND parent, int id);
  HWND hwnd() const { return hwnd_; }

  void SetDocument(PdfDocument* doc, PageRenderer* renderer);
  void OnDocumentOpened();   // reset view state for a freshly opened file
  void OnDocumentClosed();
  bool HasDocument() const { return doc_ != nullptr && doc_->IsOpen(); }

  // ---- state ----
  int PageCount() const;
  int CurrentPage() const;
  double Zoom() const { return zoom_; }
  int Rotation() const { return rotation_; }
  bool Continuous() const { return continuous_; }

  // ---- commands ----
  void GoToPage(int page, bool center = true);
  void NextPage();
  void PrevPage();
  void FirstPage();
  void LastPage();

  void ZoomIn();
  void ZoomOut();
  void SetZoom(double zoom, bool keepCenter = true);
  void ZoomAtPoint(double zoom, POINT clientPoint);
  void FitWidth();
  void FitPage();
  void ActualSize();

  void RotateCW();
  void RotateCCW();
  void SetContinuous(bool on);

  void CopySelection();
  void SelectAll();
  void ClearSelection();

  void StartSearch(const std::wstring& text);
  void StopSearch();
  void FindNext();
  void FindPrev();
  int MatchCount() const;
  int MatchIndex() const;
  bool Searching() const { return searching_.load(); }

  void RefreshLayout();
  void Invalidate() { InvalidateRect(hwnd_, nullptr, FALSE); }
  // Repaint only one page's area (used when its bitmap finishes rendering).
  void InvalidatePage(int page);
  bool ScaleMilliMatches(int scaleMilli) const;
  void FocusView();

  // ---- per-tab state ---------------------------------------------------
  struct ViewSnapshot {
    double zoom = 1.0;
    int rotation = 0;
    bool continuous = true;
    int page = 0;
    int scrollX = 0;
    int scrollY = 0;
  };
  ViewSnapshot CaptureState() const;
  void ApplyState(const ViewSnapshot& state);

  // Recent files shown on the welcome screen (no menu bar any more).
  void SetRecentFiles(const std::vector<std::wstring>& files);
  std::function<void(int)> onOpenRecent;

  void OnDpiChanged();

  // Called by the frame for wheel/scrollbar updates from other controls.
  void ScrollBy(int dxPx, int dyPx);

  // ---- callbacks ----
  std::function<void()> onStateChanged;
  std::function<void()> onOpenRequest;
  std::function<void(const std::wstring&)> onOpenUri;

 private:
  struct PageLayout {
    int x = 0, y = 0, w = 0, h = 0;
  };
  struct Match {
    int page = 0;
    int start = 0;
    int count = 0;
  };

  static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
  LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

  void ComputeLayout();
  void UpdateScrollBars();
  void NotifyState();

  double Scale() const { return zoom_ * ui::g.dpi / 72.0; }
  int PageWidthPx(int page) const;
  int PageHeightPx(int page) const;

  void Paint();
  void PaintWelcome(HDC dc, const RECT& client);
  void PaintPage(HDC dc, int page, const PageLayout& layout, const RECT& client);
  void RequestVisible();
  bool PageAtPoint(POINT pt, int* page, int* localX, int* localY) const;
  bool PointToPage(POINT pt, int* page, double* pageX, double* pageY,
                   int* localX, int* localY) const;
  int CharIndexAtPoint(POINT pt, int* page);
  RECT PageRectOnScreen(int page) const;
  int PageIndexAtScroll() const;
  void CenterOnPagePoint(int page, double pageX, double pageY);

  void OnMouseDown(UINT msg, int x, int y);
  void OnMouseMove(int x, int y, bool leftDown);
  void OnMouseUp(int x, int y);
  void OnMouseWheel(int delta, int x, int y);
  void OnKeyDown(WPARAM key);
  void OnScroll(int bar, int code);
  void UpdateCursor(POINT pt);

  void SelectWord(int page, int charIndex);
  bool ActivateLinkAt(int page, double pageX, double pageY);
  RECT WelcomeButtonRect() const;

  void JumpToMatch(int index);
  void PostSearchDone();
  void RunSearch(std::wstring text, int gen);

  HWND hwnd_ = nullptr;
  HWND parent_ = nullptr;
  PdfDocument* doc_ = nullptr;
  PageRenderer* renderer_ = nullptr;

  double zoom_ = 1.0;
  int rotation_ = 0;
  bool continuous_ = true;
  int currentPage_ = 0;

  std::vector<PageLayout> layout_;
  int contentW_ = 0, contentH_ = 0;
  int scrollX_ = 0, scrollY_ = 0;
  int offsetX_ = 0, offsetY_ = 0;  // extra centering offset used while painting
  bool layoutDirty_ = true;
  bool vScrollShown_ = true;
  bool hScrollShown_ = true;

  // selection
  int selPage_ = -1;
  int selAnchor_ = -1;
  int selCaret_ = -1;
  bool selecting_ = false;

  // links under cursor
  int hoverPage_ = -1;
  int hoverLink_ = -1;
  std::vector<PdfLinkItem> hoverLinks_;
  HCURSOR cursorHand_ = nullptr;
  HCURSOR cursorArrow_ = nullptr;
  HCURSOR cursorIBeam_ = nullptr;

  // find
  std::wstring query_;
  std::vector<Match> matches_;
  int matchIndex_ = -1;
  std::atomic<int> searchGen_{0};
  std::atomic<bool> searching_{false};
  std::thread searchThread_;
  std::mutex searchMutex_;

  bool panning_ = false;
  POINT panStart_{};
  int panScrollX_ = 0, panScrollY_ = 0;

  DWORD lastZoomTick_ = 0;

  ui::Buffer buffer_;
  HFONT fontBig_ = nullptr;
  bool welcomeHover_ = false;
  std::vector<std::wstring> recentFiles_;
  std::vector<RECT> recentRects_;
  int hoverRecent_ = -1;
};
