#include <windows.h>
#include <tlhelp32.h>   // CreateToolhelp32Snapshot, THREADENTRY32
#include <stdio.h>
#include "NtdllFunctions.h"

// 전역 함수 포인터 (InitNtdllFunctions 으로 초기화)
extern HMODULE                g_hNtdll;
extern PFN_NtOpenProcess      g_pfnNtOpenProcess;
extern PFN_NtTerminateProcess g_pfnNtTerminateProcess;
extern PFN_NtSuspendProcess   g_pfnNtSuspendProcess;

extern BOOL InitNtdllFunctions(void);
extern void UninitNtdllFunctions(void);

// ============================================================
//  NtSuspendAndTerminateProcess
//    NtSuspendProcess 로 대상의 모든 스레드를 원자적으로 동결한 뒤,
//    NtTerminateProcess 로 프로세스를 종료한다.
//    열거-종료 간 경합(race condition) 없이 가장 안전한
//    Native API 기반 프로세스 종료 패턴이다.
//
//    dwProcessId : 종료할 대상 프로세스의 식별자
//    반환값      : 성공 시 TRUE, 실패 시 FALSE
// ============================================================
BOOL NtSuspendAndTerminateProcess(DWORD dwProcessId)
{
    HANDLE            hProcess = NULL;   // 대상 프로세스 핸들
    NTSTATUS          status;             // Native API 반환 상태 코드
    OBJECT_ATTRIBUTES oa = { sizeof(OBJECT_ATTRIBUTES) };
    CLIENT_ID         cid = { 0 };
    BOOL              bResult = FALSE;  // 함수 최종 결과
    BOOL              bSuspended = FALSE; // NtSuspendProcess 성공 여부

    InitNtdllFunctions();

    // [1] NTDLL 함수가 초기화되었는지 확인한다.
    if (!g_pfnNtOpenProcess ||
        !g_pfnNtSuspendProcess ||
        !g_pfnNtTerminateProcess)
    {
        fwprintf(stderr, L"[-] NTDLL 함수가 초기화되지 않았습니다.\n");
        fwprintf(stderr, L"    InitNtdllFunctions() 를 먼저 호출해야 합니다.\n");
        return FALSE;
    }

    __try
    {
        // [2] CLIENT_ID 에 대상 PID 를 설정한다.
        cid.UniqueProcess = (HANDLE)(ULONG_PTR)dwProcessId;
        cid.UniqueThread = NULL;

        // [3] NtOpenProcess — PROCESS_SUSPEND_RESUME | PROCESS_TERMINATE 권한으로 핸들 획득.
        //     NtSuspendProcess 에 PROCESS_SUSPEND_RESUME,
        //     NtTerminateProcess 에 PROCESS_TERMINATE 가 각각 필요하다.
        status = g_pfnNtOpenProcess(
            &hProcess,
            PROCESS_SUSPEND_RESUME | PROCESS_TERMINATE,
            &oa,
            &cid);

        if (!NT_SUCCESS(status))
        {
            fwprintf(stderr,
                L"[-] NtOpenProcess 실패 (PID=%lu, NTSTATUS=0x%08X)\n",
                dwProcessId, (ULONG)status);
            __leave;
        }

        wprintf(L"[*] NtOpenProcess 성공 (Handle=0x%p)\n", hProcess);

        // [4] NtSuspendProcess — 대상 프로세스의 모든 스레드를 원자적으로 정지한다.
        //
        //     이 호출의 핵심 특성:
        //       - 단일 커널 호출로 모든 스레드를 동시에 정지한다.
        //       - 이 호출 이후 새 스레드가 생성되더라도 즉시 정지 상태로 진입한다.
        //       - 따라서 Toolhelp 스냅샷 방식의 열거-종료 간 경합이 원천 차단된다.
        //
        status = g_pfnNtSuspendProcess(hProcess);
        if (!NT_SUCCESS(status))
        {
            fwprintf(stderr,
                L"[-] NtSuspendProcess 실패 (PID=%lu, NTSTATUS=0x%08X)\n",
                dwProcessId, (ULONG)status);
            __leave;
        }

        bSuspended = TRUE;
        wprintf(L"[*] PID %lu 모든 스레드 동결 완료 (NtSuspendProcess)\n",
            dwProcessId);

        // [5] NtTerminateProcess — 정지 상태의 대상 프로세스를 종료한다.
        //     이미 모든 스레드가 멈춘 상태이므로 '고요한 상태(quiescent state)'에서
        //     종료를 실행한다. 이 시점 이후 대상의 어떤 코드도 실행되지 않는다.
        status = g_pfnNtTerminateProcess(hProcess, STATUS_SUCCESS);
        if (!NT_SUCCESS(status))
        {
            fwprintf(stderr,
                L"[-] NtTerminateProcess 실패 (PID=%lu, NTSTATUS=0x%08X)\n",
                dwProcessId, (ULONG)status);
            __leave;
        }

        bResult = TRUE;
        wprintf(L"[+] PID %lu 프로세스 종료 성공 (NtSuspend + NtTerminate)\n",
            dwProcessId);
    }
    __finally
    {
        // [6] 정상/예외 경로와 무관하게 항상 핸들을 닫는다.
        //     NtSuspendProcess 실패 후 __leave 로 여기 도달해도
        //     hProcess 핸들을 올바르게 닫는다.
        if (hProcess != NULL)
        {
            CloseHandle(hProcess);
            hProcess = NULL;
        }
    }

    UninitNtdllFunctions();

    return bResult;
}
