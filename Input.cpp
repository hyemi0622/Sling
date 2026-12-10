#include "pch.h"
#include "Input.h"
#include "Sling.h"
#include "Net.h"

std::string InputEvent::Pack() const
{
	CPacket p;
	p.PutInt(sessionId); p.PutInt(kind); p.PutInt(x); p.PutInt(y); p.PutInt(data); p.PutInt(flags);
	return p.Data();
}

BOOL InputEvent::Unpack(const std::string& s)
{
	if (s.size() != 24) return FALSE;
	CPacket p(s);
	sessionId = p.GetInt(); kind = p.GetInt(); x = p.GetInt(); y = p.GetInt(); data = p.GetInt(); flags = p.GetInt();
	if (kind < IN_MOVE || kind > IN_CHAR) return FALSE;
	if (kind == IN_CHAR) return data >= 0x20 && data <= 0xFFFF;
	if (kind == IN_KEYDOWN || kind == IN_KEYUP)
		return IsControlKey(data) || (data >= '0' && data <= '9') || (data >= 'A' && data <= 'Z');
	return kind != IN_WHEEL || (data >= -1200 && data <= 1200);
}

BOOL IsControlKey(int vk)
{
	switch (vk)
	{
	case VK_BACK: case VK_TAB: case VK_RETURN: case VK_ESCAPE: case VK_DELETE: case VK_INSERT:
	case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
	case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LSHIFT: case VK_RSHIFT: case VK_LCONTROL: case VK_RCONTROL:
	case VK_CAPITAL: case VK_HANGUL: case VK_HANJA:
		return TRUE;
	}
	if (vk >= VK_F1 && vk <= VK_F12) return TRUE;
	return FALSE;
}

static BOOL IsExtendedKey(int vk)
{
	switch (vk)
	{
	case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
	case VK_INSERT: case VK_DELETE: case VK_RCONTROL: case VK_RMENU: case VK_DIVIDE: case VK_NUMLOCK:
		return TRUE;
	}
	return FALSE;
}

CInputInjector::CInputInjector() : mLastFront(0) {}

void CInputInjector::BringToFront(HWND target)
{
	HWND root = ::GetAncestor(target, GA_ROOT);
	HWND fg = ::GetForegroundWindow();
	if (fg == root || (fg && ::GetAncestor(fg, GA_ROOTOWNER) == root)) return;
	// 포그라운드 권한: 지금 앞에 있는 창의 스레드에 잠깐 붙었다가 뗀다 (Alt 를 누르는 수는 메뉴를 닫아 버린다)
	DWORD me = ::GetCurrentThreadId();
	DWORD other = fg ? ::GetWindowThreadProcessId(fg, NULL) : 0;
	if (other && other != me) ::AttachThreadInput(me, other, TRUE);
	::SetForegroundWindow(root);
	::BringWindowToTop(root);
	if (other && other != me) ::AttachThreadInput(me, other, FALSE);
	// 실제로 앞에 올 때까지 잠깐 기다린다 (키가 엉뚱한 창으로 가지 않게)
	for (int i = 0; i < 20; i++)
	{
		HWND now = ::GetForegroundWindow();
		if (now == root || (now && ::GetAncestor(now, GA_ROOTOWNER) == root)) break;
		::Sleep(10);
	}
}

