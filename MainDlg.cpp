#include "pch.h"
#include "Sling.h"
#include "MainDlg.h"
#include "Firewall.h"
#include <mmsystem.h>
#include <cmath>
#include <memory>

#pragma comment(lib, "winmm.lib")

#define TIMER_TICK   1     // 33ms: 창 찍어 보내기
#define TIMER_SLOW   2     // 1초: 목록, 핑, 연결
#define TIMER_PEEK   3     // 300ms: 들여다보기 그림
#define TIMER_FILE   4     // 20ms: 파일 조각 밀어 넣기
#define TIMER_FIREWALL 5   // 관리자 작업이 끝났는지 확인
#define UDP_PORT     47600
#define OFFER_TIMEOUT_MS 15000
#define OWNER_IDLE_MS    10000

BEGIN_MESSAGE_MAP(CMainDlg, CStrangeDlg)
	ON_WM_DESTROY()
	ON_WM_TIMER()
	ON_MESSAGE(WM_TRAY, OnTray)
	ON_COMMAND(ID_TRAY_OPEN, OnTrayOpen)
	ON_COMMAND(ID_TRAY_EXIT, OnTrayExit)
	ON_BN_CLICKED(IDC_BTN_PAIR, OnBtnPair)
	ON_BN_CLICKED(IDC_BTN_UNPAIR, OnBtnUnpair)
	ON_BN_CLICKED(IDC_BTN_CONNECT, OnBtnConnect)
	ON_BN_CLICKED(IDC_BTN_RECALL, OnBtnRecall)
	ON_BN_CLICKED(IDC_BTN_HIDE, OnBtnHide)
	ON_BN_CLICKED(IDC_BTN_ADDR, OnBtnAddr)
	ON_BN_CLICKED(IDC_BTN_FIREWALL, OnBtnFirewall)
	ON_BN_CLICKED(IDC_CHK_HOOK, OnChkHook)
	ON_BN_CLICKED(IDC_CHK_PET, OnChkPet)
	ON_BN_CLICKED(IDC_CHK_BGM, OnChkBgm)
	ON_BN_CLICKED(IDC_CHK_PEEK, OnChkPeek)
	ON_MESSAGE(WM_NET_CONNECT_FAILED, OnNetConnectFailed)
	ON_MESSAGE(WM_PET_OPEN, OnPetOpen)
	ON_MESSAGE(WM_PET_INFO, OnPetInfo)
	ON_MESSAGE(WM_PET_OFF, OnPetOff)
	ON_EN_KILLFOCUS(IDC_EDIT_NAME, OnNameChanged)
	ON_MESSAGE(WM_NET_PEER, OnNetPeer)
	ON_MESSAGE(WM_NET_MSG, OnNetMsg)
	ON_MESSAGE(WM_NET_LOST, OnNetLost)
	ON_MESSAGE(WM_GESTURE_POINT, OnGesturePoint)
	ON_MESSAGE(WM_GESTURE_DONE, OnGestureDone)
	ON_MESSAGE(WM_GESTURE_CANCEL, OnGestureCancel)
	ON_MESSAGE(WM_SEND_PICK, OnSendPick)
	ON_MESSAGE(WM_SEND_SEL, OnSendSel)
	ON_MESSAGE(WM_ACCEPT_RESULT, OnAcceptResult)
	ON_MESSAGE(WM_FX_DONE, OnFxDone)
	ON_MESSAGE(WM_REMOTE_INPUT, OnRemoteInput)
	ON_MESSAGE(WM_REMOTE_CLOSE, OnRemoteClose)
	ON_MESSAGE(WM_REMOTE_RUNE, OnRemoteRune)
	ON_MESSAGE(WM_REMOTE_CTRL, OnRemoteCtrl)
	ON_MESSAGE(WM_GHOST_CLICK, OnGhostClick)
	ON_MESSAGE(WM_FRAME_READY, OnFrameReady)
	ON_BN_CLICKED(IDC_BTN_FILE, OnBtnFile)
END_MESSAGE_MAP()

CMainDlg::CMainDlg()
	: CStrangeDlg(IDD_MAIN, NULL), mFirstRun(FALSE), mPeerList(NULL), mSessionList(NULL), mTrayAdded(FALSE),
	  mLastPing(0), mNextSessionId(1), mPortalOpen(FALSE), mSendDlg(NULL), mPendingPort(0)
{
	memset(&mTray, 0, sizeof(mTray));
}

CMainDlg::~CMainDlg() {}

// ---------------------------------------------------------------- 시작/끝

BOOL CMainDlg::OnInitDialog()
{
	CStrangeDlg::OnInitDialog();
	ShowMandala(TRUE);
	ShowMascot(FALSE);
	srand((unsigned)time(NULL) ^ ::GetCurrentProcessId());

	mPeerListCtrl.SubclassDlgItem(IDC_LIST_PEERS, this);
	mSessionListCtrl.SubclassDlgItem(IDC_LIST_SESSIONS, this);
	mPeerListCtrl.Style();
	mSessionListCtrl.Style();
	mPeerList = &mPeerListCtrl;
	mSessionList = &mSessionListCtrl;
	mPeerList->InsertColumn(0, L"이름", LVCFMT_LEFT, 175);
	mPeerList->InsertColumn(1, L"짝", LVCFMT_CENTER, 63);
	mPeerList->InsertColumn(2, L"상태", LVCFMT_LEFT, 190);
	mSessionList->InsertColumn(0, L"보냄/받음", LVCFMT_LEFT, 80);
	mSessionList->InsertColumn(1, L"누구와", LVCFMT_LEFT, 110);
	mSessionList->InsertColumn(2, L"창 이름", LVCFMT_LEFT, 225);

	static_cast<CEdit*>(GetDlgItem(IDC_EDIT_NAME))->LimitText(64);
	LoadSettings();
	SetDlgItemText(IDC_EDIT_NAME, mMyName);
	CheckDlgButton(IDC_CHK_HOOK, theApp.mNoHook ? BST_UNCHECKED : BST_CHECKED);
	GetDlgItem(IDC_CHK_HOOK)->EnableWindow(!theApp.mNoHook);
	((CButton*)GetDlgItem(IDC_CHK_PEEK))->SetCheck(::GetPrivateProfileInt(L"me", L"peek", 0, IniPath()) ? BST_CHECKED : BST_UNCHECKED);

	if (::GetPrivateProfileInt(L"me", L"bgm", 0, IniPath()))
	{
		CheckDlgButton(IDC_CHK_BGM, BST_CHECKED);
		OnChkBgm();
	}

	if (!mNet.Start(m_hWnd, mMyName, mMyKey, theApp.mArgPort, UDP_PORT))
		AfxMessageBox(L"네트워크를 열지 못했어요. 방화벽을 확인해 주세요.");
	mFx.SetOwner(m_hWnd);
	mFx.CreateFx();
	// 마법사 펫 (기본은 켜짐)
	mPet.CreatePet(m_hWnd, &mFx);
	BOOL petOn = ::GetPrivateProfileInt(L"me", L"pet", 1, IniPath()) != 0;
	((CButton*)GetDlgItem(IDC_CHK_PET))->SetCheck(petOn ? BST_CHECKED : BST_UNCHECKED);
	mPet.SetOn(petOn);
	if (!theApp.mNoHook && !CGesture::Install(m_hWnd))
		SetStatus(L"마우스 훅을 걸지 못했어요");
	CGesture::SetAcceptInjected(theApp.mTestInput);
	AddTray();
	SetTimer(TIMER_TICK, 250, NULL);
	SetTimer(TIMER_SLOW, 1000, NULL);
	CString addrs;
	{
		std::vector<CString> ips = CNet::LocalIps();
		CString main = CNet::LocalIp();
		addrs.Format(L"%s:%d", (LPCWSTR)main, mNet.TcpPort());
		for (size_t i = 0; i < ips.size(); i++)
			if (ips[i] != main) addrs.AppendFormat(L" 또는 %s:%d", (LPCWSTR)ips[i], mNet.TcpPort());
	}
	SetDlgItemText(IDC_EDIT_LOCAL_ADDRESS, addrs);
	SetStatus(mNet.TcpPort() > 0 ? L"공유할 창 둘레에 오른쪽 버튼으로 원을 그리세요." : L"네트워크를 시작하지 못했어요.");
	return TRUE;
}

// 데스크톱 PC(유선)나 다른 공유기의 컴퓨터: 브로드캐스트가 안 닿으면 주소로 직접 건다
void CMainDlg::OnBtnAddr()
{
	CString my; my.Format(L"%s:%d", (LPCWSTR)CNet::LocalIp(), mNet.TcpPort());
	CAddrDlg dlg(my, this);
	if (dlg.DoModal() != IDOK) return;
	if (!mNet.ConnectAsync(dlg.mIp, dlg.mPort, {}, true))
	{
		SetStatus(L"주소를 확인하거나 진행 중인 연결이 끝난 뒤 다시 시도하세요.");
		return;
	}
	mPendingIp = dlg.mIp;
	mPendingPort = dlg.mPort;
	SetStatus(L"상대의 응답을 기다리는 중…");
}

