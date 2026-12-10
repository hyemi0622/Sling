#include "pch.h"
#include "RemoteWnd.h"
#include "Net.h"

#define REMOTE_TIMER 1

BEGIN_MESSAGE_MAP(CRemoteWnd, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_TIMER()
	ON_WM_MOUSEMOVE()
	ON_WM_LBUTTONDOWN()
	ON_WM_LBUTTONUP()
	ON_WM_LBUTTONDBLCLK()
	ON_WM_RBUTTONDOWN()
	ON_WM_RBUTTONUP()
	ON_WM_MBUTTONDOWN()
	ON_WM_MBUTTONUP()
	ON_WM_MOUSEWHEEL()
	ON_WM_KEYDOWN()
	ON_WM_KEYUP()
	ON_WM_CHAR()
	ON_WM_SYSKEYDOWN()
	ON_WM_GETDLGCODE()
	ON_WM_CLOSE()
END_MESSAGE_MAP()

CRemoteWnd::CRemoteWnd()
	: mOwner(NULL), mSessionId(0), mW(0), mH(0), mDW(0), mDH(0), mScale(1.0), mUserScale(1.0), mViewOnly(FALSE), mFps(0), mMs(0), mKbps(0),
	  mDragging(FALSE), mLastMove(0), mRing(0), mOwnerMine(TRUE), mRightDown(FALSE), mRuning(FALSE) {}

void CRemoteWnd::SetOwner(const CString& name, BOOL mine)
{
	mOwnerName = name;
	mOwnerMine = mine;
	CRect hdr(0, 0, mDW, REMOTE_HEADER);
	InvalidateRect(&hdr, FALSE);
}

void CRemoteWnd::DrawRunes(CDC& dc)
{
	LONGLONG now = CNet::NowMs();
	CPen pen(PS_SOLID, 3, COLOR_FIRE);
	CPen penHot(PS_SOLID, 1, COLOR_FIRE_HOT);
	for (size_t i = 0; i < mRunes.size(); )
	{
		if (now - mRunes[i].born > 10000) { mRunes.erase(mRunes.begin() + i); continue; }
		const std::vector<POINT>& p = mRunes[i].pts;
		CPen* old = dc.SelectObject(&pen);
		for (int pass = 0; pass < 2; pass++)
		{
			if (pass == 1) dc.SelectObject(&penHot);
			for (size_t k = 0; k < p.size(); k++)
			{
				if (k == 0) dc.MoveTo(p[k].x, p[k].y + REMOTE_HEADER);
				else dc.LineTo(p[k].x, p[k].y + REMOTE_HEADER);
			}
		}
		dc.SelectObject(old);
		i++;
	}
	if (mRuning && mStroke.size() > 1)
	{
		CPen* old = dc.SelectObject(&pen);
		for (size_t k = 0; k < mStroke.size(); k++)
		{
			if (k == 0) dc.MoveTo(mStroke[k].x, mStroke[k].y + REMOTE_HEADER);
			else dc.LineTo(mStroke[k].x, mStroke[k].y + REMOTE_HEADER);
		}
		dc.SelectObject(old);
	}
}
CRemoteWnd::~CRemoteWnd() {}

void CRemoteWnd::PostNcDestroy() { delete this; }

BOOL CRemoteWnd::CreateRemote(HWND owner, int sessionId, const CString& peerName, const CString& title, int w, int h, CPoint centerAt, BOOL viewOnly)
{
	mOwner = owner;
	mSessionId = sessionId;
	mPeerName = peerName;
	mTitle = title;
	mW = w; mH = h;
	mViewOnly = viewOnly;
	FitToScreen();
	LPCWSTR cls = AfxRegisterWndClass(CS_DBLCLKS, ::LoadCursor(NULL, IDC_ARROW), NULL, NULL);
	int x = centerAt.x - mDW / 2, y = centerAt.y - (mDH + REMOTE_HEADER) / 2;
	CRect work;
	::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
	if (x + mDW > work.right) x = work.right - mDW;
	if (y + mDH + REMOTE_HEADER > work.bottom) y = work.bottom - mDH - REMOTE_HEADER;
	if (x < work.left) x = work.left;
	if (y < work.top) y = work.top;
	if (!CreateEx(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, cls, L"SlingRemote", WS_POPUP, x, y, mDW, mDH + REMOTE_HEADER, NULL, NULL))
		return FALSE;
	mDib.Create(w, h);
	DWORD* b = mDib.Bits();
	for (int i = 0; i < w * h; i++) b[i] = 0xFF202020;
	mFont.CreateFont(14, 0, 0, 0, FW_BOLD, FALSE, FALSE, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
	                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
	SetTimer(REMOTE_TIMER, 50, NULL);
	return TRUE;
}

void CRemoteWnd::ShowAt(const CRect&)
{
	ShowWindow(SW_SHOW);
	SetForegroundWindow();
	SetFocus();
}

CRect CRemoteWnd::ImageRect()
{
	CRect rc;
	GetWindowRect(&rc);
	rc.top += REMOTE_HEADER;
	return rc;
}

void CRemoteWnd::SetFrame(const CPixels& frame)
{
	if (frame.w != mW || frame.h != mH)
	{
		// 상대 창 크기가 바뀌었다: 우리 창도 맞춘다
		mW = frame.w; mH = frame.h;
		ApplySize();
		mDib.Create(mW, mH);
	}
	mDib.CopyFrom(frame);
	CRect img = ImgClient();
	InvalidateRect(&img, FALSE);
}

// 상대 노트북이 배율 150%라 창이 픽셀로 크거나, 창을 최대화하면 내 화면을 넘친다. 작업 영역의 90% 안에 들어가게 줄인다 (키우지는 않는다)
void CRemoteWnd::FitToScreen()
{
	CRect work; ::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
	double maxW = work.Width() * 0.9, maxH = (work.Height() - REMOTE_HEADER) * 0.9;
	mScale = 1.0;
	if (mW > maxW) mScale = maxW / mW;
	if (mH * mScale > maxH) mScale = maxH / mH;
	mScale *= mUserScale;              // 사용자가 Ctrl+휠로 더 줄였으면 그만큼
	if (mScale < 0.2) mScale = 0.2;
	mDW = (int)(mW * mScale + 0.5);
	mDH = (int)(mH * mScale + 0.5);
	if (mDW < 200) mDW = 200;
}

void CRemoteWnd::ApplySize()
{
	FitToScreen();
	CRect rc; GetWindowRect(&rc);
	CRect work; ::SystemParametersInfo(SPI_GETWORKAREA, 0, &work, 0);
	int x = rc.left, y = rc.top;
	if (x + mDW > work.right) x = work.right - mDW;
	if (y + mDH + REMOTE_HEADER > work.bottom) y = work.bottom - mDH - REMOTE_HEADER;
	if (x < work.left) x = work.left;
	if (y < work.top) y = work.top;
	SetWindowPos(NULL, x, y, mDW, mDH + REMOTE_HEADER, SWP_NOZORDER | SWP_NOACTIVATE);
	Invalidate(FALSE);
}

void CRemoteWnd::SetStats(int fps, int ms, int kbps)
{
	mFps = fps; mMs = ms; mKbps = kbps;
	CRect hdr(0, 0, mDW, REMOTE_HEADER);
	InvalidateRect(&hdr, FALSE);
}

CRect CRemoteWnd::CloseRect() { return CRect(mDW - 86, 3, mDW - 6, REMOTE_HEADER - 3); }

BOOL CRemoteWnd::OnEraseBkgnd(CDC*) { return TRUE; }

void CRemoteWnd::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent != REMOTE_TIMER) return;
	mRing += 0.12;
	CRect hdr(0, 0, mDW, REMOTE_HEADER);
	InvalidateRect(&hdr, FALSE);
}

