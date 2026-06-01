#include <windows.h>
#include <stdio.h>
#include "NtdllFunctions.h"




// 전역 함수 포인터 (InitNtdllFunctions 으로 초기화)
extern HMODULE              g_hNtdll;
extern PFN_NtOpenProcess    g_pfnNtOpenProcess;
extern PFN_NtCreateThreadEx g_pfnNtCreateThreadEx;
extern PFN_NtResumeThread   g_pfnNtResumeThread;

extern BOOL InitNtdllFunctions(void);
extern void UninitNtdllFunctions(void);

// ============================================================
//  TerminateViaApcNtCreateThreadEx
//    1. NtOpenProcess      — 대상 프로세스 핸들 획득
//    2. NtCreateThreadEx   — 일시정지 + 디버거 숨김 플래그로 원격 스레드 생성
//    3. QueueUserAPC       — ExitProcess 를 스레드의 APC 큐에 등록
//    4. NtResumeThread     — 스레드 재개 → APC 수신 → ExitProcess 실행
//
//    dwProcessId : 종료할 대상 프로세스의 식별자
//    반환값      : 성공 시 TRUE, 실패 시 FALSE
// ============================================================
BOOL TerminateViaApcNtCreateThreadEx(DWORD dwProcessId)
{
    HANDLE  hProcess = NULL;   // 대상 프로세스 핸들
    HANDLE  hThread = NULL;   // 원격 스레드 핸들
    NTSTATUS status;
    OBJECT_ATTRIBUTES oa = { sizeof(OBJECT_ATTRIBUTES) };
    CLIENT_ID         cid = { 0 };
    BOOL    bResult = FALSE;

    InitNtdllFunctions();

    // [1] NTDLL 함수 초기화 여부 확인
    if (!g_pfnNtOpenProcess ||
        !g_pfnNtCreateThreadEx ||
        !g_pfnNtResumeThread)
    {
        fwprintf(stderr, L"[-] NTDLL 함수가 초기화되지 않았습니다.\n");
        fwprintf(stderr, L"    InitNtdllFunctions() 를 먼저 호출하십시오.\n");
        return FALSE;
    }

    __try
    {
        // [2] NtOpenProcess — 원격 스레드 생성에 필요한 권한으로 핸들 획득
        cid.UniqueProcess = (HANDLE)(ULONG_PTR)dwProcessId;
        cid.UniqueThread = NULL;

        status = g_pfnNtOpenProcess(
            &hProcess,
            PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION,
            &oa, &cid);

        if (!NT_SUCCESS(status))
        {
            fwprintf(stderr,
                L"[-] NtOpenProcess 실패 (PID=%lu, NTSTATUS=0x%08X)\n",
                dwProcessId, (ULONG)status);
            __leave;
        }

        wprintf(L"[*] NtOpenProcess 성공 (Handle=0x%p)\n", hProcess);

        // [3] ExitProcess 주소 획득
        //     kernel32.dll 은 모든 프로세스에서 동일한 주소에 매핑된다.
        HMODULE hK32 = GetModuleHandleW(L"kernel32.dll");
        LPVOID  pfnExitProc = (LPVOID)GetProcAddress(hK32, "ExitProcess");
        if (pfnExitProc == NULL)
        {
            fwprintf(stderr, L"[-] ExitProcess 주소 획득 실패\n");
                __leave;
        }

        wprintf(L"[*] ExitProcess 주소: 0x%p\n", pfnExitProc);

        // [4] NtCreateThreadEx — 일시정지(SUSPENDED) + 디버거 숨김 플래그로
        //     대상 프로세스에 원격 스레드를 생성한다.
        //
        //     THREAD_CREATE_FLAGS_CREATE_SUSPENDED  : 스레드를 즉시 실행하지 않는다.
        //     THREAD_CREATE_FLAGS_HIDE_FROM_DEBUGGER: 스레드 생성 이벤트를 디버거에 숨긴다.
        //     THREAD_CREATE_FLAGS_SKIP_THREAD_ATTACH: DLL_THREAD_ATTACH 통지를 생략한다.
        //
        //     스레드 시작 함수: ExitProcess (APC 가 먼저 실행되므로 보조 역할)
        status = g_pfnNtCreateThreadEx(
                &hThread,
                THREAD_ALL_ACCESS,
                NULL,                // 기본 보안 특성
                hProcess,
                (LPTHREAD_START_ROUTINE)pfnExitProc,   // 시작 함수
                (LPVOID)(ULONG_PTR)0,                  // ExitCode = 0
                THREAD_CREATE_FLAGS_CREATE_SUSPENDED |
                THREAD_CREATE_FLAGS_HIDE_FROM_DEBUGGER |
                THREAD_CREATE_FLAGS_SKIP_THREAD_ATTACH,
                0, 0, 0, NULL);

        if (!NT_SUCCESS(status))
        {
            fwprintf(stderr,
                L"[-] NtCreateThreadEx 실패 (NTSTATUS=0x%08X)\n",
                (ULONG)status);
            __leave;
        }

        wprintf(L"[*] NtCreateThreadEx 성공 (hThread=0x%p)\n", hThread);

        // [5] QueueUserAPC — 일시정지 상태의 스레드 APC 큐에 ExitProcess 를 등록한다.
        //
        //     스레드가 재개(Resume)되면 ntdll 초기화 코드가 NtTestAlert 를 호출하여
        //     대기 중인 APC 를 처리한다. 이 시점에 ExitProcess 가 실행된다.
        //     스레드의 '시작 함수'(ExitProcess)보다 APC 가 먼저 실행된다.
        if (!QueueUserAPC((PAPCFUNC)pfnExitProc, hThread, 0))
        {
            fwprintf(stderr,
                    L"[-] QueueUserAPC 실패 (GLE=%lu)\n", GetLastError());
                    // APC 등록 실패해도 스레드 시작 함수(ExitProcess)가 실행되므로 계속 진행한다.
        }
        else
        {
            wprintf(L"[*] QueueUserAPC 등록 완료 (ExitProcess)\n");
        }

        // [6] NtResumeThread — 일시정지된 스레드를 재개한다.
        //     재개 즉시 ntdll 초기화 → NtTestAlert → APC 처리(ExitProcess) 순서로 실행된다.
        ULONG ulPrevCount = 0;
        status = g_pfnNtResumeThread(hThread, &ulPrevCount);
        if (!NT_SUCCESS(status))
        {
            fwprintf(stderr,
                L"[-] NtResumeThread 실패 (NTSTATUS=0x%08X)\n",
                (ULONG)status);
            __leave;
        }

        wprintf(L"[+] NtResumeThread 성공 — APC 실행 대기 중...\n");

        // [7] 원격 스레드(APC → ExitProcess) 완료를 최대 5초 대기한다.
        DWORD dwWait = WaitForSingleObject(hThread, 5000);
        if (dwWait == WAIT_OBJECT_0)
        {
            bResult = TRUE;
            wprintf(L"[+] PID %lu — APC + NtCreateThreadEx 로 프로세스 종료 성공\n",
                dwProcessId);
        }
        else
        {
            fwprintf(stderr,
                L"[!] 대기 시간 초과 (PID=%lu)\n", dwProcessId);
        }
    }
    __finally
    {
        // [8] 핸들을 역순으로 정리한다.
        if (hThread != NULL) { CloseHandle(hThread);  hThread = NULL; }
        if (hProcess != NULL) { CloseHandle(hProcess); hProcess = NULL; }
    }

    UninitNtdllFunctions();

    return bResult;
}
