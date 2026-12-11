// Sling.h : 슬링 링. 실행 중인 창을 친구 노트북으로 던진다
#pragma once
#include "resource.h"

class CSlingApp : public CWinApp
{
public:
	CSlingApp();
	virtual BOOL InitInstance();
	virtual int ExitInstance();

	// 명령줄: /name:이름 /port:TCP포트 /ini:파일  (한 컴퓨터에 둘을 띄워 볼 때)
	CString mArgName;
	int mArgPort;
	CString mArgIni;
	BOOL mTestInput;        // /testinput : 프로그램이 넣은 마우스도 제스처로 받는다 (자동 시험용)
	BOOL mNoHook;           // /nohook : 마우스 훅을 걸지 않는다 (한 컴퓨터에 둘을 띄울 때 받는 쪽)
	CString IniPath();
private:
	int mExitCode = 0;
	bool mWinsockStarted = false;
	ULONG_PTR mGdiplusToken;
};

extern CSlingApp theApp;

// 시험용 기록 (/testinput 일 때만 scratch 로그 파일에 쓴다)
void SlingLog(const char* fmt, ...);
