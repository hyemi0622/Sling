// RemoteWnd.h : 넘어온 창. 상대 창의 그림을 실시간으로 보여 주고, 그 안의 입력을 상대에게 보낸다
//   위에 28픽셀 띠: 이름 · fps · ms, 오른쏙 끝 되감기 단추. 띠를 끌면 창이 움직인다
#pragma once
#include "Pixels.h"
#include "Input.h"

#define REMOTE_HEADER 28

// 받은 창 위에 오른쪽 버튼을 누른 채 그린 선 (룬 새기기). 점은 그림 좌표
struct RuneStroke
{
	int sessionId;
	int w, h;
	std::vector<POINT> pts;
};

class CRemoteWnd : public CWnd
{
public:
	CRemoteWnd();
	virtual ~CRemoteWnd();

	BOOL CreateRemote(HWND owner, int sessionId, const CString& peerName, const CString& title, int w, int h, CPoint centerAt, BOOL viewOnly);
	void SetFrame(const CPixels& frame);          // 새 그림
	void SetStats(int fps, int ms, int kbps);
	void SetOwner(const CString& name, BOOL mine);   // 여럿이 받을 때 지금 조작하는 사람
	void ShowAt(const CRect& rc);
	CRect ImageRect();                            // 그림이 놓이는 화면 좌표

protected:
	virtual void PostNcDestroy();
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);
	afx_msg void OnRButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnMButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnMButtonUp(UINT nFlags, CPoint point);
	afx_msg BOOL OnMouseWheel(UINT nFlags, short zDelta, CPoint pt);
	afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnKeyUp(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnChar(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnSysKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg UINT OnGetDlgCode();
	afx_msg void OnClose();
	DECLARE_MESSAGE_MAP()

private:
	void Post(int kind, CPoint pt, int data);
	void ApplySize();                              // 배율이 바뀐 뒤 창 크기를 다시 맞춘다
	void FitToScreen();                            // 상대 창이 내 화면보다 크면 줄여서 보여 줄 배율을 정한다
	CRect ImgClient() const { return CRect(0, REMOTE_HEADER, mDW, mDH + REMOTE_HEADER); }
	void DrawHeader(CDC& dc, const CRect& rc);
	CRect CloseRect();

	HWND mOwner;
	int mSessionId;
	CString mPeerName, mTitle;
	int mW, mH;                 // 상대 창 그림 크기 (픽셀)
	int mDW, mDH;               // 내 화면에 보여 주는 크기 (화면보다 크면 줄인다)
	double mScale;              // mDW / mW
	double mUserScale;          // Ctrl+휠로 정한 배율 (1 = 자동)
	BOOL mViewOnly;
	CDib mDib;
	CFont mFont;
	int mFps, mMs, mKbps;
	BOOL mDragging;
	CPoint mDragFrom;
	LONGLONG mLastMove;
	double mRing;
	// 조작권
	CString mOwnerName;
	BOOL mOwnerMine;
	// 룬 새기기 (오른쪽 드래그)
	BOOL mRightDown;
	BOOL mRuning;
	CPoint mRightFrom;
	std::vector<POINT> mStroke;
	struct Rune { std::vector<POINT> pts; LONGLONG born; };
	std::vector<Rune> mRunes;
	void DrawRunes(CDC& dc);
};
