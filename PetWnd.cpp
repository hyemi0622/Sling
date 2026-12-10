#include "pch.h"
#include "Sling.h"
#include "PetWnd.h"
#include "resource.h"

#define TIMER_PET   1
#define PET_H       110       // 펫 키 (픽셀)
#define BUBBLE_MAXW 290       // 말풍선 최대 너비
#define WALK_SPEED  42.0      // 1초에 걷는 거리

static double PRnd() { return rand() / (double)RAND_MAX; }

// 가만히 있다가 혼자 하는 말
static const WCHAR* kChat[] = {
	L"창 둘레에 오른쪽 버튼으로 원을 그려 보세요",
	L"두 바퀴 돌리면 보기만, 세 바퀴면 파일 포탈!",
	L"오늘도 수련 중이에요",
	L"망토가 자꾸 펄럭여요",
	L"차원 너머로 창 하나 보내 볼까요?",
	L"오래 앉아 있었죠? 기지개 한 번!",
	L"더블클릭하면 슬링 창이 열려요",
	L"물 한 잔 마시고 와요",
	L"포탈 열 준비 끝!",
	L"저를 끌어서 옮겨 볼래요?",
};
// 클릭했을 때
static const WCHAR* kPoke[] = {
	L"앗, 간지러워요",
	L"부르셨어요?",
	L"마법 쓰는 중이에요!",
	L"원 하나 그려 주세요. 바로 열어 드릴게요",
	L"헤헤",
};

BEGIN_MESSAGE_MAP(CPetWnd, CWnd)
	ON_WM_TIMER()
	ON_WM_MOUSEACTIVATE()
	ON_WM_LBUTTONDOWN()
	ON_WM_MOUSEMOVE()
	ON_WM_LBUTTONUP()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_RBUTTONUP()
END_MESSAGE_MAP()

CPetWnd::CPetWnd()
	: mOwner(NULL), mFx(NULL), mOn(FALSE), mWinW(BUBBLE_MAXW + 30), mWinH(PET_H + 120),
	  mX(0), mY(0), mVx(0), mVy(0), mState(PET_IDLE), mStateUntil(0), mWalkPhase(0), mFaceLeft(FALSE),
	  mSayUntil(0), mNextChat(0), mLastTick(0), mMoved(FALSE), mHidden(FALSE), mOne(NULL), mOnly(TRUE), mAtPortal(FALSE)
{
}

CPetWnd::~CPetWnd() { if (mOne) ::CloseHandle(mOne); }

BOOL CPetWnd::CreatePet(HWND owner, CFxWnd* fx)
{
	mOwner = owner;
	mFx = fx;
	mOne = ::CreateMutex(NULL, TRUE, L"Local\\SlingPetOne");
	mOnly = ::GetLastError() != ERROR_ALREADY_EXISTS;
	mFront.LoadFromResource(IDR_STRANGE_PNG, 0.5, 0.5);
	mSide.LoadFromResource(IDR_STRANGE_SIDE_PNG, 0.5, 0.5);
	mFront.Build(PET_H);
	mSide.Build(PET_H);
	CString cls = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(NULL, IDC_HAND));
	DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
	if (!CreateEx(ex, cls, L"SlingPet", WS_POPUP, 0, 0, mWinW, mWinH, NULL, NULL))
		return FALSE;
	mDib.Create(mWinW, mWinH);
	// 처음 자리: 주 화면 작업 영역 오른쪽 아래
	CRect wa;
	::SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
	mX = wa.right - 220;
	mY = wa.bottom;
	return TRUE;
}

void CPetWnd::SetOn(BOOL on)
{
	if (!m_hWnd || on == mOn || !mOnly) return;
	mOn = on;
	if (on)
	{
		mLastTick = ::GetTickCount();
		mState = PET_IDLE;
		mStateUntil = mLastTick + 2500;
		mNextChat = mLastTick + 25000;
		CRect wa = WorkAreaAt(mX, mY - 10);
		mY = wa.bottom;
		ShowWindow(SW_SHOWNOACTIVATE);
		SetTimer(TIMER_PET, 33, NULL);
		Say(L"안녕하세요! 슬링 링 마법사예요");
	}
	else
	{
		KillTimer(TIMER_PET);
		ShowWindow(SW_HIDE);
	}
}