void CRemoteWnd::DrawHeader(CDC& dc, const CRect& rc)
{
	CDC mem;
	mem.CreateCompatibleDC(&dc);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&dc, rc.Width(), rc.Height());
	CBitmap* oldBmp = mem.SelectObject(&bmp);
	mem.FillSolidRect(0, 0, rc.Width(), rc.Height(), RGB(24, 18, 16));
	// 왼쪽에 작은 불꽃 고리 (룬처럼 돈다)
	COLORREF ring = mViewOnly ? COLOR_ASTRAL : COLOR_FIRE;
	CPen pen(PS_SOLID, 2, ring);
	CPen* oldPen = mem.SelectObject(&pen);
	CBrush* oldBrush = (CBrush*)mem.SelectStockObject(NULL_BRUSH);
	mem.Ellipse(8, 5, 26, 23);
	for (int i = 0; i < 6; i++)
	{
		double a = mRing + i * 1.047;
		int x = 17 + (int)(cos(a) * 9), y = 14 + (int)(sin(a) * 9);
		mem.FillSolidRect(x - 1, y - 1, 3, 3, (i % 2) ? COLOR_FIRE_HOT : ring);
	}
	mem.SelectObject(oldBrush);
	mem.SelectObject(oldPen);
	CFont* oldFont = mem.SelectObject(&mFont);
	mem.SetBkMode(TRANSPARENT);
	CString text;
	text.Format(L"%s의 창 · %s · %dfps · %dms · %dKB/s%s", (LPCWSTR)mPeerName, (LPCWSTR)mTitle, mFps, mMs, mKbps,
	            mViewOnly ? L" · 보기 전용" : L"");
	if (mScale < 0.999) { CString sc; sc.Format(L" · %d%% (Ctrl+휠)", (int)(mScale * 100 + 0.5)); text += sc; }
	if (!mOwnerName.IsEmpty() && !mViewOnly)
	{
		CString own;
		own.Format(mOwnerMine ? L" · 조작: 나" : L" · 조작: %s (머리띠 두 번 클릭 = 요청)", (LPCWSTR)mOwnerName);
		text += own;
	}
	mem.SetTextColor(RGB(255, 210, 160));
	CRect tr(34, 0, mDW - 92, REMOTE_HEADER);
	mem.DrawText(text, tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	CRect cr = CloseRect();
	mem.FillSolidRect(cr, RGB(70, 40, 30));
	mem.SetTextColor(RGB(255, 230, 200));
	mem.DrawText(L"되돌리기", cr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	mem.SelectObject(oldFont);
	dc.BitBlt(rc.left, rc.top, rc.Width(), rc.Height(), &mem, 0, 0, SRCCOPY);
	mem.SelectObject(oldBmp);
}

void CRemoteWnd::OnPaint()
{
	CPaintDC dc(this);
	CRect hdr(0, 0, mDW, REMOTE_HEADER);
	DrawHeader(dc, hdr);
	if (mScale < 0.999)
	{
		dc.SetStretchBltMode(HALFTONE);
		dc.SetBrushOrg(0, 0);
		dc.StretchBlt(0, REMOTE_HEADER, mDW, mDH, &mDib.DC(), 0, 0, mW, mH, SRCCOPY);
	}
	else dc.BitBlt(0, REMOTE_HEADER, mW, mH, &mDib.DC(), 0, 0, SRCCOPY);
	DrawRunes(dc);
	// 불꽃 테두리 2픽셀
	CPen pen(PS_SOLID, 2, mViewOnly ? COLOR_ASTRAL : COLOR_FIRE);
	CPen* old = dc.SelectObject(&pen);
	dc.SelectStockObject(NULL_BRUSH);
	dc.Rectangle(1, 1, mDW, mDH + REMOTE_HEADER);
	dc.SelectObject(old);
}

void CRemoteWnd::Post(int kind, CPoint pt, int data)
{
	if (!mOwner || mViewOnly) return;
	InputEvent* e = new InputEvent;
	e->sessionId = mSessionId;
	e->kind = kind;
	e->x = (int)(pt.x / mScale + 0.5);                     // 줄여 보여 준 만큼 되돌려 상대 창 픽셀 좌표로
	e->y = (int)((pt.y - REMOTE_HEADER) / mScale + 0.5);
	e->data = data;
	e->flags = 0;
	if (!::PostMessage(mOwner, WM_REMOTE_INPUT, 0, (LPARAM)e)) delete e;
}

void CRemoteWnd::OnMouseMove(UINT nFlags, CPoint point)
{
	if (mDragging)
	{
		CPoint cur; ::GetCursorPos(&cur);
		CRect rc; GetWindowRect(&rc);
		SetWindowPos(NULL, rc.left + cur.x - mDragFrom.x, rc.top + cur.y - mDragFrom.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
		mDragFrom = cur;
		return;
	}
	if (point.y < REMOTE_HEADER) return;
	if (mRightDown)
	{
		// 오른쪽 버튼을 누른 채 움직이면 룬 새기기 (주석). 6픽셀 넘게 움직여야 선으로 본다
		CPoint ip(point.x, point.y - REMOTE_HEADER);
		if (!mRuning)
		{
			int dx = ip.x - mRightFrom.x, dy = ip.y - mRightFrom.y;
			if (dx * dx + dy * dy < 36) return;
			mRuning = TRUE;
			mStroke.clear();
			mStroke.push_back(mRightFrom);
		}
		mStroke.push_back(ip);
		CRect img = ImgClient();
		InvalidateRect(&img, FALSE);
		return;
	}
	LONGLONG now = CNet::NowMs();
	if (now - mLastMove < 16) return;      // 60/s 까지만
	mLastMove = now;
	Post(IN_MOVE, point, 0);
}

void CRemoteWnd::OnLButtonDown(UINT, CPoint point)
{
	SetFocus();
	if (point.y < REMOTE_HEADER)
	{
		if (CloseRect().PtInRect(point)) { if (mOwner) ::PostMessage(mOwner, WM_REMOTE_CLOSE, (WPARAM)mSessionId, 0); return; }
		mDragging = TRUE;
		::GetCursorPos(&mDragFrom);
		SetCapture();
		return;
	}
	Post(IN_MOVE, point, 0);
	Post(IN_LDOWN, point, 0);
}

void CRemoteWnd::OnLButtonUp(UINT, CPoint point)
{
	if (mDragging) { mDragging = FALSE; ReleaseCapture(); return; }
	if (point.y < REMOTE_HEADER) return;
	Post(IN_LUP, point, 0);
}

void CRemoteWnd::OnLButtonDblClk(UINT, CPoint point)
{
	if (point.y < REMOTE_HEADER)
	{
		// 머리띠 두 번 클릭 = 조작권 요청
		if (!CloseRect().PtInRect(point) && mOwner) ::PostMessage(mOwner, WM_REMOTE_CTRL, (WPARAM)mSessionId, 0);
		return;
	}
	Post(IN_LDOWN, point, 0);     // 두 번 클릭은 상대 쪽에서 두 번 눌림으로 보인다
}

void CRemoteWnd::OnRButtonDown(UINT, CPoint point)
{
	if (point.y < REMOTE_HEADER) return;
	SetFocus();
	mRightDown = TRUE;
	mRuning = FALSE;
	mRightFrom = CPoint(point.x, point.y - REMOTE_HEADER);
	SetCapture();
}

void CRemoteWnd::OnRButtonUp(UINT, CPoint point)
{
	if (!mRightDown) return;
	mRightDown = FALSE;
	ReleaseCapture();
	if (mRuning)
	{
		mRuning = FALSE;
		if (mStroke.size() >= 2)
		{
			Rune r; r.pts = mStroke; r.born = CNet::NowMs();
			mRunes.push_back(r);
			if (mOwner)
			{
				RuneStroke* rs = new RuneStroke;
				rs->sessionId = mSessionId; rs->w = mDW; rs->h = mDH; rs->pts = mStroke;   // 선은 보이는 크기 기준, 상대가 비율로 맞춘다
				if (!::PostMessage(mOwner, WM_REMOTE_RUNE, 0, (LPARAM)rs)) delete rs;
			}
		}
		mStroke.clear();
		CRect img = ImgClient();
		InvalidateRect(&img, FALSE);
		return;
	}
	// 움직이지 않았으면 보통 오른쪽 클릭으로 보낸다
	CPoint p(mRightFrom.x, mRightFrom.y + REMOTE_HEADER);
	Post(IN_MOVE, p, 0);
	Post(IN_RDOWN, p, 0);
	Post(IN_RUP, p, 0);
}
void CRemoteWnd::OnMButtonDown(UINT, CPoint point) { if (point.y >= REMOTE_HEADER) { Post(IN_MOVE, point, 0); Post(IN_MDOWN, point, 0); } }
void CRemoteWnd::OnMButtonUp(UINT, CPoint point) { if (point.y >= REMOTE_HEADER) Post(IN_MUP, point, 0); }

BOOL CRemoteWnd::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	if (nFlags & MK_CONTROL)
	{
		// Ctrl+휠 = 받은 창 크기 조절 (30% ~ 100%). 상대 창은 그대로, 보여 주는 크기만
		mUserScale += (zDelta > 0) ? 0.1 : -0.1;
		if (mUserScale > 1.0) mUserScale = 1.0;
		if (mUserScale < 0.3) mUserScale = 0.3;
		ApplySize();
		return TRUE;
	}
	ScreenToClient(&pt);
	if (pt.y >= REMOTE_HEADER) { Post(IN_MOVE, pt, 0); Post(IN_WHEEL, pt, zDelta); }
	return TRUE;
}

UINT CRemoteWnd::OnGetDlgCode() { return DLGC_WANTALLKEYS; }

void CRemoteWnd::OnKeyDown(UINT nChar, UINT, UINT)
{
	BOOL ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
	if (IsControlKey((int)nChar) || ctrl) Post(IN_KEYDOWN, CPoint(0, REMOTE_HEADER), (int)nChar);
}

void CRemoteWnd::OnKeyUp(UINT nChar, UINT, UINT)
{
	BOOL ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
	if (IsControlKey((int)nChar) || ctrl) Post(IN_KEYUP, CPoint(0, REMOTE_HEADER), (int)nChar);
}

void CRemoteWnd::OnChar(UINT nChar, UINT, UINT)
{
	BOOL ctrl = (::GetKeyState(VK_CONTROL) & 0x8000) != 0;
	if (ctrl || nChar < 32) return;          // 제어 글자는 가상키로 이미 갔다
	Post(IN_CHAR, CPoint(0, REMOTE_HEADER), (int)nChar);
}

void CRemoteWnd::OnSysKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags)
{
	// Alt 조합은 시스템에 넘기지 않고 먹는다 (상대에게도 보내지 않는다)
	if (nChar == VK_F4) { if (mOwner) ::PostMessage(mOwner, WM_REMOTE_CLOSE, (WPARAM)mSessionId, 0); return; }
	CWnd::OnSysKeyDown(nChar, nRepCnt, nFlags);
}

void CRemoteWnd::OnClose()
{
	if (mOwner) ::PostMessage(mOwner, WM_REMOTE_CLOSE, (WPARAM)mSessionId, 0);
}
