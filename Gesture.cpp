#include "pch.h"
#include "Gesture.h"
#include "Sling.h"

HHOOK CGesture::sHook = NULL;
DWORD CGesture::sThreadId = 0;
HANDLE CGesture::sReady = NULL;
HWND CGesture::sNotify = NULL;
BOOL CGesture::sEnabled = TRUE;
BOOL CGesture::sDown = FALSE;
BOOL CGesture::sInjecting = FALSE;
BOOL CGesture::sAcceptInjected = FALSE;
std::vector<POINT> CGesture::sPoints;
CPoint CGesture::sLast;
double CGesture::sPathLen = 0;

BOOL CGesture::Install(HWND notify)
{
	sNotify = notify;
	if (sHook) return TRUE;
	sReady = ::CreateEvent(NULL, TRUE, FALSE, NULL);
	AfxBeginThread(HookThread, NULL);
	::WaitForSingleObject(sReady, 3000);
	::CloseHandle(sReady);
	sReady = NULL;
	return sHook != NULL;
}

UINT CGesture::HookThread(LPVOID)
{
	sThreadId = ::GetCurrentThreadId();
	sHook = ::SetWindowsHookEx(WH_MOUSE_LL, HookProc, ::GetModuleHandle(NULL), 0);
	if (sReady) ::SetEvent(sReady);
	if (!sHook) return 0;
	MSG msg;
	while (::GetMessage(&msg, NULL, 0, 0) > 0)
	{
		::TranslateMessage(&msg);
		::DispatchMessage(&msg);
	}
	::UnhookWindowsHookEx(sHook);
	sHook = NULL;
	return 0;
}

void CGesture::Uninstall()
{
	if (sThreadId) ::PostThreadMessage(sThreadId, WM_QUIT, 0, 0);
	sThreadId = 0;
	for (int i = 0; i < 20 && sHook; i++) ::Sleep(10);
}

LRESULT CALLBACK CGesture::HookProc(int code, WPARAM wParam, LPARAM lParam)
{
	if (code != HC_ACTION || !sEnabled) return ::CallNextHookEx(sHook, code, wParam, lParam);
	MSLLHOOKSTRUCT* m = (MSLLHOOKSTRUCT*)lParam;
	if ((m->flags & LLMHF_INJECTED) && (!sAcceptInjected || sInjecting))
		return ::CallNextHookEx(sHook, code, wParam, lParam);   // 우리가 흘려 넣은 것

	switch (wParam)
	{
	case WM_RBUTTONDOWN:
		SlingLog("rdown at %d,%d flags=%x", m->pt.x, m->pt.y, m->flags);
		sDown = TRUE;
		sPoints.clear();
		sPoints.push_back(m->pt);
		sLast = m->pt;
		sPathLen = 0;
		return 1;       // 일단 먹는다. 원이 아니면 떼는 순간 돌려준다
	case WM_MOUSEMOVE:
		if (!sDown) break;
		{
			double dx = m->pt.x - sLast.x, dy = m->pt.y - sLast.y;
			double d = sqrt(dx * dx + dy * dy);
			if (d >= 3)
			{
				sPathLen += d;
				sLast = m->pt;
				sPoints.push_back(m->pt);
				if (sPathLen > 20)       // 그냥 클릭이 아닌 게 확실해지면 불꽃을 그린다
					::PostMessage(sNotify, WM_GESTURE_POINT, (WPARAM)m->pt.x, (LPARAM)m->pt.y);
			}
			// 움직임은 먹지 않고 흘려보낸다. 먹으면 커서가 제자리에 얼어붙고(사용자는 "마우스가 막힌" 느낌),
			// 그 뒤 훅에 오는 좌표도 얼어붙은 자리 근처에서만 흔들려 원이 될 수 없다
			break;
		}
	case WM_RBUTTONUP:
		if (!sDown) break;
		sDown = FALSE;
		Finish(m->pt);
		return 1;
	}
	return ::CallNextHookEx(sHook, code, wParam, lParam);
}

void CGesture::Finish(CPoint up)
{
	sPoints.push_back(up);
	SlingLog("gesture up: points=%d pathLen=%.0f", (int)sPoints.size(), sPathLen);
	if (sPathLen < 20)
	{
		// 보통 오른쪽 클릭이었다
		ReplayRightClick(up);
		return;
	}
	CPoint center; int radius, laps;
	if (IsCircle(sPoints, center, radius, laps))
	{
		GestureResult* r = new GestureResult;
		r->center = center;
		r->radius = radius;
		r->laps = laps;
		r->target = PickWindow(center, radius, ::GetCurrentProcessId());
		r->trail = sPoints;
		SlingLog("circle: center=%d,%d r=%d laps=%d target=%p", center.x, center.y, radius, laps, r->target);
		if (!::PostMessage(sNotify, WM_GESTURE_DONE, 0, (LPARAM)r)) delete r;
	}
	else
	{
		SlingLog("not a circle");
		::PostMessage(sNotify, WM_GESTURE_CANCEL, 0, 0);
	}
}

