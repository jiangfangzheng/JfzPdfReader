#include "common.h"

#include <winver.h>

#pragma comment(lib, "version.lib")

#include <cstdarg>
#include <cstdio>

// ---------------------------------------------------------------- encoding
std::wstring Utf8ToWide(const std::string& s) {
  if (s.empty()) return std::wstring();
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  if (n <= 0) return std::wstring();
  std::wstring out((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
  return out;
}

std::wstring Utf8ToWide(const char* s) {
  if (!s) return std::wstring();
  return Utf8ToWide(std::string(s));
}

std::string WideToUtf8(const std::wstring& s) {
  if (s.empty()) return std::string();
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0,
                              nullptr, nullptr);
  if (n <= 0) return std::string();
  std::string out((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n, nullptr,
                      nullptr);
  return out;
}

std::wstring Utf16ToWide(const void* data, size_t bytes) {
  if (!data || bytes < 2) return std::wstring();
  size_t count = bytes / 2;
  const wchar_t* p = static_cast<const wchar_t*>(data);
  // Stop at the first NUL (pdfium always NUL terminates).
  size_t len = 0;
  while (len < count && p[len] != L'\0') ++len;
  return std::wstring(p, len);
}

// ---------------------------------------------------------------- strings
std::wstring Trim(const std::wstring& s) {
  size_t b = 0, e = s.size();
  while (b < e && iswspace(s[b])) ++b;
  while (e > b && iswspace(s[e - 1])) --e;
  return s.substr(b, e - b);
}

std::wstring ToLower(const std::wstring& s) {
  std::wstring out = s;
  for (auto& c : out) c = (wchar_t)towlower(c);
  return out;
}

std::wstring FileNameOf(const std::wstring& path) {
  size_t p = path.find_last_of(L"\\/");
  return p == std::wstring::npos ? path : path.substr(p + 1);
}

std::wstring FileExtOf(const std::wstring& path) {
  std::wstring name = FileNameOf(path);
  size_t p = name.find_last_of(L'.');
  if (p == std::wstring::npos) return std::wstring();
  return name.substr(p);
}

std::wstring FormatInt(int64_t value) {
  wchar_t buf[64];
  swprintf_s(buf, L"%lld", value);
  return buf;
}

std::wstring FormatFileSize(uint64_t bytes) {
  const wchar_t* units[] = {L"B", L"KB", L"MB", L"GB"};
  double v = (double)bytes;
  int u = 0;
  while (v >= 1024.0 && u < 3) {
    v /= 1024.0;
    ++u;
  }
  wchar_t buf[64];
  if (u == 0)
    swprintf_s(buf, L"%llu %s", (unsigned long long)bytes, units[u]);
  else
    swprintf_s(buf, L"%.1f %s", v, units[u]);
  return buf;
}

std::wstring FormatPercent(double value) {
  wchar_t buf[64];
  if (value >= 99.95 && value <= 100.05)
    swprintf_s(buf, L"100%%");
  else
    swprintf_s(buf, L"%d%%", (int)lround(value));
  return buf;
}

bool EqualsNoCase(const std::wstring& a, const std::wstring& b) {
  if (a.size() != b.size()) return false;
  return CompareStringOrdinal(a.c_str(), (int)a.size(), b.c_str(), (int)b.size(),
                              TRUE) == CSTR_EQUAL;
}

bool StartsWithNoCase(const std::wstring& s, const std::wstring& prefix) {
  if (s.size() < prefix.size()) return false;
  return CompareStringOrdinal(s.c_str(), (int)prefix.size(), prefix.c_str(),
                              (int)prefix.size(), TRUE) == CSTR_EQUAL;
}

std::wstring EllipsizePath(HDC dc, const std::wstring& path, int maxWidth) {
  if (maxWidth <= 0) return path;
  SIZE sz{};
  if (GetTextExtentPoint32W(dc, path.c_str(), (int)path.size(), &sz) &&
      sz.cx <= maxWidth)
    return path;
  const std::wstring dots = L"...";
  std::wstring result = path;
  while (!result.empty()) {
    result.erase(result.begin());
    std::wstring candidate = dots + result;
    if (GetTextExtentPoint32W(dc, candidate.c_str(), (int)candidate.size(),
                              &sz) &&
        sz.cx <= maxWidth)
      return candidate;
  }
  return dots;
}

bool IsWordChar(wchar_t c) {
  if (iswalnum(c)) return true;
  if (c >= 0x2E80 && c <= 0x9FFF) return true;   // CJK
  if (c >= 0xAC00 && c <= 0xD7AF) return true;   // Hangul
  if (c >= 0xF900 && c <= 0xFAFF) return true;   // CJK compat
  return false;
}

std::wstring GetExeDir() {
  wchar_t buf[MAX_PATH * 2]{};
  GetModuleFileNameW(nullptr, buf, (DWORD)(MAX_PATH * 2));
  std::wstring path = buf;
  size_t p = path.find_last_of(L"\\/");
  return p == std::wstring::npos ? path : path.substr(0, p);
}

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name) {
  if (dir.empty()) return name;
  wchar_t last = dir[dir.size() - 1];
  if (last == L'\\' || last == L'/') return dir + name;
  return dir + L"\\" + name;
}

// ---------------------------------------------------------------- registry
static const wchar_t* kAppRegKey = L"Software\\JfzPdfReader";

std::wstring RegGetString(HKEY root, const wchar_t* subKey, const wchar_t* value) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(root, subKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
    return std::wstring();
  wchar_t buf[4096];
  DWORD size = sizeof(buf);
  DWORD type = 0;
  std::wstring out;
  if (RegQueryValueExW(key, value, nullptr, &type, (LPBYTE)buf, &size) ==
          ERROR_SUCCESS &&
      (type == REG_SZ || type == REG_EXPAND_SZ)) {
    out.assign(buf, size / sizeof(wchar_t));
    while (!out.empty() && out.back() == L'\0') out.pop_back();
  }
  RegCloseKey(key);
  return out;
}

bool RegSetString(HKEY root, const wchar_t* subKey, const wchar_t* value,
                  const std::wstring& data) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(root, subKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key,
                      nullptr) != ERROR_SUCCESS)
    return false;
  LONG r = RegSetValueExW(key, value, 0, REG_SZ, (const BYTE*)data.c_str(),
                          (DWORD)((data.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(key);
  return r == ERROR_SUCCESS;
}

void RegDeleteValueIfExists(HKEY root, const wchar_t* subKey,
                            const wchar_t* value) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(root, subKey, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS)
    return;
  RegDeleteValueW(key, value);
  RegCloseKey(key);
}

std::vector<std::wstring> LoadRecentFiles(size_t maxCount) {
  std::vector<std::wstring> out;
  for (size_t i = 0; i < maxCount; ++i) {
    wchar_t name[32];
    swprintf_s(name, L"Recent%d", (int)i);
    std::wstring p = RegGetString(HKEY_CURRENT_USER, kAppRegKey, name);
    if (!p.empty()) out.push_back(p);
  }
  return out;
}

void SaveRecentFiles(const std::vector<std::wstring>& files) {
  for (size_t i = 0; i < 10; ++i) {
    wchar_t name[32];
    swprintf_s(name, L"Recent%d", (int)i);
    if (i < files.size())
      RegSetString(HKEY_CURRENT_USER, kAppRegKey, name, files[i]);
    else
      RegDeleteValueIfExists(HKEY_CURRENT_USER, kAppRegKey, name);
  }
}

void AddRecentFile(const std::wstring& path) {
  if (path.empty()) return;
  auto files = LoadRecentFiles(10);
  files.erase(std::remove_if(files.begin(), files.end(),
                             [&](const std::wstring& p) {
                               return EqualsNoCase(p, path);
                             }),
              files.end());
  files.insert(files.begin(), path);
  if (files.size() > 10) files.resize(10);
  SaveRecentFiles(files);
}

bool LoadWindowPlacement(WINDOWPLACEMENT* wp) {
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, kAppRegKey, 0, KEY_READ, &key) !=
      ERROR_SUCCESS)
    return false;
  DWORD size = sizeof(*wp);
  DWORD type = 0;
  LONG r = RegQueryValueExW(key, L"WindowPlacement", nullptr, &type, (LPBYTE)wp,
                            &size);
  RegCloseKey(key);
  if (r != ERROR_SUCCESS || type != REG_BINARY || size != sizeof(*wp)) return false;
  wp->length = sizeof(*wp);
  return true;
}

