#include "render.h"

PageRenderer::~PageRenderer() {
  Stop();
}

void PageRenderer::Start(HWND notify, UINT msg, PdfDocument* doc) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (running_) return;
  doc_ = doc;
  notify_ = notify;
  notifyMsg_ = msg;
  stop_ = false;
  running_ = true;
  worker_ = std::thread(&PageRenderer::WorkerLoop, this);
}

void PageRenderer::Stop() {
  bool wasRunning = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    wasRunning = running_;
    if (wasRunning) {
      stop_ = true;
      pending_.clear();
      cond_.notify_all();
    }
  }
  if (wasRunning) {
    if (worker_.joinable()) worker_.join();
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
    rendering_ = false;
    doc_ = nullptr;
  }
  Clear();
}

void PageRenderer::SetDocument(PdfDocument* doc) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    doc_ = doc;
    ++gen_;
    pending_.clear();
    for (auto& kv : cache_) {
      if (kv.second.bitmap) DeleteObject(kv.second.bitmap);
    }
    cache_.clear();
  }
  // Wait for an in-flight render (which may still reference the old document).
  std::unique_lock<std::mutex> lock(mutex_);
  idle_.wait(lock, [&] { return !rendering_ && pending_.empty(); });
}

void PageRenderer::Request(const std::vector<RenderKey>& keys) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!running_ || stop_ || !doc_) return;
  for (const auto& key : keys) {
    if (key.gen != gen_) continue;
    if (cache_.find(key) != cache_.end()) continue;
    bool exists = false;
    for (const auto& p : pending_) {
      if (p == key) {
        exists = true;
        break;
      }
    }
    if (!exists) pending_.push_back(key);
  }
  if (!pending_.empty()) cond_.notify_one();
}

bool PageRenderer::Get(const RenderKey& key, HBITMAP* bitmap, int* width,
                       int* height) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = cache_.find(key);
  if (it == cache_.end()) return false;
  it->second.used = ++useCounter_;
  if (bitmap) *bitmap = it->second.bitmap;
  if (width) *width = it->second.width;
  if (height) *height = it->second.height;
  return true;
}

bool PageRenderer::GetClosest(int page, int rotation, int scaleMilli,
                              HBITMAP* bitmap, int* width, int* height,
                              int* foundScaleMilli) {
  std::lock_guard<std::mutex> lock(mutex_);
  const Entry* best = nullptr;
  int bestKeyScale = 0;
  double bestScore = 1e300;
  for (const auto& kv : cache_) {
    if (kv.first.page != page || kv.first.rotation != rotation) continue;
    if (kv.first.gen != gen_) continue;
    double ratio = (double)kv.first.scaleMilli / (double)scaleMilli;
    double score = std::fabs(std::log(ratio));
    if (score < bestScore) {
      bestScore = score;
      best = &kv.second;
      bestKeyScale = kv.first.scaleMilli;
    }
  }
  if (!best) return false;
  if (bitmap) *bitmap = best->bitmap;
  if (width) *width = best->width;
  if (height) *height = best->height;
  if (foundScaleMilli) *foundScaleMilli = bestKeyScale;
  return true;
}

void PageRenderer::Clear() {
  std::vector<HBITMAP> toDelete;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& kv : cache_) {
      if (kv.second.bitmap) toDelete.push_back(kv.second.bitmap);
    }
    cache_.clear();
  }
  for (HBITMAP bmp : toDelete) DeleteObject(bmp);
}

void PageRenderer::EvictLocked() {
  size_t total = 0;
  for (auto& kv : cache_) total += kv.second.bytes;
  while (cache_.size() > 1 && total > budget_) {
    auto oldest = cache_.begin();
    for (auto it = cache_.begin(); it != cache_.end(); ++it) {
      if (it->second.used < oldest->second.used) oldest = it;
    }
    total -= oldest->second.bytes;
    if (oldest->second.bitmap) DeleteObject(oldest->second.bitmap);
    cache_.erase(oldest);
  }
}

void PageRenderer::WorkerLoop() {
  for (;;) {
    std::vector<RenderKey> batch;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cond_.wait(lock, [&] { return stop_ || !pending_.empty(); });
      if (stop_) break;
      batch.swap(pending_);
      rendering_ = true;
    }

    for (const auto& key : batch) {
      PdfDocument* doc = nullptr;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stop_ || key.gen != gen_) continue;
        doc = doc_;
      }
      if (!doc) continue;

      std::vector<uint8_t> pixels;
      int w = 0, h = 0;
      if (!doc->RenderPage(key.page, key.scaleMilli / 1000.0, key.rotation,
                           false, &pixels, &w, &h))
        continue;

      BITMAPINFO bi{};
      bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
      bi.bmiHeader.biWidth = w;
      bi.bmiHeader.biHeight = -h;  // top-down
      bi.bmiHeader.biPlanes = 1;
      bi.bmiHeader.biBitCount = 32;
      bi.bmiHeader.biCompression = BI_RGB;
      void* bits = nullptr;
      HBITMAP bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits,
                                     nullptr, 0);
      if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        continue;
      }
      memcpy(bits, pixels.data(), (size_t)w * h * 4);

      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stop_ || key.gen != gen_) {
          DeleteObject(bmp);
          continue;
        }
        Entry entry;
        entry.bitmap = bmp;
        entry.width = w;
        entry.height = h;
        entry.scaleMilli = key.scaleMilli;
        entry.used = ++useCounter_;
        entry.bytes = (size_t)w * h * 4;
        cache_[key] = entry;
        EvictLocked();
      }
      // Tell the UI which page/scale became available (wParam = page + 1,
      // lParam = scale in thousandths) so it can repaint only that area.
      if (notify_)
        PostMessageW(notify_, notifyMsg_, (WPARAM)(key.page + 1),
                     (LPARAM)key.scaleMilli);
    }

    bool hasPending = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      rendering_ = false;
      hasPending = !pending_.empty();
      idle_.notify_all();
    }
    if (!hasPending) continue;
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    rendering_ = false;
    idle_.notify_all();
  }
}
