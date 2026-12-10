#include "pch.h"
#include "FxWnd.h"
#include "Net.h"
#include "Sling.h"
#include "resource.h"

#define FX_TIMER   1
#define FX_KEY     RGB(1, 2, 3)
#define FX_MARGIN  200
#define MAX_SPARKS 2600

static double Rnd() { return rand() / (double)RAND_MAX; }
static double Gauss() { return (Rnd() + Rnd() + Rnd() - 1.5) * 0.8165; }   // 대략 표준편차 1
static double Ease(double t) { if (t < 0) t = 0; if (t > 1) t = 1; return t * t * (3 - 2 * t); }

BEGIN_MESSAGE_MAP(CFxWnd, CWnd)
	ON_WM_TIMER()
END_MESSAGE_MAP()

CFxWnd::CFxWnd()
	: mOwner(NULL), mPhase(FX_IDLE), mSessionId(0), mRadius(0), mViewOnly(FALSE), mRingAlpha(0), mRingAngle(0),
	  mLastTick(0), mPhaseStart(0), mPhaseDur(1000), mWaitingStart(FALSE), mAreaReset(FALSE), mRefusing(FALSE), mVisible(FALSE),
	  mStrangeFlip(FALSE), mStrangeAlpha(0), mBob(0)
{
	srand((unsigned)time(NULL));
	mArea.SetRectEmpty();
	mTrailBox.SetRectEmpty();
}

CFxWnd::~CFxWnd() {}

BOOL CFxWnd::CreateFx()
{
	mScreen.left = ::GetSystemMetrics(SM_XVIRTUALSCREEN);
	mScreen.top = ::GetSystemMetrics(SM_YVIRTUALSCREEN);
	mScreen.right = mScreen.left + ::GetSystemMetrics(SM_CXVIRTUALSCREEN);
	mScreen.bottom = mScreen.top + ::GetSystemMetrics(SM_CYVIRTUALSCREEN);
	LPCWSTR cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
	DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
	if (!CreateEx(ex, cls, L"SlingFx", WS_POPUP, mScreen.left, mScreen.top, 64, 64, NULL, NULL))
		return FALSE;
	ReloadCharacter();
	mStrange.Build(240);
	return TRUE;
}

// 캐릭터 그림: %APPDATA%\Sling\strange.png 가 있으면 그것, 없으면 실행 파일 옆 strange.png, 둘 다 없으면 그려 둔 마법사
void CFxWnd::ReloadCharacter()
{
	CString ini = theApp.IniPath();
	CString dir = ini.Left(ini.ReverseFind(L'\\'));
	double hx = ::GetPrivateProfileInt(L"strange", L"hand_x", 95, ini) / 100.0;
	double hy = ::GetPrivateProfileInt(L"strange", L"hand_y", 42, ini) / 100.0;
	CString cands[2];
	cands[0] = dir + L"\\strange.png";
	WCHAR exe[MAX_PATH] = L"";
	::GetModuleFileName(NULL, exe, MAX_PATH);
	::PathRemoveFileSpec(exe);
	cands[1] = CString(exe) + L"\\strange.png";
	BOOL loaded = FALSE;
	for (int i = 0; i < 2 && !loaded; i++)
		if (::PathFileExists(cands[i]) && mStrange.LoadFile(cands[i], hx, hy)) loaded = TRUE;
	// 없으면 exe 에 넣어 둔 픽셀 마법사 (앞을 보고 서 있고, 오른손 주먹이 78%, 80% 자리)
	if (!loaded)
	{
		int ihx = ::GetPrivateProfileInt(L"strange", L"hand_x", -1, ini), ihy = ::GetPrivateProfileInt(L"strange", L"hand_y", -1, ini);
		mStrange.LoadFromResource(IDR_STRANGE_PNG, ihx < 0 ? 0.78 : ihx / 100.0, ihy < 0 ? 0.80 : ihy / 100.0);
	}
	mStrange.Build(240);
}

COLORREF CFxWnd::RingColor(int kind) const
{
	if (mRefusing) return kind == 0 ? RGB(255, 170, 170) : (kind == 1 ? COLOR_REFUSE : RGB(140, 20, 20));
	if (mViewOnly) return kind == 0 ? RGB(220, 240, 255) : (kind == 1 ? COLOR_ASTRAL : RGB(40, 90, 200));
	return kind == 0 ? RGB(255, 240, 190) : (kind == 1 ? RGB(255, 150, 40) : RGB(230, 70, 15));
}

