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

// 앱 안에서 주고받는 메시지
#define WM_NET_PEER      (WM_APP + 1)    // lParam = PeerInfo*  (찾기 패킷이 왔다)
#define WM_NET_MSG       (WM_APP + 2)    // lParam = NetMsg*    (TCP 메시지가 왔다)
#define WM_NET_LOST      (WM_APP + 3)    // lParam = NetMsg*    (연결이 끊겼다, key 만 들어 있다)
#define WM_GESTURE_POINT (WM_APP + 4)    // wParam = x, lParam = y  (오른쪽 버튼 궤적 점)
#define WM_GESTURE_DONE  (WM_APP + 5)    // lParam = GestureResult*
#define WM_GESTURE_CANCEL (WM_APP + 6)   // 궤적이 원이 아니었다 (불꽃만 지운다)
#define WM_REMOTE_INPUT  (WM_APP + 7)    // 받은 창에서 입력이 있었다. lParam = InputEvent*
#define WM_REMOTE_CLOSE  (WM_APP + 8)    // 받은 창에서 되감기를 눌렀다. wParam = sessionId
#define WM_GHOST_CLICK   (WM_APP + 9)    // 아스트랄 창을 눌렀다. wParam = sessionId
#define WM_TRAY          (WM_APP + 10)
#define WM_SEND_PICK     (WM_APP + 11)   // 보내기 창에서 생텀을 골랐다. wParam = 고른 줄의 비트마스크 (0 = 닫기)
#define WM_SEND_SEL      (WM_APP + 14)   // 보내기 창에서 선택이 바뀌었다. wParam = 첫 선택 줄 (들여다보기 대상)
#define WM_REMOTE_RUNE   (WM_APP + 15)   // 받은 창 위에 주석 선을 그렸다. lParam = RuneStroke*
#define WM_NET_CONNECT_FAILED (WM_APP + 18) // lParam = NetMsg*
#define WM_REMOTE_CTRL   (WM_APP + 16)   // 받은 창에서 조작권을 요청했다. wParam = sessionId

// 색 (주황 불꽃 / 아스트랄 파랑 / 거부 빨강) - 이 셋만 쓴다
#define COLOR_FIRE      RGB(255, 140, 30)
#define COLOR_FIRE_HOT  RGB(255, 230, 120)
#define COLOR_ASTRAL    RGB(90, 170, 255)
#define COLOR_REFUSE    RGB(230, 60, 60)