void CPetWnd::Say(const CString& text)
{
	if (!mOn || text.IsEmpty()) return;
	mSay = text;
	mSayUntil = ::GetTickCount() + 3000 + text.GetLength() * 110;
	// 말하는 동안에는 멈춰 서서 앞을 본다
	if (mState == PET_WALK) { mState = PET_IDLE; mStateUntil = mSayUntil; }
	// 포탈 연출 창보다 위에 (말풍선이 가려지지 않게)
	if (m_hWnd) SetWindowPos(&wndTopMost, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
	Render();
}

// 펫이 서 있는 곳의 모니터 작업 영역 (작업 표시줄을 뺀 부분)
CRect CPetWnd::WorkAreaAt(double x, double y) const
{
	POINT pt = { (LONG)x, (LONG)y };
	HMONITOR mon = ::MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
	MONITORINFO mi = { sizeof(mi) };
	::GetMonitorInfo(mon, &mi);
	return CRect(mi.rcWork);
}

void CPetWnd::PickNextMove()
{
	DWORD now = ::GetTickCount();
	if (PRnd() < 0.55)
	{
		mState = PET_WALK;
		mFaceLeft = PRnd() < 0.5;
		mVx = mFaceLeft ? -WALK_SPEED : WALK_SPEED;
		mStateUntil = now + 2500 + (DWORD)(PRnd() * 5000);
	}
	else
	{
		mState = PET_IDLE;
		mVx = 0;
		mStateUntil = now + 1500 + (DWORD)(PRnd() * 3500);
	}
}

void CPetWnd::RandomChat()
{
	int r = rand() % 14;
	CString s;
	if (r == 0)
	{
		CTime t = CTime::GetCurrentTime();
		int h = t.GetHour();
		s.Format(L"지금 %s %d시 %d분이에요", h < 12 ? L"오전" : L"오후", h % 12 == 0 ? 12 : h % 12, t.GetMinute());
	}
	else if (r == 1)
	{
		int n = mOwner ? (int)::SendMessage(mOwner, WM_PET_INFO, 0, 0) : 0;
		if (n > 0) s.Format(L"친구 컴퓨터 %d대와 이어져 있어요", n);
		else s = L"아직 이어진 친구 컴퓨터가 없어요";
	}
	else
		s = kChat[rand() % _countof(kChat)];
	Say(s);
}

void CPetWnd::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent != TIMER_PET) { CWnd::OnTimer(nIDEvent); return; }
	DWORD now = ::GetTickCount();
	double dt = (now - mLastTick) / 1000.0;
	if (dt > 0.1) dt = 0.1;
	mLastTick = now;

	CRect wa = WorkAreaAt(mX, mY - 10);
	double halfW = mFront.W() / 2.0;
	switch (mState)
	{
	case PET_WALK:
		mX += mVx * dt;
		mWalkPhase += dt * 9;
		if (mX < wa.left + halfW) { mX = wa.left + halfW; mVx = WALK_SPEED; mFaceLeft = FALSE; }
		if (mX > wa.right - halfW) { mX = wa.right - halfW; mVx = -WALK_SPEED; mFaceLeft = TRUE; }
		mY = wa.bottom;
		if (now > mStateUntil) PickNextMove();
		break;
	case PET_IDLE:
		mY = wa.bottom;
		if (now > mStateUntil && now > mSayUntil) PickNextMove();
		break;
	case PET_FALL:
		mVy += 1800 * dt;
		mY += mVy * dt;
		if (mY >= wa.bottom)
		{
			mY = wa.bottom;
			if (mVy > 350) { mVy = -mVy * 0.3; }         // 살짝 튄다
			else { mVy = 0; mState = PET_IDLE; mStateUntil = now + 1500; if (mSay.IsEmpty()) Say(L"휴, 착지!"); }
		}
		break;
	case PET_DRAG:
		break;
	}
	if (mSayUntil && now > mSayUntil) { mSay.Empty(); mSayUntil = 0; }
	if (now > mNextChat && mState != PET_DRAG && mSay.IsEmpty())
	{
		mNextChat = now + 30000 + (DWORD)(PRnd() * 30000);
		RandomChat();
	}
	Render();
}