// 마법사 자리: 포탈 왼쪽 바깥, 뻗은 손이 고리 높이에 오게. 왼쪽이 좁으면 오른쪽에 서서 왼쪽을 본다
void CFxWnd::PlaceStrange()
{
	int h = 110;   // 화면을 돌아다니는 펫과 같은 키 (펫이 포탈로 와서 선 것처럼 보이게)
	mStrange.Build(h);
	int w = mStrange.W();
	CPoint hand = mStrange.HandTip();
	int gap = 10;
	int leftX = mCenter.x - mRadius - gap - w;
	if (leftX >= mScreen.left + 8)
	{
		mStrangeFlip = FALSE;
		mStrangePos = CPoint(leftX, mCenter.y - hand.y + (int)(mRadius * 0.05));
	}
	else
	{
		mStrangeFlip = TRUE;
		mStrangePos = CPoint(mCenter.x + mRadius + gap, mCenter.y - hand.y + (int)(mRadius * 0.05));
	}
	if (mStrangePos.y + mStrange.H() > mScreen.bottom) mStrangePos.y = mScreen.bottom - mStrange.H();
	if (mStrangePos.y < mScreen.top) mStrangePos.y = mScreen.top;
}

void CFxWnd::UpdateArea()
{
	CRect a;
	switch (mPhase)
	{
	case FX_TRAIL:
		a = mTrailBox;
		a.InflateRect(FX_MARGIN, FX_MARGIN);
		break;
	case FX_FOLD:
	case FX_UNFOLD:
		a = CRect(mCenter.x - mRadius, mCenter.y - mRadius, mCenter.x + mRadius, mCenter.y + mRadius);
		a.InflateRect(FX_MARGIN, FX_MARGIN);
		{
			CRect w = mWinRect;
			w.InflateRect(40, 40);
			a.UnionRect(&a, &w);
		}
		break;
	default:
		a = CRect(mCenter.x - mRadius, mCenter.y - mRadius, mCenter.x + mRadius, mCenter.y + mRadius);
		a.InflateRect(FX_MARGIN + 40, FX_MARGIN + 40);
		if (!mTrailBox.IsRectEmpty()) { CRect t = mTrailBox; t.InflateRect(FX_MARGIN, FX_MARGIN); a.UnionRect(&a, &t); }
		break;
	}
	if (mPhase != FX_TRAIL && mStrangeAlpha > 0.01)
	{
		CRect s(mStrangePos, CSize(mStrange.W(), mStrange.H()));
		s.InflateRect(30, 30);
		a.UnionRect(&a, &s);
	}
	a.IntersectRect(&a, &mScreen);
	if (a.Width() < 8 || a.Height() < 8) a = CRect(mScreen.left, mScreen.top, mScreen.left + 8, mScreen.top + 8);
	if (!mArea.IsRectEmpty() && mPhase != FX_IDLE && !mAreaReset) a.UnionRect(&a, &mArea);
	mAreaReset = FALSE;
	if (a != mArea)
	{
		mArea = a;
		mBuf.Create(mArea.Width(), mArea.Height());
		mDib.Create(mArea.Width(), mArea.Height());
		mShardLayer.Create(mArea.Width(), mArea.Height());
	}
}

void CFxWnd::EnsureVisible()
{
	if (!mVisible)
	{
		mVisible = TRUE;
		mLastTick = CNet::NowMs();
		SetTimer(FX_TIMER, 33, NULL);        // 30fps: CPU 로 그리기엔 이 정도가 매끄럽고 가볍다
		ShowWindow(SW_SHOWNOACTIVATE);
	}
}

void CFxWnd::Hide()
{
	KillTimer(FX_TIMER);
	mVisible = FALSE;
	mSparks.clear();
	mTrail.clear();
	mTrailBox.SetRectEmpty();
	mPhase = FX_IDLE;
	mArea.SetRectEmpty();
	mRefusing = FALSE;
	mStrangeAlpha = 0;
	ClearPeek();
	ShowWindow(SW_HIDE);
}

void CFxWnd::Emit(double x, double y, double vx, double vy, double life, double size, int hot, int streak)
{
	if (mSparks.size() >= MAX_SPARKS) return;
	Spark s;
	s.x = s.px = x; s.y = s.py = y; s.vx = vx; s.vy = vy; s.life = s.maxLife = life; s.size = size; s.hot = hot; s.streak = streak;
	mSparks.push_back(s);
}