void CGesture::ReplayRightClick(CPoint pt)
{
	INPUT in[2];
	memset(in, 0, sizeof(in));
	in[0].type = INPUT_MOUSE; in[0].mi.dwFlags = MOUSEEVENTF_RIGHTDOWN;
	in[1].type = INPUT_MOUSE; in[1].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
	sInjecting = TRUE;
	::SendInput(2, in, sizeof(INPUT));
	sInjecting = FALSE;
}

// 손으로 대충 그린 원·타원도 받아 준다.
//   1) 최소제곱 원 맞춤(Kasa)으로 중심·반지름을 구한다 (점이 몰린 구간에 중심이 끌려가지 않게)
//   2) 그 중심 기준으로 각도를 누적해 한 바퀴 가까이(270도 이상) 돌았는지 본다
//   3) 반지름 흔들림(sd/r)이 0.45 이하면 원으로 친다 (가로로 긴 창 둘레의 타원도 통과)
BOOL CGesture::IsCircle(const std::vector<POINT>& pts, CPoint& center, int& radius, int& laps)
{
	if (pts.size() < 12) return FALSE;
	double n = (double)pts.size();
	double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0, sxz = 0, syz = 0, sz = 0;
	for (size_t i = 0; i < pts.size(); i++)
	{
		double x = pts[i].x, y = pts[i].y, z = x * x + y * y;
		sx += x; sy += y; sxx += x * x; syy += y * y; sxy += x * y; sxz += x * z; syz += y * z; sz += z;
	}
	// [sxx sxy sx; sxy syy sy; sx sy n] * [A B C]^T = [sxz syz sz]
	double a11 = sxx, a12 = sxy, a13 = sx, a22 = syy, a23 = sy, a33 = n;
	double b1 = sxz, b2 = syz, b3 = sz;
	double det = a11 * (a22 * a33 - a23 * a23) - a12 * (a12 * a33 - a23 * a13) + a13 * (a12 * a23 - a22 * a13);
	double cx, cy;
	if (fabs(det) < 1e-6)
	{
		cx = sx / n; cy = sy / n;
	}
	else
	{
		double A = (b1 * (a22 * a33 - a23 * a23) - a12 * (b2 * a33 - a23 * b3) + a13 * (b2 * a23 - a22 * b3)) / det;
		double B = (a11 * (b2 * a33 - a23 * b3) - b1 * (a12 * a33 - a23 * a13) + a13 * (a12 * b3 - b2 * a13)) / det;
		cx = A / 2; cy = B / 2;
	}
	double meanR = 0;
	std::vector<double> rs(pts.size());
	for (size_t i = 0; i < pts.size(); i++)
	{
		double dx = pts[i].x - cx, dy = pts[i].y - cy;
		rs[i] = sqrt(dx * dx + dy * dy);
		meanR += rs[i];
	}
	meanR /= n;
	double var = 0;
	for (size_t i = 0; i < rs.size(); i++) var += (rs[i] - meanR) * (rs[i] - meanR);
	double sd = sqrt(var / n);
	// 각도 누적
	double sweep = 0, prev = atan2(pts[0].y - cy, pts[0].x - cx);
	for (size_t i = 1; i < pts.size(); i++)
	{
		double a = atan2(pts[i].y - cy, pts[i].x - cx);
		double d = a - prev;
		while (d > 3.14159265) d -= 6.2831853;
		while (d < -3.14159265) d += 6.2831853;
		sweep += d;
		prev = a;
	}
	double deg = fabs(sweep) * 180.0 / 3.14159265;
	SlingLog("circle test: r=%.0f sd/r=%.2f sweep=%.0f", meanR, meanR > 0 ? sd / meanR : 0, deg);
	if (meanR < 35) return FALSE;
	if (sd / meanR > 0.45) return FALSE;
	if (deg < 270) return FALSE;
	laps = (int)((deg + 90) / 360);
	if (laps < 1) laps = 1;
	center = CPoint((int)cx, (int)cy);
	radius = (int)meanR;
	return TRUE;
}

