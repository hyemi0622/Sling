// Input.h : 받은 창에서 일어난 입력을 보낸 쪽의 진짜 창에 넣는다
#pragma once

#define IN_MOVE     1
#define IN_LDOWN    2
#define IN_LUP      3
#define IN_RDOWN    4
#define IN_RUP      5
#define IN_MDOWN    6
#define IN_MUP      7
#define IN_WHEEL    8     // data = 델타
#define IN_KEYDOWN  9     // data = 가상키
#define IN_KEYUP    10
#define IN_CHAR     11    // data = 유니코드 글자

struct InputEvent
{
	int sessionId;
	int kind;
	int x, y;          // 창 그림 기준 좌표
	int data;
	int flags;
	std::string Pack() const;
	BOOL Unpack(const std::string& s);
};

// 글자(WM_CHAR)로 오지 않는, 가상키로 보내야 하는 키인지
BOOL IsControlKey(int vk);

class CInputInjector
{
public:
	CInputInjector();
	// winRect: 진짜 창의 화면 위치 (그림 좌표 -> 화면 좌표 변환에 쓴다)
	BOOL Inject(HWND target, const CRect& winRect, const InputEvent& e);   // FALSE 면 버렸다 (창을 앞에 못 가져옴)
private:
	void BringToFront(HWND target);
	DWORD mLastFront;
};