void CFxWnd::AddTrailPoint(CPoint pt)
{
	if (mPhase == FX_IDLE || mPhase == FX_CLOSE)
	{
		mPhase = FX_TRAIL;
		mTrail.clear();
		mTrailBox = CRect(pt, pt);
		mAreaReset = TRUE;
		mRefusing = FALSE;
		mViewOnly = FALSE;
	}
	if (mPhase != FX_TRAIL) return;
	EnsureVisible();
	if (!mTrail.empty())
	{
		double px = mTrail.back().x, py = mTrail.back().y;
		double dx = pt.x - px, dy = pt.y - py;
		double d = sqrt(dx * dx + dy * dy);
		int n = (int)(d / 4) + 1;
		// 손끝이 지나간 자리에 불티: 진행 방향으로 길게 튀는 것 + 사방으로 짧게 튀는 것
		for (int i = 0; i < n; i++)
		{
			double t = (i + 1.0) / n;
			double ex = px + dx * t, ey = py + dy * t;
			double dir = atan2(dy, dx);
			Emit(ex, ey, cos(dir + (Rnd() - 0.5) * 0.6) * (80 + Rnd() * 160), sin(dir + (Rnd() - 0.5) * 0.6) * (80 + Rnd() * 160), 250 + Rnd() * 350, 1.2 + Rnd() * 1.5, Rnd() < 0.5, 1);
			for (int k = 0; k < 2; k++)
			{
				double a = Rnd() * 6.2831853, sp = 10 + Rnd() * 50;
				Emit(ex + (Rnd() - 0.5) * 3, ey + (Rnd() - 0.5) * 3, cos(a) * sp, sin(a) * sp - 15, 200 + Rnd() * 300, 1.0 + Rnd() * 1.6, Rnd() < 0.35, 0);
			}
		}
	}
	mTrail.push_back(pt);
	if (pt.x < mTrailBox.left) mTrailBox.left = pt.x;
	if (pt.x > mTrailBox.right) mTrailBox.right = pt.x;
	if (pt.y < mTrailBox.top) mTrailBox.top = pt.y;
	if (pt.y > mTrailBox.bottom) mTrailBox.bottom = pt.y;
}

void CFxWnd::CancelTrail()
{
	if (mPhase == FX_TRAIL) { mPhase = FX_CLOSE; mRingAlpha = 0; mRadius = 0; mPhaseStart = CNet::NowMs(); mPhaseDur = 300; mTrail.clear(); }
}

void CFxWnd::OpenPortal(CPoint center, int radius, BOOL viewOnly)
{
	mCenter = center;
	mRadius = radius;
	mViewOnly = viewOnly;
	mRefusing = FALSE;
	mRingAlpha = 1.0;
	mTrail.clear();
	mPhase = FX_PORTAL;
	mAreaReset = TRUE;
	// 포탈 옆 마법사는 이제 안 나온다 (화면 아래 펫이 설명을 맡는다)
	EnsureVisible();
	// 열리는 순간: 고리에서 불티가 한 번 흩어진다 (그 뒤로는 조용히 타오른다)
	for (int i = 0; i < 90; i++)
	{
		double a = Rnd() * 6.2831853, sp = 100 + Rnd() * 220;
		double tx = -sin(a), ty = cos(a);
		Emit(center.x + cos(a) * radius, center.y + sin(a) * radius, tx * sp + cos(a) * sp * 0.3, ty * sp + sin(a) * sp * 0.3,
		     400 + Rnd() * 600, 1.2 + Rnd() * 1.6, Rnd() < 0.5, 1);
	}
}

void CFxWnd::ClosePortal()
{
	if (mPhase == FX_IDLE) return;
	mPhase = FX_CLOSE;
	mPhaseStart = CNet::NowMs();
	mPhaseDur = 450;
}

