#include "pch.h"
#include "Net.h"

// ---------------------------------------------------------------- CPacket

void CPacket::PutInt(int v) { mBuf.append((const char*)&v, 4); }
void CPacket::PutInt64(LONGLONG v) { mBuf.append((const char*)&v, 8); }
void CPacket::PutDouble(double v) { mBuf.append((const char*)&v, 8); }
void CPacket::PutStr(const CString& s)
{
	CStringA utf8;
	int n = ::WideCharToMultiByte(CP_UTF8, 0, s, -1, NULL, 0, NULL, NULL);
	if (n > 0)
	{
		std::vector<char> buf(n);
		::WideCharToMultiByte(CP_UTF8, 0, s, -1, &buf[0], n, NULL, NULL);
		utf8 = &buf[0];
	}
	PutBytes(std::string((const char*)utf8, utf8.GetLength()));
}
void CPacket::PutBytes(const std::string& s) { PutInt((int)s.size()); mBuf.append(s); }
int CPacket::GetInt()
{
	if (mPos + 4 > mBuf.size()) { mValid = false; mPos = mBuf.size(); return 0; }
	int v; memcpy(&v, &mBuf[mPos], 4); mPos += 4; return v;
}
LONGLONG CPacket::GetInt64()
{
	if (mPos + 8 > mBuf.size()) { mValid = false; mPos = mBuf.size(); return 0; }
	LONGLONG v; memcpy(&v, &mBuf[mPos], 8); mPos += 8; return v;
}
double CPacket::GetDouble()
{
	if (mPos + 8 > mBuf.size()) { mValid = false; mPos = mBuf.size(); return 0; }
	double v; memcpy(&v, &mBuf[mPos], 8); mPos += 8; return v;
}
std::string CPacket::GetBytes()
{
	int n = GetInt();
	if (n < 0 || mPos + (size_t)n > mBuf.size()) { mValid = false; mPos = mBuf.size(); return std::string(); }
	std::string s = mBuf.substr(mPos, n);
	mPos += n;
	return s;
}
CString CPacket::GetStr()
{
	std::string s = GetBytes();
	CString out;
	if (s.empty()) return out;
	int n = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), NULL, 0);
	if (n <= 0 || s.find('\0') != std::string::npos) { mValid = false; return out; }
	if (n > 0)
	{
		::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), out.GetBuffer(n), n);
		out.ReleaseBuffer(n);
	}
	return out;
}

// ---------------------------------------------------------------- CNet

namespace
{
	constexpr int MaxMessageBytes = 16 * 1024 * 1024;
	constexpr size_t MaxQueueBytes = 24 * 1024 * 1024;
	constexpr size_t MaxConnections = 48;

	std::string Frame(int type, const std::string& data)
	{
		int len = static_cast<int>(data.size());
		std::string frame(reinterpret_cast<const char*>(&type), sizeof(type));
		frame.append(reinterpret_cast<const char*>(&len), sizeof(len));
		frame.append(data);
		return frame;
	}
}

CNet::CNet() : mNotify(NULL), mTcpPort(0), mUdpPort(0), mListen(INVALID_SOCKET), mUdp(INVALID_SOCKET) {}
CNet::~CNet() { Stop(); }

bool CNet::ValidKey(const std::string& key)
{
	return key.size() == 8 && key.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
}

void CNet::SetName(const CString& name)
{
	std::lock_guard<std::mutex> lock(mLock);
	mMyName = name.Left(64);
}

bool CNet::StartWorker(std::function<void()> run)
{
	++mWorkers;
	try
	{
		std::thread([this, run = std::move(run)] {
			run();
			std::lock_guard<std::mutex> lock(mLock);
			if (--mWorkers == 0) mWorkersDone.notify_all();
		}).detach();
		return true;
	}
	catch (const std::system_error&)
	{
		--mWorkers;
		return false;
	}
}

