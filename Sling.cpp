#include "pch.h"
#include "Sling.h"
#include "MainDlg.h"
#include "Firewall.h"
#include "Strange.h"
#include "resource.h"
#include <sys/stat.h>

CSlingApp theApp;

int RunNetworkSmoke();

void SlingLog(const char* fmt, ...)
{
	// 항상 남긴다 (친구 컴퓨터에서 안 될 때 받아 볼 수 있게). 시험용 ini 가 있으면 그 옆에, 아니면 %APPDATA%\Sling\sling_log.txt
	CString path = theApp.mArgIni.IsEmpty() ? theApp.IniPath().Left(theApp.IniPath().ReverseFind(L'\\') + 1) + L"sling_log.txt" : theApp.mArgIni + L".log";
	struct _stat64 st;
	if (_wstat64(path, &st) == 0 && st.st_size > 2 * 1024 * 1024) ::DeleteFile(path);   // 너무 커지면 새로
	FILE* f = NULL;
	if (_wfopen_s(&f, path, L"a") != 0 || !f) return;
	char line[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	fprintf(f, "%lu %s\n", ::GetTickCount(), line);
	fclose(f);
}

CSlingApp::CSlingApp() : mArgPort(47601), mTestInput(FALSE), mNoHook(FALSE), mGdiplusToken(0) {}

CString CSlingApp::IniPath()
{
	if (!mArgIni.IsEmpty()) return mArgIni;
	WCHAR path[MAX_PATH] = L"";
	::SHGetFolderPath(NULL, CSIDL_APPDATA, NULL, 0, path);
	CString dir = CString(path) + L"\\Sling";
	::CreateDirectory(dir, NULL);
	return dir + L"\\sling.ini";
}

BOOL CSlingApp::InitInstance()
{
	INITCOMMONCONTROLSEX icc;
	icc.dwSize = sizeof(icc);
	icc.dwICC = ICC_WIN95_CLASSES;
	InitCommonControlsEx(&icc);
	CWinApp::InitInstance();

	if (__argc == 2 && _wcsicmp(__wargv[1], SlingFirewallArgument) == 0)
	{
		mExitCode = InstallSlingFirewallRule();
		return FALSE;
	}

	WSADATA wsa;
	if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { AfxMessageBox(L"소켓을 시작하지 못했어요."); return FALSE; }
	mWinsockStarted = true;
	Gdiplus::GdiplusStartupInput gsi;
	Gdiplus::GdiplusStartup(&mGdiplusToken, &gsi, NULL);

	if (__argc == 2 && _wcsicmp(__wargv[1], L"/network-smoke") == 0)
	{
		mExitCode = RunNetworkSmoke();
		return FALSE;
	}

	// 명령줄
	for (int i = 1; i < __argc; i++)
	{
		CString a = __wargv[i];
		if (a.Left(6).CompareNoCase(L"/name:") == 0) mArgName = a.Mid(6);
		else if (a.Left(6).CompareNoCase(L"/port:") == 0) mArgPort = _wtoi(a.Mid(6));
		else if (a.Left(5).CompareNoCase(L"/ini:") == 0) mArgIni = a.Mid(5);
		else if (a.CompareNoCase(L"/testinput") == 0) mTestInput = TRUE;
		else if (a.CompareNoCase(L"/nohook") == 0) mNoHook = TRUE;
		else if (a.Left(10).CompareNoCase(L"/dumpchar:") == 0)
		{
			// 그려 둔 마법사를 PNG 로 뽑아 보고 끝낸다 (그림 확인용)
			CStrangeSprite sp;
			sp.LoadFromResource(IDR_STRANGE_PNG, 0.78, 0.80);   // 내장 픽셀 마법사
			sp.Build(600);
			sp.SavePng(a.Mid(10));
			return FALSE;
		}
	}

	CMainDlg* dlg = new CMainDlg;
	if (!dlg->Create(IDD_MAIN, NULL)) { delete dlg; return FALSE; }
	m_pMainWnd = dlg;
	// 트레이에만 두고 시작한다. 처음 실행(이름 없음)이면 창을 보인다
	if (dlg->FirstRun()) dlg->ShowWindow(SW_SHOW);
	else dlg->ShowWindow(SW_HIDE);
	return TRUE;
}

int CSlingApp::ExitInstance()
{
	if (mGdiplusToken) Gdiplus::GdiplusShutdown(mGdiplusToken);
	if (mWinsockStarted) WSACleanup();
	int code = CWinApp::ExitInstance();
	return mExitCode ? mExitCode : code;
}