void CFxWnd::Burst(CPoint center, int radius)
{
	mCenter = center;
	mRadius = radius;
	mRingAlpha = 1.0;
	mRefusing = FALSE;
	mPhase = FX_CLOSE;
	mPhaseStart = CNet::NowMs();
	mPhaseDur = 700;
	mAreaReset = TRUE;
	mTrailBox.SetRectEmpty();
	mStrangeAlpha = 0;
	EnsureVisible();
	for (int i = 0; i < 260; i++)
	{
		double a = Rnd() * 6.2831853, sp = 60 + Rnd() * 240;
		Emit(center.x + cos(a) * radius, center.y + sin(a) * radius, cos(a) * sp - sin(a) * sp * 0.5, sin(a) * sp + cos(a) * sp * 0.5, 300 + Rnd() * 600, 1.2 + Rnd() * 2, Rnd() < 0.5, 1);
	}
}

void CFxWnd::Refuse(CPoint center, int radius)
{
	mCenter = center;
	mRadius = radius;
	mRingAlpha = 1.0;
	mRefusing = TRUE;
	mViewOnly = FALSE;
	mPhase = FX_CLOSE;
	mPhaseStart = CNet::NowMs();
	mPhaseDur = 900;
	mAreaReset = TRUE;
	mTrailBox.SetRectEmpty();
	mStrangeAlpha = 0;
	EnsureVisible();
	for (int i = 0; i < 300; i++)
	{
		double a = Rnd() * 6.2831853, sp = 60 + Rnd() * 260;
		Emit(center.x + cos(a) * radius, center.y + sin(a) * radius, cos(a) * sp, sin(a) * sp, 300 + Rnd() * 600, 1.2 + Rnd() * 2, 0, 1);
	}
}

void CFxWnd::SetPeek(const CPixels& desktop) { if (desktop.IsOk()) mPeek = desktop; }
void CFxWnd::ClearPeek() { mPeek.w = mPeek.h = 0; mPeek.bgra.clear(); }

void CFxWnd::SetSnapshot(const CPixels& snapshot)
{
	if (!snapshot.IsOk()) return;
	mSnap.Create(snapshot.w, snapshot.h);
	mSnap.CopyFrom(snapshot);
}

void CFxWnd::StartFold(int sessionId, const CPixels& snapshot, const CRect& from, CPoint center, int radius, LONGLONG startMs)
{
	mSessionId = sessionId;
	SetSnapshot(snapshot);
	mWinRect = from;
	mCenter = center;
	mRadius = radius;
	mRingAlpha = 1.0;
	mPhase = FX_FOLD;
	mPhaseStart = startMs;
	mPhaseDur = 1000;
	mWaitingStart = TRUE;
	mAreaReset = TRUE;
	mTrailBox.SetRectEmpty();
	EnsureVisible();
}

void CFxWnd::StartUnfold(int sessionId, const CPixels& snapshot, const CRect& to, CPoint center, int radius, LONGLONG startMs)
{
	mSessionId = sessionId;
	if (snapshot.IsOk()) SetSnapshot(snapshot);
	else
	{
		mSnap.Create(to.Width(), to.Height());
		DWORD* b = mSnap.Bits();
		for (int i = 0; i < to.Width() * to.Height(); i++) b[i] = 0xFF202020;
	}
	mWinRect = to;
	mCenter = center;
	mRadius = radius;
	mRingAlpha = 1.0;
	mPhase = FX_UNFOLD;
	mPhaseStart = startMs;
	mPhaseDur = 1000;
	mWaitingStart = TRUE;
	mAreaReset = TRUE;
	mTrailBox.SetRectEmpty();
	EnsureVisible();
}

void CFxWnd::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent != FX_TIMER) { CWnd::OnTimer(nIDEvent); return; }
	LONGLONG now = CNet::NowMs();
	double dt = (double)(now - mLastTick);
	if (dt > 100) dt = 100;
	mLastTick = now;
	mRingAngle += dt * 0.012;          // 발화점이 1초에 두 바퀴쯤
	mBob += dt * 0.004;
	StepSparks(dt);

	// 마법사는 포탈이 열려 있는 동안 스르륵 나타나고 닫히면 사라진다
	BOOL wantStrange = (mPhase == FX_PORTAL || mPhase == FX_FOLD || mPhase == FX_UNFOLD);
	if (mStrangeAlpha > 0)
	{
		if (wantStrange) { mStrangeAlpha += dt / 350.0; if (mStrangeAlpha > 1) mStrangeAlpha = 1; }
		else { mStrangeAlpha -= dt / 450.0; if (mStrangeAlpha < 0) mStrangeAlpha = 0; }
	}

	switch (mPhase)
	{
	case FX_TRAIL:
		break;
	case FX_PORTAL:
		EmitRing(dt, 1.0);
		break;
	case FX_FOLD:
	case FX_UNFOLD:
		if (now >= mPhaseStart) mWaitingStart = FALSE;
		EmitRing(dt, 0.8);
		if (!mWaitingStart && now >= mPhaseStart + mPhaseDur)
		{
			int done = mPhase;
			mPhase = FX_CLOSE;
			mPhaseStart = now;
			mPhaseDur = 500;
			if (mOwner) ::PostMessage(mOwner, WM_FX_DONE, (WPARAM)mSessionId, (LPARAM)done);
		}
		break;
	case FX_CLOSE:
		{
			double t = (double)(now - mPhaseStart) / mPhaseDur;
			if (t > 1) t = 1;
			mRingAlpha = 1.0 - t;
			if (mRadius > 0) EmitRing(dt, 0.5 * (1.0 - t));
			if (t >= 1 && mSparks.empty() && mStrangeAlpha <= 0) { Hide(); return; }
		}
		break;
	default:
		if (mSparks.empty()) { Hide(); return; }
	}
	Render();
}

