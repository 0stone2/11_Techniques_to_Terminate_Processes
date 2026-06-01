#include <windows.h>
#include <stdio.h>

//
// EnumWindowsProc (콜백 함수)
//   EnumWindows 가 시스템의 모든 최상위 윈도우를 순회하면서
//   각 윈도우마다 이 함수를 호출한다.
//
//   hWnd   : 현재 순회 중인 윈도우 핸들
//   lParam : EnumWindows 호출 시 전달한 추가 데이터 (여기서는 대상 PID)
//   반환값 : TRUE = 열거 계속, FALSE = 열거 중단
//
static BOOL CALLBACK EnumWindowsProc(HWND hWnd, LPARAM lParam)
{
    DWORD dwTargetPid = (DWORD)lParam;   // 종료할 대상 PID
    DWORD dwWindowPid = 0;               // 해당 윈도우를 소유한 프로세스 PID

    // [내부-1] 윈도우를 소유한 프로세스 PID 를 조회한다.
    GetWindowThreadProcessId(hWnd, &dwWindowPid);

    // [내부-2] 소유 PID 가 대상과 일치하고 최상위 가시(visible) 윈도우일 때만 처리한다.
    if (dwWindowPid == dwTargetPid && IsWindowVisible(hWnd))
    {
        wprintf(L"[+] WM_CLOSE 전송 -> HWND=0x%p (PID=%lu)\n", (void*)hWnd, dwWindowPid);

        // [내부-3] SendMessage 로 WM_CLOSE 를 동기적으로 전송한다.
        //          대상 윈도우 프로시저가 처리를 완료할 때까지 이 호출은 블로킹된다.
        SendMessage(hWnd, WM_CLOSE, 0, 0);
    }

    return TRUE;   // 항상 TRUE 를 반환하여 나머지 윈도우도 계속 열거한다.
}

//
// CloseProcessByWindow
//   지정한 프로세스 ID(PID)에 속한 최상위 윈도우를 열거하여
//   각 윈도우에 WM_CLOSE 를 동기적으로 전송한다.
//   대상 프로세스가 WM_CLOSE 를 처리하면 스스로 정상 종료한다.
//
//   dwProcessId : 종료를 요청할 대상 프로세스의 식별자
//   dwWaitMs    : 종료 완료까지 대기할 최대 시간(밀리초, 0이면 대기 안 함)
//   반환값      : 프로세스가 지정 시간 내에 종료되면 TRUE, 아니면 FALSE
//
BOOL CloseProcessByWindow(DWORD dwProcessId, DWORD dwWaitMs)
{
    HANDLE hProcess = NULL;   // 종료 확인용 프로세스 핸들
    BOOL   bResult = FALSE;  // 함수 최종 결과

    __try
    {
        // [1] 종료 완료를 대기하기 위해 SYNCHRONIZE 권한으로 프로세스 핸들을 연다.
        //     WM_CLOSE 전송 자체에는 핸들이 불필요하나,
        //     종료 확인을 위해 사전에 핸들을 확보해 둔다.
        if (dwWaitMs > 0)
        {
            hProcess = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                FALSE, dwProcessId);
            if (hProcess == NULL)
            {
                fwprintf(stderr, L"[-] OpenProcess 실패 (PID=%lu, GLE=%lu)\n",
                    dwProcessId, GetLastError());
                __leave;
            }
        }

        // [2] 시스템의 모든 최상위 윈도우를 열거하며 대상 PID 소속 윈도우에
        //     WM_CLOSE 를 전송한다. 콜백 안에서 SendMessage 가 동기적으로 처리된다.
        if (!EnumWindows(EnumWindowsProc, (LPARAM)dwProcessId))
        {
            fwprintf(stderr, L"[-] EnumWindows 실패 (GLE=%lu)\n", GetLastError());
            __leave;
        }

        // [3] 대기 시간이 지정된 경우, 프로세스가 실제로 종료될 때까지 기다린다.
        if (dwWaitMs > 0 && hProcess != NULL)
        {
            DWORD dwRet = WaitForSingleObject(hProcess, dwWaitMs);
            if (dwRet == WAIT_OBJECT_0)
            {
                bResult = TRUE;
                wprintf(L"[+] PID %lu 프로세스가 정상적으로 종료되었습니다.\n",
                    dwProcessId);
            }
            else
            {
                fwprintf(stderr, L"[!] 종료 대기 시간 초과 또는 오류 (PID=%lu)\n",
                    dwProcessId);
            }
        }
        else
        {
            bResult = TRUE;
        }
    }
    __finally
    {
        // [4] 정상/예외 경로와 무관하게 프로세스 핸들을 항상 닫는다.
        if (hProcess != NULL)
        {
            CloseHandle(hProcess);
            hProcess = NULL;
        }
    }

    return bResult;
}