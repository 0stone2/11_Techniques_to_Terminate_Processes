#include <windows.h>
#include <tlhelp32.h>   // CreateToolhelp32Snapshot, THREADENTRY32
#include <stdio.h>

//
// TerminateProcessByThreads
//   지정한 프로세스 ID(PID)에 속한 모든 스레드를 열거하여 하나씩 강제 종료한다.
//   살아 있는 스레드가 모두 사라지면 프로세스도 함께 소멸한다.
//
//   dwProcessId : 대상 프로세스의 식별자
//   반환값      : 스레드를 하나 이상 종료했으면 TRUE, 아니면 FALSE
//
BOOL TerminateProcessByThreads(DWORD dwProcessId)
{
    HANDLE        hSnapshot = INVALID_HANDLE_VALUE;  // 스레드 스냅샷 핸들
    HANDLE        hThread = NULL;                  // 개별 스레드 핸들
    THREADENTRY32 te = { 0 };                        // 스레드 정보 구조체
    BOOL          bResult = FALSE;                 // 함수 최종 결과
    DWORD         dwKilled = 0;                     // 종료에 성공한 스레드 수

    __try
    {
        // [1] 시스템 전체 스레드의 스냅샷을 생성한다.
        hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (hSnapshot == INVALID_HANDLE_VALUE)
        {
            fwprintf(stderr, L"[-] CreateToolhelp32Snapshot 실패 (GLE=%lu)\n",
                GetLastError());
            __leave;
        }

        // [2] 열거 전에 반드시 구조체 크기를 설정해야 한다.
        te.dwSize = sizeof(THREADENTRY32);

        // [3] 첫 번째 스레드 항목을 가져온다.
        if (!Thread32First(hSnapshot, &te))
        {
            fwprintf(stderr, L"[-] Thread32First 실패 (GLE=%lu)\n", GetLastError());
            __leave;
        }

        // [4] 모든 스레드를 순회하며 대상 프로세스 소속만 종료한다.
        do
        {
            // th32OwnerProcessID 가 대상 PID 와 일치하는 스레드만 처리한다.
            if (te.th32OwnerProcessID == dwProcessId)
            {
                // [4-1] 종료 권한(THREAD_TERMINATE)만으로 스레드 핸들을 연다.
                hThread = OpenThread(THREAD_TERMINATE, FALSE, te.th32ThreadID);
                if (hThread != NULL)
                {
                    // [4-2] 스레드를 강제 종료한다. 종료 코드는 0 으로 지정.
                    if (TerminateThread(hThread, 0))
                    {
                        dwKilled++;
                        wprintf(L"[+] 스레드 종료 성공 (TID=%lu)\n", te.th32ThreadID);
                    }
                    else
                    {
                        fwprintf(stderr, L"[-] TerminateThread 실패 (TID=%lu, GLE=%lu)\n",
                            te.th32ThreadID, GetLastError());
                    }

                    // [4-3] 스레드 핸들을 즉시 닫는다.
                    CloseHandle(hThread);
                    hThread = NULL;
                }
            }
        } while (Thread32Next(hSnapshot, &te));

        // [5] 하나 이상 종료에 성공했는지로 결과를 판정한다.
        bResult = (dwKilled > 0);
        wprintf(L"[*] PID %lu: 총 %lu 개 스레드를 종료했습니다.\n",
            dwProcessId, dwKilled);
    }
    __finally
    {
        // [6] 정상/예외 경로와 무관하게 모든 핸들을 정리한다.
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

    return bResult;
}
