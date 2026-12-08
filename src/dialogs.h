#pragma once

#include "common.h"
#include "pdf_doc.h"

bool PromptOpenFile(HWND owner, std::wstring* path);
bool PromptSaveFile(HWND owner, const std::wstring& suggested,
                    std::wstring* path);
bool PromptPassword(HWND owner, std::wstring* password);
void ShowAboutDialog(HWND owner);
void ShowDocumentProperties(HWND owner, PdfDocument& doc,
                            const std::wstring& path);
