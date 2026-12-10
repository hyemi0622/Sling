// Capture.h : 창 하나를 찍고, 바뀐 타일만 JPEG 로 묶는다
//   FRAME 본문: [세션id][w][h][키프레임 1/0][타일 수] 그리고 타일마다 [x][y][w][h][jpeg 길이][jpeg]
#pragma once
#include "Pixels.h"

#define TILE 32

#include <atomic>

// 다른 앱이 겹쳐 보여도 선택한 창의 PrintWindow 결과만 사용한다.
class CWindowCapture
{
public:
	CWindowCapture();
	BOOL Grab(HWND hwnd, CPixels& out, CRect& winRect);
private:
	CDib mDib;
};

class CDeltaEncoder
{
public:
	CDeltaEncoder();
	void Reset();
	// 바뀐 데가 없으면 FALSE (보낼 것 없음)
	BOOL Encode(int sessionId, const CPixels& frame, BOOL forceKey, std::string& out, BOOL& wasKey, int& bytes);
	int mQuality;
private:
	CPixels mPrev;
	DWORD mLastKeyTick;
};

class CDeltaDecoder
{
public:
	// 받은 FRAME 본문을 frame 에 적용한다. 크기가 다르면 frame 을 다시 만든다
	BOOL Apply(const std::string& payload, int& sessionId, CPixels& frame, BOOL& wasKey);
};

// 창 제목 (없으면 클래스 이름)
CString WindowTitle(HWND hwnd);

#define WM_FRAME_READY (WM_APP + 17)   // wParam = sessionId. 스트리머가 새 프레임을 만들었다

// 창 찍기와 압축을 따로 둔 스레드에서 한다 (UI 스레드가 끊기지 않게).
// UI가 전송할 프레임을 가져갈 때까지 다음 델타를 만들지 않는다.
class CStreamer
{
public:
	CStreamer();
	~CStreamer();
	void Start(HWND target, int sessionId, HWND notify);
	void Stop();
	BOOL Take(std::string& payload, CRect& winRect, int& bytes, BOOL& wasKey);   // 들고 있던 프레임을 가져간다 (없으면 FALSE)
	void ForceKey() { mForceKey = TRUE; }
	void SetPaused(BOOL p) { mPaused = p; }
private:
	static UINT Thread(LPVOID param);
	HWND mTarget, mNotify;
	int mSessionId;
	std::atomic<bool> mRunning, mForceKey, mPaused;
	HANDLE mDone;
	CRITICAL_SECTION mLock;
	std::string mPayload;
	CRect mRect;
	int mBytes;
	BOOL mWasKey;
};
