#include "pch.h"
#include "SmallDlgs.h"

// ---------------------------------------------------------------- CAcceptDlg

BEGIN_MESSAGE_MAP(CAcceptDlg, CStrangeDlg)
	ON_WM_TIMER()
	ON_BN_CLICKED(IDC_BTN_ACCEPT, OnAccept)
	ON_BN_CLICKED(IDC_BTN_REJECT, OnReject)
END_MESSAGE_MAP()

CAcceptDlg::CAcceptDlg(HWND owner, int sessionId, const CString& text, int seconds)
	: CStrangeDlg(IDD_ACCEPT, NULL), mOwner(owner), mSessionId(sessionId), mText(text), mLeft(seconds), mDone(FALSE) {}

BOOL CAcceptDlg::CreateAccept()
{
	return Create(IDD_ACCEPT, NULL);
}

BOOL CAcceptDlg::OnInitDialog()
{
	CStrangeDlg::OnInitDialog();
	SetDlgItemText(IDC_LBL_ACCEPT, mText);
	CString cnt; cnt.Format(L"%d초 뒤 거절", mLeft);
	SetLabel(IDC_LBL_COUNT, cnt);
	// 오른쪽 아래 구석
	CRect work; ::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
	CRect rc; GetWindowRect(&rc);
	SetWindowPos(&wndTopMost, work.right - rc.Width() - 16, work.bottom - rc.Height() - 16, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
	SetTimer(1, 1000, NULL);
	::MessageBeep(MB_OK);
	return TRUE;
}

void CAcceptDlg::PostNcDestroy() { delete this; }

void CAcceptDlg::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent != 1) return;
	mLeft--;
	CString s; s.Format(L"%d초 뒤 거절", mLeft);
	SetLabel(IDC_LBL_COUNT, s);
	if (mLeft <= 0) Finish(0);
}

void CAcceptDlg::OnAccept() { Finish(1); }
void CAcceptDlg::OnOK() { Finish(1); }
void CAcceptDlg::OnReject() { Finish(0); }
void CAcceptDlg::OnCancel() { Finish(0); }

void CAcceptDlg::Finish(int result)
{
	if (mDone) return;
	mDone = TRUE;
	KillTimer(1);
	if (mOwner) ::PostMessage(mOwner, WM_ACCEPT_RESULT, (WPARAM)mSessionId, (LPARAM)result);
	DestroyWindow();
}

// ---------------------------------------------------------------- CAddrDlg

CAddrDlg::CAddrDlg(const CString& myAddr, CWnd* parent) : CStrangeDlg(IDD_ADDR, parent), mPort(47601), mMyAddr(myAddr) {}

BOOL CAddrDlg::OnInitDialog()
{
	CStrangeDlg::OnInitDialog();
	CString s; s.Format(L"상대 화면 상태줄의 주소를 넣으세요 (예: 192.168.0.10:47601).\n내 주소: %s", (LPCWSTR)mMyAddr);
	SetLabel(IDC_LBL_ADDR, s);
	GetDlgItem(IDC_EDIT_ADDR)->SetFocus();
	return FALSE;
}

void CAddrDlg::OnOK()
{
	CString t;
	GetDlgItemText(IDC_EDIT_ADDR, t);
	t.Trim();
	int colon = t.Find(L':');
	mIp = colon >= 0 ? t.Left(colon) : t;
	CString port = colon >= 0 ? t.Mid(colon + 1) : CString(L"47601");
	mIp.Trim();
	port.Trim();
	mPort = port.GetLength() <= 5 && port.SpanIncluding(L"0123456789") == port ? _wtoi(port) : 0;
	IN_ADDR address{};
	if (InetPtonW(AF_INET, mIp, &address) != 1 || mPort <= 0 || mPort > 65535) { AfxMessageBox(L"주소가 이상해요. 예: 192.168.0.10:47601"); return; }
	CDialog::OnOK();
}

// ---------------------------------------------------------------- CSendDlg

BEGIN_MESSAGE_MAP(CSendDlg, CStrangeDlg)
	ON_BN_CLICKED(IDC_BTN_SEND, OnSend)
	ON_LBN_DBLCLK(IDC_LIST_SEND, OnDblClk)
	ON_LBN_SELCHANGE(IDC_LIST_SEND, OnSelChange)
END_MESSAGE_MAP()

void CSendDlg::OnSelChange()
{
	CListBox* list = (CListBox*)GetDlgItem(IDC_LIST_SEND);
	int sel = list->GetCaretIndex();
	if (mOwner) ::PostMessage(mOwner, WM_SEND_SEL, (WPARAM)sel, 0);
}

CSendDlg::CSendDlg(HWND owner, const std::vector<CString>& names, const CString& title, CPoint at, BOOL viewOnly)
	: CStrangeDlg(IDD_SEND, NULL), mOwner(owner), mNames(names), mTitle(title), mNear(at), mViewOnly(viewOnly), mDone(FALSE) {}

BOOL CSendDlg::CreateSend() { return Create(IDD_SEND, NULL); }

BOOL CSendDlg::OnInitDialog()
{
	CStrangeDlg::OnInitDialog();
	CString s;
	s.Format(L"\"%s\" 창을 %s어느 컴퓨터로 보낼까요?", (LPCWSTR)mTitle, mViewOnly ? L"보기 전용으로 " : L"");
	SetLabel(IDC_LBL_SEND, s);
	CListBox* list = (CListBox*)GetDlgItem(IDC_LIST_SEND);
	for (size_t i = 0; i < mNames.size(); i++) list->AddString(mNames[i]);
	if (!mNames.empty()) { list->SetSel(0, TRUE); list->SetCaretIndex(0); }
	CRect rc; GetWindowRect(&rc);
	CRect work; ::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
	int x = mNear.x, y = mNear.y;
	if (x + rc.Width() > work.right) x = work.right - rc.Width();
	if (y + rc.Height() > work.bottom) y = work.bottom - rc.Height();
	if (x < work.left) x = work.left;
	if (y < work.top) y = work.top;
	SetWindowPos(&wndTopMost, x, y, 0, 0, SWP_NOSIZE | SWP_SHOWWINDOW);
	SetForegroundWindow();
	list->SetFocus();
	return FALSE;
}

void CSendDlg::PostNcDestroy() { delete this; }
void CSendDlg::OnOK() { OnSend(); }
void CSendDlg::OnCancel() { Pick(0); }
void CSendDlg::OnDblClk() { OnSend(); }

void CSendDlg::OnSend()
{
	CListBox* list = (CListBox*)GetDlgItem(IDC_LIST_SEND);
	UINT mask = 0;
	for (int i = 0; i < list->GetCount() && i < 31; i++)
		if (list->GetSel(i) > 0) mask |= (1u << i);
	if (mask == 0 && !mNames.empty()) mask = 1;
	Pick(mask);
}

void CSendDlg::Pick(UINT mask)
{
	if (mDone) return;
	mDone = TRUE;
	if (mOwner) ::PostMessage(mOwner, WM_SEND_PICK, (WPARAM)mask, 0);
	DestroyWindow();
}