// 고리에서 불티를 쏟아낸다. 영화 속 슬링 링처럼 고리가 돌면서 접선 방향으로 불티가 튕겨 나가고, 무게 때문에 아래로 휜다
void CFxWnd::EmitRing(double dtMs, double rate)
{
	if (mRadius <= 0) return;
	double want = dtMs * (0.10 + mRadius * 0.00025) * rate;
	int m = (int)want;
	if (Rnd() < want - m) m++;
	for (int i = 0; i < m; i++)
	{
		double aa = Rnd() * 6.2831853;
		double r = mRadius + Gauss() * 2.0;
		double tx = -sin(aa), ty = cos(aa);            // 시계 방향 접선 (고리가 도는 방향)
		double sp = 140 + Rnd() * 320;
		double out = 20 + Rnd() * 110;                 // 바깥으로 살짝 벌어진다
		Emit(mCenter.x + cos(aa) * r, mCenter.y + sin(aa) * r, tx * sp + cos(aa) * out, ty * sp + sin(aa) * out,
		     250 + Rnd() * 550, 0.8 + Rnd() * 1.2, Rnd() < 0.45, 1);
	}
	// 아래쪽 고리에서는 불티가 더 흘러내린다
	double drip = dtMs * 0.03 * rate;
	int d = (int)drip;
	if (Rnd() < drip - d) d++;
	for (int i = 0; i < d; i++)
	{
		double aa = 3.1415926 * (0.15 + Rnd() * 0.7);   // 아래 반원
		Emit(mCenter.x + cos(aa) * mRadius, mCenter.y + sin(aa) * mRadius, Gauss() * 40, 40 + Rnd() * 80,
		     500 + Rnd() * 500, 0.7 + Rnd() * 0.8, FALSE, 1);
	}
	// 마법사 손끝에서 고리 쪽으로 불티
	if (mStrangeAlpha > 0.3)
	{
		CPoint hand = mStrange.HandTip();
		double hx = mStrangePos.x + (mStrangeFlip ? mStrange.W() - hand.x : hand.x), hy = mStrangePos.y + hand.y;
		double wantHand = dtMs * 0.008 * rate;
		int k = (int)wantHand;
		if (Rnd() < wantHand - k) k++;
		for (int i = 0; i < k; i++)
		{
			double dir = atan2(mCenter.y - hy, mCenter.x - hx) + Gauss() * 0.25;
			double sp = 90 + Rnd() * 160;
			Emit(hx + Gauss() * 3, hy + Gauss() * 3, cos(dir) * sp, sin(dir) * sp, 300 + Rnd() * 400, 0.9 + Rnd() * 1.2, Rnd() < 0.5, 1);
		}
	}
}

void CFxWnd::StepSparks(double dtMs)
{
	double dt = dtMs / 1000.0;
	size_t w = 0;
	for (size_t i = 0; i < mSparks.size(); i++)
	{
		Spark& s = mSparks[i];
		s.life -= dtMs;
		if (s.life <= 0) continue;
		s.px = s.x; s.py = s.y;
		s.x += s.vx * dt;
		s.y += s.vy * dt;
		s.vy += 260 * dt;               // 불티는 제법 떨어진다
		double drag = s.streak ? 0.975 : 0.985;
		s.vx *= drag; s.vy *= drag;
		// 가끔 둘로 갈라진다 (영화의 불티처럼)
		if (s.streak && Rnd() < 0.004 && mSparks.size() < MAX_SPARKS - 1)
		{
			Spark c = s; c.vx += Gauss() * 60; c.vy += Gauss() * 60; c.size *= 0.7; c.life *= 0.6;
			mSparks[w++] = s;
			s = c;
		}
		mSparks[w++] = s;
	}
	mSparks.resize(w);
}

