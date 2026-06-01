#include <windows.h>
#include <tlhelp32.h>   // CreateToolhelp32Snapshot, THREADENTRY32
#include <stdio.h>

//
// IsGUIThread
//   주어진 TID 가 메시지 큐를 보유한 GUI 스레드인지 확인한다.
//   스레드 핸들을 열어 user32!IsGUIThread 를 원격으로 호출하는 대신,
//   OpenThread + NtQueryInformationThread 조합 없이도 같은 결과를
//   얻기 위해 user32.dll 의 IsGUIThread(FALSE) 를 직접 사용한다.
//
//   dwThreadId : 확인할 스레드 TID
//   반환값     : GUI 스레드이면 TRUE, 아니면 FALSE
//
static BOOL CheckIsGUIThread(DWORD dwThreadId)
{
    // IsGUIThread 는 현재 스레드에 대해서만 직접 동작한다.
    // 원격 스레드에 대해서는 OpenThread 로 핸들을 얻은 뒤
    // QueueUserAPC 로 프로브하는 방법이 있으나, 단순 열거 목적에서는
    // PostThreadMessage 의 성공/실패로 GUI 여부를 간접 판별하거나,
    // GetGUIThreadInfo 로 대상 스레드의 GUITHREADINFO 를 조회한다.
    GUITHREADINFO gti = { 0 };
    gti.cbSize = sizeof(GUITHREADINFO);
    return GetGUIThreadInfo(dwThreadId, &gti);
}

//
// PostQuitToProcess
//   지정한 프로세스 ID(PID)에 속한 모든 스레드 중 GUI 스레드에 한해
//   메시지 큐에 WM_QUIT 을 게시하여, 메시지 루프를 가진 스레드가
//   스스로 정상 종료하도록 유도한다. (협조적 종료)
//
//   dwProcessId : 종료를 요청할 대상 프로세스의 식별자
//   반환값      : WM_QUIT 을 하나 이상 게시했으면 TRUE, 아니면 FALSE
//
BOOL PostQuitToProcess(DWORD dwProcessId)
{
    HANDLE        hSnapshot = INVALID_HANDLE_VALUE;  // 스레드 스냅샷 핸들
    THREADENTRY32 te = { 0 };                        // 스레드 정보 구조체
    BOOL          bResult = FALSE;                  // 함수 최종 결과
    DWORD         dwPosted = 0;                      // 게시에 성공한 스레드 수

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

        // [4] 모든 스레드를 순회하며 대상 PID 소속 GUI 스레드에만 WM_QUIT 을 게시한다.
        do
        {
            if (te.th32OwnerProcessID != dwProcessId)
                continue;   // 다른 프로세스 소속 스레드는 건너뛴다.

            // [4-1] GetGUIThreadInfo 로 GUI 스레드 여부를 확인한다.
            //       GUI 스레드가 아니면(메시지 큐 없음) 게시를 시도하지 않는다.
            GUITHREADINFO gti = { 0 };
            gti.cbSize = sizeof(GUITHREADINFO);
            if (!GetGUIThreadInfo(te.th32ThreadID, &gti))
            {
                wprintf(L"[~] 비-GUI 스레드 건너뜀 (TID=%lu)\n", te.th32ThreadID);
                continue;
            }

            // [4-2] GUI 스레드의 메시지 큐에 WM_QUIT 을 게시한다.
            if (PostThreadMessageW(te.th32ThreadID, WM_QUIT, 0, 0))
            {
                dwPosted++;
                wprintf(L"[+] WM_QUIT 게시 성공 (TID=%lu)\n", te.th32ThreadID);
            }
            else
            {
                fwprintf(stderr, L"[-] PostThreadMessage 실패 (TID=%lu, GLE=%lu)\n",
                    te.th32ThreadID, GetLastError());
            }
        } while (Thread32Next(hSnapshot, &te));

        // [5] 하나 이상 게시에 성공했는지로 결과를 판정한다.
        bResult = (dwPosted > 0);
        wprintf(L"[*] PID %lu: 총 %lu 개 GUI 스레드에 WM_QUIT 을 게시했습니다.\n",
            dwProcessId, dwPosted);
    }
    __finally
    {
        // [6] 정상/예외 경로와 무관하게 스냅샷 핸들을 정리한다.
        if (hSnapshot != INVALID_HANDLE_VALUE)
        {
            CloseHandle(hSnapshot);
            hSnapshot = INVALID_HANDLE_VALUE;
        }
    }

    return bResult;
}