CString CNet::LocalIp()
{
	// 바깥으로 나가는 UDP 소켓을 하나 만들어 '연결'해 보면 쓰이는 인터페이스 주소를 알 수 있다 (실제로 보내지 않는다)
	SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (s == INVALID_SOCKET) return L"?";
	sockaddr_in to;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons(53);
	inet_pton(AF_INET, "8.8.8.8", &to.sin_addr);
	CString out = L"?";
	if (connect(s, (sockaddr*)&to, sizeof(to)) == 0)
	{
		sockaddr_in me;
		int len = sizeof(me);
		if (getsockname(s, (sockaddr*)&me, &len) == 0)
		{
			char ip[64];
			inet_ntop(AF_INET, &me.sin_addr, ip, sizeof(ip));
			out = CString(ip);
		}
	}
	closesocket(s);
	return out;
}

LONGLONG CNet::NowMs()
{
	LARGE_INTEGER f, c;
	::QueryPerformanceFrequency(&f);
	::QueryPerformanceCounter(&c);
	return c.QuadPart * 1000 / f.QuadPart;
}

BOOL CNet::Start(HWND notify, const CString& myName, const std::string& myKey, int tcpPort, int udpPort)
{
	mNotify = notify;
	mMyName = myName.Left(64);
	mMyKey = myKey;
	mUdpPort = udpPort;
	if (tcpPort <= 0 || tcpPort > 65535 || !ValidKey(myKey)) return FALSE;

	// TCP 듣기. 포트가 쓰이고 있으면 다음 포트를 쓴다 (한 컴퓨터에 두 개 띄울 때)
	mListen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (mListen == INVALID_SOCKET) return FALSE;
	sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	BOOL yes = TRUE;
	setsockopt(mListen, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&yes, sizeof(yes));
	BOOL bound = FALSE;
	for (int p = tcpPort; p < tcpPort + 20 && p <= 65535; p++)
	{
		addr.sin_port = htons((u_short)p);
		if (bind(mListen, (sockaddr*)&addr, sizeof(addr)) == 0) { mTcpPort = p; bound = TRUE; break; }
	}
	if (!bound || listen(mListen, 8) != 0) { closesocket(mListen); mListen = INVALID_SOCKET; return FALSE; }

	// UDP 찾기 (여럿이 같은 포트를 들을 수 있게 REUSEADDR)
	if (udpPort > 0)
	{
		mUdp = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
		setsockopt(mUdp, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof(yes));
		setsockopt(mUdp, SOL_SOCKET, SO_BROADCAST, (const char*)&yes, sizeof(yes));
		addr.sin_port = htons((u_short)udpPort);
		if (bind(mUdp, (sockaddr*)&addr, sizeof(addr)) != 0) { closesocket(mUdp); mUdp = INVALID_SOCKET; }
	}

	bool listening;
	{
		std::lock_guard<std::mutex> lock(mLock);
		mRunning = true;
		listening = StartWorker([this] { ListenLoop(); });
		if (listening && mUdp != INVALID_SOCKET) StartWorker([this] { DiscoveryLoop(); });
	}
	if (!listening) Stop();
	return listening;
}

void CNet::Stop()
{
	std::unique_lock<std::mutex> lock(mLock);
	mRunning = false;
	for (const auto& c : mConns) Close(c);
	mWorkersDone.wait(lock, [this] { return mWorkers == 0; });
	if (mListen != INVALID_SOCKET) closesocket(mListen);
	if (mUdp != INVALID_SOCKET) closesocket(mUdp);
	mListen = mUdp = INVALID_SOCKET;
	mNotify = NULL;
}

std::string CNet::MakeHello()
{
	CPacket p;
	p.PutStr(mMyName);
	p.PutBytes(mMyKey);
	p.PutInt(mTcpPort);      // 상대가 나중에 이 주소:포트로 다시 걸 수 있게
	return p.Data();
}

