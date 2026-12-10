// SmallDlgs.h : 수락 창(창 받기·짝 맺기 겸용), 주소 창, 보내기 창
#pragma once
#include "resource.h"
#include "Theme.h"

#define WM_ACCEPT_RESULT (WM_APP + 13)   // wParam = sessionId, lParam = 1 수락 / 0 거절

// 모달리스. 정해진 초 안에 안 누르면 거절. sessionId 가 음수면 짝 맺기 요청
class CAcceptDlg : public CStrangeDlg
{
public:
	CAcceptDlg(HWND owner, int sessionId, const CString& text, int seconds = 10);
	BOOL CreateAccept();
	int SessionId() const { return mSessionId; }
protected:
	virtual BOOL OnInitDialog();
	virtual void PostNcDestroy();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	virtual void OnOK();
	afx_msg void OnAccept();
	afx_msg void OnReject();
	afx_msg void OnCancel();
	DECLARE_MESSAGE_MAP()
private:
	void Finish(int result);
	HWND mOwner;
	int mSessionId;
	CString mText;
	int mLeft;
	BOOL mDone;
};

// 모달. 상대 주소 "IP:포트" 를 넣는다 (같은 공유기가 아니거나 브로드캐스트가 막힌 데스크톱용)
class CAddrDlg : public CStrangeDlg
{
public:
	CAddrDlg(const CString& myAddr, CWnd* parent);
	CString mIp;
	int mPort;
protected:
	virtual BOOL OnInitDialog();
	virtual void OnOK();
private:
	CString mMyAddr;
};

// 모달리스. 포탈 옆에 뜬다. 고르면 WM_SEND_PICK(index), 닫으면 WM_SEND_PICK(-1)
class CSendDlg : public CStrangeDlg
{
public:
	CSendDlg(HWND owner, const std::vector<CString>& names, const CString& title, CPoint at, BOOL viewOnly);
	BOOL CreateSend();
protected:
	virtual BOOL OnInitDialog();
	virtual void PostNcDestroy();
	virtual void OnOK();
	virtual void OnCancel();
	afx_msg void OnSend();
	afx_msg void OnDblClk();
	afx_msg void OnSelChange();
	DECLARE_MESSAGE_MAP()
private:
	void Pick(UINT mask);
	HWND mOwner;
	std::vector<CString> mNames;
	CString mTitle;
	CPoint mNear;
	BOOL mViewOnly;
	BOOL mDone;
};
