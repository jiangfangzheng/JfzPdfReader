#include "pdf_doc.h"

#include <cstdio>
#include <cstdlib>
#include <functional>

namespace {

std::wstring DescribeLoadError(unsigned long err) {
  switch (err) {
    case FPDF_ERR_SUCCESS:
      return L"成功";
    case FPDF_ERR_UNKNOWN:
      return L"未知错误";
    case FPDF_ERR_FILE:
      return L"文件不存在或无法读取";
    case FPDF_ERR_FORMAT:
      return L"文件格式无效或已损坏，不是有效的 PDF";
    case FPDF_ERR_PASSWORD:
      return L"文档已加密，需要输入密码";
    case FPDF_ERR_SECURITY:
      return L"文档使用了不支持的加密方案";
    case FPDF_ERR_PAGE:
      return L"页面不存在或无法加载";
    default:
      return L"未知错误";
  }
}

std::wstring ReadUtf16Buffer(const std::function<unsigned long(void*, unsigned long)>& fn) {
  unsigned long len = fn(nullptr, 0);
  if (len < 2) return std::wstring();
  std::vector<uint8_t> buf(len + 2, 0);
  unsigned long written = fn(buf.data(), (unsigned long)buf.size());
  if (written < 2) return std::wstring();
  return Utf16ToWide(buf.data(), written);
}

struct FileWriterImpl {
  FPDF_FILEWRITE base;
  FILE* fp;
};

int WriteBlockThunk(FPDF_FILEWRITE* self, const void* data, unsigned long size) {
  FileWriterImpl* w = reinterpret_cast<FileWriterImpl*>(self);
  if (!w->fp) return 0;
  return fwrite(data, 1, size, w->fp) == size ? 1 : 0;
}

}  // namespace

PdfDocument::PdfDocument() = default;

PdfDocument::~PdfDocument() {
  Close();
}

bool PdfDocument::Open(const std::wstring& path, const std::wstring& password) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  Close();
  if (path.empty()) {
    lastError_ = L"文件名为空";
    return false;
  }

  std::string utf8Path = WideToUtf8(path);
  std::string utf8Pwd = WideToUtf8(password);
  doc_ = FPDF_LoadDocument(utf8Path.c_str(),
                           password.empty() ? nullptr : utf8Pwd.c_str());
  if (!doc_) {
    lastErrorCode_ = (int)FPDF_GetLastError();
    lastError_ = DescribeLoadError(FPDF_GetLastError());
    return false;
  }

  pageCount_ = FPDF_GetPageCount(doc_);
  if (pageCount_ <= 0) {
    FPDF_CloseDocument(doc_);
    doc_ = nullptr;
    lastError_ = L"文档中没有可显示的页面";
    return false;
  }

  sizes_.assign(pageCount_, PdfPageSize());
  for (int i = 0; i < pageCount_; ++i) {
    FS_SIZEF sz{};
    if (FPDF_GetPageSizeByIndexF(doc_, i, &sz) && sz.width > 1.0f &&
        sz.height > 1.0f) {
      sizes_[i].w = sz.width;
      sizes_[i].h = sz.height;
    } else {
      FPDF_PAGE page = FPDF_LoadPage(doc_, i);
      if (page) {
        double w = FPDF_GetPageWidthF(page);
        double h = FPDF_GetPageHeightF(page);
        if (w > 1.0 && h > 1.0) {
          sizes_[i].w = w;
          sizes_[i].h = h;
        }
        FPDF_ClosePage(page);
      }
    }
  }

  path_ = path;
  lastError_.clear();
  lastErrorCode_ = 0;
  return true;
}

void PdfDocument::Close() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  for (auto& kv : pages_) {
    if (kv.second.text) FPDFText_ClosePage(kv.second.text);
    if (kv.second.page) FPDF_ClosePage(kv.second.page);
  }
  pages_.clear();
  if (doc_) {
    FPDF_CloseDocument(doc_);
    doc_ = nullptr;
  }
  pageCount_ = 0;
  sizes_.clear();
  path_.clear();
}

PdfPageSize PdfDocument::PageSize(int index) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (index < 0 || index >= (int)sizes_.size()) return PdfPageSize();
  return sizes_[index];
}

FPDF_PAGE PdfDocument::GetPage(int index) {
  if (!doc_ || index < 0 || index >= pageCount_) return nullptr;
  auto it = pages_.find(index);
  if (it != pages_.end()) {
    it->second.used = ++useCounter_;
    return it->second.page;
  }
  FPDF_PAGE page = FPDF_LoadPage(doc_, index);  if (!page) return nullptr;
  PageEntry entry;
  entry.page = page;
  entry.used = ++useCounter_;
  pages_[index] = entry;
  TrimPageCache();
  return page;
}

