#include <windows.h>
#include <stdio.h>
#include "NtdllFunctions.h"


// 전역 함수 포인터 (InitNtdllFunctions 으로 초기화)
extern HMODULE                  g_hNtdll;
extern PFN_NtOpenProcess        g_pfnNtOpenProcess;
extern PFN_NtTerminateProcess   g_pfnNtTerminateProcess;

// InitNtdllFunctions / UninitNtdllFunctions 선언 (별도 구현)
extern BOOL InitNtdllFunctions(void);
extern void UninitNtdllFunctions(void);

// ============================================================
//  NtTerminateProcessById
//    NtOpenProcess 로 핸들을 얻고,
//    NtTerminateProcess 로 대상 프로세스를 종료한다.
//
//    dwProcessId : 종료할 대상 프로세스의 식별자
//    반환값      : 성공 시 TRUE, 실패 시 FALSE
// ============================================================
BOOL NtTerminateProcessById(DWORD dwProcessId)
{
    HANDLE            hProcess = NULL;   // NtOpenProcess 로 획득한 핸들
    NTSTATUS          status;            // Native API 반환 상태 코드
    OBJECT_ATTRIBUTES oa = { sizeof(OBJECT_ATTRIBUTES) }; // 기본 특성
    CLIENT_ID         cid = { 0 };      // 대상 PID/TID 식별자 쌍
    BOOL              bResult = FALSE;   // 함수 최종 결과

    InitNtdllFunctions();

    // [1] NTDLL 함수가 초기화되었는지 확인한다.
    if (!g_pfnNtOpenProcess || !g_pfnNtTerminateProcess)
    {
        fwprintf(stderr, L"[-] NTDLL 함수가 초기화되지 않았습니다.\n");
        fwprintf(stderr, L"    InitNtdllFunctions() 를 먼저 호출해야 합니다.\n");
        return FALSE;
    }

    __try
    {
        // [2] CLIENT_ID 에 대상 PID 를 설정한다.
        //     UniqueProcess 는 HANDLE 크기(x64: 8바이트)이므로 캐스팅이 필요하다.
        //     UniqueThread 는 프로세스를 열 때 사용하지 않으므로 NULL 로 둔다.
        cid.UniqueProcess = (HANDLE)(ULONG_PTR)dwProcessId;
        cid.UniqueThread = NULL;

        // [3] NtOpenProcess 로 PROCESS_TERMINATE 권한의 핸들을 획득한다.
        //     OBJECT_ATTRIBUTES 는 사용자 모드에서 기본값(Length만 설정)으로 충분하다.
        //     Win32 의 OpenProcess(PROCESS_TERMINATE, FALSE, dwProcessId) 와 동일하다.
        status = g_pfnNtOpenProcess(
            &hProcess,          // [out] 획득한 프로세스 핸들
            PROCESS_TERMINATE,  // [in]  요청 접근 권한
            &oa,                // [in]  객체 특성 (기본값)
            &cid);              // [in]  대상 PID/TID 쌍

        if (!NT_SUCCESS(status))
        {
            fwprintf(stderr,
                L"[-] NtOpenProcess 실패 (PID=%lu, NTSTATUS=0x%08X)\n",
                dwProcessId, (ULONG)status);
            __leave;
        }

        wprintf(L"[*] NtOpenProcess 성공 (PID=%lu, Handle=0x%p)\n",
            dwProcessId, hProcess);

        // [4] 획득한 핸들로 NtTerminateProcess 를 호출하여 프로세스를 종료한다.
        //     ExitStatus 는 STATUS_SUCCESS(0) 를 사용한다.
        //     Win32 의 TerminateProcess(hProcess, 0) 와 동일한 커널 경로를 거친다.
        status = g_pfnNtTerminateProcess(hProcess, STATUS_SUCCESS);

        if (!NT_SUCCESS(status))
        {
            fwprintf(stderr,
                L"[-] NtTerminateProcess 실패 (PID=%lu, NTSTATUS=0x%08X)\n",
                dwProcessId, (ULONG)status);
            __leave;
        }

        bResult = TRUE;
        wprintf(L"[+] PID %lu 프로세스 종료 성공 (NtTerminateProcess)\n",
            dwProcessId);
    }
    __finally
    {
        // [5] 정상/예외 경로와 무관하게 항상 핸들을 닫는다.
        //     NtClose 대신 CloseHandle 도 NTDLL 핸들을 올바르게 닫는다.
        if (hProcess != NULL)
        {
            CloseHandle(hProcess);
            hProcess = NULL;
        }
    }

    UninitNtdllFunctions();

    return bResult;
}
