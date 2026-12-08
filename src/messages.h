#pragma once

#include <windows.h>

// Application-private window messages.
constexpr UINT WM_APP_RENDER_DONE = WM_APP + 10;
constexpr UINT WM_APP_SEARCH_PROGRESS = WM_APP + 11;
constexpr UINT WM_APP_SEARCH_DONE = WM_APP + 12;
constexpr UINT WM_APP_VIEW_STATE = WM_APP + 13;
constexpr UINT WM_APP_SIDEBAR_JUMP = WM_APP + 14;