FPDF_TEXTPAGE PdfDocument::GetTextPage(int index) {
  if (!doc_ || index < 0 || index >= pageCount_) return nullptr;
  auto it = pages_.find(index);
  if (it == pages_.end() || it->second.page == nullptr) {
    if (!GetPage(index)) return nullptr;
    it = pages_.find(index);
    if (it == pages_.end()) return nullptr;
  }
  if (!it->second.text) {
    it->second.text = FPDFText_LoadPage(it->second.page);
    it->second.used = ++useCounter_;
  }
  return it->second.text;
}

void PdfDocument::TrimPageCache() {
  const size_t kMaxPages = 6;
  while (pages_.size() > kMaxPages) {
    auto oldest = pages_.begin();
    for (auto it = pages_.begin(); it != pages_.end(); ++it) {
      if (it->second.used < oldest->second.used) oldest = it;
    }
    if (oldest->second.text) FPDFText_ClosePage(oldest->second.text);
    if (oldest->second.page) FPDF_ClosePage(oldest->second.page);
    pages_.erase(oldest);
  }
}

bool PdfDocument::RenderPage(int index, double scale, int rotation,
                             bool forPrint, std::vector<uint8_t>* bgra,
                             int* outWidth, int* outHeight) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (!doc_ || !bgra || index < 0 || index >= pageCount_) return false;
  if (scale <= 0.0001) return false;

  FPDF_PAGE page = GetPage(index);
  if (!page) return false;

  PdfPageSize ps = sizes_[index];
  bool swap = ((rotation % 180) != 0);
  double wpt = swap ? ps.h : ps.w;
  double hpt = swap ? ps.w : ps.h;
  int w = (int)std::ceil(wpt * scale);
  int h = (int)std::ceil(hpt * scale);
  if (w < 1) w = 1;
  if (h < 1) h = 1;

  // Guard against runaway memory usage at extreme zoom levels.
  const int64_t kMaxPixels = 80LL * 1000 * 1000;
  if ((int64_t)w * h > kMaxPixels) {
    double f = std::sqrt((double)kMaxPixels / ((double)w * h));
    w = std::max(1, (int)(w * f));
    h = std::max(1, (int)(h * f));
  }

  size_t stride = (size_t)w * 4;
  bgra->assign(stride * (size_t)h, 0xFF);

  FPDF_BITMAP bitmap = FPDFBitmap_CreateEx(w, h, FPDFBitmap_BGRA, bgra->data(),
                                           (int)stride);
  if (!bitmap) return false;
  FPDFBitmap_FillRect(bitmap, 0, 0, w, h, 0xFFFFFFFF);
  int flags = FPDF_ANNOT | FPDF_LCD_TEXT;
  if (forPrint) flags = FPDF_ANNOT | FPDF_PRINTING;
  FPDF_RenderPageBitmap(bitmap, page, 0, 0, w, h, (rotation / 90) & 3, flags);
  FPDFBitmap_Destroy(bitmap);

  if (outWidth) *outWidth = w;
  if (outHeight) *outHeight = h;
  return true;
}

int PdfDocument::CharCount(int index) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  FPDF_TEXTPAGE tp = GetTextPage(index);
  return tp ? FPDFText_CountChars(tp) : 0;
}

int PdfDocument::CharIndexAt(int index, double pageX, double pageY) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  FPDF_TEXTPAGE tp = GetTextPage(index);
  if (!tp) return -1;
  return FPDFText_GetCharIndexAtPos(tp, pageX, pageY, 2.0, 2.0);
}

std::wstring PdfDocument::PageText(int index) {
  int n = CharCount(index);
  if (n <= 0) return std::wstring();
  return TextRange(index, 0, n);
}

std::wstring PdfDocument::TextRange(int index, int start, int count) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  FPDF_TEXTPAGE tp = GetTextPage(index);
  if (!tp) return std::wstring();
  int total = FPDFText_CountChars(tp);
  if (total <= 0) return std::wstring();
  if (start < 0) start = 0;
  if (start >= total) return std::wstring();
  if (count < 0 || start + count > total) count = total - start;
  if (count <= 0) return std::wstring();

  std::vector<unsigned short> buf((size_t)count + 2, 0);
  int written = FPDFText_GetText(tp, start, count, buf.data());
  if (written <= 0) return std::wstring();
  size_t len = (size_t)written;
  if (len > 0 && buf[len - 1] == 0) --len;
  // PDFium reports the terminator as written in some versions.
  while (len > 0 && buf[len - 1] == 0) --len;
  return std::wstring((const wchar_t*)buf.data(), len);
}

