// GhostWnd.h : 아스트랄 창. 보낸 창 자리에 남는 푸른 반투명 창. 상대가 조작하면 밝아지고, 누르면 되돌려받는다
#pragma once
#include "Pixels.h"

class CGhostWnd : public CWnd
{
public:
	CGhostWnd();
	virtual ~CGhostWnd();

	BOOL CreateGhost(HWND owner, int sessionId, const CPixels& snapshot, const CRect& rect, const CString& peerName);
	void Pulse();                          // 상대 쪽 입력이 왔다. 잠깐 클릭이 통과하게 해서 넣는 입력이 이 창에 걸리지 않게 한다
	void SetRemoteRect(const CRect& rc);   // 상대 화면에서 창이 있는 자리 (미니어처용)
	void MoveTo(const CRect& rect);        // 진짜 창이 움직였다
	// 룬 새기기: 상대가 넘어온 창 위에 그린 선. 점은 그림(w×h) 좌표. 10초 뒤 사라진다
	void AddRune(const std::vector<POINT>& pts, int w, int h);
	void SetOwnerName(const CString& name) { mOwnerName = name; }   // 지금 조작하는 생텀 (여럿일 때)

protected:
	virtual void PostNcDestroy();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnDestroy();
	DECLARE_MESSAGE_MAP()

private:
	void Render();

	HWND mOwner;
	int mSessionId;
	CRect mRect;
	CPixels mTint;        // 파랗게 물들인 그림
	CDib mDib;
	CFont mFont;
	CString mPeerName;
	double mGlow;         // 0~1
	LONGLONG mLastPulse;
	BOOL mPassing;        // 지금 클릭이 통과하는 상태 (WS_EX_TRANSPARENT)
	struct Rune { std::vector<POINT> pts; int w, h; LONGLONG born; };
	std::vector<Rune> mRunes;
	CString mOwnerName;
	double mBreath;
};