// 관리자 권한은 규칙을 등록하는 별도 실행에만 사용한다.
void CMainDlg::OnBtnFirewall()
{
	if (mFirewallProcess) return;
	CString executable = SlingExecutablePath();
	if (executable.IsEmpty())
	{
		AfxMessageBox(L"Sling 실행 파일 경로를 확인할 수 없어요.");
		return;
	}

	CWnd* button = GetDlgItem(IDC_BTN_FIREWALL);
	button->EnableWindow(FALSE);
	if (!SetTimer(TIMER_FIREWALL, 250, nullptr))
	{
		button->EnableWindow(TRUE);
		AfxMessageBox(L"방화벽 등록 결과를 확인할 타이머를 시작하지 못했어요.");
		return;
	}

	SetStatus(L"Windows 관리자 승인을 기다리는 중…");
	SHELLEXECUTEINFOW info{};
	info.cbSize = sizeof(info);
	info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
	info.hwnd = m_hWnd;
	info.lpVerb = L"runas";
	info.lpFile = executable;
	info.lpParameters = SlingFirewallArgument;
	info.nShow = SW_HIDE;

	if (::ShellExecuteExW(&info) && info.hProcess)
	{
		mFirewallProcess = info.hProcess;
		SetStatus(L"Windows 방화벽 규칙을 등록하는 중…");
		return;
	}

	DWORD error = ::GetLastError();
	KillTimer(TIMER_FIREWALL);
	button->EnableWindow(TRUE);
	if (error == ERROR_CANCELLED)
		SetStatus(L"관리자 승인이 취소됐어요.");
	else
		ShowFirewallError(HRESULT_FROM_WIN32(error ? error : ERROR_GEN_FAILURE));
}

void CMainDlg::CheckFirewallResult()
{
	if (!mFirewallProcess || ::WaitForSingleObject(mFirewallProcess, 0) == WAIT_TIMEOUT) return;

	DWORD exitCode = 0;
	if (!::GetExitCodeProcess(mFirewallProcess, &exitCode))
		exitCode = HRESULT_FROM_WIN32(::GetLastError());
	::CloseHandle(mFirewallProcess);
	mFirewallProcess = nullptr;
	KillTimer(TIMER_FIREWALL);
	GetDlgItem(IDC_BTN_FIREWALL)->EnableWindow(TRUE);

	if (exitCode == S_OK)
		SetStatus(L"개인 네트워크용 Sling 방화벽 규칙이 등록됐어요.");
	else if (exitCode == S_FALSE)
	{
		SetStatus(L"개인 네트워크용 Sling 방화벽 규칙이 등록됐어요.");
		AfxMessageBox(L"방화벽 규칙을 등록했어요. 현재 연결에 개인 네트워크 프로필이 없어 이 규칙은 적용되지 않아요.");
	}
	else
		ShowFirewallError(static_cast<HRESULT>(exitCode));
}

void CMainDlg::ShowFirewallError(HRESULT result)
{
	SetStatus(L"방화벽 규칙 등록을 완료하지 못했어요.");
	CString message;
	if (result == HRESULT_FROM_WIN32(ERROR_ACCESS_DISABLED_BY_POLICY))
		message = L"현재 네트워크의 관리 정책이 로컬 방화벽 허용 규칙을 막고 있어요. 학교나 기관 PC라면 전산 담당자에게 문의하세요.";
	else if (result == E_ACCESSDENIED || result == HRESULT_FROM_WIN32(ERROR_ELEVATION_REQUIRED))
		message = L"Windows 관리자 권한이 필요해요. 학교나 기관 PC라면 전산 담당자의 승인이 필요할 수 있어요.";
	else if (result == HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS))
		message = L"같은 이름의 Sling 방화벽 규칙이 다른 설정으로 등록돼 있어요. Windows 방화벽에서 기존 설정을 확인해 주세요.";
	else
		message.Format(L"Windows가 방화벽 설정을 완료하지 못했어요. 오류 코드: 0x%08lX", static_cast<unsigned long>(result));
	AfxMessageBox(message, MB_OK | MB_ICONWARNING);
}

void CMainDlg::SaveAddr(const std::string& key, const CString& ip, int port)
{
	CString v; v.Format(L"%s:%d", (LPCWSTR)ip, port);
	::WritePrivateProfileString(L"addr", CString(key.c_str()), v, IniPath());
}

void CMainDlg::OnDestroy()
{
	KillTimer(TIMER_TICK);
	KillTimer(TIMER_SLOW);
	KillTimer(TIMER_PEEK);
	KillTimer(TIMER_FILE);
	KillTimer(TIMER_FIREWALL);
	if (mFirewallProcess)
	{
		::CloseHandle(mFirewallProcess);
		mFirewallProcess = nullptr;
	}
	::PlaySoundW(NULL, NULL, 0);
	CGesture::Uninstall();
	for (size_t i = 0; i < mFileSends.size(); i++) { if (mFileSends[i]->fp) fclose(mFileSends[i]->fp); delete mFileSends[i]; }
	for (size_t i = 0; i < mFileRecvs.size(); i++) { if (mFileRecvs[i]->fp) fclose(mFileRecvs[i]->fp);
		for (const auto& path : mFileRecvs[i]->saved) ::DeleteFileW(path);
		delete mFileRecvs[i]; }
	mFileSends.clear(); mFileRecvs.clear();
	for (size_t i = 0; i < mSends.size(); i++) { mSends[i]->streamer.Stop(); if (mSends[i]->ghost) mSends[i]->ghost->DestroyWindow(); delete mSends[i]; }
	for (size_t i = 0; i < mRecvs.size(); i++) { if (mRecvs[i]->wnd) mRecvs[i]->wnd->DestroyWindow(); delete mRecvs[i]; }
	mSends.clear(); mRecvs.clear();
	mNet.Stop();
	MSG queued;
	while (::PeekMessage(&queued, m_hWnd, WM_NET_PEER, WM_NET_LOST, PM_REMOVE))
	{
		if (queued.message == WM_NET_PEER) delete reinterpret_cast<PeerInfo*>(queued.lParam);
		else delete reinterpret_cast<NetMsg*>(queued.lParam);
	}
	while (::PeekMessage(&queued, m_hWnd, WM_NET_CONNECT_FAILED, WM_NET_CONNECT_FAILED, PM_REMOVE))
		delete reinterpret_cast<NetMsg*>(queued.lParam);
	for (int i = 0; i < mPeerList->GetItemCount(); ++i)
		delete reinterpret_cast<std::string*>(mPeerList->GetItemData(i));
	RemoveTray();
	if (mFx.m_hWnd) mFx.DestroyWindow();
	if (mPet.m_hWnd) mPet.DestroyWindow();
	CStrangeDlg::OnDestroy();
}

void CMainDlg::OnCancel() { OnBtnHide(); }
void CMainDlg::OnOK() { OnNameChanged(); }
void CMainDlg::OnBtnHide()
{
	::WritePrivateProfileString(L"me", L"peek", ((CButton*)GetDlgItem(IDC_CHK_PEEK))->GetCheck() == BST_CHECKED ? L"1" : L"0", IniPath());
	ShowWindow(SW_HIDE);
}

// ---------------------------------------------------------------- 설정

CString CMainDlg::IniPath() { return theApp.IniPath(); }

void CMainDlg::LoadSettings()
{
	CString ini = IniPath();
	WCHAR buf[256] = L"";
	::GetPrivateProfileString(L"me", L"name", L"", buf, 256, ini);
	mMyName = CString(buf).Left(64);
	if (!theApp.mArgName.IsEmpty()) mMyName = theApp.mArgName.Left(64);
	if (mMyName.IsEmpty())
	{
		mFirstRun = TRUE;
		WCHAR comp[256] = L"";
		DWORD n = 256;
		::GetComputerName(comp, &n);
		mMyName = comp;
	}
	::GetPrivateProfileString(L"me", L"key", L"", buf, 256, ini);
	CStringA keyA(buf);
	if (!CNet::ValidKey((LPCSTR)keyA))
	{
		keyA.Format("%08x", (unsigned)(rand() * 65536 + rand()) ^ (unsigned)::GetTickCount());
		::WritePrivateProfileString(L"me", L"key", CString(keyA), ini);
	}
	mMyKey = (const char*)keyA;
	SaveName();
	WCHAR* section = new WCHAR[32768];
	DWORD got = ::GetPrivateProfileSection(L"peers", section, 32768, ini);
	for (WCHAR* p = section; got > 0 && *p; p += wcslen(p) + 1)
	{
		CString line(p);
		int eq = line.Find(L'=');
		if (eq <= 0) continue;
		PeerInfo info;
		info.key = (const char*)CStringA(line.Left(eq));
		info.name = line.Mid(eq + 1);
		info.paired = TRUE;
		// 주소로 직접 걸었던 상대면 주소도
		WCHAR addr[128] = L"";
		::GetPrivateProfileString(L"addr", line.Left(eq), L"", addr, 128, ini);
		CString a(addr);
		int colon = a.Find(L':');
		if (colon > 0) { info.ip = a.Left(colon); info.tcpPort = _wtoi(a.Mid(colon + 1)); info.manual = TRUE; }
		mPeers[info.key] = info;
	}
	delete[] section;
}

