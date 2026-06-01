#include <windows.h>
#include <tlhelp32.h>   // CreateToolhelp32Snapshot, THREADENTRY32
#include <stdio.h>
#include "NtdllFunctions.h"


// 전역 함수 포인터 (InitNtdllFunctions 으로 초기화)
extern HMODULE               g_hNtdll;
extern PFN_NtOpenThread      g_pfnNtOpenThread;
extern PFN_NtTerminateThread g_pfnNtTerminateThread;

extern BOOL InitNtdllFunctions(void);
extern void UninitNtdllFunctions(void);

// ============================================================
//  NtTerminateProcessByThreads
//    Toolhelp 스냅샷으로 대상 PID 소속 스레드를 열거한 뒤,
//    NtOpenThread + NtTerminateThread 로 하나씩 강제 종료한다.
//    마지막 스레드가 사라지면 프로세스도 함께 소멸한다.
//
//    dwProcessId : 종료할 대상 프로세스의 식별자
//    반환값      : 스레드를 하나 이상 종료했으면 TRUE, 아니면 FALSE
// ============================================================
BOOL NtTerminateProcessByThreads(DWORD dwProcessId)
{
    HANDLE        hSnapshot = INVALID_HANDLE_VALUE;  // 스레드 스냅샷 핸들
    HANDLE        hThread = NULL;                  // 개별 스레드 핸들
    THREADENTRY32 te = { 0 };                 // 스레드 정보 구조체
    NTSTATUS      status;                            // Native API 반환 코드
    BOOL          bResult = FALSE;                 // 함수 최종 결과
    DWORD         dwKilled = 0;                     // 종료 성공 스레드 수

    InitNtdllFunctions();

    // [1] NTDLL 함수가 초기화되었는지 확인한다.
    if (!g_pfnNtOpenThread || !g_pfnNtTerminateThread)
    {
        fwprintf(stderr, L"[-] NTDLL 함수가 초기화되지 않았습니다.\n");
        fwprintf(stderr, L"    InitNtdllFunctions() 를 먼저 호출해야 합니다.\n");
        return FALSE;
    }

    __try
    {
        // [2] 시스템 전체 스레드 스냅샷을 생성한다.
        hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (hSnapshot == INVALID_HANDLE_VALUE)
        {
            fwprintf(stderr, L"[-] CreateToolhelp32Snapshot 실패 (GLE=%lu)\n",
                GetLastError());
            __leave;
        }

        // [3] 열거 전 반드시 구조체 크기를 설정해야 한다.
        te.dwSize = sizeof(THREADENTRY32);

        // [4] 첫 번째 스레드 항목을 가져온다.
        if (!Thread32First(hSnapshot, &te))
        {
            fwprintf(stderr, L"[-] Thread32First 실패 (GLE=%lu)\n",
                GetLastError());
            __leave;
        }

        // [5] 모든 스레드를 순회하며 대상 PID 소속만 종료한다.
        do
        {
            if (te.th32OwnerProcessID != dwProcessId)
                continue;   // 다른 프로세스 소속 스레드는 건너뛴다.

            // [5-1] CLIENT_ID 에 PID/TID 를 모두 설정한다.
            //        NtOpenThread 는 프로세스와 달리 UniqueThread 가 핵심 키다.
            OBJECT_ATTRIBUTES oa = { sizeof(OBJECT_ATTRIBUTES) };
            CLIENT_ID         cid = { 0 };
            cid.UniqueProcess = (HANDLE)(ULONG_PTR)dwProcessId;
            cid.UniqueThread = (HANDLE)(ULONG_PTR)te.th32ThreadID;

            // [5-2] NtOpenThread 로 THREAD_TERMINATE 권한 핸들을 획득한다.
            status = g_pfnNtOpenThread(
                &hThread,
                THREAD_TERMINATE,   // 종료 권한만 요청
                &oa,
                &cid);

            if (!NT_SUCCESS(status))
            {
                fwprintf(stderr,
                    L"[-] NtOpenThread 실패 (TID=%lu, NTSTATUS=0x%08X)\n",
                    te.th32ThreadID, (ULONG)status);
                hThread = NULL;
                continue;   // 한 스레드 실패가 전체 순회를 멈추면 안 된다.
            }

            // [5-3] NtTerminateThread 로 스레드를 강제 종료한다.
            status = g_pfnNtTerminateThread(hThread, STATUS_SUCCESS);
            if (NT_SUCCESS(status))
            {
                dwKilled++;
                wprintf(L"[+] TID %lu 스레드 종료 성공\n", te.th32ThreadID);
            }
            else
            {
                fwprintf(stderr,
                    L"[-] NtTerminateThread 실패 (TID=%lu, NTSTATUS=0x%08X)\n",
                    te.th32ThreadID, (ULONG)status);
            }

            // [5-4] 스레드 핸들을 즉시 닫는다.
            CloseHandle(hThread);
            hThread = NULL;

        } while (Thread32Next(hSnapshot, &te));

        // [6] 하나 이상 종료에 성공했는지로 결과를 판정한다.
        bResult = (dwKilled > 0);
        wprintf(L"[*] PID %lu: NtTerminateThread 로 %lu 개 스레드를 종료했습니다.\n",
            dwProcessId, dwKilled);
    }
    __finally
    {
        // [7] 정상/예외 경로와 무관하게 모든 핸들을 정리한다.
        if (hThread != NULL)
        {
            CloseHandle(hThread);
            hThread = NULL;
        }
        if (hSnapshot != INVALID_HANDLE_VALUE)
        {
            CloseHandle(hSnapshot);
            hSnapshot = INVALID_HANDLE_VALUE;
        }
    }

    UninitNtdllFunctions();

    return bResult;
}
