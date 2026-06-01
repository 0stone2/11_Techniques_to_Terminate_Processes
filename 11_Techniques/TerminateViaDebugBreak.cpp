#include <windows.h>
#include <stdio.h>

//
// TerminateViaDebugBreak
//   Debug API 로 대상 프로세스에 디버거로 부착한 뒤,
//   DebugBreakProcess 로 브레이크포인트를 주입하고,
//   EXCEPTION_BREAKPOINT 이벤트를 수신한 시점에 대상을 종료한다.
//
//   dwProcessId : 종료할 대상 프로세스의 식별자
//   반환값      : 성공 시 TRUE, 실패 시 FALSE
//
BOOL TerminateViaDebugBreak(DWORD dwProcessId)
{
    HANDLE     hProcess = NULL;   // CREATE_PROCESS_DEBUG_EVENT 에서 획득
    DEBUG_EVENT de = { 0 };  // 디버그 이벤트 구조체
    BOOL       bResult = FALSE;  // 함수 최종 결과
    BOOL       bAttached = FALSE;  // DebugActiveProcess 성공 여부
    BOOL       bBreakSent = FALSE; // DebugBreakProcess 요청 여부

    __try
    {
        // [1] 대상 프로세스에 디버거로 부착한다.
        //     성공하면 대상은 즉시 정지하고 초기 디버그 이벤트를 전송하기 시작한다.
        if (!DebugActiveProcess(dwProcessId))
        {
            fwprintf(stderr, L"[-] DebugActiveProcess 실패 (PID=%lu, GLE=%lu)\n",
                dwProcessId, GetLastError());
            __leave;
        }
        bAttached = TRUE;

        // [2] 디버거 분리 시 대상 프로세스를 자동 종료하지 않도록 설정한다.
        //     TRUE 이면 DebugActiveProcessStop 시 대상도 함께 종료된다.
        DebugSetProcessKillOnExit(FALSE);

        // [3] 디버그 이벤트 루프 — 이벤트를 수신하며 적절히 처리한다.
        BOOL bLoop = TRUE;
        while (bLoop)
        {
            // 무한 대기로 다음 디버그 이벤트를 수신한다.
            if (!WaitForDebugEvent(&de, INFINITE))
            {
                fwprintf(stderr, L"[-] WaitForDebugEvent 실패 (GLE=%lu)\n",
                    GetLastError());
                break;
            }

            DWORD dwContinue = DBG_CONTINUE;  // 기본 계속 상태

            switch (de.dwDebugEventCode)
            {
            // ── [4] 프로세스 생성 이벤트 ───────────────────────────────────
            case CREATE_PROCESS_DEBUG_EVENT:
                // 초기 부착 시 수신하는 첫 번째 이벤트.
                // 프로세스·스레드 핸들과 베이스 주소 등의 정보가 포함된다.
                hProcess = de.u.CreateProcessInfo.hProcess;

                wprintf(L"[*] CREATE_PROCESS 이벤트 수신 (PID=%lu)\n", dwProcessId);

                // [4-1] DebugBreakProcess 로 대상에 INT 3 브레이크포인트를 삽입한다.
                //       내부적으로 CreateRemoteThread + DebugBreak 를 호출하여
                //       대상 프로세스의 스레드가 EXCEPTION_BREAKPOINT 를 발생시킨다.
                if (!DebugBreakProcess(hProcess))
                {
                    fwprintf(stderr, L"[-] DebugBreakProcess 실패 (GLE=%lu)\n",
                            GetLastError());
                }
                else
                {
                    bBreakSent = TRUE;
                    wprintf(L"[*] DebugBreakProcess 호출 완료\n");
                }

                // hFile 은 반드시 닫아야 핸들 누수가 없다.
                if (de.u.CreateProcessInfo.hFile != NULL)
                    CloseHandle(de.u.CreateProcessInfo.hFile);
                break;

            // ── [5] 예외 이벤트 ────────────────────────────────────────────
            case EXCEPTION_DEBUG_EVENT:
            {
                DWORD dwCode = de.u.Exception.ExceptionRecord.ExceptionCode;

                if (dwCode == EXCEPTION_BREAKPOINT && bBreakSent)
                {
                    // [5-1] 우리가 주입한 브레이크포인트에 의한 예외.
                    //       이 시점이 종료 트리거다.
                    wprintf(L"[+] EXCEPTION_BREAKPOINT 수신 — 대상 프로세스 종료\n");
                        TerminateProcess(hProcess, 0);
                    bResult = TRUE;
                    bLoop = FALSE;   // 이벤트 루프를 빠져나간다.
                }
                else
                {
                    // 다른 예외는 대상에게 그대로 전달한다.
                    dwContinue = DBG_EXCEPTION_NOT_HANDLED;
                }
                break;
            }

            // ── [6] 프로세스 종료 이벤트 ──────────────────────────────────
            case EXIT_PROCESS_DEBUG_EVENT:
                wprintf(L"[*] 대상 프로세스가 종료되었습니다.\n");
                    bResult = TRUE;
                bLoop = FALSE;
                break;

            // ── DLL 로드/언로드: hFile 누수 방지 ──────────────────────────
            case LOAD_DLL_DEBUG_EVENT:
                if (de.u.LoadDll.hFile != NULL)
                    CloseHandle(de.u.LoadDll.hFile);
                break;

            default:
                break;
            }

            // [7] 이벤트를 처리했음을 운영체제에 알린다. 루프 탈출 조건에서도 호출한다.
            ContinueDebugEvent(de.dwProcessId, de.dwThreadId, dwContinue);
        }
    }
    __finally
    {
        // [8] 부착 상태라면 반드시 분리한다. 분리하지 않으면
        //     호출자 프로세스가 종료될 때 대상도 함께 종료될 수 있다.
        if (bAttached)
        {
            DebugActiveProcessStop(dwProcessId);
            bAttached = FALSE;
        }
    }

    return bResult;
}
