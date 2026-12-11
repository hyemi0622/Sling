// MainDlg.h : 본 창. 트레이에 숨어 있고, 생텀 목록과 넘어간/넘어온 창 목록을 보여 준다.
//   네트워크·제스처·연출·세션 전부를 여기서 잇는다 (처리는 UI 스레드 하나)
#pragma once
#include "resource.h"
#include "Net.h"
#include "Capture.h"
#include "Input.h"
#include "Gesture.h"
#include "FxWnd.h"
#include "PetWnd.h"
#include "GhostWnd.h"
#include "RemoteWnd.h"
#include "SmallDlgs.h"
#include "Theme.h"

#define SS_OFFERED    1    // 수락을 기다린다
#define SS_FOLDING    2    // 접히는 중 (프레임은 이미 보낸다)
#define SS_LIVE       3    // 아스트랄 창이 떠 있다

#define RS_ASKING     1    // 수락 창이 떠 있다
#define RS_ACCEPTED   2    // 수락했다, FX 시각을 기다린다
#define RS_UNFOLDING  3
#define RS_LIVE       4

// 보낸 창 하나. 여러 생텀에 동시에 갈 수 있다 (프레임은 같은 것을 모두에게, 조작권은 한 명)
struct SendSession
{
	int id;
	std::vector<std::string> invited;     // OFFER 를 보낸 생텀
	std::vector<std::string> accepted;    // 수락한 생텀 (프레임을 받는다)
	std::string ownerKey;                 // 지금 조작하는 생텀
	LONGLONG lastInputMs;                 // 조작자의 마지막 입력 (10초 쉬면 다른 사람에게 넘어간다)
	HWND target;
	CRect winRect;
	BOOL viewOnly;
	CPoint center;
	int radius;
	int state;
	CStreamer streamer;          // 찍기·압축은 따로 둔 스레드에서
	CGhostWnd* ghost;
	CPixels snapshot;
	LONGLONG offerMs;
	int frames, bytes;
	int fps, kbps;
	SendSession() : id(0), lastInputMs(0), target(NULL), viewOnly(FALSE), radius(0), state(0), ghost(NULL), offerMs(0), frames(0), bytes(0), fps(0), kbps(0) {}
	BOOL HasAccepted(const std::string& k) const { for (size_t i = 0; i < accepted.size(); i++) if (accepted[i] == k) return TRUE; return FALSE; }
};

struct RecvSession
{
	int id;
	std::string peerKey;
	CString title;
	int w, h;
	BOOL viewOnly;
	CPoint arrive;
	int radius;
	int state;
	CRemoteWnd* wnd;
	CPixels frame;
	CDeltaDecoder dec;
	BOOL haveFrame;
	int frames, bytes;
	int fps, kbps;
	RecvSession() : id(0), w(0), h(0), viewOnly(FALSE), radius(0), state(0), wnd(NULL), haveFrame(FALSE), frames(0), bytes(0), fps(0), kbps(0) {}
};

#define FS_OFFERED  1    // 파일: 수락을 기다린다
#define FS_SENDING  2    // 파일: 조각이 오간다