std::vector<FRect> PdfDocument::TextRects(int index, int start, int count) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::vector<FRect> out;
  FPDF_TEXTPAGE tp = GetTextPage(index);
  if (!tp || count <= 0) return out;
  int n = FPDFText_CountRects(tp, start, count);
  for (int i = 0; i < n; ++i) {
    double l = 0, t = 0, r = 0, b = 0;
    if (!FPDFText_GetRect(tp, i, &l, &t, &r, &b)) continue;
    FRect rc;
    rc.left = (float)l;
    rc.top = (float)t;
    rc.right = (float)r;
    rc.bottom = (float)b;
    out.push_back(rc);
  }
  return out;
}

std::vector<std::pair<int, int>> PdfDocument::Search(int index,
                                                     const std::wstring& needle,
                                                     int maxHits) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::vector<std::pair<int, int>> hits;
  if (needle.empty() || maxHits <= 0) return hits;
  FPDF_TEXTPAGE tp = GetTextPage(index);
  if (!tp) return hits;

  FPDF_SCHHANDLE handle = FPDFText_FindStart(
      tp, (FPDF_WIDESTRING)needle.c_str(), 0, 0);
  if (!handle) return hits;
  while (FPDFText_FindNext(handle)) {
    int start = FPDFText_GetSchResultIndex(handle);
    int count = FPDFText_GetSchCount(handle);
    if (start >= 0 && count > 0) hits.emplace_back(start, count);
    if ((int)hits.size() >= maxHits) break;
  }
  FPDFText_FindClose(handle);
  return hits;
}

bool PdfDocument::PageToDevice(int index, int rotation, int wpx, int hpx,
                               double px, double py, int* dx, int* dy) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  FPDF_PAGE page = GetPage(index);
  if (!page) return false;
  return FPDF_PageToDevice(page, 0, 0, wpx, hpx, (rotation / 90) & 3, px, py, dx,
                           dy) != 0;
}

bool PdfDocument::DeviceToPage(int index, int rotation, int wpx, int hpx,
                               int dx, int dy, double* px, double* py) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  FPDF_PAGE page = GetPage(index);
  if (!page) return false;
  return FPDF_DeviceToPage(page, 0, 0, wpx, hpx, (rotation / 90) & 3, dx, dy, px,
                           py) != 0;
}

std::vector<PdfLinkItem> PdfDocument::Links(int index) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::vector<PdfLinkItem> out;
  if (!doc_) return out;
  FPDF_PAGE page = GetPage(index);
  if (!page) return out;

  int pos = 0;
  FPDF_LINK link = nullptr;
  while (FPDFLink_Enumerate(page, &pos, &link) && link) {
    FS_RECTF rect{};
    if (!FPDFLink_GetAnnotRect(link, &rect)) continue;
    PdfLinkItem item;
    item.left = rect.left;
    item.right = rect.right;
    item.top = rect.top;
    item.bottom = rect.bottom;
    if (item.top > item.bottom) std::swap(item.top, item.bottom);

    FPDF_DEST dest = FPDFLink_GetDest(doc_, link);
    if (dest) item.destPage = FPDFDest_GetDestPageIndex(doc_, dest);

    FPDF_ACTION action = FPDFLink_GetAction(link);
    if (action) {
      unsigned long type = FPDFAction_GetType(action);
      if (type == PDFACTION_URI) {
        unsigned long len = FPDFAction_GetURIPath(doc_, action, nullptr, 0);
        if (len > 1) {
          std::vector<char> buf(len + 2, 0);
          FPDFAction_GetURIPath(doc_, action, buf.data(), (unsigned long)buf.size());
          item.uri = Utf8ToWide(std::string(buf.data()));
        }
      }
    }
    if (item.destPage < 0 && item.uri.empty()) continue;
    out.push_back(item);
  }
  return out;
}

