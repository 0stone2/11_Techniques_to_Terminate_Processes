#include <windows.h>
#include <stdio.h>

//
// TerminateViaRemoteThread
//   대상 프로세스에 원격 스레드를 생성하여 ExitProcess 를 호출함으로써
//   해당 프로세스를 종료시킨다.
//
//   kernel32.dll 은 모든 프로세스에서 동일한 가상 주소에 매핑되므로,
//   현재 프로세스에서 구한 ExitProcess 주소를 대상 프로세스에서도 그대로 사용할 수 있다.
//
//   dwProcessId : 종료할 대상 프로세스의 식별자
//   uExitCode   : 대상 프로세스에 부여할 종료 코드
//   반환값      : 성공 시 TRUE, 실패 시 FALSE (상세 원인은 GetLastError)
//
BOOL TerminateViaRemoteThread(DWORD dwProcessId, UINT uExitCode)
{
    HANDLE hProcess = NULL;   // 대상 프로세스 핸들
    HANDLE hThread = NULL;   // 원격 스레드 핸들
    BOOL   bResult = FALSE;  // 함수 최종 결과

    __try
    {
        // [1] 원격 스레드 생성에 필요한 권한으로 대상 프로세스 핸들을 연다.
        hProcess = OpenProcess(
            PROCESS_CREATE_THREAD |       // CreateRemoteThread 호출 권한
            PROCESS_QUERY_INFORMATION |   // 프로세스 정보 조회 권한
            PROCESS_VM_OPERATION,         // 가상 메모리 작업 권한
            FALSE, dwProcessId);

        if (hProcess == NULL)
        {
            fwprintf(stderr, L"[-] OpenProcess 실패 (PID=%lu, GLE=%lu)\n",
                dwProcessId, GetLastError());
            __leave;
        }

        // [2] 현재 프로세스에서 ExitProcess 의 주소를 구한다.
        //     kernel32.dll 은 시스템 전역으로 동일한 주소에 매핑되므로
        //     이 주소를 대상 프로세스에서도 그대로 사용할 수 있다.
        HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
        if (hKernel32 == NULL)
        {
            fwprintf(stderr, L"[-] GetModuleHandle 실패 (GLE=%lu)\n", GetLastError());
            __leave;
        }

        LPVOID pfnExitProcess = (LPVOID)GetProcAddress(hKernel32, "ExitProcess");
        if (pfnExitProcess == NULL)
        {
            fwprintf(stderr, L"[-] GetProcAddress(ExitProcess) 실패 (GLE=%lu)\n",
                GetLastError());
            __leave;
        }

        wprintf(L"[*] ExitProcess 주소: 0x%p\n", pfnExitProcess);

        // [3] 대상 프로세스에 원격 스레드를 생성한다.
        //     시작 주소(lpStartAddress) = ExitProcess 함수 포인터
        //     파라미터(lpParameter)    = 종료 코드 (UINT -> LPVOID 캐스팅)
        //     ExitProcess 시그니처 : VOID WINAPI ExitProcess(UINT uExitCode)
        //     LPTHREAD_START_ROUTINE : DWORD WINAPI Func(LPVOID lpParam)
        //     두 함수 모두 단일 포인터 크기 인자를 받으므로 호환된다.
        hThread = CreateRemoteThread(
            hProcess,                                    // 대상 프로세스
            NULL,                                        // 기본 보안 특성
            0,                                           // 기본 스택 크기
            (LPTHREAD_START_ROUTINE)pfnExitProcess,      // 스레드 시작점 = ExitProcess
            (LPVOID)(ULONG_PTR)uExitCode,               // ExitProcess 에 전달할 종료 코드
            0,                                           // 즉시 실행
            NULL);                                       // 스레드 ID 불필요

        if (hThread == NULL)
        {
            fwprintf(stderr, L"[-] CreateRemoteThread 실패 (PID=%lu, GLE=%lu)\n",
                dwProcessId, GetLastError());
            __leave;
        }

        wprintf(L"[+] 원격 스레드 생성 성공 (PID=%lu)\n", dwProcessId);

        // [4] 원격 스레드(ExitProcess)가 실제로 완료될 때까지 최대 5초간 대기한다.
        DWORD dwWait = WaitForSingleObject(hThread, 5000);
        if (dwWait == WAIT_OBJECT_0)
        {
            bResult = TRUE;
            wprintf(L"[+] PID %lu 프로세스가 정상적으로 종료되었습니다.\n", dwProcessId);
        }
        else
        {
            fwprintf(stderr, L"[!] 원격 스레드 대기 시간 초과 (PID=%lu)\n", dwProcessId);
        }
    }
    __finally
    {
        // [5] 정상/예외 경로와 무관하게 모든 핸들을 반드시 닫는다.
        if (hThread != NULL)
        {
            CloseHandle(hThread);
            hThread = NULL;
        }
        if (hProcess != NULL)
        {
            CloseHandle(hProcess);
            hProcess = NULL;
        }
    }

    return bResult;
}