void CMainDlg::SaveName() { ::WritePrivateProfileString(L"me", L"name", mMyName, IniPath()); }
void CMainDlg::SavePeer(const std::string& key, const CString& name) { ::WritePrivateProfileString(L"peers", CString(key.c_str()), name, IniPath()); }
void CMainDlg::ForgetPeer(const std::string& key) { ::WritePrivateProfileString(L"peers", CString(key.c_str()), NULL, IniPath()); }

void CMainDlg::OnNameChanged()
{
	CString name;
	GetDlgItemText(IDC_EDIT_NAME, name);
	name.Trim();
	if (name.IsEmpty() || name == mMyName) return;
	mMyName = name;
	mNet.SetName(name);
	SaveName();
}

void CMainDlg::OnChkHook()
{
	CGesture::SetEnabled(((CButton*)GetDlgItem(IDC_CHK_HOOK))->GetCheck() == BST_CHECKED);
}

void CMainDlg::OnChkBgm()
{
	bool enabled = IsDlgButtonChecked(IDC_CHK_BGM) == BST_CHECKED;
	if (enabled && !::PlaySoundW(MAKEINTRESOURCEW(IDR_PORTAL_BGM), AfxGetResourceHandle(),
	                             SND_RESOURCE | SND_ASYNC | SND_LOOP | SND_NODEFAULT))
	{
		enabled = false;
		CheckDlgButton(IDC_CHK_BGM, BST_UNCHECKED);
		SetStatus(L"배경 음악을 재생할 수 없어요.");
	}
	if (!enabled) ::PlaySoundW(NULL, NULL, 0);
	::WritePrivateProfileString(L"me", L"bgm", enabled ? L"1" : L"0", IniPath());
}

void CMainDlg::OnChkPeek()
{
	bool enabled = IsDlgButtonChecked(IDC_CHK_PEEK) == BST_CHECKED;
	::WritePrivateProfileString(L"me", L"peek", enabled ? L"1" : L"0", IniPath());
	if (!enabled)
	{
		mPeekers.clear();
		KillTimer(TIMER_PEEK);
	}
}

// ---------------------------------------------------------------- 마법사 펫

void CMainDlg::OnChkPet()
{
	BOOL on = ((CButton*)GetDlgItem(IDC_CHK_PET))->GetCheck() == BST_CHECKED;
	::WritePrivateProfileString(L"me", L"pet", on ? L"1" : L"0", IniPath());
	mPet.SetOn(on);
}

LRESULT CMainDlg::OnPetOpen(WPARAM, LPARAM)
{
	OnTrayOpen();
	return 0;
}

// 펫이 "친구 몇 명이랑 이어져 있어?" 하고 묻는다
LRESULT CMainDlg::OnPetInfo(WPARAM, LPARAM)
{
	int n = 0;
	for (std::map<std::string, PeerInfo>::iterator it = mPeers.begin(); it != mPeers.end(); ++it)
		if (it->second.paired && it->second.connected) n++;
	return n;
}

LRESULT CMainDlg::OnPetOff(WPARAM, LPARAM)
{
	((CButton*)GetDlgItem(IDC_CHK_PET))->SetCheck(BST_UNCHECKED);
	OnChkPet();
	return 0;
}


// ---------------------------------------------------------------- 트레이

void CMainDlg::AddTray()
{
	mTray.cbSize = sizeof(mTray);
	mTray.hWnd = m_hWnd;
	mTray.uID = 1;
	mTray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
	mTray.uCallbackMessage = WM_TRAY;
	mTray.hIcon = AfxGetApp()->LoadIcon(IDI_SLING);
	SetIcon(mTray.hIcon, TRUE);
	SetIcon(mTray.hIcon, FALSE);
	wcscpy_s(mTray.szTip, L"슬링 링");
	mTrayAdded = ::Shell_NotifyIcon(NIM_ADD, &mTray);
}

void CMainDlg::RemoveTray()
{
	if (mTrayAdded) ::Shell_NotifyIcon(NIM_DELETE, &mTray);
	mTrayAdded = FALSE;
}

void CMainDlg::Balloon(const CString& title, const CString& text)
{
	mPet.Say(text);
	if (!mTrayAdded) return;
	NOTIFYICONDATA n = mTray;
	n.uFlags = NIF_INFO;
	n.dwInfoFlags = NIIF_INFO;
	wcsncpy_s(n.szInfoTitle, title, _TRUNCATE);
	wcsncpy_s(n.szInfo, text, _TRUNCATE);
	::Shell_NotifyIcon(NIM_MODIFY, &n);
}

LRESULT CMainDlg::OnTray(WPARAM, LPARAM lParam)
{
	if (lParam == WM_LBUTTONDBLCLK) OnTrayOpen();
	else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU)
	{
		CMenu menu;
		menu.LoadMenu(IDR_TRAY_MENU);
		CPoint pt; ::GetCursorPos(&pt);
		SetForegroundWindow();
		menu.GetSubMenu(0)->TrackPopupMenu(TPM_RIGHTBUTTON, pt.x, pt.y, this);
	}
	return 0;
}

void CMainDlg::OnTrayOpen()
{
	ShowWindow(IsIconic() ? SW_RESTORE : SW_SHOW);
	SetForegroundWindow();
}
void CMainDlg::OnTrayExit() { DestroyWindow(); }

void CMainDlg::SetStatus(const CString& s) { SetLabel(IDC_LBL_STATUS, s); }

// ---------------------------------------------------------------- 생텀 목록

PeerInfo* CMainDlg::FindPeer(const std::string& key)
{
	std::map<std::string, PeerInfo>::iterator it = mPeers.find(key);
	return it == mPeers.end() ? NULL : &it->second;
}

CString CMainDlg::PeerName(const std::string& key)
{
	PeerInfo* p = FindPeer(key);
	return p ? p->name : CString(L"?");
}

std::string CMainDlg::SelectedPeerKey()
{
	int sel = mPeerList->GetNextItem(-1, LVNI_SELECTED);
	if (sel < 0) return std::string();
	std::string* k = (std::string*)mPeerList->GetItemData(sel);
	return k ? *k : std::string();
}

void CMainDlg::RefreshPeerList()
{
	std::string selected = SelectedPeerKey();
	for (int i = 0; i < mPeerList->GetItemCount(); i++) delete (std::string*)mPeerList->GetItemData(i);
	mPeerList->DeleteAllItems();
	DWORD now = ::GetTickCount();
	int row = 0;
	for (std::map<std::string, PeerInfo>::iterator it = mPeers.begin(); it != mPeers.end(); ++it)
	{
		PeerInfo& p = it->second;
		BOOL seen = p.lastSeen && (now - p.lastSeen < 8000);
		mPeerList->InsertItem(row, p.name);
		mPeerList->SetItemText(row, 1, p.paired ? L"맺음" : L"아직");
		CString st = p.connected ? L"연결됨" : (seen ? L"찾았음 (연결 중)" : (p.manual ? L"주소로 연결 시도 중" : L"안 보임"));
		mPeerList->SetItemText(row, 2, st);
		mPeerList->SetItemData(row, (DWORD_PTR)new std::string(p.key));
		if (p.key == selected) mPeerList->SetItemState(row, LVIS_SELECTED, LVIS_SELECTED);
		row++;
	}
}

CString CMainDlg::SessionPeerNames(SendSession* s)
{
	CString names;
	for (size_t i = 0; i < s->accepted.size(); i++)
	{
		if (!names.IsEmpty()) names += L", ";
		names += PeerName(s->accepted[i]);
		if (s->accepted[i] == s->ownerKey && s->accepted.size() > 1) names += L"*";
	}
	if (names.IsEmpty() && !s->invited.empty()) names = PeerName(s->invited[0]) + L" (대기)";
	return names;
}

void CMainDlg::RefreshSessionList()
{
	mSessionList->DeleteAllItems();
	int row = 0;
	for (size_t i = 0; i < mSends.size(); i++)
	{
		SendSession* s = mSends[i];
		mSessionList->InsertItem(row, s->viewOnly ? L"보냄 (보기만)" : L"보냄");
		mSessionList->SetItemText(row, 1, SessionPeerNames(s));
		mSessionList->SetItemText(row, 2, WindowTitle(s->target));
		mSessionList->SetItemData(row, (DWORD_PTR)s->id);
		row++;
	}
	for (size_t i = 0; i < mRecvs.size(); i++)
	{
		RecvSession* r = mRecvs[i];
		mSessionList->InsertItem(row, r->viewOnly ? L"받음 (보기만)" : L"받음");
		mSessionList->SetItemText(row, 1, PeerName(r->peerKey));
		mSessionList->SetItemText(row, 2, r->title);
		mSessionList->SetItemData(row, (DWORD_PTR)(-r->id));
		row++;
	}
	row = AddFileRows(row);
}

