// PetWnd.h : 화면 아래(작업 표시줄 위)를 걸어 다니며 말풍선으로 말하는 작은 마법사 펫
//   클릭하면 한마디, 끌어서 옮기면 바닥으로 떨어지고, 더블클릭하면 슬링 창이 열린다.
//   친구가 창이나 파일을 보내면 무엇이 왔고 어떻게 쓰는지 말풍선으로 설명한다 (포탈 옆에는 가지 않는다)
#pragma once
#include "Pixels.h"
#include "Strange.h"
#include "FxWnd.h"

#define WM_PET_OPEN  (WM_APP + 18)   // 펫을 더블클릭했다 (슬링 창 열기)
#define WM_PET_INFO  (WM_APP + 19)   // 펫이 물어본다: 돌려주는 값 = 연결된 친구 수
#define WM_PET_OFF   (WM_APP + 20)   // 펫 메뉴에서 '펫 숨기기'를 골랐다

#define PET_WALK 0
#define PET_IDLE 1
#define PET_DRAG 2
#define PET_FALL 3

class CPetWnd : public CWnd
{
public:
	CPetWnd();
	virtual ~CPetWnd();
	BOOL CreatePet(HWND owner, CFxWnd* fx);
	void SetOn(BOOL on);                  // 켜기/끄기
	BOOL IsOn() const { return mOn; }
	void Say(const CString& text);        // 말풍선 (몇 초 뒤 사라진다)

protected:
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg int OnMouseActivate(CWnd* pDesktopWnd, UINT nHitTest, UINT message);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);
	afx_msg void OnRButtonUp(UINT nFlags, CPoint point);
	DECLARE_MESSAGE_MAP()

private:
	HWND mOwner;
	CFxWnd* mFx;
	BOOL mOn;
	CStrangeSprite mFront, mSide;
	CDib mDib;
	int mWinW, mWinH;
	double mX, mY;          // 펫 발밑 가운데 (화면 좌표)
	double mVx, mVy;
	int mState;
	DWORD mStateUntil;      // 이 시각까지 지금 상태를 유지
	double mWalkPhase;      // 걸음 들썩임
	BOOL mFaceLeft;
	CString mSay;
	DWORD mSayUntil;
	DWORD mNextChat;        // 다음에 혼잣말할 시각
	DWORD mLastTick;
	CPoint mDragOff, mDownPt;
	BOOL mMoved;
	BOOL mHidden;           // 연출 때문에 잠깐 숨김
	HANDLE mOne;            // 이 컴퓨터에 펫이 이미 있으면 (슬링을 둘 켰을 때) 두 번째 것은 안 나온다
	BOOL mOnly;
	BOOL mAtPortal;         // 포탈 옆 마법사 자리에서 말하는 중 (그림은 연출 창이 그린다)

	CRect WorkAreaAt(double x, double y) const;
	void PickNextMove();
	void RandomChat();
	void Render();
};
