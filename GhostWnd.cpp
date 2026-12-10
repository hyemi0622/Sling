#include "pch.h"
#include "GhostWnd.h"
#include "Net.h"

#define GHOST_TIMER 1

BEGIN_MESSAGE_MAP(CGhostWnd, CWnd)
	ON_WM_TIMER()
	ON_WM_LBUTTONDOWN()
	ON_WM_DESTROY()
END_MESSAGE_MAP()

CGhostWnd::CGhostWnd() : mOwner(NULL), mSessionId(0), mGlow(0), mLastPulse(0), mPassing(FALSE), mBreath(0) {}
CGhostWnd::~CGhostWnd() {}

void CGhostWnd::PostNcDestroy() { delete this; }

BOOL CGhostWnd::CreateGhost(HWND owner, int sessionId, const CPixels& snapshot, const CRect& rect, const CString& peerName)
{
	mOwner = owner;
	mSessionId = sessionId;
	mRect = rect;
	mPeerName = peerName;
	// 파랗게: 밝기를 살리고 색은 아스트랄 파랑으로
	mTint.Create(snapshot.w, snapshot.h);
	for (int y = 0; y < snapshot.h; y++)
	{
		const BYTE* s = snapshot.Row(y);
		BYTE* d = mTint.Row(y);
		for (int x = 0; x < snapshot.w; x++, s += 4, d += 4)
		{
			int lum = (s[2] * 30 + s[1] * 59 + s[0] * 11) / 100;
			d[0] = (BYTE)min(255, 110 + lum * 145 / 255);
			d[1] = (BYTE)min(255, 60 + lum * 150 / 255);
			d[2] = (BYTE)min(255, 20 + lum * 120 / 255);
			d[3] = 255;
		}
	}
	LPCWSTR cls = AfxRegisterWndClass(0, ::LoadCursor(NULL, IDC_HAND), NULL, NULL);
	DWORD ex = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
	if (!CreateEx(ex, cls, L"SlingGhost", WS_POPUP, rect.left, rect.top, rect.Width(), rect.Height(), NULL, NULL))
		return FALSE;
	mDib.Create(rect.Width(), rect.Height());
	mFont.CreateFont(15, 0, 0, 0, FW_BOLD, FALSE, FALSE, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
	                 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"맑은 고딕");
	Render();
	ShowWindow(SW_SHOWNOACTIVATE);
	SetTimer(GHOST_TIMER, 66, NULL);
	return TRUE;
}

void CGhostWnd::Pulse()
{
	mGlow = 1.0;
	mLastPulse = CNet::NowMs();
	if (!mPassing)
	{
		mPassing = TRUE;
		ModifyStyleEx(0, WS_EX_TRANSPARENT);
	}
}

void CGhostWnd::SetRemoteRect(const CRect&) {}

void CGhostWnd::AddRune(const std::vector<POINT>& pts, int w, int h)
{
	if (pts.size() < 2 || w <= 0 || h <= 0) return;
	Rune r;
	r.pts = pts; r.w = w; r.h = h; r.born = CNet::NowMs();
	mRunes.push_back(r);
	if (mRunes.size() > 40) mRunes.erase(mRunes.begin());
	Pulse();
}

void CGhostWnd::MoveTo(const CRect& rect)
{
	if (rect == mRect) return;
	mRect = rect;
	SetWindowPos(NULL, rect.left, rect.top, rect.Width(), rect.Height(), SWP_NOACTIVATE | SWP_NOZORDER);
	mDib.Create(rect.Width(), rect.Height());
	Render();
}

void CGhostWnd::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent != GHOST_TIMER) return;
	mBreath += 0.06;
	if (mGlow > 0) mGlow -= 0.03;
	if (mGlow < 0) mGlow = 0;
	if (mPassing && CNet::NowMs() - mLastPulse > 600)
	{
		mPassing = FALSE;
		ModifyStyleEx(WS_EX_TRANSPARENT, 0);
	}
	Render();
}

void CGhostWnd::OnLButtonDown(UINT, CPoint)
{
	if (mOwner) ::PostMessage(mOwner, WM_GHOST_CLICK, (WPARAM)mSessionId, 0);
}

void CGhostWnd::OnDestroy()
{
	KillTimer(GHOST_TIMER);
	CWnd::OnDestroy();
}