// 코드 없이: 요청을 보내면 상대 화면에 수락/거절 창이 뜬다 (블루투스 짝 맺기처럼)
void CMainDlg::OnBtnPair()
{
	PeerInfo* p = FindPeer(SelectedPeerKey());
	if (!p) { SetStatus(L"목록에서 친구 컴퓨터를 먼저 고르세요."); return; }
	if (p->paired) { SetStatus(p->name + L" 컴퓨터와는 이미 짝이에요"); return; }
	mPairRequests[p->key] = ::GetTickCount64() + 35000;
	if (mNet.IsConnected(p->key)) RequestPair(*p);
	else if (mNet.ConnectAsync(p->ip, p->tcpPort, p->key, true))
		SetStatus(L"짝 맺기 전에 상대와 연결하는 중…");
	else
	{
		mPairRequests.erase(p->key);
		SetStatus(L"상대의 주소를 확인한 뒤 다시 시도하세요.");
	}
}

void CMainDlg::RequestPair(PeerInfo& peer)
{
	mNet.Send(peer.key, MSG_PAIR_REQ, {});
	SetStatus(peer.name + L" 컴퓨터에 짝 맺기를 요청했어요.");
}

void CMainDlg::OnBtnUnpair()
{
	std::string key = SelectedPeerKey();
	PeerInfo* p = FindPeer(key);
	if (!p) return;
	p->paired = FALSE;
	ForgetPeer(key);
	ClearPeerSessions(key);
	mNet.Disconnect(key);
	RefreshPeerList();
}

void CMainDlg::OnBtnConnect()
{
	PeerInfo* p = FindPeer(SelectedPeerKey());
	if (!p || p->ip.IsEmpty()) return;
	mNet.Disconnect(p->key);
	ClearPeerSessions(p->key);
	if (mNet.ConnectAsync(p->ip, p->tcpPort, p->key, true)) SetStatus(L"상대의 응답을 기다리는 중…");
	else SetStatus(L"진행 중인 연결이 끝난 뒤 다시 시도하세요.");
}

void CMainDlg::OnBtnRecall()
{
	int sel = mSessionList->GetNextItem(-1, LVNI_SELECTED);
	if (sel < 0) return;
	int id = (int)(LONG_PTR)mSessionList->GetItemData(sel);
	if (id == 0) return;    // 파일 줄
	if (id > 0) EndSend(id, TRUE, TRUE);
	else EndRecv(-id, TRUE, TRUE);
}

// ---------------------------------------------------------------- 네트워크

LRESULT CMainDlg::OnNetPeer(WPARAM, LPARAM lParam)
{
	PeerInfo* info = (PeerInfo*)lParam;
	PeerInfo* p = FindPeer(info->key);
	if (!p)
	{
		mPeers[info->key] = *info;
		p = FindPeer(info->key);
	}
	else
	{
		p->name = info->name;
		p->ip = info->ip;
		p->tcpPort = info->tcpPort;
		p->lastSeen = info->lastSeen;
	}
	delete info;
	if (p->paired && !p->connected) TryConnect(*p);
	return 0;
}

LRESULT CMainDlg::OnNetLost(WPARAM, LPARAM lParam)
{
	std::unique_ptr<NetMsg> msg(reinterpret_cast<NetMsg*>(lParam));
	if (!mNet.IsConnected(msg->key)) ClearPeerSessions(msg->key);
	RefreshPeerList();
	return 0;
}

LRESULT CMainDlg::OnNetConnectFailed(WPARAM, LPARAM lParam)
{
	std::unique_ptr<NetMsg> msg(reinterpret_cast<NetMsg*>(lParam));
	if (!msg) return 0;
	if (!msg->key.empty()) mPairRequests.erase(msg->key);
	else if (msg->ip == mPendingIp && msg->port == mPendingPort) mPendingIp.Empty();
	SetStatus(L"응답이 없어요. 상대에서 Sling을 열고 주소와 방화벽 설정을 확인하세요.");
	return 0;
}

void CMainDlg::ClearPeerSessions(const std::string& key)
{
	if (auto* peer = FindPeer(key)) peer->connected = FALSE;
	mPairRequests.erase(key);
	for (auto it = mPairAsks.begin(); it != mPairAsks.end(); )
	{
		if (it->second == key) it = mPairAsks.erase(it);
		else ++it;
	}
	for (size_t i = 0; i < mSends.size(); )
	{
		size_t before = mSends.size();
		DropSendPeer(mSends[i], key);
		if (mSends.size() == before) ++i;
	}
	for (size_t i = 0; i < mRecvs.size(); )
		if (mRecvs[i]->peerKey == key) EndRecv(mRecvs[i]->id, FALSE, TRUE); else ++i;
	DropFilePeer(key);
	mPeekers.erase(std::remove(mPeekers.begin(), mPeekers.end(), key), mPeekers.end());
	if (mPeekers.empty()) KillTimer(TIMER_PEEK);
}

LRESULT CMainDlg::OnNetMsg(WPARAM, LPARAM lParam)
{
	NetMsg* m = (NetMsg*)lParam;
	HandleMsg(m);
	delete m;
	return 0;
}

