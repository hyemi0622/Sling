#pragma once

#include "targetver.h"

#define VC_EXTRALEAN

// 소켓 헤더는 windows.h(afxwin.h) 보다 먼저 들어와야 한다
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>     // 어댑터 목록 (서브넷 브로드캐스트)

#include <afxwin.h>         // MFC 핵심
#include <afxext.h>         // MFC 확장
#include <afxcmn.h>         // 리스트 컨트롤 등 공용 컨트롤
#include <afxdlgs.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <objbase.h>
#include <dwmapi.h>

#include <math.h>
#include <time.h>
#include <stdlib.h>
#include <vector>
#include <string>
#include <map>

// GDI+ (JPEG 압축/해제). min/max 매크로와 충돌하지 않게 따로 정의한다
#include <algorithm>
namespace Gdiplus
{
	using std::min;
	using std::max;
}
#include <gdiplus.h>

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "dwmapi.lib")

// 공용 컨트롤 6.0
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

// 창 사이에서 주고받는 메시지. 고유한 번호를 유지하기 위해 여기에서만 정의한다.
enum SlingWindowMessage : UINT
{
	WM_NET_PEER = WM_APP + 1, // lParam = PeerInfo*
	WM_NET_MSG,               // lParam = NetMsg*
	WM_NET_LOST,              // lParam = NetMsg*
	WM_GESTURE_POINT,         // wParam = x, lParam = y
	WM_GESTURE_DONE,          // lParam = GestureResult*
	WM_GESTURE_CANCEL,
	WM_REMOTE_INPUT,          // lParam = InputEvent*
	WM_REMOTE_CLOSE,          // wParam = sessionId
	WM_GHOST_CLICK,           // wParam = sessionId
	WM_TRAY,
	WM_SEND_PICK,             // wParam = 선택 비트마스크 (0 = 닫기)
	WM_FX_DONE,               // wParam = sessionId, lParam = 효과 단계
	WM_ACCEPT_RESULT,         // wParam = sessionId, lParam = 수락 여부
	WM_SEND_SEL,              // wParam = 첫 선택 줄
	WM_REMOTE_RUNE,           // lParam = RuneStroke*
	WM_REMOTE_CTRL,           // wParam = sessionId
	WM_FRAME_READY,           // wParam = sessionId
	WM_PET_OPEN,
	WM_PET_INFO,              // 반환값 = 연결된 친구 수
	WM_PET_OFF,
	WM_NET_CONNECT_FAILED     // lParam = NetMsg*
};

// 색 (주황 불꽃 / 아스트랄 파랑 / 거부 빨강) - 이 셋만 쓴다
#define COLOR_FIRE      RGB(255, 140, 30)
#define COLOR_FIRE_HOT  RGB(255, 230, 120)
#define COLOR_ASTRAL    RGB(90, 170, 255)
#define COLOR_REFUSE    RGB(230, 60, 60)