class CMainDlg : public CStrangeDlg
{
public:
	CMainDlg();
	virtual ~CMainDlg();
	BOOL FirstRun() const { return mFirstRun; }

protected:
	virtual BOOL OnInitDialog();
	virtual void OnCancel();
	virtual void OnOK();
	afx_msg void OnDestroy();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg LRESULT OnTray(WPARAM wParam, LPARAM lParam);
	afx_msg void OnTrayOpen();
	afx_msg void OnTrayExit();
	afx_msg void OnBtnPair();
	afx_msg void OnBtnUnpair();
	afx_msg void OnBtnConnect();
	afx_msg void OnBtnRecall();
	afx_msg void OnBtnHide();
	afx_msg void OnBtnAddr();
	afx_msg void OnBtnFirewall();
	afx_msg void OnBtnFile();
	afx_msg void OnChkHook();
	afx_msg void OnChkPet();
	afx_msg void OnChkBgm();
	afx_msg void OnChkPeek();
	afx_msg LRESULT OnNetConnectFailed(WPARAM, LPARAM);
	afx_msg LRESULT OnPetOpen(WPARAM, LPARAM);
	afx_msg LRESULT OnPetInfo(WPARAM, LPARAM);
	afx_msg LRESULT OnPetOff(WPARAM, LPARAM);
	afx_msg void OnNameChanged();
	afx_msg LRESULT OnNetPeer(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnNetMsg(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnNetLost(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnGesturePoint(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnGestureDone(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnGestureCancel(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnSendPick(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnSendSel(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnAcceptResult(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnFxDone(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnRemoteInput(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnRemoteClose(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnRemoteRune(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnRemoteCtrl(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnGhostClick(WPARAM wParam, LPARAM lParam);
	afx_msg LRESULT OnFrameReady(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()

private:
	// 설정
	void LoadSettings();
	void SaveName();
	void SavePeer(const std::string& key, const CString& name);
	void ForgetPeer(const std::string& key);
	CString IniPath();

	// 네트워크
	void HandleMsg(NetMsg* m);
	void ConnectPaired();
	void PingAll();
	void RequestPair(PeerInfo& peer);
	void ClearPeerSessions(const std::string& key);
	void TryConnect(PeerInfo& p);
	PeerInfo* FindPeer(const std::string& key);
	CString PeerName(const std::string& key);
	std::string SelectedPeerKey();

	// 세션
	SendSession* FindSend(int id);
	RecvSession* FindRecv(int id);
	void StartOffer(const std::vector<std::string>& peers);
	void StreamTick();
	void EndSend(int id, BOOL notifyPeers, BOOL burst);
	void DropSendPeer(SendSession* s, const std::string& key);   // 한 생텀만 빠진다. 아무도 없으면 세션 끝
	void EndRecv(int id, BOOL notifyPeer, BOOL fold);
	void SetOwner(SendSession* s, const std::string& key);       // 조작권을 넘기고 모두에게 알린다
	void OnOfferMsg(const std::string& key, CPacket& p);
	void OnFxMsg(const std::string& key, CPacket& p);
	void OnFrameMsg(const std::string& key, const std::string& data);
	void OnInputMsg(const std::string& key, const std::string& data);
	void OnRuneMsg(const std::string& key, CPacket& p);
	void OnPeekReqMsg(const std::string& key, CPacket& p);
	void OnPeekMsg(const std::string& key, CPacket& p);
	void ClosePortal();                 // 포탈과 보내기 창을 닫고 들여다보기를 그만둔다
	void PeekTick();                    // 내 바탕화면 작은 그림을 요청한 생텀들에게
	CString SessionPeerNames(SendSession* s);

	// 파일 보내기 (FileXfer.cpp)
	struct FileSend
	{
		int id; std::string peerKey; int state;
		std::vector<CString> paths, names; std::vector<LONGLONG> sizes;
		LONGLONG total, sent, fileSent = 0; int index; FILE* fp; DWORD lastShown;
		CPoint center; int radius;
		FileSend() : id(0), state(0), total(0), sent(0), index(0), fp(NULL), lastShown(0), radius(0) {}
	};
	struct FileRecv
	{
		int id; std::string peerKey; int state;
		std::vector<CString> names, saved; std::vector<LONGLONG> sizes; std::vector<BOOL> opened;
		LONGLONG total, got, fileGot = 0; int index; FILE* fp; CString dir; DWORD lastShown;
		FileRecv() : id(0), state(0), total(0), got(0), index(-1), fp(NULL), lastShown(0) {}
	};
	std::vector<FileSend*> mFileSends;
	std::vector<FileRecv*> mFileRecvs;
	std::map<int, int> mFileAsks;             // 수락 창 id(아주 작은 음수) → 전송 id
	std::vector<CString> mPendingFiles;       // 고른 파일 (친구 고르기 창이 닫히면 보낸다)
	BOOL PickFiles(std::vector<CString>& out);
	void OpenFilePortal(const GestureResult& g);
	void StartFileSend(const std::vector<std::string>& peers);
	void FileTick();
	FileSend* FindFileSend(int id);
	FileRecv* FindFileRecv(int id);
	void OnFileOfferMsg(const std::string& key, CPacket& p);
	void OnFileAcceptMsg(const std::string& key, CPacket& p, BOOL accepted);
	void OnFileDataMsg(const std::string& key, CPacket& p);
	void OnFileEndMsg(const std::string& key, CPacket& p);
	BOOL OnFileAskResult(int askId, BOOL accepted);
	void EndFileSend(int id, BOOL notifyPeer);
	void EndFileRecv(int id, BOOL notifyPeer, bool complete = false);
	void DropFilePeer(const std::string& key);
	int AddFileRows(int row);

	// 화면
	void RefreshPeerList();
	void RefreshSessionList();
	void SetStatus(const CString& s);
	void CheckFirewallResult();
	void ShowFirewallError(HRESULT result);
	HANDLE mFirewallProcess = nullptr;
	void Balloon(const CString& title, const CString& text);
	void AddTray();
	void RemoveTray();

	CNet mNet;
	CFxWnd mFx;
	CPetWnd mPet;
	CInputInjector mInjector;
	CString mMyName;
	std::string mMyKey;
	std::map<int, std::string> mPairAsks;   // 짝 맺기 물음 창 id(음수) → 상대 key
	std::map<std::string, ULONGLONG> mPairRequests;
	BOOL mFirstRun;
	std::map<std::string, PeerInfo> mPeers;
	std::vector<SendSession*> mSends;
	std::vector<RecvSession*> mRecvs;
	CStrangeList mPeerListCtrl;
	CStrangeList mSessionListCtrl;
	CListCtrl* mPeerList;
	CListCtrl* mSessionList;
	NOTIFYICONDATA mTray;
	BOOL mTrayAdded;
	DWORD mLastPing;
	int mNextSessionId;

	// 열려 있는 포탈 (제스처 뒤, 보내기 창이 떠 있는 동안)
	BOOL mPortalOpen;
	GestureResult mGesture;
	std::vector<std::string> mPortalPeers;    // 보내기 창의 줄 순서대로
	CSendDlg* mSendDlg;
	std::string mPeekKey;                     // 지금 포탈 속에 비치는 생텀
	std::vector<std::string> mPeekers;        // 내 바탕화면을 들여다보는 생텀들
	CWindowCapture mPeekCap;
	// 주소로 직접 건 연결: HELLO 가 오면 그 생텀에 이 주소를 적어 둔다 (브로드캐스트가 안 닿는 상대)
	CString mPendingIp;
	int mPendingPort;
	void SaveAddr(const std::string& key, const CString& ip, int port);
};