void CMainDlg::HandleMsg(NetMsg* m)
{
	if (m->type != MSG_FRAME && m->type != MSG_INPUT && m->type != MSG_PING && m->type != MSG_PONG && m->type != MSG_PEEK && m->type != MSG_FILE_DATA)
		SlingLog("net msg type=%d from=%s len=%d", m->type, m->key.c_str(), (int)m->data.size());
	PeerInfo* p = FindPeer(m->key);
	if (!p)
	{
		PeerInfo info; info.key = m->key;
		mPeers[m->key] = info;
		p = FindPeer(m->key);
	}
	if (m->type >= MSG_OFFER && m->type != MSG_PING && m->type != MSG_PONG &&
	    m->type != MSG_PAIR_REQ && m->type != MSG_PAIR_OK && m->type != MSG_PAIR_NO && !p->paired)
		return;
	CPacket pk(m->data);
	switch (m->type)
	{
	case MSG_HELLO:
		p->name = pk.GetStr();
		p->connected = TRUE;
		p->waitSince = 0;
		{
			pk.GetBytes();                                   // 키 (연결 쪽에서 이미 읽었다)
			int theirPort = pk.AtEnd() ? 0 : pk.GetInt();    // 상대가 듣는 TCP 포트
			bool manual = !mPendingIp.IsEmpty() && m->ip == mPendingIp && m->port == mPendingPort;
			if (manual || (!m->ip.IsEmpty() && theirPort > 0))
			{
				p->ip = m->ip;
				p->tcpPort = manual ? mPendingPort : theirPort;
				p->manual = TRUE;
				if (p->paired) SaveAddr(p->key, p->ip, p->tcpPort);
			}
			if (manual)
			{
				mPendingIp.Empty();
				SetStatus(p->name + L" 컴퓨터와 연결했어요. 목록에서 짝 맺기를 선택하세요.");
			}
		}
		{
			auto request = mPairRequests.find(m->key);
			if (request != mPairRequests.end() && request->second >= ::GetTickCount64()) RequestPair(*p);
		}
		{
			CPacket ping; ping.PutInt64(CNet::NowMs());
			mNet.Send(m->key, MSG_PING, ping.Data());
		}
		RefreshPeerList();
		break;
	case MSG_PING:
		{
			LONGLONG t0 = pk.GetInt64();
			CPacket pong; pong.PutInt64(t0); pong.PutInt64(CNet::NowMs());
			mNet.Send(m->key, MSG_PONG, pong.Data());
		}
		break;
	case MSG_PONG:
		{
			LONGLONG t0 = pk.GetInt64(), t1 = pk.GetInt64(), t2 = CNet::NowMs();
			if (!pk.Valid() || !pk.AtEnd() || t0 < 0 || t0 > t2 || t2 - t0 > 20000 || t1 < 0) break;
			p->rttMs = (int)(t2 - t0);
			double off = (double)t1 - ((double)t0 + (double)t2) / 2.0;
			if (p->clockOffset == 0) p->clockOffset = off; else p->clockOffset = p->clockOffset * 0.7 + off * 0.3;
		}
		break;
	case MSG_PAIR_REQ:
		if (std::any_of(mPairAsks.begin(), mPairAsks.end(), [&](const auto& ask) { return ask.second == p->key; })) break;
		if (p->paired)
		{
			mNet.Send(m->key, MSG_PAIR_OK, std::string());
		}
		else
		{
			static int sAskId = 0;
			int askId = --sAskId;      // 음수 = 짝 맺기 물음
			mPairAsks[askId] = p->key;
			CString text;
			text.Format(L"%s 컴퓨터가 짝을 맺자고 해요.\n수락하면 서로 창을 주고받을 수 있어요.", (LPCWSTR)p->name);
			CAcceptDlg* dlg = new CAcceptDlg(m_hWnd, askId, text, 30);
			dlg->CreateAccept();
		}
		break;
	case MSG_PAIR_OK:
		{
			auto request = mPairRequests.find(m->key);
			if (request == mPairRequests.end()) break;
			auto expires = request->second;
			mPairRequests.erase(request);
			if (expires < ::GetTickCount64()) break;
		}
		p->paired = TRUE;
		SavePeer(p->key, p->name);
		if (p->manual) SaveAddr(p->key, p->ip, p->tcpPort);
		Balloon(L"슬링 링", p->name + L" 컴퓨터와 짝을 맺었어요");
		RefreshPeerList();
		break;
	case MSG_PAIR_NO:
		if (!mPairRequests.erase(m->key)) break;
		Balloon(L"슬링 링", p->name + L" 컴퓨터가 짝 맺기를 거절했어요");
		break;
	case MSG_OFFER:
		OnOfferMsg(m->key, pk);
		break;
	case MSG_ACCEPT:
		{
			int id = pk.GetInt();
			SendSession* s = FindSend(id);
			if (!s || s->HasAccepted(m->key) ||
			    std::find(s->invited.begin(), s->invited.end(), m->key) == s->invited.end()) break;
			s->accepted.push_back(m->key);
			if (s->state == SS_OFFERED) s->streamer.Start(s->target, s->id, m_hWnd);
			s->streamer.ForceKey();          // 새로 온 생텀을 위해 다음 프레임은 키프레임
			LONGLONG start = CNet::NowMs() + 500;
			CPacket fx;
			fx.PutInt(id);
			fx.PutInt64(start + (LONGLONG)p->clockOffset);
			fx.PutInt(s->radius);
			mNet.Send(m->key, MSG_FX, fx.Data());
			if (s->state == SS_OFFERED)
			{
				s->state = SS_FOLDING;
				mFx.StartFold(id, s->snapshot, s->winRect, s->center, s->radius, start);
				if (mSendDlg) { mSendDlg->DestroyWindow(); mSendDlg = NULL; }
				CString say;
				say.Format(L"'%s' 창을 %s 컴퓨터로 보냈어요! 돌려받으려면 슬링 창에서 '창 되돌리기'를 누르세요",
				           (LPCWSTR)WindowTitle(s->target), (LPCWSTR)PeerName(m->key));
				mPet.Say(say);
				ClosePortal();
			}
			if (s->ownerKey.empty()) SetOwner(s, m->key);
			else
			{
				// 이미 조작자가 있으면 새 생텀에게 누가 쥐고 있는지 알린다
				CPacket c; c.PutInt(id); c.PutBytes(s->ownerKey); c.PutStr(PeerName(s->ownerKey));
				mNet.Send(m->key, MSG_CONTROL, c.Data());
			}
			SetStatus(SessionPeerNames(s) + L" 컴퓨터로 창을 보내는 중");
			RefreshSessionList();
		}
		break;
	case MSG_REJECT:
		{
			int id = pk.GetInt();
			SendSession* s = FindSend(id);
			if (!s) break;
			Balloon(L"슬링 링", PeerName(m->key) + L" 컴퓨터가 거절했어요");
			DropSendPeer(s, m->key);
		}
		break;
	case MSG_FX:
		OnFxMsg(m->key, pk);
		break;
	case MSG_FRAME:
		OnFrameMsg(m->key, m->data);
		break;
	case MSG_INPUT:
		OnInputMsg(m->key, m->data);
		break;
	case MSG_RUNE:
		OnRuneMsg(m->key, pk);
		break;
	case MSG_CONTROL_REQ:
		{
			int id = pk.GetInt();
			SendSession* s = FindSend(id);
			if (!s || !s->HasAccepted(m->key) || s->ownerKey == m->key) break;
			LONGLONG now = CNet::NowMs();
			if (now - s->lastInputMs > OWNER_IDLE_MS || !s->HasAccepted(s->ownerKey)) SetOwner(s, m->key);
		}
		break;
	case MSG_CONTROL:
		{
			int id = pk.GetInt();
			std::string owner = pk.GetBytes();
			CString name = pk.GetStr();
			RecvSession* r = FindRecv(id);
			if (r && r->peerKey == m->key && r->wnd) r->wnd->SetOwner(name, owner == mMyKey);
		}
		break;
	case MSG_PEEK_REQ:
		OnPeekReqMsg(m->key, pk);
		break;
	case MSG_PEEK:
		OnPeekMsg(m->key, pk);
		break;
	case MSG_FILE_OFFER:  OnFileOfferMsg(m->key, pk); break;
	case MSG_FILE_ACCEPT: OnFileAcceptMsg(m->key, pk, TRUE); break;
	case MSG_FILE_REJECT:
		{
			CPacket pk2(m->data);
			int fid = pk2.GetInt();
			if (FindFileSend(fid)) { CPacket pk3(m->data); OnFileAcceptMsg(m->key, pk3, FALSE); }
			else if (auto* f = FindFileRecv(fid); f && f->peerKey == m->key) { SetStatus(PeerName(m->key) + L" 컴퓨터가 파일 보내기를 그만뒀어요"); EndFileRecv(fid, FALSE); }
		}
		break;
	case MSG_FILE_DATA:   OnFileDataMsg(m->key, pk); break;
	case MSG_FILE_END:    OnFileEndMsg(m->key, pk); break;
	case MSG_RECALL:
		{
			int id = pk.GetInt();
			SendSession* s = FindSend(id);
			if (s) DropSendPeer(s, m->key);
			else if (RecvSession* r = FindRecv(id); r && r->peerKey == m->key)
			{
				CString say; say.Format(L"%s 컴퓨터가 '%s' 창을 다시 가져갔어요", (LPCWSTR)PeerName(m->key), (LPCWSTR)r->title);
				EndRecv(id, FALSE, TRUE);
				mPet.Say(say);
			}
		}
		break;
	}
}

void CMainDlg::ConnectPaired()
{
	DWORD now = ::GetTickCount();
	for (std::map<std::string, PeerInfo>::iterator it = mPeers.begin(); it != mPeers.end(); ++it)
	{
		PeerInfo& p = it->second;
		if (p.connected) continue;
		if (!p.paired || p.ip.IsEmpty()) continue;
		BOOL seen = p.lastSeen && now - p.lastSeen <= 8000;
		if (seen) { TryConnect(p); continue; }
		// 브로드캐스트에 안 보이는 상대(데스크톱, 다른 공유기)는 적어 둔 주소로 10초마다 다시 건다
		if (p.manual && (!p.lastConnectTry || now - p.lastConnectTry >= 10000))
		{
			p.lastConnectTry = now;
			mNet.ConnectAsync(p.ip, p.tcpPort, p.key);
		}
	}
}

// 누가 거는가: 키가 큰 쪽이 먼저 건다. 6초가 지나도 안 붙으면(그쪽 방화벽이 들어오는 연결을 막는 경우) 작은 쪽도 건다.
// 두 연결이 겹치면 HELLO 때 하나를 닫는다. 걸기는 작업 스레드라 UI 가 멈추지 않는다
void CMainDlg::TryConnect(PeerInfo& p)
{
	if (p.connected || p.ip.IsEmpty() || p.tcpPort <= 0) return;
	DWORD now = ::GetTickCount();
	if (!p.waitSince) p.waitSince = now;
	if (p.lastConnectTry && now - p.lastConnectTry < 2000) return;
	if (mMyKey > p.key || now - p.waitSince > 6000)
	{
		p.lastConnectTry = now;
		mNet.ConnectAsync(p.ip, p.tcpPort, p.key);
	}
}

void CMainDlg::PingAll()
{
	CPacket ping; ping.PutInt64(CNet::NowMs());
	for (std::map<std::string, PeerInfo>::iterator it = mPeers.begin(); it != mPeers.end(); ++it)
		if (it->second.connected) mNet.Send(it->first, MSG_PING, ping.Data());
}

// ---------------------------------------------------------------- 제스처 -> 포탈 -> 보내기

LRESULT CMainDlg::OnGesturePoint(WPARAM wParam, LPARAM lParam)
{
	if (mPortalOpen) return 0;
	mFx.AddTrailPoint(CPoint((int)wParam, (int)lParam));
	return 0;
}

LRESULT CMainDlg::OnGestureCancel(WPARAM, LPARAM)
{
	if (!mPortalOpen) mFx.CancelTrail();
	return 0;
}

