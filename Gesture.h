// Gesture.h : 슬링 링. 오른쪽 버튼을 누른 채 그린 궤적이 원이면 창 하나를 고른다
//   전역 마우스 훅(WH_MOUSE_LL). 원이 아니고 거의 움직이지 않았으면 보통 오른쪽 클릭으로 돌려준다
#pragma once

struct GestureResult
{
	CPoint center;
	int radius;
	int laps;              // 1 = 보내기, 2 이상 = 보기 전용
	HWND target;           // 원 안에 든 창 (없으면 NULL)
	std::vector<POINT> trail;
};

class CGesture
{
public:
	static BOOL Install(HWND notify);
	static void Uninstall();
	static void SetEnabled(BOOL on) { sEnabled = on; }
	static void SetAcceptInjected(BOOL on) { sAcceptInjected = on; }   // 시험용: 프로그램이 넣은 마우스도 받는다
	static HWND PickWindow(CPoint center, int radius, DWORD skipPid);   // 원 안의 맨 위 창
	static BOOL IsCloaked(HWND hwnd);     // 클로크: 비밀번호·로그인·UAC 같은 창이면 TRUE (보내지 않는다)

private:
	// 훅은 따로 둔 스레드에서 건다. UI 스레드가 바쁠 때 윈도우가 훅을 떼어 버리지 않게
	static UINT HookThread(LPVOID param);
	static LRESULT CALLBACK HookProc(int code, WPARAM wParam, LPARAM lParam);
	static void Finish(CPoint up);
	static BOOL IsCircle(const std::vector<POINT>& pts, CPoint& center, int& radius, int& laps);
	static void ReplayRightClick(CPoint pt);

	static HHOOK sHook;
	static DWORD sThreadId;
	static HANDLE sReady;
	static HWND sNotify;
	static BOOL sEnabled;
	static BOOL sDown;
	static BOOL sInjecting;
	static BOOL sAcceptInjected;
	static std::vector<POINT> sPoints;
	static CPoint sLast;
	static double sPathLen;
};
