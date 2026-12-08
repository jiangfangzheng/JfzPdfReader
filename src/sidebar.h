// Left side panel: page thumbnails and document outline.
#pragma once

#include "common.h"
#include "pdf_doc.h"
#include "render.h"
#include "ui.h"

#include <functional>

class Sidebar {
 public:
  static ATOM RegisterClass(HINSTANCE instance);

  Sidebar() = default;
  ~Sidebar();

  HWND Create(HWND parent, int id);
  HWND hwnd() const { return hwnd_; }

  void SetDocument(PdfDocument* doc, PageRenderer* renderer);
  void OnDocumentChanged();
  void SetCurrentPage(int page);
  void Refresh();  // repaint + request thumbnails

  int Tab() const { return tab_; }
  void SetTab(int tab);

  std::function<void(int page)> onJumpPage;
  std::function<void(const std::wstring&)> onOpenUri;

 private:
  struct ThumbItem {
    RECT rect;    // whole item (thumbnail + label)
    RECT thumb;   // thumbnail image area
  };

  static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
  LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp);

  void ComputeThumbLayout();
  void ComputeOutlineVisible();
  void UpdateScrollBar();
  void Paint();
  void PaintTabs(HDC dc, const RECT& client, int tabHeight);
  void PaintThumbs(HDC dc, const RECT& content);
  void PaintOutline(HDC dc, const RECT& content);
  void RequestThumbs();
  int HitTab(POINT pt) const;
  int HitThumb(POINT pt) const;
  int HitOutlineRow(POINT pt) const;
  RECT TabRect(int index) const;
  RECT ContentRect() const;

  HWND hwnd_ = nullptr;
  PdfDocument* doc_ = nullptr;
  PageRenderer* renderer_ = nullptr;

  int tab_ = 0;  // 0 = thumbnails, 1 = outline
  int currentPage_ = 0;
  int scrollY_ = 0;
  int hoverThumb_ = -1;
  int hoverOutline_ = -1;

  std::vector<ThumbItem> thumbs_;
  int contentHeight_ = 0;

  std::vector<PdfOutlineItem> outline_;
  std::vector<int> visibleOutline_;
  std::vector<bool> expanded_;
  std::vector<bool> hasKids_;
  std::vector<std::vector<int>> children_;

  ui::Buffer buffer_;
};