LRESULT CMainDlg::OnGestureDone(WPARAM, LPARAM lParam)
{
	GestureResult* g = (GestureResult*)lParam;
	SlingLog("gesture done: target=%p portalOpen=%d laps=%d", g->target, mPortalOpen, g->laps);
	if (mPortalOpen) { delete g; return 0; }
	if (g->laps >= 3)   // 세 바퀴 = 파일 포탈 (창이 없어도 된다)
	{
		GestureResult fg = *g;
		delete g;
		OpenFilePortal(fg);
		return 0;
	}
	BOOL busy = FALSE;
	for (size_t i = 0; i < mSends.size(); i++) if (mSends[i]->target == g->target) busy = TRUE;
	if (!g->target || busy)
	{
		mFx.CancelTrail();
		SetStatus(busy ? L"그 창은 이미 넘어가 있어요" : L"원 안에 창이 없어요");
		delete g;
		return 0;
	}
	// 클로크: 비밀번호·로그인 창은 붉게 흩어진다
	if (CGesture::IsCloaked(g->target))
	{
		SlingLog("refused: password/login window");
		mFx.Refuse(g->center, g->radius);
		Balloon(L"슬링 링", L"비밀번호나 로그인 창은 보낼 수 없어요");
		SetStatus(L"비밀번호·로그인 창은 보내지 않아요");
		delete g;
		return 0;
	}
	std::vector<CString> names;
	mPortalPeers.clear();
	for (std::map<std::string, PeerInfo>::iterator it = mPeers.begin(); it != mPeers.end(); ++it)
		if (it->second.paired && it->second.connected) { names.push_back(it->second.name); mPortalPeers.push_back(it->first); }
	if (names.empty())
	{
		mFx.CancelTrail();
		Balloon(L"슬링 링", L"짝 맺은 친구 컴퓨터가 없어요. 먼저 짝을 맺어 주세요.");
		ShowWindow(SW_SHOW);
		delete g;
		return 0;
	}
	mGesture = *g;
	delete g;
	mPortalOpen = TRUE;
	mFx.OpenPortal(mGesture.center, mGesture.radius, mGesture.laps >= 2);
	{
		CString say;
		if (mGesture.laps >= 2) say.Format(L"'%s' 창을 보여 줄 친구를 골라 주세요. 두 바퀴라서 친구는 보기만 해요", (LPCWSTR)WindowTitle(mGesture.target));
		else say.Format(L"'%s' 창을 보낼 친구를 골라 주세요. 보내면 친구가 이 창을 직접 만질 수 있어요", (LPCWSTR)WindowTitle(mGesture.target));
		mPet.Say(say);
	}
	// 들여다보기: 생텀들에게 바탕화면을 살짝 보여 달라고 한다 (허용한 쪽만 보내 준다)
	CPacket req; req.PutInt(1);
	for (size_t i = 0; i < mPortalPeers.size(); i++) mNet.Send(mPortalPeers[i], MSG_PEEK_REQ, req.Data());
	mPeekKey = mPortalPeers[0];
	// 보내기 창은 마법사가 선 반대쪽에 (마법사가 오른쪽이면 왼쪽, 왼쪽이면 오른쪽)
	CPoint at(mGesture.center.x + mGesture.radius + 16, mGesture.center.y - 60);
	if (mFx.StrangeOnRight())
	{
		CRect sr = mFx.StrangeRect();
		at.x = mGesture.center.x - mGesture.radius - 16 - 230;
		if (at.x < 0) at = CPoint(sr.right + 8, sr.top);
	}
	mSendDlg = new CSendDlg(m_hWnd, names, WindowTitle(mGesture.target), at, mGesture.laps >= 2);
	BOOL made = mSendDlg->CreateSend();
	SlingLog("send dlg created=%d peers=%d", made, (int)names.size());
	if (!made) { mSendDlg = NULL; ClosePortal(); }
	return 0;
}

void CMainDlg::ClosePortal()
{
	if (mPortalOpen)
	{
		CPacket req; req.PutInt(0);
		for (size_t i = 0; i < mPortalPeers.size(); i++) mNet.Send(mPortalPeers[i], MSG_PEEK_REQ, req.Data());
	}
	mPortalOpen = FALSE;
	mPeekKey.clear();
	mFx.ClearPeek();
	if (mFx.Phase() == FX_PORTAL) mFx.ClosePortal();
}

LRESULT CMainDlg::OnSendSel(WPARAM wParam, LPARAM)
{
	int idx = (int)wParam;
	if (idx >= 0 && idx < (int)mPortalPeers.size() && mPortalPeers[idx] != mPeekKey)
	{
		mPeekKey = mPortalPeers[idx];
		mFx.ClearPeek();
	}
	return 0;
}

LRESULT CMainDlg::OnSendPick(WPARAM wParam, LPARAM)
{
	mSendDlg = NULL;
	UINT mask = (UINT)wParam;
	std::vector<std::string> peers;
	for (size_t i = 0; i < mPortalPeers.size() && i < 31; i++)
		if (mask & (1u << i)) peers.push_back(mPortalPeers[i]);
	if (peers.empty()) { mPendingFiles.clear(); ClosePortal(); return 0; }
	if (!mPendingFiles.empty()) { StartFileSend(peers); return 0; }
	StartOffer(peers);
	return 0;
}

void CMainDlg::StartOffer(const std::vector<std::string>& peers)
{
	SendSession* s = new SendSession;
	s->id = mNextSessionId++ * 7919 + (rand() % 7919);
	s->invited = peers;
	s->target = mGesture.target;
	s->viewOnly = mGesture.laps >= 2;
	s->center = mGesture.center;
	s->radius = mGesture.radius;
	s->state = SS_OFFERED;
	s->offerMs = CNet::NowMs();
	CWindowCapture firstShot;
	if (!firstShot.Grab(s->target, s->snapshot, s->winRect))
	{
		delete s;
		ClosePortal();
		SetStatus(L"그 창은 찍을 수 없어요");
		return;
	}
	mSends.push_back(s);
	int sw = ::GetSystemMetrics(SM_CXSCREEN), sh = ::GetSystemMetrics(SM_CYSCREEN);
	CPacket p;
	p.PutInt(s->id);
	p.PutStr(WindowTitle(s->target));
	p.PutInt(s->snapshot.w);
	p.PutInt(s->snapshot.h);
	p.PutDouble((double)s->center.x / sw);
	p.PutDouble((double)s->center.y / sh);
	p.PutInt(s->radius);
	p.PutInt(s->viewOnly ? 1 : 0);
	for (size_t i = 0; i < peers.size(); i++) mNet.Send(peers[i], MSG_OFFER, p.Data());
	// 들여다보기는 이제 그만 (포탈은 수락 때까지 열어 둔다)
	CPacket req; req.PutInt(0);
	for (size_t i = 0; i < mPortalPeers.size(); i++) mNet.Send(mPortalPeers[i], MSG_PEEK_REQ, req.Data());
	mFx.ClearPeek();
	SetStatus(L"수락을 기다립니다");
	RefreshSessionList();
}

void CMainDlg::SetOwner(SendSession* s, const std::string& key)
{
	s->ownerKey = key;
	s->lastInputMs = CNet::NowMs();
	CPacket c; c.PutInt(s->id); c.PutBytes(key); c.PutStr(PeerName(key));
	for (size_t i = 0; i < s->accepted.size(); i++) mNet.Send(s->accepted[i], MSG_CONTROL, c.Data());
	if (s->ghost) s->ghost->SetOwnerName(s->accepted.size() > 1 ? PeerName(key) : CString());
	RefreshSessionList();
}

// ---------------------------------------------------------------- 받는 쪽

void CMainDlg::OnOfferMsg(const std::string& key, CPacket& p)
{
	PeerInfo* peer = FindPeer(key);
	RecvSession* r = new RecvSession;
	r->id = p.GetInt();
	r->peerKey = key;
	r->title = p.GetStr();
	r->w = p.GetInt();
	r->h = p.GetInt();
	double nx = p.GetDouble(), ny = p.GetDouble();
	r->radius = p.GetInt();
	r->viewOnly = p.GetInt() != 0;
	int sw = ::GetSystemMetrics(SM_CXSCREEN), sh = ::GetSystemMetrics(SM_CYSCREEN);
	if (!peer || !peer->paired || !p.Valid() || !p.AtEnd() ||
	    r->id <= 0 || FindRecv(r->id) || r->w <= 0 || r->h <= 0 || r->w > 2560 || r->h > 1600 ||
	    !std::isfinite(nx) || !std::isfinite(ny))
	{
		CPacket rej; rej.PutInt(r->id);
		mNet.Send(key, MSG_REJECT, rej.Data());
		delete r;
		return;
	}
	r->arrive = CPoint((int)(std::clamp(nx, 0.0, 1.0) * sw), (int)(std::clamp(ny, 0.0, 1.0) * sh));
	r->radius = std::clamp(r->radius, 60, 800);
	r->state = RS_ASKING;
	mRecvs.push_back(r);
	CString text;
	text.Format(L"%s 컴퓨터에서 창을 보냈어요%s:\n\"%s\" (%d×%d)", (LPCWSTR)peer->name, r->viewOnly ? L" (보기 전용)" : L"", (LPCWSTR)r->title, r->w, r->h);
	CAcceptDlg* dlg = new CAcceptDlg(m_hWnd, r->id, text);
	dlg->CreateAccept();
	CString say;
	say.Format(L"%s 컴퓨터가 '%s' 창을 보내려고 해요. 수락하면 여기로 포탈이 열려요%s",
	           (LPCWSTR)peer->name, (LPCWSTR)r->title, r->viewOnly ? L" (보기만 하는 창)" : L"");
	mPet.Say(say);
	RefreshSessionList();
}