void CFxWnd::DrawSparks()
{
	double ox = mArea.left, oy = mArea.top;
	COLORREF hot = RingColor(0), fire = RingColor(1), ember = RingColor(2);
	for (size_t i = 0; i < mSparks.size(); i++)
	{
		const Spark& s = mSparks[i];
		double k = s.life / s.maxLife;         // 1 -> 0
		COLORREF c = k > 0.55 ? (s.hot ? hot : fire) : (k > 0.25 ? fire : ember);
		int alpha = (int)(255 * (k < 0.3 ? k / 0.3 : 1.0));
		int r = (int)(s.size * (0.7 + 0.5 * k) + 0.5);
		if (r < 1) r = 1;
		if (s.streak)
		{
			// 움직인 만큼 꼬리를 그린다 (움직임 번짐)
			AddGlowLine(mBuf, s.px - ox, s.py - oy, s.x - ox, s.y - oy, r, c, alpha * 2 / 3);
			if (s.hot && k > 0.5) AddGlow(mBuf, (int)(s.x - ox), (int)(s.y - oy), r + 1, hot, alpha / 2);
		}
		else
			AddGlow(mBuf, (int)(s.x - ox), (int)(s.y - oy), r + 1, c, alpha);
	}
}

void CFxWnd::DrawPortalDisc(double alphaScale)
{
	if (alphaScale <= 0.01 || mRadius <= 0) return;
	double cx = mCenter.x - mArea.left, cy = mCenter.y - mArea.top;
	COLORREF inner = mViewOnly ? RGB(20, 40, 80) : RGB(28, 14, 8);
	BOOL peek = mPeek.IsOk() && mPhase == FX_PORTAL;
	// 들여다보기가 있으면 속은 또렷하게 (영화처럼 건너편이 보인다), 없으면 어두운 포탈 속
	FillSoftDisc(mBuf, cx, cy, mRadius * 0.98, inner, (int)((peek ? 70 : 185) * alphaScale), FALSE);
	if (!peek) return;
	double r = mRadius * 0.96;
	int x0 = (int)(cx - r), x1 = (int)(cx + r), y0 = (int)(cy - r), y1 = (int)(cy + r);
	double scale = max(2.0 * r / mPeek.w, 2.0 * r / mPeek.h);
	double pw = mPeek.w * scale, ph = mPeek.h * scale;
	double px0 = cx - pw / 2, py0 = cy - ph / 2;
	for (int y = y0; y <= y1; y++)
	{
		if (y < 0 || y >= mBuf.h) continue;
		for (int x = x0; x <= x1; x++)
		{
			if (x < 0 || x >= mBuf.w) continue;
			double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
			double d = sqrt(dx * dx + dy * dy) / r;
			if (d >= 1.0) continue;
			int sx = (int)((x - px0) / scale), sy = (int)((y - py0) / scale);
			if (sx < 0 || sy < 0 || sx >= mPeek.w || sy >= mPeek.h) continue;
			const BYTE* s = mPeek.Row(sy) + sx * 4;
			int a = (int)(alphaScale * (d > 0.9 ? 235 * (1.0 - d) / 0.1 : 235));
			BlendOver(mBuf, x, y, RGB(s[2], s[1], s[0]), a);
		}
	}
}

