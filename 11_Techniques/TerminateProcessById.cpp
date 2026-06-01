#include <windows.h>
#include <stdio.h>

//
// TerminateProcessById
//   지정한 프로세스 ID(PID)에 해당하는 프로세스를 강제로 종료한다.
//
//   dwProcessId : 종료할 대상 프로세스의 식별자
//   dwExitCode  : 대상 프로세스에 부여할 종료 코드
//   반환값      : 성공 시 TRUE, 실패 시 FALSE (상세 원인은 GetLastError)
//
BOOL TerminateProcessById(DWORD dwProcessId, UINT dwExitCode)
{
    HANDLE hProcess = NULL;    // 대상 프로세스 핸들
    BOOL   bResult = FALSE;   // 함수 최종 결과

    __try
    {
        // [1] 종료 권한(PROCESS_TERMINATE)만으로 대상 프로세스 핸들을 연다.
        hProcess = OpenProcess(PROCESS_TERMINATE, FALSE, dwProcessId);
        if (hProcess == NULL)
        {
            fwprintf(stderr, L"[-] OpenProcess 실패 (PID=%lu, GLE=%lu)\n",
                dwProcessId, GetLastError());
            __leave;   // __finally 블록으로 즉시 이동한다.
        }

        // [2] 핸들을 통해 프로세스를 강제 종료한다.
        if (!TerminateProcess(hProcess, dwExitCode))
        {
            fwprintf(stderr, L"[-] TerminateProcess 실패 (PID=%lu, GLE=%lu)\n",
                dwProcessId, GetLastError());
            __leave;
        }

        // [3] 종료가 실제로 완료될 때까지 최대 5초간 대기한다.
        if (WaitForSingleObject(hProcess, 5000) != WAIT_OBJECT_0)
        {
            fwprintf(stderr, L"[!] 프로세스 종료 대기 시간 초과 (PID=%lu)\n",
                dwProcessId);
            __leave;
        }

        bResult = TRUE;
        wprintf(L"[+] PID %lu 프로세스를 정상적으로 종료했습니다.\n", dwProcessId);
    }
    __finally
    {
        // [4] 정상/예외 경로와 무관하게 항상 핸들을 닫아 자원 누수를 막는다.
        if (hProcess != NULL)
        {
            CloseHandle(hProcess);
            hProcess = NULL;
        }
    }

    return bResult;
}