// 찾기: 2초마다 내 소식을 브로드캐스트하고, 들려오는 소식은 창에 넘긴다
void CNet::DiscoveryLoop()
{
	DWORD lastSend = 0;
	while (mRunning)
	{
		DWORD now = ::GetTickCount();
		if (now - lastSend > 2000)
		{
			lastSend = now;
			CStringA line;
			CStringA nameUtf8;
			{
				CString name;
				{
					std::lock_guard<std::mutex> lock(mLock);
					name = mMyName;
				}
				name.Replace(L'|', L' ');
				int n = ::WideCharToMultiByte(CP_UTF8, 0, name, -1, NULL, 0, NULL, NULL);
				std::vector<char> buf(n > 0 ? n : 1);
				if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, name, -1, &buf[0], n, NULL, NULL);
				nameUtf8 = n > 0 ? &buf[0] : "";
			}
			line.Format("SLNG|%s|%s|%d", (const char*)nameUtf8, mMyKey.c_str(), mTcpPort);
			sockaddr_in to;
			memset(&to, 0, sizeof(to));
			to.sin_family = AF_INET;
			to.sin_port = htons((u_short)mUdpPort);
			to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
			sendto(mUdp, line, line.GetLength(), 0, (sockaddr*)&to, sizeof(to));
			// 255.255.255.255 는 어댑터 하나로만 나간다(가상 어댑터로 새기도 한다). 어댑터마다 그 서브넷 브로드캐스트로도 보낸다
			{
				std::vector<DWORD> bcasts = SubnetBroadcasts();
				for (size_t i = 0; i < bcasts.size(); i++)
				{
					to.sin_addr.s_addr = bcasts[i];
					sendto(mUdp, line, line.GetLength(), 0, (sockaddr*)&to, sizeof(to));
				}
			}
			// 같은 컴퓨터의 다른 인스턴스도 들을 수 있게 루프백에도 보낸다
			to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
			sendto(mUdp, line, line.GetLength(), 0, (sockaddr*)&to, sizeof(to));
		}

		fd_set fds;
		FD_ZERO(&fds);
		FD_SET(mUdp, &fds);
		timeval tv = { 0, 300000 };
		int r = select(0, &fds, NULL, NULL, &tv);
		if (r <= 0 || !mRunning) continue;
		char buf[512];
		sockaddr_in from;
		int fromLen = sizeof(from);
		int n = recvfrom(mUdp, buf, sizeof(buf) - 1, 0, (sockaddr*)&from, &fromLen);
		if (n <= 0) continue;
		buf[n] = 0;
		if (strncmp(buf, "SLNG|", 5) != 0) continue;
		// 쪼개기
		CStringA s(buf + 5);
		int p1 = s.Find('|');
		int p2 = (p1 >= 0) ? s.Find('|', p1 + 1) : -1;
		if (p1 < 0 || p2 < 0) continue;
		CStringA nameUtf8 = s.Left(p1);
		std::string key = (const char*)s.Mid(p1 + 1, p2 - p1 - 1);
		CStringA portText = s.Mid(p2 + 1);
		char* end = nullptr;
		long port = strtol(portText, &end, 10);
		if (*end || port <= 0 || port > 65535 || !ValidKey(key) || key == mMyKey) continue;      // 내 소리

		PeerInfo* info = new PeerInfo;
		info->key = key;
		info->tcpPort = port;
		{
			int wn = ::MultiByteToWideChar(CP_UTF8, 0, nameUtf8, -1, NULL, 0);
			if (wn > 0) { ::MultiByteToWideChar(CP_UTF8, 0, nameUtf8, -1, info->name.GetBuffer(wn), wn); info->name.ReleaseBuffer(); }
		}
		char ip[64];
		inet_ntop(AF_INET, &from.sin_addr, ip, sizeof(ip));
		info->ip = CString(ip);
		info->lastSeen = ::GetTickCount();
		if (!::PostMessage(mNotify, WM_NET_PEER, 0, (LPARAM)info))
			delete info;
	}
}

void CNet::ListenLoop()
{
	while (mRunning)
	{
		fd_set readable;
		FD_ZERO(&readable);
		FD_SET(mListen, &readable);
		timeval timeout = {0, 300000};
		if (select(0, &readable, NULL, NULL, &timeout) <= 0 || !mRunning) continue;

		sockaddr_in peer{};
		int length = sizeof(peer);
		SOCKET sock = accept(mListen, reinterpret_cast<sockaddr*>(&peer), &length);
		if (sock == INVALID_SOCKET) continue;
		char address[INET_ADDRSTRLEN]{};
		inet_ntop(AF_INET, &peer.sin_addr, address, sizeof(address));
		if (!StartConnection(sock, CString(address), 0, {}, false, false)) closesocket(sock);
	}
}

