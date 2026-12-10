#include "pch.h"
#include "Capture.h"
#include "Net.h"
#include "resource.h"
#include <memory>

namespace
{
	std::unique_ptr<NetMsg> NextMessage(HWND window, UINT message)
	{
		MSG event{};
		if (!::PeekMessageW(&event, window, message, message, PM_REMOVE)) return {};
		return std::unique_ptr<NetMsg>(reinterpret_cast<NetMsg*>(event.lParam));
	}

	bool WaitFor(const std::function<bool()>& ready)
	{
		ULONGLONG deadline = ::GetTickCount64() + 8000;
		do
		{
			if (ready()) return true;
			::Sleep(15);
		} while (::GetTickCount64() < deadline);
		return false;
	}

	bool TestNetwork(HWND windowA, HWND windowB)
	{
		CNet a, b;
		const std::string aKey = "00000001", bKey = "00000002";
		if (!a.Start(windowA, L"Desktop", aKey, 47601, 0) ||
		    !b.Start(windowB, L"Laptop", bKey, 47611, 0)) return false;

		bool connected = a.ConnectAsync(L"127.0.0.1", b.TcpPort(), {}, true) &&
		                 WaitFor([&] { return a.IsConnected(bKey) && b.IsConnected(aKey); });
		if (!connected) return false;
		auto helloA = NextMessage(windowA, WM_NET_MSG);
		auto helloB = NextMessage(windowB, WM_NET_MSG);
		if (!helloA || !helloB || helloA->type != MSG_HELLO || helloB->type != MSG_HELLO ||
		    helloA->key != bKey || helloB->key != aKey || helloA->port != b.TcpPort()) return false;

		CPacket packet;
		packet.PutStr(L"창 공유");
		packet.PutBytes(std::string(256 * 1024, '\xA5'));
		a.Send(bKey, MSG_FILE_DATA, packet.Data());
		if (!WaitFor([&] {
			auto msg = NextMessage(windowB, WM_NET_MSG);
			return msg && msg->type == MSG_FILE_DATA && msg->key == aKey && msg->data == packet.Data();
		})) return false;

		b.Send(aKey, MSG_PONG, packet.Data());
		if (!WaitFor([&] {
			auto msg = NextMessage(windowA, WM_NET_MSG);
			return msg && msg->type == MSG_PONG && msg->key == bKey && msg->data == packet.Data();
		})) return false;

		a.Disconnect(bKey);
		if (!WaitFor([&] { return !a.IsConnected(bKey) && !b.IsConnected(aKey); })) return false;

		// The TCP address alone cannot substitute for the expected peer identity.
		if (!a.ConnectAsync(L"127.0.0.1", b.TcpPort(), "00000003", true)) return false;
		if (!WaitFor([&] {
			auto msg = NextMessage(windowA, WM_NET_CONNECT_FAILED);
			return msg && msg->key == "00000003";
		})) return false;
		if (a.IsConnected(bKey) || a.IsConnected("00000003") ||
		    !WaitFor([&] { return !b.IsConnected(aKey); })) return false;

		return b.ConnectAsync(L"127.0.0.1", a.TcpPort(), aKey, true) &&
		       WaitFor([&] { return a.IsConnected(bKey) && b.IsConnected(aKey); });
	}

	bool TestFrames()
	{
		CPixels source, received;
		source.Create(64, 64);
		std::fill(source.bgra.begin(), source.bgra.end(), 28);
		CDeltaEncoder encoder;
		CDeltaDecoder decoder;
		BOOL key = FALSE;
		int bytes = 0, id = 0;
		std::string payload;
		if (!encoder.Encode(25, source, TRUE, payload, key, bytes) || !key ||
		    !decoder.Apply(payload, id, received, key) || id != 25 || !key) return false;

		for (int row = 0; row < 32; ++row) memset(source.Row(row), 235, 32 * 4);
		if (!encoder.Encode(25, source, FALSE, payload, key, bytes) || key ||
		    !decoder.Apply(payload, id, received, key) || key) return false;
		if (received.Row(10)[0] < 200 || received.Row(50)[0] > 60) return false;

		CPixels noBaseline;
		auto before = received.bgra;
		if (decoder.Apply(payload, id, noBaseline, key)) return false;
		payload.pop_back();
		return !decoder.Apply(payload, id, received, key) && received.bgra == before;
	}
}

int RunNetworkSmoke()
{
	HWND a = ::CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
	HWND b = ::CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
	bool connected = a && b && TestNetwork(a, b);
	for (HWND hwnd : {a, b})
	{
		if (!hwnd) continue;
		for (UINT message : {WM_NET_MSG, WM_NET_LOST, WM_NET_CONNECT_FAILED})
			while (NextMessage(hwnd, message)) {}
		::DestroyWindow(hwnd);
	}
	if (!connected) return 10;
	if (!TestFrames()) return 11;
	HRSRC track = ::FindResourceW(::GetModuleHandleW(NULL), MAKEINTRESOURCEW(IDR_PORTAL_BGM), L"WAVE");
	if (!track || ::SizeofResource(::GetModuleHandleW(NULL), track) < 44) return 12;
	return 0;
}