// 고리: 주황빛 번짐 위에 흰빛에 가까운 가는 심, 그 위를 서로 다른 빠르기로 도는 짧은 불꽃 호들이 겹친다.
// 호들이 반지름을 조금씩 벗어나 있어서 고리가 매끈한 선이 아니라 불티가 엉켜 도는 띠로 보인다
void CFxWnd::DrawRing(double alphaScale)
{
	if (alphaScale <= 0.01 || mRadius <= 0) return;
	double cx = mCenter.x - mArea.left, cy = mCenter.y - mArea.top;
	COLORREF hot = RingColor(0), fire = RingColor(1), ember = RingColor(2);
	double band = max(3.0, mRadius * 0.022);
	double t = mRingAngle;
	// 1) 바깥 번짐
	int halo = (int)(mRadius * 0.12) + 24;
	for (int i = 0; i < halo; i++)
	{
		double a = i * 6.2831853 / halo;
		AddGlow(mBuf, (int)(cx + cos(a) * mRadius), (int)(cy + sin(a) * mRadius), (int)(band * 6), ember, (int)(18 * alphaScale));
	}
	// 2) 몸통과 심
	int steps = (int)(mRadius * 1.3) + 120;
	for (int i = 0; i < steps; i++)
	{
		double a = i * 6.2831853 / steps;
		double flick = 0.75 + 0.25 * sin(a * 23 + t * 3.1) * sin(a * 7 - t * 1.9);
		int x = (int)(cx + cos(a) * mRadius), y = (int)(cy + sin(a) * mRadius);
		AddGlow(mBuf, x, y, (int)(band * 2.2), fire, (int)(55 * flick * alphaScale));
		AddGlow(mBuf, x, y, (int)(band * 0.9) + 1, hot, (int)(170 * flick * alphaScale));
	}
	// 두 겹의 회전하는 눈금과 마름모 문양. 보기 전용 포탈은 청색 팔레트를 그대로 쓴다.
	for (int i = 0; i < 36; ++i)
	{
		double a = i * 6.2831853 / 36 - t * 0.19;
		double outer = mRadius - band * 2.7;
		double inner = outer - band * (i % 3 == 0 ? 2.3 : 1.0);
		AddGlowLine(mBuf, cx + cos(a) * inner, cy + sin(a) * inner,
		            cx + cos(a) * outer, cy + sin(a) * outer,
		            1, fire, (int)(110 * alphaScale));
		if (i % 3 != 0) continue;
		double mid = mRadius - band * 6.0;
		double wing = band / mRadius;
		AddGlowLine(mBuf, cx + cos(a - wing) * mid, cy + sin(a - wing) * mid,
		            cx + cos(a) * (mid - band), cy + sin(a) * (mid - band),
		            1, hot, (int)(100 * alphaScale));
		AddGlowLine(mBuf, cx + cos(a) * (mid - band), cy + sin(a) * (mid - band),
		            cx + cos(a + wing) * mid, cy + sin(a + wing) * mid,
		            1, hot, (int)(100 * alphaScale));
	}
	// 3) 도는 불꽃 호: 각자 반지름·빠르기·길이가 다르다
	int arcs = 70 + (int)(mRadius * 0.15);
	for (int k = 0; k < arcs; k++)
	{
		double seed = k * 2.39996;                          // 황금각으로 흩어 놓기
		double speed = 0.55 + 0.45 * sin(k * 1.7);          // 0.1 ~ 1.0
		double a0 = seed + t * speed;
		double len = (0.10 + 0.14 * (0.5 + 0.5 * sin(k * 3.3))) * (1.0 + 60.0 / mRadius);
		double rr = mRadius + band * 1.6 * sin(k * 5.1 + t * 0.7);
		int seg = 6;
		COLORREF c = (k % 3 == 0) ? hot : fire;
		int alpha = (int)((k % 3 == 0 ? 150 : 110) * alphaScale);
		for (int j = 0; j < seg; j++)
		{
			double b0 = a0 + len * j / seg, b1 = a0 + len * (j + 1) / seg;
			double fade = (double)(j + 1) / seg;                // 머리 쪽이 밝다
			double r0 = rr + band * 0.6 * j / seg, r1 = rr + band * 0.6 * (j + 1) / seg;
			AddGlowLine(mBuf, cx + cos(b0) * r0, cy + sin(b0) * r0, cx + cos(b1) * r1, cy + sin(b1) * r1,
			            1, c, (int)(alpha * fade));
		}
	}
}