bool CNet::StartConnection(SOCKET sock, const CString& ip, int port, const std::string& expectKey,
                           bool outgoing, bool reportFailure)
{
	std::lock_guard<std::mutex> lock(mLock);
	if (!mRunning || mConns.size() >= MaxConnections) return false;

	BOOL yes = TRUE;
	DWORD timeout = 4000;
	setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&yes), sizeof(yes));
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
	setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));

	auto c = std::make_shared<Conn>();
	c->sock = sock;
	c->ip = ip;
	c->port = port;
	c->expectKey = expectKey;
	c->outgoing = outgoing;
	c->reportFailure = reportFailure;
	if (outgoing)
	{
		c->queue.emplace_back(0, Frame(MSG_HELLO, MakeHello()));
		c->queuedBytes = c->queue.front().second.size();
	}

	mConns.push_back(c);
	if (StartWorker([this, c] { Receive(c); })) return true;
	mConns.pop_back();
	return false;
}

bool CNet::ConnectAsync(const CString& ip, int port, const std::string& expectKey, bool reportFailure)
{
	IN_ADDR address{};
	if (port <= 0 || port > 65535 || InetPtonW(AF_INET, ip, &address) != 1) return false;

	std::lock_guard<std::mutex> lock(mLock);
	if (!mRunning || mConnecting.size() >= MaxConnections) return false;
	if (std::find(mConnecting.begin(), mConnecting.end(), expectKey) != mConnecting.end()) return false;
	for (const auto& c : mConns)
		if (!c->closing && (c->key == expectKey && !expectKey.empty() ||
		                   c->outgoing && c->ip == ip && c->port == port))
			return false;

	mConnecting.push_back(expectKey);
	if (StartWorker([this, ip, port, expectKey, reportFailure] { ConnectTo(ip, port, expectKey, reportFailure); }))
		return true;
	mConnecting.pop_back();
	return false;
}

