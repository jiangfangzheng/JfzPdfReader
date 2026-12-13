// Common helpers shared by all modules of JfzPdfReader.
#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ---------------------------------------------------------------- encoding
std::wstring Utf8ToWide(const std::string& s);
std::string WideToUtf8(const std::wstring& s);
std::wstring Utf8ToWide(const char* s);
std::wstring Utf16ToWide(const void* data, size_t bytes);

// ---------------------------------------------------------------- strings
std::wstring Trim(const std::wstring& s);
std::wstring ToLower(const std::wstring& s);
std::wstring FileNameOf(const std::wstring& path);
std::wstring FileExtOf(const std::wstring& path);
std::wstring FormatFileSize(uint64_t bytes);
std::wstring FormatInt(int64_t value);
std::wstring FormatPercent(double value);  // 117.4 -> L"117%"
bool EqualsNoCase(const std::wstring& a, const std::wstring& b);
bool StartsWithNoCase(const std::wstring& s, const std::wstring& prefix);
std::wstring EllipsizePath(HDC dc, const std::wstring& path, int maxWidth);
bool IsWordChar(wchar_t c);
std::wstring GetExeDir();
std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);

// ---------------------------------------------------------------- registry
std::wstring RegGetString(HKEY root, const wchar_t* subKey, const wchar_t* value);
bool RegSetString(HKEY root, const wchar_t* subKey, const wchar_t* value,
                  const std::wstring& data);
void RegDeleteValueIfExists(HKEY root, const wchar_t* subKey, const wchar_t* value);

// Recent file list (most recent first).
std::vector<std::wstring> LoadRecentFiles(size_t maxCount);
void SaveRecentFiles(const std::vector<std::wstring>& files);
void AddRecentFile(const std::wstring& path);

// Window placement persistence.
bool LoadWindowPlacement(WINDOWPLACEMENT* wp);
void SaveWindowPlacement(const WINDOWPLACEMENT* wp);

// ---------------------------------------------------------------- misc
std::wstring FormatW(const wchar_t* fmt, ...);
int ClampInt(int v, int lo, int hi);
double ClampDouble(double v, double lo, double hi);

// Version of the loaded pdfium.dll, e.g. L"161.0.8206" (empty if unknown).
std::wstring PdfiumVersionString();
// "PDFium" or "PDFium <version>" for display in the UI / about box.
std::wstring PdfiumVersionLabel();

