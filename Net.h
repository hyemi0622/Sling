// Net.h : 같은 와이파이 안의 생텀(친구 노트북)을 찾고, TCP 로 메시지를 주고받는다
//   - 찾기: UDP 브로드캐스트 "SLNG|이름|기기키|TCP포트" 를 2초마다
//   - 연결: 생텀 하나에 TCP 하나. 첫 메시지는 HELLO(이름|기기키)
//   - 받은 메시지는 WM_NET_MSG 로 창에 넘긴다 (처리는 UI 스레드만)
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#define MSG_HELLO      1    // 이름|키
#define MSG_OFFER      2    // 세션id, 제목, w, h            (창을 보내겠다)
#define MSG_ACCEPT     3    // 세션id
#define MSG_REJECT     4    // 세션id
#define MSG_FRAME      5    // 세션id + 타일 묶음           (Capture.h 참고)
#define MSG_INPUT      6    // InputEvent                  (받은 쪽 -> 보낸 쪽)
#define MSG_RECALL     7    // 세션id                       (되감기, 양쪽 어디서든)
#define MSG_PING       8    // t0 (내 시계)
#define MSG_PONG       9    // t0, t1 (상대 시계)
#define MSG_FX         10   // 세션id, 상대 시계로 바꾼 시작 시각, 중심x, 중심y, 반지름, 플래그
#define MSG_HELLO_PORT_IN_HELLO 1   // HELLO = 이름, 키, (듣는 TCP 포트)
#define MSG_PAIR_REQ   11   // (내용 없음) 상대 화면에 수락/거절 창
#define MSG_PAIR_OK    12   //
#define MSG_PAIR_NO    13   //
#define MSG_RUNE       14   // 세션id, 그림 w, h, 점 수, (x,y)...   (받은 쪽 -> 보낸 쪽: 창 위 주석 선)
#define MSG_CONTROL_REQ 15  // 세션id                               (받은 쪽 -> 보낸 쪽: 조작권 요청)
#define MSG_CONTROL    16   // 세션id, 조작자 키, 조작자 이름        (보낸 쪽 -> 모든 받은 쪽)
#define MSG_PEEK_REQ   17   // 1 시작 / 0 그만                       (포탈을 연 쪽 -> 생텀: 바탕화면 살짝 보여 줘)
#define MSG_PEEK       18   // jpeg (320px 바탕화면)
#define MSG_FILE_OFFER 19   // 전송id, 개수, 전체 바이트(64), [이름, 크기(64)]...   (파일을 보내겠다)
#define MSG_FILE_ACCEPT 20  // 전송id
#define MSG_FILE_REJECT 21  // 전송id                                            (거절, 또는 도중 취소. 양쪽 어디서든)
#define MSG_FILE_DATA  22   // 전송id, 파일 번호, 바이트 조각
#define MSG_FILE_END   23   // 전송id                                            (다 보냈다)

struct PeerInfo
{
	std::string key;        // 기기 키 (8자리 16진수)
	CString name;
	CString ip;
	int tcpPort;
	DWORD lastSeen;         // GetTickCount
	BOOL paired;            // 짝을 맺었다 (peers.ini)
	BOOL manual;            // 주소로 직접 건 상대 (브로드캐스트에 안 보여도 주소로 다시 건다)
	BOOL connected;
	double clockOffset;     // 상대 시계 - 내 시계 (ms). 핑으로 잰다
	int rttMs;
	DWORD lastConnectTry = 0;
	DWORD waitSince;        // 보이는데 연결이 안 된 채로 기다리기 시작한 때 (키가 작은 쪽도 6초 뒤엔 직접 건다)
	PeerInfo() : tcpPort(0), lastSeen(0), paired(FALSE), manual(FALSE), connected(FALSE), clockOffset(0), rttMs(0), waitSince(0) {}
};

struct NetMsg
{
	std::string key;
	CString ip;             // 연결 상대 주소 (HELLO 때 쓴다)
	int type;
	int port;
	std::string data;
};

// 메시지 본문 읽고 쓰기 (리틀엔디언 정수 + 길이 붙은 문자열)
class CPacket
{
public:
	CPacket() : mPos(0) {}
	CPacket(const std::string& s) : mBuf(s), mPos(0) {}
	void PutInt(int v);
	void PutInt64(LONGLONG v);
	void PutDouble(double v);
	void PutStr(const CString& s);          // UTF-8
	void PutBytes(const std::string& s);    // 길이 + 바이트
	int GetInt();
	LONGLONG GetInt64();
	double GetDouble();
	CString GetStr();
	std::string GetBytes();
	BOOL AtEnd() const { return mPos == mBuf.size(); }
	bool Valid() const { return mValid; }
	const std::string& Data() const { return mBuf; }
private:
	std::string mBuf;
	size_t mPos;
	bool mValid = true;
};

class CNet
{
public:
	CNet();
	~CNet();

	BOOL Start(HWND notify, const CString& myName, const std::string& myKey, int tcpPort, int udpPort);
	void Stop();
	void SetName(const CString& name);
	static bool ValidKey(const std::string& key);
	int TcpPort() const { return mTcpPort; }

	bool ConnectAsync(const CString& ip, int port, const std::string& expectKey,
	                  bool reportFailure = false);
	static std::vector<CString> LocalIps();     // 어댑터마다의 내 주소 (가상 어댑터 포함)
	BOOL IsConnected(const std::string& key);
	void Send(const std::string& key, int type, const std::string& data, int coalesce = 0);
	// coalesce != 0 이면 큐에 같은 coalesce 값이 있을 때 그것을 바꿔 넣는다 (느린 상대에게 프레임이 쌓이지 않게)
	int QueueDepth(const std::string& key);     // 그 상대의 보내기 큐에 쌓인 메시지 수 (파일 조각 흐름 조절용)
	void Disconnect(const std::string& key);
	static LONGLONG NowMs();                    // 내 시계 (ms)
	static CString LocalIp();                   // 내 주소 (상대에게 불러 줄 것)

private:
	struct Conn
	{
		SOCKET sock = INVALID_SOCKET;
		std::string key;
		std::string expectKey;
		std::deque<std::pair<int, std::string>> queue;
		size_t queuedBytes = 0;
		std::condition_variable ready;
		std::atomic<bool> closing{false};
		bool outgoing = false;
		bool reportFailure = false;
		int port = 0;
		CString ip;
	};
	using Connection = std::shared_ptr<Conn>;
	bool StartWorker(std::function<void()> run); // mLock held
	void DiscoveryLoop();
	void ListenLoop();
	void ConnectTo(const CString& ip, int port, const std::string& expectKey, bool reportFailure);
	bool StartConnection(SOCKET s, const CString& ip, int port, const std::string& expectKey,
	                     bool outgoing, bool reportFailure);
	void Receive(const Connection& c);
	void Transmit(const Connection& c);
	void Close(const Connection& c);
	void Post(UINT msg, const std::string& key, int type, const std::string& data,
	          const CString& ip = CString(), int port = 0);
	std::vector<DWORD> SubnetBroadcasts();
	static BOOL SendAll(SOCKET s, const char* p, int len);
	static BOOL RecvAll(SOCKET s, char* p, int len);
	std::string MakeHello(); // mLock held

	HWND mNotify;
	CString mMyName;
	std::string mMyKey;
	int mTcpPort, mUdpPort;
	SOCKET mListen;
	SOCKET mUdp;
	std::atomic<bool> mRunning{false};
	std::mutex mLock;
	std::condition_variable mWorkersDone;
	size_t mWorkers = 0;
	std::vector<Connection> mConns;
	std::vector<std::string> mConnecting;
};
