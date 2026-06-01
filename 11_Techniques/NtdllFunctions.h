#pragma once
#include <Windows.h>


// ── NtCreateThreadEx 미문서화 플래그 ──────────────────────────────
#define THREAD_CREATE_FLAGS_CREATE_SUSPENDED    0x00000001  // 일시정지 상태로 생성
#define THREAD_CREATE_FLAGS_HIDE_FROM_DEBUGGER  0x00000004  // 디버거 이벤트 숨김
#define THREAD_CREATE_FLAGS_SKIP_THREAD_ATTACH  0x00000002  // DLL_THREAD_ATTACH 생략


// NTSTATUS 및 관련 타입
typedef LONG NTSTATUS;
#define STATUS_SUCCESS  ((NTSTATUS)0x00000000)
#define NT_SUCCESS(s)   ((NTSTATUS)(s) >= 0)


// 커널 구조체
typedef struct _UNICODE_STRING {
    USHORT Length; USHORT MaximumLength; PWSTR Buffer;
} UNICODE_STRING, * PUNICODE_STRING;

typedef struct _OBJECT_ATTRIBUTES {
    ULONG Length; HANDLE RootDirectory; PUNICODE_STRING ObjectName;
    ULONG Attributes; PVOID SecurityDescriptor; PVOID SecurityQualityOfService;
} OBJECT_ATTRIBUTES, * POBJECT_ATTRIBUTES;

typedef struct _CLIENT_ID {
    HANDLE UniqueProcess;   // PID
    HANDLE UniqueThread;    // TID (프로세스 열기 시 NULL)
} CLIENT_ID, * PCLIENT_ID;

// 함수 포인터 타입
typedef NTSTATUS(NTAPI* PFN_NtOpenProcess)(
    PHANDLE ProcessHandle, ACCESS_MASK DesiredAccess,
    POBJECT_ATTRIBUTES ObjectAttributes, PCLIENT_ID ClientId);

typedef NTSTATUS(NTAPI* PFN_NtTerminateProcess)(
    HANDLE ProcessHandle, NTSTATUS ExitStatus);

typedef NTSTATUS(NTAPI* PFN_NtOpenThread)(
    PHANDLE            ThreadHandle,
    ACCESS_MASK        DesiredAccess,
    POBJECT_ATTRIBUTES ObjectAttributes,
    PCLIENT_ID         ClientId);

typedef NTSTATUS(NTAPI* PFN_NtTerminateThread)(
    HANDLE   ThreadHandle,
    NTSTATUS ExitStatus);

typedef NTSTATUS(NTAPI* PFN_NtSuspendProcess)(
    HANDLE ProcessHandle);

// NtCreateThreadEx — 미문서화 확장 스레드 생성 API
typedef NTSTATUS(NTAPI* PFN_NtCreateThreadEx)(
    PHANDLE            ThreadHandle,       // [out] 생성된 스레드 핸들
    ACCESS_MASK        DesiredAccess,      // THREAD_ALL_ACCESS 권장
    POBJECT_ATTRIBUTES ObjectAttributes,  // NULL = 기본값
    HANDLE             ProcessHandle,      // 대상 프로세스 핸들
    LPTHREAD_START_ROUTINE StartRoutine,  // 스레드 시작 함수 주소
    LPVOID             Argument,           // 스레드 함수에 전달할 인자
    ULONG              CreateFlags,        // 위 플래그 조합
    SIZE_T             ZeroBits,           // 0 = 기본값
    SIZE_T             StackSize,          // 0 = 기본 스택 크기
    SIZE_T             MaximumStackSize,   // 0 = 기본값
    LPVOID             AttributeList);     // NULL = 없음

typedef NTSTATUS(NTAPI* PFN_NtResumeThread)(
    HANDLE ThreadHandle,
    PULONG PreviousSuspendCount);