void CPetWnd::Render()
{
	if (!m_hWnd || !mOn || mHidden) return;
	BOOL walking = mState == PET_WALK;
	const CStrangeSprite& sp = walking ? mSide : mFront;
	const CPixels& img = sp.Image();
	BOOL flip = walking && mFaceLeft;
	int bob = walking ? (int)(fabs(sin(mWalkPhase)) * 3) : 0;
	if (mState == PET_DRAG) bob = 0;

	DWORD* bits = mDib.Bits();
	memset(bits, 0, (size_t)mWinW * mWinH * 4);
	// 펫은 창 아래 가운데
	int ox = (mWinW - img.w) / 2, oy = mWinH - img.h - bob;
	for (int y = 0; y < img.h; y++)
	{
		int dy = oy + y;
		if (dy < 0 || dy >= mWinH) continue;
		const DWORD* src = (const DWORD*)img.Row(y);
		DWORD* dst = bits + (size_t)dy * mWinW;
		for (int x = 0; x < img.w; x++)
		{
			int dx = ox + x;
			if (dx < 0 || dx >= mWinW) continue;
			dst[dx] = src[flip ? img.w - 1 - x : x];
		}
	}
	// 말풍선
	if (!mSay.IsEmpty())
	{
		Gdiplus::Bitmap canvas(mWinW, mWinH, mWinW * 4, PixelFormat32bppPARGB, (BYTE*)bits);
		Gdiplus::Graphics g(&canvas);
		g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
		Gdiplus::Font font(L"맑은 고딕", 13.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
		Gdiplus::StringFormat fmt;
		fmt.SetAlignment(Gdiplus::StringAlignmentCenter);
		Gdiplus::RectF box;
		g.MeasureString(mSay, -1, &font, Gdiplus::RectF(0, 0, (Gdiplus::REAL)(BUBBLE_MAXW - 20), 200), &fmt, &box);
		float bw = box.Width + 20, bh = box.Height + 12;
		float bx = (mWinW - bw) / 2, by = (float)(oy - 10) - bh;
		if (by < 1) by = 1;
		Gdiplus::GraphicsPath path;
		float r = 8;
		path.AddArc(bx, by, r * 2, r * 2, 180, 90);
		path.AddArc(bx + bw - r * 2, by, r * 2, r * 2, 270, 90);
		path.AddArc(bx + bw - r * 2, by + bh - r * 2, r * 2, r * 2, 0, 90);
		// 아래쪽 꼬리 (펫 머리를 가리킨다)
		float tx = mWinW / 2.0f;
		path.AddLine(tx + 7, by + bh, tx, by + bh + 8);
		path.AddLine(tx, by + bh + 8, tx - 7, by + bh);
		path.AddArc(bx, by + bh - r * 2, r * 2, r * 2, 90, 90);
		path.CloseFigure();
		Gdiplus::SolidBrush bg(Gdiplus::Color(238, 24, 18, 18));
		Gdiplus::Pen edge(Gdiplus::Color(255, 232, 172, 104), 1.5f);
		g.FillPath(&bg, &path);
		g.DrawPath(&edge, &path);
		Gdiplus::SolidBrush ink(Gdiplus::Color(255, 250, 236, 214));
		g.DrawString(mSay, -1, &font, Gdiplus::RectF(bx + 10, by + 6, bw - 20, bh - 12), &fmt, &ink);
	}
	int wx = (int)(mX - mWinW / 2.0), wy = (int)(mY - mWinH);
	mDib.Present(m_hWnd, wx, wy);
}

int CPetWnd::OnMouseActivate(CWnd*, UINT, UINT) { return MA_NOACTIVATE; }

void CPetWnd::OnLButtonDown(UINT, CPoint point)
{
	ClientToScreen(&point);
	mDownPt = point;
	mDragOff = CPoint((int)mX - point.x, (int)mY - point.y);
	mMoved = FALSE;
	SetCapture();
}

void CPetWnd::OnMouseMove(UINT nFlags, CPoint point)
{
	if (GetCapture() != this || !(nFlags & MK_LBUTTON)) return;
	ClientToScreen(&point);
	if (!mMoved && abs(point.x - mDownPt.x) + abs(point.y - mDownPt.y) < 5) return;
	if (!mMoved) { mMoved = TRUE; mState = PET_DRAG; Say(L"으앗, 어디 가요?"); }
	mX = point.x + mDragOff.x;
	mY = point.y + mDragOff.y;
	Render();
}

void CPetWnd::OnLButtonUp(UINT, CPoint)
{
	if (GetCapture() == this) ReleaseCapture();
	if (mMoved)
	{
		mState = PET_FALL;
		mVy = 0;
		mSay.Empty(); mSayUntil = 0;
	}
	else
		Say(kPoke[rand() % _countof(kPoke)]);
}

void CPetWnd::OnLButtonDblClk(UINT, CPoint)
{
	if (mOwner) ::PostMessage(mOwner, WM_PET_OPEN, 0, 0);
	Say(L"슬링 창 열어 드렸어요");
}

void CPetWnd::OnRButtonUp(UINT, CPoint point)
{
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING, 1, L"말 걸기");
	menu.AppendMenu(MF_STRING, 2, L"슬링 창 열기");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, 3, L"펫 숨기기");
	ClientToScreen(&point);
	::SetForegroundWindow(m_hWnd);
	int cmd = menu.TrackPopupMenu(TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, this);
	if (cmd == 1) RandomChat();
	else if (cmd == 2 && mOwner) ::PostMessage(mOwner, WM_PET_OPEN, 0, 0);
	else if (cmd == 3 && mOwner) ::PostMessage(mOwner, WM_PET_OFF, 0, 0);
}
