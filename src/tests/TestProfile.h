#pragma once

#include <shlobj.h>

HRESULT WINAPI TestSHGetFolderPathW(HWND window, int folder, HANDLE token, DWORD flags, LPWSTR path);
BOOL WINAPI TestSHGetSpecialFolderPathW(HWND window, LPWSTR path, int folder, BOOL create);

#ifdef SHGetFolderPath
#undef SHGetFolderPath
#endif
#ifdef SHGetSpecialFolderPath
#undef SHGetSpecialFolderPath
#endif

#define SHGetFolderPathW TestSHGetFolderPathW
#define SHGetFolderPath TestSHGetFolderPathW
#define SHGetSpecialFolderPathW TestSHGetSpecialFolderPathW
#define SHGetSpecialFolderPath TestSHGetSpecialFolderPathW