void CFxWnd::DrawShards(double t, BOOL reverse)
{
	if (mSnap.W() <= 0) return;
	if (reverse) t = 1.0 - t;
	mShardLayer.FillKey(FX_KEY);
	CDC& dc = mShardLayer.DC();
	int cell = 48;
	int nx = (mSnap.W() + cell - 1) / cell, ny = (mSnap.H() + cell - 1) / cell;
	double cx = mCenter.x - mArea.left, cy = mCenter.y - mArea.top;
	double ox = mWinRect.left - mArea.left, oy = mWinRect.top - mArea.top;
	double maxD = sqrt((double)mWinRect.Width() * mWinRect.Width() + (double)mWinRect.Height() * mWinRect.Height()) + 1;
	for (int j = 0; j < ny; j++)
	{
		for (int i = 0; i < nx; i++)
		{
			int sx = i * cell, sy = j * cell;
			int sw = min(cell, mSnap.W() - sx), sh = min(cell, mSnap.H() - sy);
			double scx = ox + sx + sw / 2.0, scy = oy + sy + sh / 2.0;
			double d = sqrt((scx - cx) * (scx - cx) + (scy - cy) * (scy - cy)) / maxD;
			double delay = (1.0 - d) * 0.45;
			double u = (t - delay) / 0.55;
			if (u < 0) u = 0; if (u > 1) u = 1;
			double e = Ease(u);
			double px = scx + (cx - scx) * e, py = scy + (cy - scy) * e;
			double scale = 1.0 - e * 0.97;
			if (scale < 0.03) continue;
			double ang = e * 3.14159265 * ((i + j) % 2 ? 1 : -1) * 0.8;
			double hw = sw / 2.0 * scale, hh = sh / 2.0 * scale;
			double ca = cos(ang), sa = sin(ang);
			POINT pts[3];
			pts[0].x = (LONG)(px + (-hw) * ca - (-hh) * sa); pts[0].y = (LONG)(py + (-hw) * sa + (-hh) * ca);
			pts[1].x = (LONG)(px + (hw) * ca - (-hh) * sa);  pts[1].y = (LONG)(py + (hw) * sa + (-hh) * ca);
			pts[2].x = (LONG)(px + (-hw) * ca - (hh) * sa);  pts[2].y = (LONG)(py + (-hw) * sa + (hh) * ca);
			::PlgBlt(dc.m_hDC, pts, mSnap.DC().m_hDC, sx, sy, sw, sh, NULL, 0, 0);
		}
	}
	::GdiFlush();
	DWORD k = (GetRValue(FX_KEY) << 16) | (GetGValue(FX_KEY) << 8) | GetBValue(FX_KEY);
	DWORD* src = mShardLayer.Bits();
	DWORD* dst = (DWORD*)&mBuf.bgra[0];
	int n = mBuf.w * mBuf.h;
	for (int i = 0; i < n; i++)
		if ((src[i] & 0x00FFFFFF) != k) dst[i] = src[i] | 0xFF000000;
}

void CFxWnd::DrawStrange(double alphaScale)
{
	if (mStrangeAlpha <= 0.01 || !mStrange.Image().IsOk()) return;
	int a = (int)(255 * mStrangeAlpha * alphaScale);
	int bob = (int)(sin(mBob) * 3);
	int x = mStrangePos.x - mArea.left, y = mStrangePos.y - mArea.top + bob;
	// 발밑 불빛 (포탈 빛이 비친다)
	CPoint hand = mStrange.HandTip();
	int hx = x + (mStrangeFlip ? mStrange.W() - hand.x : hand.x), hy = y + hand.y;
	AddGlow(mBuf, hx, hy, 26, RingColor(1), (int)(60 * mStrangeAlpha * alphaScale));
	BlitOver(mBuf, mStrange.Image(), x, y, a, mStrangeFlip);
	AddGlow(mBuf, hx, hy, 9, RingColor(0), (int)(150 * mStrangeAlpha * alphaScale));
}

void CFxWnd::Render()
{
	UpdateArea();
	mBuf.Clear();
	LONGLONG now = CNet::NowMs();
	switch (mPhase)
	{
	case FX_PORTAL:
		DrawPortalDisc(1.0);
		DrawStrange(1.0);
		DrawRing(1.0);
		break;
	case FX_FOLD:
	case FX_UNFOLD:
		{
			double t = mWaitingStart ? 0 : (double)(now - mPhaseStart) / mPhaseDur;
			if (t > 1) t = 1;
			DrawPortalDisc(1.0);
			DrawStrange(1.0);
			DrawShards(t, mPhase == FX_UNFOLD);
			DrawRing(1.0);
		}
		break;
	case FX_CLOSE:
		DrawStrange(1.0);
		DrawRing(mRingAlpha);
		break;
	default:
		break;
	}
	DrawSparks();
	mDib.CopyFrom(mBuf);
	mDib.Present(m_hWnd, mArea.left, mArea.top);
}
