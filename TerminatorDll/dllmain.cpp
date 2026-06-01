// dllmain.cpp : DLL 애플리케이션의 진입점을 정의합니다.
#include "pch.h"

BOOL APIENTRY DllMain( HMODULE hModule,
                       DWORD  ul_reason_for_call,
                       LPVOID lpReserved
                     )
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        // 로드 즉시 프로세스를 종료한다.
        // 로더 락 상태에서 ExitProcess 를 호출하는 것은 기술적으로 권고하지 않으나,
        // 프로세스 자체가 소멸되므로 락 해제 여부가 무의미해 실무에서 쓰이는 패턴이다.
        OutputDebugString(L"ExitProcess");
        ExitProcess(0);
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
    case DLL_PROCESS_DETACH:
        break;
    }
    return TRUE;
}