void PdfDocument::AddOutlineLevel(FPDF_BOOKMARK first, int level,
                                  int parentIndex,
                                  std::vector<PdfOutlineItem>* out) {
  FPDF_BOOKMARK bm = first;
  int guard = 0;
  while (bm && guard++ < 5000) {
    if (out->size() > 5000) return;
    PdfOutlineItem item;
    item.level = level;
    item.parent = parentIndex;
    item.title = ReadUtf16Buffer([&](void* buf, unsigned long len) {
      return FPDFBookmark_GetTitle(bm, buf, len);
    });
    if (item.title.empty()) item.title = L"(无标题)";

    FPDF_DEST dest = FPDFBookmark_GetDest(doc_, bm);
    if (dest) item.page = FPDFDest_GetDestPageIndex(doc_, dest);
    if (item.page < 0) {
      FPDF_ACTION action = FPDFBookmark_GetAction(bm);
      if (action) {
        unsigned long type = FPDFAction_GetType(action);
        if (type == PDFACTION_GOTO) {
          FPDF_DEST adest = FPDFAction_GetDest(doc_, action);
          if (adest) item.page = FPDFDest_GetDestPageIndex(doc_, adest);
        } else if (type == PDFACTION_URI) {
          unsigned long len = FPDFAction_GetURIPath(doc_, action, nullptr, 0);
          if (len > 1) {
            std::vector<char> buf(len + 2, 0);
            FPDFAction_GetURIPath(doc_, action, buf.data(),
                                  (unsigned long)buf.size());
            item.uri = Utf8ToWide(std::string(buf.data()));
          }
        }
      }
    }

    int index = (int)out->size();
    out->push_back(item);

    FPDF_BOOKMARK child = FPDFBookmark_GetFirstChild(doc_, bm);
    if (child && level < 32) {
      (*out)[index].hasChildren = true;
      AddOutlineLevel(child, level + 1, index, out);
    }
    bm = FPDFBookmark_GetNextSibling(doc_, bm);
  }
}

std::vector<PdfOutlineItem> PdfDocument::Outline() {  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::vector<PdfOutlineItem> out;
  if (!doc_) return out;
  FPDF_BOOKMARK first = FPDFBookmark_GetFirstChild(doc_, nullptr);
  if (!first) return out;
  AddOutlineLevel(first, 0, -1, &out);
  return out;
}

std::wstring PdfDocument::Meta(const char* tag) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (!doc_) return std::wstring();
  return ReadUtf16Buffer([&](void* buf, unsigned long len) {
    return FPDF_GetMetaText(doc_, tag, buf, len);
  });
}

unsigned long PdfDocument::Permissions() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return doc_ ? FPDF_GetDocPermissions(doc_) : 0;
}

int PdfDocument::SecurityRevision() {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  return doc_ ? FPDF_GetSecurityHandlerRevision(doc_) : -1;
}

bool PdfDocument::SaveCopy(const std::wstring& path) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (!doc_) return false;
  FILE* fp = _wfopen(path.c_str(), L"wb");
  if (!fp) return false;
  FileWriterImpl writer{};
  writer.base.version = 1;
  writer.base.WriteBlock = WriteBlockThunk;
  writer.fp = fp;
  FPDF_BOOL ok =
      FPDF_SaveAsCopy(doc_, &writer.base, FPDF_NO_INCREMENTAL);
  fclose(fp);
  if (!ok) _wremove(path.c_str());
  return ok != 0;
}

bool PdfDocument::PrintPage(int index, HDC dc, int x, int y, int widthPx,
                            int heightPx, int rotation) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  if (!doc_ || !dc || index < 0 || index >= pageCount_) return false;
  FPDF_PAGE page = GetPage(index);
  if (!page) return false;
  FPDF_RenderPage(dc, page, x, y, widthPx, heightPx, (rotation / 90) & 3,
                  FPDF_ANNOT | FPDF_PRINTING);
  return true;
}

std::wstring PdfDocument::DumpStructure(int maxPages) {
  std::lock_guard<std::recursive_mutex> lock(mutex_);
  std::wstring out;
  if (!doc_) return L"<no document>\n";
  out += FormatW(L"pages=%d\n", pageCount_);
  for (int i = 0; i < pageCount_ && i < maxPages; ++i) {
    PdfPageSize ps = sizes_[i];
    out += FormatW(L"page %d size %.1f x %.1f\n", i, ps.w, ps.h);
    auto links = Links(i);
    for (const auto& l : links) {
      out += FormatW(L"  link %.1f %.1f %.1f %.1f dest=%d uri=%s\n", l.left,
                     l.top, l.right, l.bottom, l.destPage, l.uri.c_str());
    }
    FPDF_PAGE page = GetPage(i);
    if (!page) continue;
    FPDF_TEXTPAGE tp = FPDFText_LoadPage(page);
    if (!tp) continue;
    int n = FPDFText_CountChars(tp);
    out += FormatW(L"  chars=%d\n", n);
    for (int c = 0; c < n && c < 8; ++c) {
      double l = 0, t = 0, r = 0, b = 0;
      if (!FPDFText_GetCharBox(tp, c, &l, &t, &r, &b)) continue;
      unsigned int u = FPDFText_GetUnicode(tp, c);
      out += FormatW(L"   char %d U+%04X box %.1f %.1f %.1f %.1f\n", c, u, l, t,
                     r, b);
    }
    FPDFText_ClosePage(tp);
  }
  return out;
}
