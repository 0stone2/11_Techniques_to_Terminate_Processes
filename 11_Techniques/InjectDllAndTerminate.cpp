#include <windows.h>
#include <stdio.h>

//
// InjectDllAndTerminate
//   대상 프로세스에 TerminatorDll.dll 을 주입하여 프로세스를 종료시킨다.
//
//   주입 순서:
//     OpenProcess → VirtualAllocEx → WriteProcessMemory
//     → CreateRemoteThread(LoadLibraryW) → WaitForSingleObject → 정리
//
//   dwProcessId : 종료할 대상 프로세스의 식별자
//   pwszDllPath : 대상 프로세스가 접근 가능한 DLL 의 전체 경로
//   반환값      : 성공 시 TRUE, 실패 시 FALSE
//
BOOL InjectDllAndTerminate(DWORD dwProcessId, LPCWSTR pwszDllPath)
{
    HANDLE hProcess = NULL;  // 대상 프로세스 핸들
    HANDLE hThread = NULL;  // 원격 스레드 핸들
    LPVOID pRemoteBuf = NULL;  // 대상 프로세스 내 할당 버퍼
    BOOL   bResult = FALSE; // 함수 최종 결과

    // [1] 주입할 DLL 경로의 바이트 크기를 계산한다. (NULL 포함)
    SIZE_T cbPath = (wcslen(pwszDllPath) + 1) * sizeof(WCHAR);

    __try
    {
        // [2] 대상 프로세스 핸들을 획득한다.
        //     DLL 주입에는 세 가지 권한이 필요하다.
        //     - PROCESS_CREATE_THREAD : CreateRemoteThread 호출
        //     - PROCESS_VM_OPERATION  : VirtualAllocEx / VirtualFreeEx
        //     - PROCESS_VM_WRITE      : WriteProcessMemory
        hProcess = OpenProcess(
            PROCESS_CREATE_THREAD |
            PROCESS_VM_OPERATION |
            PROCESS_VM_WRITE,
            FALSE, dwProcessId);

        if (hProcess == NULL)
        {
            fwprintf(stderr,
                L"[-] OpenProcess 실패 (PID=%lu, GLE=%lu)\n",
                dwProcessId, GetLastError());
            __leave;
        }

        wprintf(L"[*] OpenProcess 성공 (Handle=0x%p)\n", hProcess);

        // [3] 대상 프로세스의 가상 메모리에 DLL 경로를 저장할 버퍼를 할당한다.
        //     MEM_COMMIT | MEM_RESERVE : 즉시 물리 메모리를 커밋한다.
        //     PAGE_READWRITE           : 읽기/쓰기 가능한 페이지로 설정한다.
        pRemoteBuf = VirtualAllocEx(
                hProcess, NULL, cbPath,
                MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);

        if (pRemoteBuf == NULL)
        {
            fwprintf(stderr,
                L"[-] VirtualAllocEx 실패 (GLE=%lu)\n", GetLastError());
                __leave;
        }

        wprintf(L"[*] 원격 버퍼 할당 (Addr=0x%p, Size=%zu bytes)\n",
            pRemoteBuf, cbPath);

        // [4] DLL 의 전체 경로 문자열을 대상 프로세스 메모리에 기록한다.
        SIZE_T cbWritten = 0;
        if (!WriteProcessMemory(hProcess, pRemoteBuf,
            pwszDllPath, cbPath, &cbWritten))
        {
            fwprintf(stderr,
                L"[-] WriteProcessMemory 실패 (GLE=%lu)\n", GetLastError());
                __leave;
        }

        wprintf(L"[*] DLL 경로 기록 완료 (%zu bytes)\n", cbWritten);

        // [5] kernel32.dll 에서 LoadLibraryW 의 주소를 구한다.
        //     kernel32.dll 은 모든 프로세스에서 동일한 가상 주소에 매핑되므로
        //     현재 프로세스에서 구한 주소를 대상 프로세스에서도 그대로 사용할 수 있다.
        HMODULE hK32 = GetModuleHandleW(L"kernel32.dll");
        LPVOID  pfnLoadLib = (LPVOID)GetProcAddress(hK32, "LoadLibraryW");

        if (pfnLoadLib == NULL)
        {
            fwprintf(stderr, L"[-] LoadLibraryW 주소 획득 실패\n");
                __leave;
        }

        wprintf(L"[*] LoadLibraryW: 0x%p\n", pfnLoadLib);

        // [6] 대상 프로세스에 원격 스레드를 생성한다.
        //     시작 함수:  LoadLibraryW
        //     인자:       pRemoteBuf (대상 메모리의 DLL 경로 포인터)
        //
        //     LoadLibraryW 가 DLL 을 로드하면 OS 로더가 DllMain 을 호출하고,
        //     DllMain(DLL_PROCESS_ATTACH) 안의 ExitProcess(0) 이 실행되어
        //     대상 프로세스가 종료된다.
        hThread = CreateRemoteThread(
                hProcess, NULL, 0,
                (LPTHREAD_START_ROUTINE)pfnLoadLib,
                pRemoteBuf,  // LoadLibraryW 에 전달할 DLL 경로 포인터
                0, NULL);

        if (hThread == NULL)
        {
            fwprintf(stderr,
                L"[-] CreateRemoteThread 실패 (GLE=%lu)\n", GetLastError());
                __leave;
        }

        wprintf(L"[+] 원격 스레드 생성 성공 (PID=%lu)\n", dwProcessId);

        // [7] 원격 스레드 완료를 대기한다.
        //     ExitProcess 가 실행되면 프로세스 자체가 종료되므로
        //     스레드 핸들도 시그널 상태가 된다.
        DWORD dwWait = WaitForSingleObject(hThread, 5000);
        if (dwWait == WAIT_OBJECT_0)
        {
            bResult = TRUE;
            wprintf(L"[+] PID %lu — DLL 인젝션으로 프로세스 종료 성공\n",
                dwProcessId);
        }
        else
        {
            fwprintf(stderr,
                L"[!] 대기 시간 초과 또는 오류 (PID=%lu)\n", dwProcessId);
        }
    }
    __finally
    {
        // [8] 자원을 역순으로 정리한다.
        //     hThread 를 먼저 닫고, pRemoteBuf 를 해제한 뒤, hProcess 를 마지막에 닫는다.
        //     VirtualFreeEx 는 hProcess 가 유효해야 하므로 hProcess 보다 먼저 호출한다.
        if (hThread != NULL)
        {
            CloseHandle(hThread);
            hThread = NULL;
        }
        if (pRemoteBuf != NULL && hProcess != NULL)
        {
            VirtualFreeEx(hProcess, pRemoteBuf, 0, MEM_RELEASE);
            pRemoteBuf = NULL;
        }
        if (hProcess != NULL)
        {
            CloseHandle(hProcess);
            hProcess = NULL;
        }
    }

    return bResult;
}
