// FxWnd.h : 연출 창. 화면 일부를 덮는 클릭이 통과하는 레이어드 창 하나에
//   슬링 링 불꽃, 열린 포탈(불티 고리), 만화경 접기/펼치기, 옆에 선 마법사를 그린다
//   영화의 포탈은 그라인더에서 튀는 불티처럼: 고리를 따라 도는 발화점에서 긴 불티가 접선 방향으로 뿌려지고,
//   금빛 심 → 주황 → 붉은 잔불로 식으며 바닥 쪽으로 떨어진다. 고리 자체는 선이 아니라 촘촘한 불티 덩어리다.
#pragma once
#include "Pixels.h"
#include "Strange.h"

#define WM_FX_DONE (WM_APP + 12)   // wParam = sessionId, lParam = 끝난 단계 (FX_FOLD / FX_UNFOLD / FX_CLOSE)

#define FX_IDLE    0
#define FX_TRAIL   1    // 오른쪽 버튼으로 그리는 중
#define FX_PORTAL  2    // 원이 열려 있다
#define FX_FOLD    3    // 창이 조각으로 접혀 들어간다
#define FX_UNFOLD  4    // 조각이 펼쳐져 창이 된다
#define FX_CLOSE   5    // 고리가 줄어들며 닫힌다

struct Spark
{
	double x, y, px, py;    // 지금 위치와 직전 위치 (움직임 번짐)
	double vx, vy;
	double life, maxLife;   // ms
	double size;
	int hot;                // 1 = 금빛 심
	int streak;             // 1 = 긴 꼬리 (접선 불티)
};

class CFxWnd : public CWnd
{
public:
	CFxWnd();
	virtual ~CFxWnd();

	BOOL CreateFx();
	void AddTrailPoint(CPoint pt);
	void CancelTrail();
	void OpenPortal(CPoint center, int radius, BOOL viewOnly);
	void ClosePortal();
	void StartFold(int sessionId, const CPixels& snapshot, const CRect& from, CPoint center, int radius, LONGLONG startMs);
	void StartUnfold(int sessionId, const CPixels& snapshot, const CRect& to, CPoint center, int radius, LONGLONG startMs);
	void SetSnapshot(const CPixels& snapshot);
	void Burst(CPoint center, int radius);
	void Refuse(CPoint center, int radius);
	void SetPeek(const CPixels& desktop);
	void ClearPeek();
	int Phase() const { return mPhase; }
	void SetOwner(HWND owner) { mOwner = owner; }
	void ReloadCharacter();                        // strange.png 를 다시 읽는다
	CRect StrangeRect() const { return CRect(mStrangePos, CSize(mStrange.W(), mStrange.H())); }   // 마법사가 선 자리 (화면 좌표)
	BOOL StrangeOnRight() const { return mStrangeFlip; }
	BOOL StrangeShown() const { return mStrangeAlpha > 0.05 && mStrange.Image().IsOk(); }   // 포탈 옆에 마법사가 서 있나
	BOOL HasCharacterFile() const { return mStrange.HasFile(); }

protected:
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	DECLARE_MESSAGE_MAP()

private:
	void Render();
	void UpdateArea();
	void EnsureVisible();
	void Hide();
	void Emit(double x, double y, double vx, double vy, double life, double size, int hot, int streak);
	void EmitRing(double dtMs, double rate);
	void StepSparks(double dtMs);
	void DrawSparks();
	void DrawRing(double alphaScale);
	void DrawPortalDisc(double alphaScale);
	void DrawShards(double t, BOOL reverse);
	void DrawStrange(double alphaScale);
	void PlaceStrange();
	COLORREF RingColor(int kind) const;      // 0 심, 1 불꽃, 2 잔불

	HWND mOwner;
	int mPhase;
	int mSessionId;
	CPoint mCenter;
	int mRadius;
	BOOL mViewOnly;
	double mRingAlpha;
	double mRingAngle;          // 발화점이 도는 각도
	LONGLONG mLastTick;
	LONGLONG mPhaseStart;
	int mPhaseDur;
	CRect mWinRect;
	BOOL mWaitingStart;

	CRect mScreen;
	CRect mArea;
	CRect mTrailBox;
	BOOL mAreaReset;
	CPixels mBuf;
	CDib mDib;
	CDib mShardLayer;
	CDib mSnap;
	CPixels mPeek;
	BOOL mRefusing;
	std::vector<Spark> mSparks;
	std::vector<POINT> mTrail;
	BOOL mVisible;

	// 마법사
	CStrangeSprite mStrange;
	CPoint mStrangePos;         // 그림 왼쪽 위 (화면 좌표)
	BOOL mStrangeFlip;          // 포탈이 왼쪽에 있으면 뒤집어 왼쪽을 보게
	double mStrangeAlpha;
	double mBob;
};