void CNet::ConnectTo(const CString& ip, int port, const std::string& expectKey, bool reportFailure)
{
	SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	bool started = false;
	if (sock != INVALID_SOCKET)
	{
		sockaddr_in address{};
		address.sin_family = AF_INET;
		address.sin_port = htons(static_cast<u_short>(port));
		InetPtonW(AF_INET, ip, &address.sin_addr);
		u_long nonblocking = 1;
		if (ioctlsocket(sock, FIONBIO, &nonblocking) == 0)
		{
			int result = connect(sock, reinterpret_cast<sockaddr*>(&address), sizeof(address));
			if (result == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
			{
				fd_set writable, errors;
				FD_ZERO(&writable); FD_SET(sock, &writable);
				FD_ZERO(&errors); FD_SET(sock, &errors);
				timeval timeout = {2, 0};
				if (select(0, NULL, &writable, &errors, &timeout) > 0 && FD_ISSET(sock, &writable))
					result = 0;
			}
			nonblocking = 0;
			if (result == 0 && ioctlsocket(sock, FIONBIO, &nonblocking) == 0)
				started = StartConnection(sock, ip, port, expectKey, true, reportFailure);
		}
		if (!started) closesocket(sock);
	}

	std::lock_guard<std::mutex> lock(mLock);
	mConnecting.erase(std::remove(mConnecting.begin(), mConnecting.end(), expectKey), mConnecting.end());
	if (!started && reportFailure && mRunning)
		Post(WM_NET_CONNECT_FAILED, expectKey, 0, {}, ip, port);
}

// 어댑터마다의 IPv4 주소 (루프백 제외). 와이파이·유선·가상 어댑터가 섞여 있어도 전부
static void EachUnicast(void (*fn)(DWORD ip, DWORD mask, void* ctx), void* ctx)
{
	ULONG size = 16 * 1024;
	std::vector<BYTE> buf(size);
	ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
	ULONG r = ::GetAdaptersAddresses(AF_INET, flags, NULL, (IP_ADAPTER_ADDRESSES*)&buf[0], &size);
	if (r == ERROR_BUFFER_OVERFLOW) { buf.resize(size); r = ::GetAdaptersAddresses(AF_INET, flags, NULL, (IP_ADAPTER_ADDRESSES*)&buf[0], &size); }
	if (r != NO_ERROR) return;
	for (IP_ADAPTER_ADDRESSES* a = (IP_ADAPTER_ADDRESSES*)&buf[0]; a; a = a->Next)
	{
		if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
		for (IP_ADAPTER_UNICAST_ADDRESS* u = a->FirstUnicastAddress; u; u = u->Next)
		{
			if (u->Address.lpSockaddr->sa_family != AF_INET) continue;
			DWORD ip = ((sockaddr_in*)u->Address.lpSockaddr)->sin_addr.s_addr;
			ULONG mask = 0;
			::ConvertLengthToIpv4Mask(u->OnLinkPrefixLength, &mask);
			fn(ip, (DWORD)mask, ctx);
		}
	}
}

static void CollectIp(DWORD ip, DWORD, void* ctx)
{
	char t[64]; inet_ntop(AF_INET, &ip, t, sizeof(t));
	((std::vector<CString>*)ctx)->push_back(CString(t));
}

static void CollectBcast(DWORD ip, DWORD mask, void* ctx)
{
	if (mask == 0 || mask == 0xFFFFFFFF) return;
	((std::vector<DWORD>*)ctx)->push_back(ip | ~mask);
}

std::vector<CString> CNet::LocalIps()
{
	std::vector<CString> out;
	EachUnicast(CollectIp, &out);
	return out;
}

std::vector<DWORD> CNet::SubnetBroadcasts()
{
	std::vector<DWORD> out;
	EachUnicast(CollectBcast, &out);
	return out;
}

BOOL CNet::IsConnected(const std::string& key)
{
	std::lock_guard<std::mutex> lock(mLock);
	for (const auto& c : mConns)
		if (!key.empty() && c->key == key && !c->closing) return TRUE;
	return FALSE;
}

void CNet::Close(const Connection& c)
{
	if (c->closing.exchange(true)) return;
	shutdown(c->sock, SD_BOTH);
	c->ready.notify_one();
}

void CNet::Disconnect(const std::string& key)
{
	std::lock_guard<std::mutex> lock(mLock);
	for (const auto& c : mConns)
		if (!key.empty() && c->key == key) Close(c);
}

void CNet::Send(const std::string& key, int type, const std::string& data, int coalesce)
{
	if (key.empty() || data.size() > MaxMessageBytes) return;
	std::string frame = Frame(type, data);
	std::lock_guard<std::mutex> lock(mLock);
	for (const auto& c : mConns)
	{
		if (c->key != key || c->closing) continue;
		auto pending = c->queue.end();
		if (coalesce && type != MSG_FRAME)
			pending = std::find_if(c->queue.begin(), c->queue.end(),
			                       [coalesce](const auto& item) { return item.first == coalesce; });
		if (pending != c->queue.end())
		{
			c->queuedBytes -= pending->second.size();
			c->queue.erase(pending);
		}
		if (frame.size() + c->queuedBytes > MaxQueueBytes || c->queue.size() >= 512)
		{
			Close(c);
			return;
		}
		c->queuedBytes += frame.size();
		c->queue.emplace_back(coalesce, std::move(frame));
		c->ready.notify_one();
		return;
	}
}

int CNet::QueueDepth(const std::string& key)
{
	std::lock_guard<std::mutex> lock(mLock);
	for (const auto& c : mConns)
		if (c->key == key && !c->closing) return static_cast<int>(c->queue.size());
	return 1000;
}

BOOL CNet::SendAll(SOCKET s, const char* p, int len)
{
	while (len > 0)
	{
		int n = send(s, p, len, 0);
		if (n <= 0) return FALSE;
		p += n; len -= n;
	}
	return TRUE;
}

BOOL CNet::RecvAll(SOCKET s, char* p, int len)
{
	while (len > 0)
	{
		int n = recv(s, p, len, 0);
		if (n <= 0) return FALSE;
		p += n; len -= n;
	}
	return TRUE;
}

void CNet::Transmit(const Connection& c)
{
	std::unique_lock<std::mutex> lock(mLock);
	for (;;)
	{
		c->ready.wait(lock, [&] { return c->closing || !c->queue.empty(); });
		if (c->closing) return;
		std::string frame = std::move(c->queue.front().second);
		c->queue.pop_front();
		c->queuedBytes -= frame.size();
		lock.unlock();
		bool sent = SendAll(c->sock, frame.data(), static_cast<int>(frame.size()));
		lock.lock();
		if (!sent) { Close(c); return; }
	}
}

void CNet::Receive(const Connection& c)
{
	std::thread sender;
	try { sender = std::thread([this, c] { Transmit(c); }); }
	catch (const std::system_error&) {}

	bool greeted = false;
	while (sender.joinable() && !c->closing)
	{
		int head[2];
		if (!RecvAll(c->sock, reinterpret_cast<char*>(head), sizeof(head))) break;
		int type = head[0], len = head[1];
		if (type < MSG_HELLO || type > MSG_FILE_END || len < 0 || len > MaxMessageBytes) break;
		if (!greeted && (type != MSG_HELLO || len > 512)) break;

		std::string data(len, '\0');
		if (len && !RecvAll(c->sock, data.data(), len)) break;
		std::lock_guard<std::mutex> lock(mLock);
		if (!mRunning || c->closing) break;

		if (type == MSG_HELLO)
		{
			if (greeted) break;
			CPacket p(data);
			CString name = p.GetStr();
			std::string key = p.GetBytes();
			int port = p.AtEnd() ? 0 : p.GetInt();
			if (!p.Valid() || !p.AtEnd() || name.GetLength() > 64 || !ValidKey(key) || key == mMyKey ||
			    port < 0 || port > 65535 || (!c->expectKey.empty() && key != c->expectKey)) break;

			bool duplicate = false;
			for (const auto& other : mConns)
			{
				if (other == c || other->closing || other->key != key) continue;
				// When both sides dial, keep the connection initiated by the higher key.
				if (other->outgoing == c->outgoing || c->outgoing != (mMyKey > key))
					duplicate = true;
				else
					Close(other);
				break;
			}
			if (duplicate)
			{
				greeted = true; // the peer already has a usable connection
				break;
			}

			c->key = key;
			greeted = true;
			DWORD idleTimeout = 20000; // peers normally ping every five seconds
			setsockopt(c->sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&idleTimeout), sizeof(idleTimeout));
			if (!c->outgoing)
			{
				c->queue.emplace_back(0, Frame(MSG_HELLO, MakeHello()));
				c->queuedBytes += c->queue.back().second.size();
				c->ready.notify_one();
			}
		}
		Post(WM_NET_MSG, c->key, type, data, c->ip, c->port);
	}

	{
		std::lock_guard<std::mutex> lock(mLock);
		Close(c);
	}
	if (sender.joinable()) sender.join();
	std::lock_guard<std::mutex> lock(mLock);
	closesocket(c->sock);
	mConns.erase(std::remove(mConns.begin(), mConns.end(), c), mConns.end());
	if (!mRunning) return;
	if (!greeted && c->reportFailure)
		Post(WM_NET_CONNECT_FAILED, c->expectKey, 0, {}, c->ip, c->port);
	if (!c->key.empty() && std::none_of(mConns.begin(), mConns.end(),
		[&](const auto& other) { return !other->closing && other->key == c->key; }))
		Post(WM_NET_LOST, c->key, 0, {});
}

void CNet::Post(UINT msg, const std::string& key, int type, const std::string& data,
                const CString& ip, int port)
{
	if (!mNotify) return;
	auto m = std::make_unique<NetMsg>();
	m->key = key;
	m->ip = ip;
	m->port = port;
	m->type = type;
	m->data = data;
	if (::PostMessage(mNotify, msg, 0, reinterpret_cast<LPARAM>(m.get()))) m.release();
}