BOOL CInputInjector::Inject(HWND target, const CRect& winRect, const InputEvent& e)
{
	if (!::IsWindow(target)) return FALSE;
	INPUT in;
	memset(&in, 0, sizeof(in));

	if (e.kind >= IN_MOVE && e.kind <= IN_WHEEL)
	{
		if (e.x < 0 || e.y < 0 || e.x >= winRect.Width() || e.y >= winRect.Height()) return FALSE;
		int sx = winRect.left + e.x, sy = winRect.top + e.y;
		int vx = ::GetSystemMetrics(SM_XVIRTUALSCREEN), vy = ::GetSystemMetrics(SM_YVIRTUALSCREEN);
		int vw = ::GetSystemMetrics(SM_CXVIRTUALSCREEN), vh = ::GetSystemMetrics(SM_CYVIRTUALSCREEN);
		if (vw <= 0 || vh <= 0 || sx < vx || sy < vy || sx >= vx + vw || sy >= vy + vh) return FALSE;
		in.type = INPUT_MOUSE;
		in.mi.dx = (LONG)(((double)(sx - vx) + 0.5) * 65535.0 / vw);
		in.mi.dy = (LONG)(((double)(sy - vy) + 0.5) * 65535.0 / vh);
		in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
		HWND root = ::GetAncestor(target, GA_ROOT);
		auto targetsWindow = [&] {
			HWND under = ::WindowFromPoint(CPoint(sx, sy));
			return under && (::GetAncestor(under, GA_ROOT) == root ||
			                 ::GetAncestor(under, GA_ROOTOWNER) == root);
		};
		if (!targetsWindow() && (e.kind == IN_LDOWN || e.kind == IN_RDOWN || e.kind == IN_MDOWN))
			BringToFront(target);
		if (!targetsWindow()) return FALSE;
		switch (e.kind)
		{
		case IN_LDOWN: in.mi.dwFlags |= MOUSEEVENTF_LEFTDOWN; break;
		case IN_LUP:   in.mi.dwFlags |= MOUSEEVENTF_LEFTUP; break;
		case IN_RDOWN: in.mi.dwFlags |= MOUSEEVENTF_RIGHTDOWN; break;
		case IN_RUP:   in.mi.dwFlags |= MOUSEEVENTF_RIGHTUP; break;
		case IN_MDOWN: in.mi.dwFlags |= MOUSEEVENTF_MIDDLEDOWN; break;
		case IN_MUP:   in.mi.dwFlags |= MOUSEEVENTF_MIDDLEUP; break;
		case IN_WHEEL: in.mi.dwFlags |= MOUSEEVENTF_WHEEL; in.mi.mouseData = (DWORD)e.data; break;
		}
		return ::SendInput(1, &in, sizeof(INPUT)) == 1;
	}

	BringToFront(target);
	// 그래도 앞에 오지 못했으면 키를 버린다. 다른 창에 글자가 들어가는 것보다 낫다
	{
		HWND root = ::GetAncestor(target, GA_ROOT);
		HWND now = ::GetForegroundWindow();
		if (now != root && !(now && ::GetAncestor(now, GA_ROOTOWNER) == root)) return FALSE;
	}
	in.type = INPUT_KEYBOARD;
	if (e.kind == IN_CHAR)
	{
		// 영문·숫자·기호는 진짜 키처럼 넣는다 (콘솔·게임은 유니코드 주입을 안 받는다). 한글 등은 유니코드로
		SHORT vks = (e.data < 128) ? ::VkKeyScanW((WCHAR)e.data) : -1;
		if (vks != -1 && (vks & 0xFF) != 0xFF)
		{
			int vk = vks & 0xFF, shift = (vks >> 8) & 0x7;
			INPUT seq[6];
			int n = 0;
			memset(seq, 0, sizeof(seq));
			if (shift & 1) { seq[n].type = INPUT_KEYBOARD; seq[n].ki.wVk = VK_SHIFT; n++; }
			if (shift & 2) { seq[n].type = INPUT_KEYBOARD; seq[n].ki.wVk = VK_CONTROL; n++; }
			seq[n].type = INPUT_KEYBOARD; seq[n].ki.wVk = (WORD)vk; seq[n].ki.wScan = (WORD)::MapVirtualKey(vk, MAPVK_VK_TO_VSC); n++;
			seq[n] = seq[n - 1]; seq[n].ki.dwFlags = KEYEVENTF_KEYUP; n++;
			if (shift & 2) { seq[n].type = INPUT_KEYBOARD; seq[n].ki.wVk = VK_CONTROL; seq[n].ki.dwFlags = KEYEVENTF_KEYUP; n++; }
			if (shift & 1) { seq[n].type = INPUT_KEYBOARD; seq[n].ki.wVk = VK_SHIFT; seq[n].ki.dwFlags = KEYEVENTF_KEYUP; n++; }
			return ::SendInput(n, seq, sizeof(INPUT)) == static_cast<UINT>(n);
		}
		in.ki.wScan = (WORD)e.data;
		in.ki.dwFlags = KEYEVENTF_UNICODE;
		INPUT pair[] = {in, in};
		pair[1].ki.dwFlags |= KEYEVENTF_KEYUP;
		return ::SendInput(2, pair, sizeof(INPUT)) == 2;
	}
	else if (e.kind == IN_KEYDOWN || e.kind == IN_KEYUP)
	{
		in.ki.wVk = (WORD)e.data;
		in.ki.wScan = (WORD)::MapVirtualKey(e.data, MAPVK_VK_TO_VSC);
		in.ki.dwFlags = (e.kind == IN_KEYUP ? KEYEVENTF_KEYUP : 0) | (IsExtendedKey(e.data) ? KEYEVENTF_EXTENDEDKEY : 0);
		return ::SendInput(1, &in, sizeof(INPUT)) == 1;
	}
	return FALSE;
}
