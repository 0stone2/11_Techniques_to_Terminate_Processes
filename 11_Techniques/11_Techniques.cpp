#include <windows.h> 
#include <tlhelp32.h> 
#include <stdio.h> 
#include <locale.h>

#include "TerminateProcessById.h"
#include "TerminateProcessByThreads.h"
#include "PostQuitToProcess.h"
#include "CloseProcessByWindow.h"
#include "TerminateViaRemoteThread.h"
#include "TerminateViaDebugBreak.h"
#include "NtTerminateProcessById.h"
#include "NtTerminateProcessByThreads.h"
#include "NtSuspendAndTerminateProcess.h"
#include "InjectDllAndTerminate.h"
#include "TerminateViaApcNtCreateThreadEx.h"

DWORD GetPidByName(LPCWSTR pwszExeName);

// 
// main 
//   명령줄 인수로 실행 파일 이름을 받아 PID를 구하고, 
//   해당 PID로 각 기법의 종료 함수를 호출한다. 
// 
//   사용법: killer.exe <실행파일이름> 
//   예시 : killer.exe notepad.exe 
// 
int wmain(int argc, wchar_t* argv[])
{
    setlocale(LC_ALL, "");

    if (argc < 2)
    {
        wprintf(L"사용법: %s <실행파일이름>\n", argv[0]);
        wprintf(L"예시 : %s notepad.exe\n", argv[0]);
        return 1;
    }

    // [1] 실행 파일 이름으로 PID를 조회한다. 
    DWORD dwPid = GetPidByName(argv[1]);
    if (dwPid == 0)
    {
        fwprintf(stderr, L"[-] 프로세스를 찾을 수 없습니다: %s\n", argv[1]); 
        return 1;
    }

    wprintf(L"[+] 발견: %s (PID=%lu)\n", argv[1], dwPid); 

    // [2] 원하는 기법의 함수를 호출한다. 
    //     아래 중 하나만 활성화하여 사용한다. 

    // 기법 1  — Win32 API 강제 종료 
    // TerminateProcessById(dwPid, 0); 

    // 기법 2  — 스레드 단위 종료 
    // TerminateProcessByThreads(dwPid); 

    // 기법 3  — WM_QUIT 메시지 게시 
    // PostQuitToProcess(dwPid); 

    // 기법 4  — WM_CLOSE 동기 전송 
    // CloseProcessByWindow(dwPid, 5000); 

    // 기법 5  — CreateRemoteThread + ExitProcess 
    // TerminateViaRemoteThread(dwPid, 0); 

    // 기법 6  — Debug API + BreakPoint 
    // TerminateViaDebugBreak(dwPid); 

    // 기법 7  — NtOpenProcess + NtTerminateProcess 
    // NtTerminateProcessById(dwPid); 

    // 기법 8  — NtOpenThread + NtTerminateThread 
    // NtTerminateProcessByThreads(dwPid); 

    // 기법 9  — NtSuspendProcess + NtTerminateProcess 
    // NtSuspendAndTerminateProcess(dwPid); 

    // 기법 10 — DLL 인젝션 (CreateRemoteThread 기반) 
    // wchar_t DLLPath[MAX_PATH] = { 0, };
	// GetFullPathName(L"TerminatorDll.dll", MAX_PATH, DLLPath, NULL);
    // InjectDllAndTerminate(dwPid, DLLPath);

    // 기법 11 — APC + NtCreateThreadEx 
    // TerminateViaApcNtCreateThreadEx(dwPid); 

    return 0;
}


// 
// GetPidByName 
//   실행 파일 이름(예: "notepad.exe")으로 프로세스 ID(PID)를 찾아 반환한다. 
//   동일 이름의 프로세스가 여러 개 실행 중이면 가장 먼저 발견된 PID를 반환한다. 
// 
//   pwszExeName : 찾을 실행 파일 이름 (대소문자 무관) 
//   반환값      : 찾으면 PID, 찾지 못하면 0 
// 
DWORD GetPidByName(LPCWSTR pwszExeName)
{
    HANDLE        hSnapshot = INVALID_HANDLE_VALUE;
    PROCESSENTRY32 pe = { 0 };
    DWORD          dwPid = 0;

    hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE)
        return 0;

    pe.dwSize = sizeof(PROCESSENTRY32);

    if (Process32First(hSnapshot, &pe))
    {
        do
        {
            // 실행 파일 이름을 대소문자 무관하게 비교한다. 
            if (_wcsicmp(pe.szExeFile, pwszExeName) == 0)
            {
                dwPid = pe.th32ProcessID;
                break;
            }
        } while (Process32Next(hSnapshot, &pe));
    }

    CloseHandle(hSnapshot);
    return dwPid;
}