LRESULT CMainDlg::OnAcceptResult(WPARAM wParam, LPARAM lParam)
{
	int id = (int)wParam;
	if (id <= -100000)   // 파일 물음에 대한 답
	{
		OnFileAskResult(id, lParam == 1);
		return 0;
	}
	if (id < 0)   // 짝 맺기 물음에 대한 답
	{
		std::map<int, std::string>::iterator it = mPairAsks.find(id);
		if (it == mPairAsks.end()) return 0;
		std::string key = it->second;
		mPairAsks.erase(it);
		PeerInfo* p = FindPeer(key);
		if (!p || !mNet.IsConnected(key)) return 0;
		if (lParam == 1)
		{
			p->paired = TRUE;
			SavePeer(p->key, p->name);
			if (p->manual) SaveAddr(p->key, p->ip, p->tcpPort);
			mNet.Send(key, MSG_PAIR_OK, std::string());
			Balloon(L"슬링 링", p->name + L" 컴퓨터와 짝을 맺었어요");
			RefreshPeerList();
		}
		else mNet.Send(key, MSG_PAIR_NO, std::string());
		return 0;
	}
	RecvSession* r = FindRecv(id);
	if (!r || r->state != RS_ASKING) return 0;
	CPacket p; p.PutInt(id);
	if (lParam == 1)
	{
		r->state = RS_ACCEPTED;
		mNet.Send(r->peerKey, MSG_ACCEPT, p.Data());
		SetStatus(PeerName(r->peerKey) + L" 컴퓨터에서 창을 받는 중");
	}
	else
	{
		mNet.Send(r->peerKey, MSG_REJECT, p.Data());
		EndRecv(id, FALSE, FALSE);
	}
	return 0;
}

void CMainDlg::OnFxMsg(const std::string& key, CPacket& p)
{
	int id = p.GetInt();
	LONGLONG start = p.GetInt64();
	int radius = p.GetInt();
	RecvSession* r = FindRecv(id);
	if (!r || r->peerKey != key || r->state != RS_ACCEPTED) return;
	LONGLONG now = CNet::NowMs();
	if (start < now - 2000 || start > now + 5000) start = now + 300;
	radius = std::clamp(radius, 60, 800);
	r->radius = radius;
	// 같은 컴퓨터에서 보낸 것(한 대로 시연)이면 원래 창 바로 위에 놓지 않는다.
	// 위에 놓으면 보내는 쪽이 화면을 잘라 올 때 우리 창까지 찍혀 거울 속 거울처럼 겹겹이 보인다
	CPoint at = r->arrive;
	PeerInfo* from = FindPeer(key);
	if (from && (from->ip == CNet::LocalIp() || from->ip.Left(4) == L"127."))
	{
		CRect work; ::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
		int gap = 24;
		if (at.x + r->w / 2 + gap + r->w <= work.right) at.x += r->w + gap;          // 오른쪽 옆
		else if (at.x - r->w / 2 - gap - r->w >= work.left) at.x -= r->w + gap;     // 왼쪽 옆
		else if (at.y + r->h / 2 + gap + r->h <= work.bottom) at.y += r->h + gap;   // 아래
		else at = CPoint(work.right - r->w / 2, work.bottom - r->h / 2);           // 오른쪽 아래 구석
	}
	r->wnd = new CRemoteWnd;
	r->wnd->CreateRemote(m_hWnd, id, PeerName(key), r->title, r->w, r->h, at, r->viewOnly);
	CRect to = r->wnd->ImageRect();
	r->state = RS_UNFOLDING;
	mFx.OpenPortal(r->arrive, radius, r->viewOnly);
	mFx.StartUnfold(id, r->haveFrame ? r->frame : CPixels(), to, r->arrive, radius, start);
	CString say, who = PeerName(key);
	if (r->viewOnly)
		say.Format(L"%s 컴퓨터가 '%s' 창을 보여 주고 있어요. 보기만 할 수 있고, 끝나면 저쪽에서 닫아요", (LPCWSTR)who, (LPCWSTR)r->title);
	else
		say.Format(L"%s 컴퓨터가 보낸 '%s' 창이에요. 클릭하고 타이핑하면 %s 컴퓨터에서 그대로 움직여요. 크기는 Ctrl+휠", (LPCWSTR)who, (LPCWSTR)r->title, (LPCWSTR)who);
	mPet.Say(say);
}

void CMainDlg::OnFrameMsg(const std::string& key, const std::string& data)
{
	int id = 0;
	if (data.size() < 4) return;
	memcpy(&id, data.data(), 4);
	RecvSession* r = FindRecv(id);
	if (!r || r->peerKey != key || r->state == RS_ASKING) return;
	BOOL wasKey = FALSE;
	if (!r->dec.Apply(data, id, r->frame, wasKey)) return;
	r->frames++;
	r->bytes += (int)data.size();
	if (!r->haveFrame && wasKey && r->state == RS_UNFOLDING)
		mFx.SetSnapshot(r->frame);
	r->haveFrame = TRUE;
	if (r->wnd && r->state == RS_LIVE) r->wnd->SetFrame(r->frame);
}

LRESULT CMainDlg::OnFxDone(WPARAM wParam, LPARAM lParam)
{
	int id = (int)wParam;
	SlingLog("fx done id=%d phase=%d", id, (int)lParam);
	if (lParam == FX_FOLD)
	{
		SendSession* s = FindSend(id);
		if (!s) return 0;
		s->state = SS_LIVE;
		s->ghost = new CGhostWnd;
		s->ghost->CreateGhost(m_hWnd, id, s->snapshot, s->winRect, SessionPeerNames(s));
		if (s->accepted.size() > 1) s->ghost->SetOwnerName(PeerName(s->ownerKey));
		SetStatus(L"남아 있는 파란 창을 누르면 되돌아와요");
	}
	else if (lParam == FX_UNFOLD)
	{
		RecvSession* r = FindRecv(id);
		if (!r || !r->wnd) return 0;
		r->state = RS_LIVE;
		if (r->haveFrame) r->wnd->SetFrame(r->frame);
		r->wnd->ShowAt(CRect());
	}
	RefreshSessionList();
	return 0;
}

LRESULT CMainDlg::OnRemoteInput(WPARAM, LPARAM lParam)
{
	InputEvent* e = (InputEvent*)lParam;
	RecvSession* r = FindRecv(e->sessionId);
	if (r && r->state == RS_LIVE && !r->viewOnly)
		mNet.Send(r->peerKey, MSG_INPUT, e->Pack(), e->kind == IN_MOVE ? 1000000 + e->sessionId : 0);
	delete e;
	return 0;
}

LRESULT CMainDlg::OnRemoteRune(WPARAM, LPARAM lParam)
{
	RuneStroke* rs = (RuneStroke*)lParam;
	RecvSession* r = FindRecv(rs->sessionId);
	if (r && r->state == RS_LIVE)
	{
		CPacket p;
		p.PutInt(rs->sessionId);
		p.PutInt(rs->w);
		p.PutInt(rs->h);
		p.PutInt((int)rs->pts.size());
		for (size_t i = 0; i < rs->pts.size(); i++) { p.PutInt(rs->pts[i].x); p.PutInt(rs->pts[i].y); }
		mNet.Send(r->peerKey, MSG_RUNE, p.Data());
	}
	delete rs;
	return 0;
}

LRESULT CMainDlg::OnRemoteCtrl(WPARAM wParam, LPARAM)
{
	RecvSession* r = FindRecv((int)wParam);
	if (r && r->state == RS_LIVE)
	{
		CPacket p; p.PutInt(r->id);
		mNet.Send(r->peerKey, MSG_CONTROL_REQ, p.Data());
	}
	return 0;
}

LRESULT CMainDlg::OnRemoteClose(WPARAM wParam, LPARAM)
{
	EndRecv((int)wParam, TRUE, TRUE);
	return 0;
}

LRESULT CMainDlg::OnGhostClick(WPARAM wParam, LPARAM)
{
	EndSend((int)wParam, TRUE, TRUE);
	return 0;
}

// ---------------------------------------------------------------- 들여다보기

void CMainDlg::OnPeekReqMsg(const std::string& key, CPacket& p)
{
	int on = p.GetInt();
	PeerInfo* peer = FindPeer(key);
	BOOL allowed = peer && peer->paired && ((CButton*)GetDlgItem(IDC_CHK_PEEK))->GetCheck() == BST_CHECKED;
	for (size_t i = 0; i < mPeekers.size(); i++) if (mPeekers[i] == key) { mPeekers.erase(mPeekers.begin() + i); break; }
	if (on && allowed) mPeekers.push_back(key);
	if (mPeekers.empty()) KillTimer(TIMER_PEEK);
	else { SetTimer(TIMER_PEEK, 300, NULL); PeekTick(); }
}

void CMainDlg::PeekTick()
{
	if (mPeekers.empty() || IsDlgButtonChecked(IDC_CHK_PEEK) != BST_CHECKED) return;
	// 주 화면을 320픽셀 너비로 줄여 JPEG 로
	int sw = ::GetSystemMetrics(SM_CXSCREEN), sh = ::GetSystemMetrics(SM_CYSCREEN);
	int pw = 640, ph = max(1, sh * 640 / sw);
	CDib shot;
	if (!shot.Create(pw, ph)) return;
	HDC screen = ::GetDC(NULL);
	::SetStretchBltMode(shot.DC().m_hDC, HALFTONE);
	::StretchBlt(shot.DC().m_hDC, 0, 0, pw, ph, screen, 0, 0, sw, sh, SRCCOPY);
	::ReleaseDC(NULL, screen);
	::GdiFlush();
	std::string jpg;
	if (!EncodeJpeg((const BYTE*)shot.Bits(), pw, ph, pw * 4, 65, jpg)) return;
	CPacket p; p.PutBytes(jpg);
	for (size_t i = 0; i < mPeekers.size(); i++) mNet.Send(mPeekers[i], MSG_PEEK, p.Data(), 3000000);
}

