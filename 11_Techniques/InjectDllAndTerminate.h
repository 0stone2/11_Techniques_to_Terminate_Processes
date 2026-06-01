#pragma once
#include <windows.h>

BOOL InjectDllAndTerminate(DWORD dwProcessId, LPCWSTR pwszDllPath);