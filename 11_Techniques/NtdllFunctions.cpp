#include <Windows.h>
#include <stdio.h>
#include "NtdllFunctions.h"


// 전역 함수 포인터
HMODULE                  g_hNtdll = NULL;
PFN_NtOpenProcess        g_pfnNtOpenProcess = NULL;
PFN_NtTerminateProcess   g_pfnNtTerminateProcess = NULL;
PFN_NtOpenThread         g_pfnNtOpenThread = NULL;
PFN_NtTerminateThread    g_pfnNtTerminateThread = NULL;
PFN_NtSuspendProcess     g_pfnNtSuspendProcess = NULL;
PFN_NtCreateThreadEx     g_pfnNtCreateThreadEx = NULL;
PFN_NtResumeThread       g_pfnNtResumeThread = NULL;


BOOL InitNtdllFunctions(void)
{
    // ntdll.dll 은 이미 프로세스에 로드되어 있으므로
    // GetModuleHandle 로 충분하지만, 명시적 LoadLibrary 패턴도 동일하게 동작한다.
    g_hNtdll = LoadLibraryW(L"ntdll.dll");
    if (g_hNtdll == NULL)
    {
        fwprintf(stderr, L"[-] LoadLibrary(ntdll.dll) 실패 (GLE=%lu)\n",
            GetLastError());
        return FALSE;
    }

    // GetProcAddress 로 각 함수 포인터를 획득한다.
    // 함수 이름은 ASCII 이므로 GetProcAddress 에는 ANSI 문자열을 사용한다.
    g_pfnNtOpenProcess = (PFN_NtOpenProcess)
        GetProcAddress(g_hNtdll, "NtOpenProcess");

    g_pfnNtTerminateProcess = (PFN_NtTerminateProcess)
        GetProcAddress(g_hNtdll, "NtTerminateProcess");

    g_pfnNtOpenThread = (PFN_NtOpenThread)
        GetProcAddress(g_hNtdll, "NtOpenThread");

    g_pfnNtTerminateThread = (PFN_NtTerminateThread)
        GetProcAddress(g_hNtdll, "NtTerminateThread");

    g_pfnNtSuspendProcess = (PFN_NtSuspendProcess)
        GetProcAddress(g_hNtdll, "NtSuspendProcess");

    g_pfnNtCreateThreadEx = (PFN_NtCreateThreadEx)
        GetProcAddress(g_hNtdll, "NtCreateThreadEx");

    g_pfnNtResumeThread = (PFN_NtResumeThread)
        GetProcAddress(g_hNtdll, "NtResumeThread");

    // 하나라도 실패하면 초기화 실패로 처리한다.
    if (!g_pfnNtOpenProcess || !g_pfnNtTerminateProcess ||
        !g_pfnNtOpenThread || !g_pfnNtTerminateThread ||
        !g_pfnNtSuspendProcess || !g_pfnNtCreateThreadEx ||
        !g_pfnNtResumeThread)
    {
        fwprintf(stderr, L"[-] GetProcAddress 실패 — 일부 함수를 찾을 수 없음\n");
        FreeLibrary(g_hNtdll);
        g_hNtdll = NULL;
        return FALSE;
    }

    wprintf(L"[+] NTDLL 함수 초기화 완료\n");
    wprintf(L"    NtOpenProcess      : 0x%p\n", g_pfnNtOpenProcess);
    wprintf(L"    NtTerminateProcess : 0x%p\n", g_pfnNtTerminateProcess);
    wprintf(L"    NtOpenThread       : 0x%p\n", g_pfnNtOpenThread);
    wprintf(L"    NtTerminateThread  : 0x%p\n", g_pfnNtTerminateThread);
    wprintf(L"    NtSuspendProcess   : 0x%p\n", g_pfnNtSuspendProcess);
    wprintf(L"    NtCreateThreadEx   : 0x%p\n", g_pfnNtCreateThreadEx);
    wprintf(L"    NtResumeThread     : 0x%p\n", g_pfnNtResumeThread);

    return TRUE;
}

//
// UninitNtdllFunctions
//   획득한 모든 함수 포인터를 초기화하고 ntdll 핸들을 해제한다.
//
void UninitNtdllFunctions(void)
{
    g_pfnNtOpenProcess = NULL;
    g_pfnNtTerminateProcess = NULL;
    g_pfnNtOpenThread = NULL;
    g_pfnNtTerminateThread = NULL;
    g_pfnNtSuspendProcess = NULL;
    g_pfnNtCreateThreadEx = NULL;
    g_pfnNtResumeThread = NULL;

    if (g_hNtdll != NULL)
    {
        FreeLibrary(g_hNtdll);
        g_hNtdll = NULL;
    }
}