void CMainDlg::OnPeekMsg(const std::string& key, CPacket& p)
{
	if (!mPortalOpen || key != mPeekKey) return;
	std::string jpg = p.GetBytes();
	CPixels img;
	if (p.Valid() && p.AtEnd() && DecodeJpeg(jpg.data(), (int)jpg.size(), img, 640, 2048)) mFx.SetPeek(img);
}

// ---------------------------------------------------------------- 보내는 쪽

void CMainDlg::OnInputMsg(const std::string& key, const std::string& data)
{
	InputEvent e;
	if (!e.Unpack(data)) return;
	SendSession* s = FindSend(e.sessionId);
	if (!s || !s->HasAccepted(key) || s->viewOnly || s->state != SS_LIVE) return;
	if (!::IsWindow(s->target)) { EndSend(s->id, TRUE, TRUE); return; }
	// 조작권: 조작자가 아니면 무시. 조작자가 10초 쉬었으면 넘겨받는다
	LONGLONG now = CNet::NowMs();
	if (key != s->ownerKey)
	{
		if (now - s->lastInputMs > OWNER_IDLE_MS || !s->HasAccepted(s->ownerKey)) SetOwner(s, key);
		else return;
	}
	s->lastInputMs = now;
	if (s->ghost) s->ghost->Pulse();
	BOOL ok = mInjector.Inject(s->target, s->winRect, e);
	if (e.kind >= IN_KEYDOWN) SlingLog("inject kind=%d data=%d ok=%d", e.kind, e.data, ok);
}

void CMainDlg::OnRuneMsg(const std::string& key, CPacket& p)
{
	int id = p.GetInt();
	SendSession* s = FindSend(id);
	if (!s || !s->HasAccepted(key) || !s->ghost) return;
	int w = p.GetInt(), h = p.GetInt(), n = p.GetInt();
	if (w <= 0 || w > 4096 || h <= 0 || h > 4096 || n < 2 || n > 5000) return;
	std::vector<POINT> pts(n);
	for (auto& point : pts)
	{
		point.x = p.GetInt();
		point.y = p.GetInt();
		if (point.x < 0 || point.x >= w || point.y < 0 || point.y >= h) return;
	}
	if (!p.Valid() || !p.AtEnd()) return;
	s->ghost->AddRune(pts, w, h);
}

void CMainDlg::StreamTick()
{
	// 찍기는 스트리머 스레드가 한다. 여기서는 창이 사라졌는지, 수락이 늦는지만 본다
	for (size_t i = 0; i < mSends.size(); )
	{
		SendSession* s = mSends[i];
		if (!::IsWindow(s->target) || CGesture::IsCloaked(s->target)) { EndSend(s->id, TRUE, TRUE); continue; }
		if (s->state == SS_OFFERED && CNet::NowMs() - s->offerMs > OFFER_TIMEOUT_MS)
		{
			EndSend(s->id, TRUE, FALSE);
			ClosePortal();
			SetStatus(L"수락이 없어 그만뒀어요");
			continue;
		}
		i++;
	}
}

LRESULT CMainDlg::OnFrameReady(WPARAM wParam, LPARAM)
{
	SendSession* s = FindSend((int)wParam);
	if (!s) return 0;
	std::string payload;
	CRect rc;
	int bytes = 0;
	BOOL wasKey = FALSE;
	if (!s->streamer.Take(payload, rc, bytes, wasKey)) return 0;
	if (!rc.IsRectEmpty() && rc != s->winRect) { s->winRect = rc; if (s->ghost) s->ghost->MoveTo(rc); }
	for (size_t k = 0; k < s->accepted.size(); k++)
		mNet.Send(s->accepted[k], MSG_FRAME, payload);
	s->frames++;
	s->bytes += bytes;
	return 0;
}

// ---------------------------------------------------------------- 끝내기

SendSession* CMainDlg::FindSend(int id)
{
	for (size_t i = 0; i < mSends.size(); i++) if (mSends[i]->id == id) return mSends[i];
	return NULL;
}

RecvSession* CMainDlg::FindRecv(int id)
{
	for (size_t i = 0; i < mRecvs.size(); i++) if (mRecvs[i]->id == id) return mRecvs[i];
	return NULL;
}

void CMainDlg::DropSendPeer(SendSession* s, const std::string& key)
{
	BOOL was = FALSE;
	for (size_t i = 0; i < s->invited.size(); i++) if (s->invited[i] == key) { s->invited.erase(s->invited.begin() + i); was = TRUE; break; }
	for (size_t i = 0; i < s->accepted.size(); i++) if (s->accepted[i] == key) { s->accepted.erase(s->accepted.begin() + i); was = TRUE; break; }
	if (!was) return;
	if (s->accepted.empty() && (s->state != SS_OFFERED || s->invited.empty()))
	{
		// 아무도 안 남았다
		if (s->state == SS_OFFERED) ClosePortal();
		EndSend(s->id, FALSE, TRUE);
		return;
	}
	if (s->ownerKey == key && !s->accepted.empty()) SetOwner(s, s->accepted[0]);
	if (s->ghost) { s->ghost->SetOwnerName(s->accepted.size() > 1 ? PeerName(s->ownerKey) : CString()); }
	RefreshSessionList();
}

void CMainDlg::EndSend(int id, BOOL notifyPeers, BOOL burst)
{
	for (size_t i = 0; i < mSends.size(); i++)
	{
		SendSession* s = mSends[i];
		if (s->id != id) continue;
		if (notifyPeers)
		{
			CPacket p; p.PutInt(id);
			for (size_t k = 0; k < s->accepted.size(); k++) mNet.Send(s->accepted[k], MSG_RECALL, p.Data());
			for (size_t k = 0; k < s->invited.size(); k++) if (!s->HasAccepted(s->invited[k])) mNet.Send(s->invited[k], MSG_RECALL, p.Data());
		}
		s->streamer.Stop();
		if (s->ghost) { s->ghost->DestroyWindow(); s->ghost = NULL; }
		if (burst && s->state == SS_LIVE) mFx.Burst(s->winRect.CenterPoint(), min(s->winRect.Width(), s->winRect.Height()) / 3);
		if (::IsWindow(s->target)) { ::SetForegroundWindow(s->target); }
		delete s;
		mSends.erase(mSends.begin() + i);
		break;
	}
	RefreshSessionList();
}

void CMainDlg::EndRecv(int id, BOOL notifyPeer, BOOL fold)
{
	for (size_t i = 0; i < mRecvs.size(); i++)
	{
		RecvSession* r = mRecvs[i];
		if (r->id != id) continue;
		if (notifyPeer) { CPacket p; p.PutInt(id); mNet.Send(r->peerKey, MSG_RECALL, p.Data()); }
		if (r->wnd)
		{
			CRect img = r->wnd->ImageRect();
			r->wnd->ShowWindow(SW_HIDE);
			if (fold && r->state == RS_LIVE && r->haveFrame)
				mFx.StartFold(0, r->frame, img, img.CenterPoint(), min(img.Width(), img.Height()) / 3, CNet::NowMs());
			r->wnd->DestroyWindow();
			r->wnd = NULL;
		}
		delete r;
		mRecvs.erase(mRecvs.begin() + i);
		break;
	}
	RefreshSessionList();
}

// ---------------------------------------------------------------- 타이머

void CMainDlg::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_TICK) { StreamTick(); return; }
	if (nIDEvent == TIMER_PEEK) { PeekTick(); return; }
	if (nIDEvent == TIMER_FILE) { FileTick(); return; }
	if (nIDEvent == TIMER_FIREWALL) { CheckFirewallResult(); return; }
	if (nIDEvent == TIMER_SLOW)
	{
		DWORD now = ::GetTickCount();
		for (size_t i = 0; i < mSends.size(); i++)
		{
			SendSession* s = mSends[i];
			s->fps = s->frames; s->kbps = s->bytes / 1024; s->frames = 0; s->bytes = 0;
		}
		for (size_t i = 0; i < mRecvs.size(); i++)
		{
			RecvSession* r = mRecvs[i];
			r->fps = r->frames; r->kbps = r->bytes / 1024; r->frames = 0; r->bytes = 0;
			PeerInfo* p = FindPeer(r->peerKey);
			if (r->wnd && r->state == RS_LIVE) r->wnd->SetStats(r->fps, p ? p->rttMs / 2 : 0, r->kbps);
		}
		for (auto it = mPairRequests.begin(); it != mPairRequests.end(); )
		{
			if (it->second < ::GetTickCount64()) it = mPairRequests.erase(it);
			else ++it;
		}
		ConnectPaired();
		if (now - mLastPing > 5000) { mLastPing = now; PingAll(); }
		if (IsWindowVisible()) { RefreshPeerList(); RefreshSessionList(); }
		return;
	}
	CStrangeDlg::OnTimer(nIDEvent);
}