static BOOL CALLBACK FindPasswordEdit(HWND child, LPARAM lParam)
{
	WCHAR cls[64] = L"";
	::GetClassName(child, cls, 64);
	// 보이는 칸만 (카카오톡처럼 로그인 뒤에도 비밀번호 칸을 숨겨 둔 채 가지고 있는 프로그램이 있다)
	if (::IsWindowVisible(child) && _wcsicmp(cls, L"Edit") == 0 && (::GetWindowLong(child, GWL_STYLE) & ES_PASSWORD))
	{
		*(BOOL*)lParam = TRUE;
		return FALSE;
	}
	return TRUE;
}

BOOL CGesture::IsCloaked(HWND hwnd)
{
	if (!hwnd) return FALSE;
	CString title;
	int n = ::GetWindowTextLength(hwnd);
	if (n > 0) { ::GetWindowText(hwnd, title.GetBuffer(n + 1), n + 1); title.ReleaseBuffer(); }
	CString low = title; low.MakeLower();
	static LPCWSTR words[] = { L"비밀번호", L"암호", L"password", L"passcode", L"로그인", L"log in", L"login", L"sign in",
	                           L"credential", L"자격 증명", L"인증", L"authenticat", L"otp", L"pin " };
	for (int i = 0; i < _countof(words); i++)
		if (low.Find(words[i]) >= 0) return TRUE;
	WCHAR cls[128] = L"";
	::GetClassName(hwnd, cls, 128);
	if (wcsstr(cls, L"Credential") != NULL) return TRUE;
	// 프로세스 이름: UAC, 자격 증명 창, 잠금 화면
	DWORD pid = 0;
	::GetWindowThreadProcessId(hwnd, &pid);
	HANDLE h = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (h)
	{
		WCHAR path[MAX_PATH] = L"";
		DWORD len = MAX_PATH;
		if (::QueryFullProcessImageName(h, 0, path, &len))
		{
			CString exe = ::PathFindFileName(path);
			exe.MakeLower();
			if (exe == L"consent.exe" || exe == L"credentialuibroker.exe" || exe == L"lockapp.exe" || exe == L"logonui.exe")
			{ ::CloseHandle(h); return TRUE; }
		}
		::CloseHandle(h);
	}
	// 비밀번호 입력칸(ES_PASSWORD)이 들어 있는 창
	BOOL found = FALSE;
	::EnumChildWindows(hwnd, FindPasswordEdit, (LPARAM)&found);
	return found;
}

struct PickArg
{
	CRect circle;
	CPoint center;
	DWORD skipPid;
	HWND best;
	int bestArea;
	HWND containing;
};

static BOOL CALLBACK PickProc(HWND hwnd, LPARAM lParam)
{
	PickArg* a = (PickArg*)lParam;
	if (!::IsWindowVisible(hwnd) || ::IsIconic(hwnd)) return TRUE;
	DWORD pid = 0;
	::GetWindowThreadProcessId(hwnd, &pid);
	if (pid == a->skipPid) return TRUE;
	LONG ex = ::GetWindowLong(hwnd, GWL_EXSTYLE);
	if (ex & WS_EX_TOOLWINDOW) return TRUE;
	int cloaked = 0;
	::DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
	if (cloaked) return TRUE;
	if (::GetWindowTextLength(hwnd) == 0) return TRUE;
	WCHAR cls[64] = L"";
	::GetClassName(hwnd, cls, 64);
	if (wcscmp(cls, L"Progman") == 0 || wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Shell_TrayWnd") == 0) return TRUE;
	RECT rc;
	if (FAILED(::DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rc, sizeof(rc)))) ::GetWindowRect(hwnd, &rc);
	CRect r(rc);
	if (r.IsRectEmpty()) return TRUE;
	CRect ov;
	if (!ov.IntersectRect(&r, &a->circle)) return TRUE;
	int winArea = r.Width() * r.Height();
	int ovArea = ov.Width() * ov.Height();
	// 창의 대부분(60% 이상)이 원 안에 들어온 것 중 맨 위 창이 1순위.
	// 중심만 들어 있는 큰 창(바탕화면 가득한 창)은 그런 창이 없을 때만 고른다
	if (!a->containing && ovArea * 10 >= winArea * 6) { a->containing = hwnd; return TRUE; }
	if (r.PtInRect(a->center) && ovArea * 10 >= winArea * 2 && ovArea > a->bestArea) { a->bestArea = ovArea; a->best = hwnd; }
	return TRUE;
}

HWND CGesture::PickWindow(CPoint center, int radius, DWORD skipPid)
{
	PickArg a;
	a.circle = CRect(center.x - radius, center.y - radius, center.x + radius, center.y + radius);
	a.center = center;
	a.skipPid = skipPid;
	a.best = NULL;
	a.bestArea = 0;
	a.containing = NULL;
	::EnumWindows(PickProc, (LPARAM)&a);   // 위에서 아래 순서로 온다
	if (a.containing) return a.containing;
	return a.best;
}
