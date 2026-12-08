// Background page renderer with an LRU bitmap cache.
#pragma once

#include "common.h"
#include "pdf_doc.h"

struct RenderKey {
  int page = 0;
  int scaleMilli = 1000;  // pixels per point * 1000
  int rotation = 0;       // 0/90/180/270
  int gen = 0;            // document generation

  bool operator<(const RenderKey& o) const {
    if (gen != o.gen) return gen < o.gen;
    if (page != o.page) return page < o.page;
    if (rotation != o.rotation) return rotation < o.rotation;
    return scaleMilli < o.scaleMilli;
  }
  bool operator==(const RenderKey& o) const {
    return gen == o.gen && page == o.page && rotation == o.rotation &&
           scaleMilli == o.scaleMilli;
  }
};

class PageRenderer {
 public:
  PageRenderer() = default;
  ~PageRenderer();

  // Starts the worker thread. `notify` receives `msg` whenever new bitmaps
  // become available.
  void Start(HWND notify, UINT msg, PdfDocument* doc);
  void Stop();

  // Switches document (bumps generation, drops cached bitmaps). Blocks until
  // the worker is idle so the old document may be closed safely.
  void SetDocument(PdfDocument* doc);
  PdfDocument* Document() const { return doc_; }
  int Generation() const { return gen_; }

  void Request(const std::vector<RenderKey>& keys);
  bool Get(const RenderKey& key, HBITMAP* bitmap, int* width, int* height);
  // Best cached bitmap for the same page/rotation, whatever its scale.
  bool GetClosest(int page, int rotation, int scaleMilli, HBITMAP* bitmap,
                  int* width, int* height, int* foundScaleMilli);
  void Clear();

  void SetMemoryBudget(size_t bytes) { budget_ = bytes; }

 private:
  struct Entry {
    HBITMAP bitmap = nullptr;
    int width = 0;
    int height = 0;
    int scaleMilli = 0;
    uint64_t used = 0;
    size_t bytes = 0;
  };

  void WorkerLoop();
  void EvictLocked();

  PdfDocument* doc_ = nullptr;
  HWND notify_ = nullptr;
  UINT notifyMsg_ = 0;
  int gen_ = 1;

  mutable std::mutex mutex_;
  std::condition_variable cond_;
  std::condition_variable idle_;
  std::map<RenderKey, Entry> cache_;
  std::vector<RenderKey> pending_;
  uint64_t useCounter_ = 0;
  size_t budget_ = 320ull * 1024 * 1024;
  bool stop_ = false;
  bool running_ = false;
  bool rendering_ = false;
  std::thread worker_;
};