void SaveWindowPlacement(const WINDOWPLACEMENT* wp) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kAppRegKey, 0, nullptr, 0, KEY_WRITE,
                      nullptr, &key, nullptr) != ERROR_SUCCESS)
    return;
  RegSetValueExW(key, L"WindowPlacement", 0, REG_BINARY, (const BYTE*)wp,
                 sizeof(*wp));
  RegCloseKey(key);
}

// ---------------------------------------------------------------- misc
std::wstring FormatW(const wchar_t* fmt, ...) {
  wchar_t buf[2048];
  va_list args;
  va_start(args, fmt);
  _vsnwprintf_s(buf, _TRUNCATE, fmt, args);
  va_end(args);
  return buf;
}

int ClampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

double ClampDouble(double v, double lo, double hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}


// ---------------------------------------------------------------- pdfium version
std::wstring PdfiumVersionString() {
  static std::wstring cached;
  static bool resolved = false;
  if (resolved) return cached;
  resolved = true;

  HMODULE module = GetModuleHandleW(L"pdfium.dll");
  if (!module) return cached;

  wchar_t path[MAX_PATH * 2]{};
  if (!GetModuleFileNameW(module, path, MAX_PATH * 2)) return cached;

  DWORD ignored = 0;
  DWORD size = GetFileVersionInfoSizeW(path, &ignored);
  if (size == 0) return cached;

  std::vector<BYTE> data(size);
  if (!GetFileVersionInfoW(path, 0, size, data.data())) return cached;

  VS_FIXEDFILEINFO* info = nullptr;
  UINT infoSize = 0;
  if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<LPVOID*>(&info),
                      &infoSize) ||
      !info || infoSize < sizeof(VS_FIXEDFILEINFO) ||
      info->dwSignature != 0xFEEF04BD) {
    return cached;
  }

  DWORD ms = info->dwFileVersionMS;
  DWORD ls = info->dwFileVersionLS;
  if (ms == 0 && ls == 0) return cached;

  unsigned major = HIWORD(ms);
  unsigned minor = LOWORD(ms);
  unsigned build = HIWORD(ls);
  unsigned revision = LOWORD(ls);
  if (revision != 0)
    cached = FormatW(L"%u.%u.%u.%u", major, minor, build, revision);
  else
    cached = FormatW(L"%u.%u.%u", major, minor, build);
  return cached;
}

std::wstring PdfiumVersionLabel() {
  std::wstring version = PdfiumVersionString();
  if (version.empty()) return L"PDFium";
  return L"PDFium " + version;
}

