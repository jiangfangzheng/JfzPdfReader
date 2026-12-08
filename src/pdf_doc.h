// Thin, thread-safe wrapper around the PDFium C API.
#pragma once

#include "common.h"

#include "fpdfview.h"
#include "fpdf_text.h"
#include "fpdf_doc.h"
#include "fpdf_annot.h"
#include "fpdf_save.h"

struct PdfPageSize {
  double w = 612.0;  // points, already accounting for /Rotate
  double h = 792.0;
};

struct FRect {
  float left = 0, top = 0, right = 0, bottom = 0;
};

struct PdfOutlineItem {
  std::wstring title;
  int level = 0;
  int page = -1;  // 0-based destination page, -1 when none
  std::wstring uri;
  int parent = -1;
  bool hasChildren = false;
  bool expanded = true;
};

struct PdfLinkItem {
  float left = 0, top = 0, right = 0, bottom = 0;  // page space, points
  int destPage = -1;
  std::wstring uri;
};

class PdfDocument {
 public:
  PdfDocument();
  ~PdfDocument();

  // Returns true on success. On failure, LastError() describes the reason.
  bool Open(const std::wstring& path, const std::wstring& password);
  void Close();
  bool IsOpen() const { return doc_ != nullptr; }
  const std::wstring& Path() const { return path_; }
  std::wstring LastError() const { return lastError_; }
  int LastErrorCode() const { return lastErrorCode_; }

  int PageCount() const { return pageCount_; }
  PdfPageSize PageSize(int index);

  // Renders a page into a top-down BGRA buffer. scale = pixels per point.
  // Returns false if the page could not be loaded/rendered.
  bool RenderPage(int index, double scale, int rotation, bool forPrint,
                  std::vector<uint8_t>* bgra, int* outWidth, int* outHeight);

  // --- text -------------------------------------------------------------
  int CharCount(int index);
  int CharIndexAt(int index, double pageX, double pageY);
  std::wstring PageText(int index);
  std::wstring TextRange(int index, int start, int count);
  // Rects in page space (points, origin top-left).
  std::vector<FRect> TextRects(int index, int start, int count);
  // (start, count) matches of `needle` on the page.
  std::vector<std::pair<int, int>> Search(int index, const std::wstring& needle,
                                          int maxHits);

  // --- geometry ---------------------------------------------------------
  bool PageToDevice(int index, int rotation, int wpx, int hpx, double px,
                    double py, int* dx, int* dy);
  bool DeviceToPage(int index, int rotation, int wpx, int hpx, int dx, int dy,
                    double* px, double* py);

  // --- links / outline --------------------------------------------------
  std::vector<PdfLinkItem> Links(int index);
  std::vector<PdfOutlineItem> Outline();
  // Diagnostic helper used by --dump-links (development aid).
  std::wstring DumpStructure(int maxPages);

  // --- metadata ---------------------------------------------------------
  std::wstring Meta(const char* tag);
  unsigned long Permissions();
  int SecurityRevision();
  bool SaveCopy(const std::wstring& path);

  // Printing: renders straight onto a printer DC via PDFium's GDI path.
  bool PrintPage(int index, HDC dc, int x, int y, int widthPx, int heightPx,
                 int rotation);

 private:
  struct PageEntry {
    FPDF_PAGE page = nullptr;
    FPDF_TEXTPAGE text = nullptr;
    uint64_t used = 0;
  };

  FPDF_PAGE GetPage(int index);
  FPDF_TEXTPAGE GetTextPage(int index);
  void TrimPageCache();
  void AddOutlineLevel(FPDF_BOOKMARK parent, int level, int parentIndex,
                       std::vector<PdfOutlineItem>* out);

  FPDF_DOCUMENT doc_ = nullptr;
  std::wstring path_;
  std::wstring lastError_;
  int lastErrorCode_ = 0;
  int pageCount_ = 0;
  std::vector<PdfPageSize> sizes_;
  std::map<int, PageEntry> pages_;
  uint64_t useCounter_ = 0;
  mutable std::recursive_mutex mutex_;
};