void CGhostWnd::Render()
{
	int w = mDib.W(), h = mDib.H();
	if (w <= 0 || h <= 0) return;
	CPixels buf;
	buf.Create(w, h);
	// 그림을 창 크기에 맞춰 (크기가 다르면 가장 가까운 픽셀)
	int baseAlpha = 120 + (int)(mGlow * 70);
	for (int y = 0; y < h; y++)
	{
		int sy = mTint.h ? y * mTint.h / h : 0;
		BYTE* d = buf.Row(y);
		const BYTE* srow = mTint.h ? mTint.Row(sy) : NULL;
		for (int x = 0; x < w; x++, d += 4)
		{
			if (srow)
			{
				int sx = x * mTint.w / w;
				const BYTE* s = srow + sx * 4;
				d[0] = s[0]; d[1] = s[1]; d[2] = s[2];
			}
			else { d[0] = 200; d[1] = 150; d[2] = 90; }
			d[3] = (BYTE)baseAlpha;
		}
	}
	// 숨 쉬는 테두리 (상대가 조작하면 밝게)
	int border = 3;
	int ba = (int)(150 + 60 * sin(mBreath) + mGlow * 100);
	if (ba > 255) ba = 255;
	for (int y = 0; y < h; y++)
	{
		BYTE* d = buf.Row(y);
		for (int x = 0; x < w; x++, d += 4)
		{
			if (x < border || y < border || x >= w - border || y >= h - border)
			{
				d[0] = 255; d[1] = 190; d[2] = 120; d[3] = (BYTE)ba;
			}
		}
	}
	// 룬: 상대가 그린 주석 선. 10초에 걸쳐 흐려진다
	LONGLONG now = CNet::NowMs();
	for (size_t i = 0; i < mRunes.size(); )
	{
		Rune& r = mRunes[i];
		double age = (double)(now - r.born) / 10000.0;
		if (age >= 1.0) { mRunes.erase(mRunes.begin() + i); continue; }
		int a = (int)(255 * (age < 0.7 ? 1.0 : (1.0 - age) / 0.3));
		for (size_t k = 1; k < r.pts.size(); k++)
		{
			double x0 = (double)r.pts[k - 1].x * w / r.w, y0 = (double)r.pts[k - 1].y * h / r.h;
			double x1 = (double)r.pts[k].x * w / r.w, y1 = (double)r.pts[k].y * h / r.h;
			double d = sqrt((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
			int n = (int)(d / 2) + 1;
			for (int s = 0; s <= n; s++)
			{
				double t = (double)s / n;
				FillSoftDisc(buf, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 5, COLOR_FIRE, a, FALSE);
				FillSoftDisc(buf, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 2.2, COLOR_FIRE_HOT, a, FALSE);
			}
		}
		i++;
	}
	buf.Premultiply();
	mDib.CopyFrom(buf);
	// 이름표
	CDC& dc = mDib.DC();
	CFont* old = dc.SelectObject(&mFont);
	dc.SetBkMode(TRANSPARENT);
	CString text;
	if (mOwnerName.IsEmpty()) text.Format(L"%s 컴퓨터에 가 있음 · 누르면 되돌아옴", (LPCWSTR)mPeerName);
	else text.Format(L"%s 컴퓨터에 가 있음 · 지금 %s이(가) 조작 중 · 누르면 되돌아옴", (LPCWSTR)mPeerName, (LPCWSTR)mOwnerName);
	CRect tr(12, 10, w - 12, 30);
	dc.SetTextColor(RGB(0, 0, 0));
	dc.DrawText(text, tr + CPoint(1, 1), DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
	dc.SetTextColor(RGB(230, 240, 255));
	dc.DrawText(text, tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
	dc.SelectObject(old);
	// 글자를 그린 자리의 알파를 세운다 (GDI 는 알파를 0으로 쓴다)
	DWORD* bits = mDib.Bits();
	for (int y = tr.top; y <= tr.bottom + 1 && y < h; y++)
		for (int x = tr.left; x <= tr.right && x < w; x++)
		{
			DWORD& p = bits[y * w + x];
			if ((p >> 24) == 0 && (p & 0xFFFFFF) != 0) p |= 0xFF000000;
		}
	mDib.Present(m_hWnd, mRect.left, mRect.top);
}
