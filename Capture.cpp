#include "pch.h"
#include "Capture.h"
#include "Net.h"

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

CString WindowTitle(HWND hwnd)
{
	CString t;
	int n = ::GetWindowTextLength(hwnd);
	if (n > 0) { ::GetWindowText(hwnd, t.GetBuffer(n + 1), n + 1); t.ReleaseBuffer(); }
	if (t.IsEmpty())
	{
		WCHAR cls[128] = L"";
		::GetClassName(hwnd, cls, 128);
		t = cls;
	}
	return t;
}

// ---------------------------------------------------------------- CWindowCapture

CWindowCapture::CWindowCapture() = default;

BOOL CWindowCapture::Grab(HWND hwnd, CPixels& out, CRect& winRect)
{
	if (!::IsWindow(hwnd) || ::IsIconic(hwnd)) return FALSE;
	// DWM 이 보는 실제 테두리 (그림자 제외)
	RECT rc{};
	if (FAILED(::DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rc, sizeof(rc))))
		if (!::GetWindowRect(hwnd, &rc)) return FALSE;
	winRect = rc;
	int w = winRect.Width(), h = winRect.Height();
	if (w <= 0 || h <= 0) return FALSE;
	// 너무 큰 창은 그대로 (최대 2560 까지만)
	if (w > 2560 || h > 1600) return FALSE;
	if (!mDib.Create(w, h)) return FALSE;

	DWORD_PTR responsive = 0;
	if (!::SendMessageTimeout(hwnd, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, 150, &responsive))
		return FALSE;

	RECT wr{};
	if (!::GetWindowRect(hwnd, &wr)) return FALSE;
	int pw = wr.right - wr.left, ph = wr.bottom - wr.top;
	int offX = winRect.left - wr.left, offY = winRect.top - wr.top;
	if (pw <= 0 || ph <= 0 || pw > 4096 || ph > 4096 ||
	    offX < 0 || offY < 0 || offX + w > pw || offY + h > ph) return FALSE;
	CDib tmp;
	if (!tmp.Create(pw, ph)) return FALSE;
	memset(tmp.Bits(), 0, (size_t)pw * ph * 4);
	if (!::PrintWindow(hwnd, tmp.DC().m_hDC, PW_RENDERFULLCONTENT)) return FALSE;
	::GdiFlush();
	bool visible = false;
	for (int i = 0, step = pw * ph / 500 + 1; i < pw * ph; i += step)
		if (tmp.Bits()[i] & 0x00FFFFFF) { visible = true; break; }
	if (!visible || !mDib.DC().BitBlt(0, 0, w, h, &tmp.DC(), offX, offY, SRCCOPY)) return FALSE;
	::GdiFlush();
	out.Create(w, h);
	memcpy(&out.bgra[0], mDib.Bits(), (size_t)w * h * 4);
	// 알파를 불투명으로
	for (int i = 0; i < w * h; i++) ((DWORD*)&out.bgra[0])[i] |= 0xFF000000;
	return TRUE;
}

// ---------------------------------------------------------------- CDeltaEncoder

CDeltaEncoder::CDeltaEncoder() : mQuality(70), mLastKeyTick(0) {}

void CDeltaEncoder::Reset()
{
	mPrev.w = mPrev.h = 0;
	mPrev.bgra.clear();
	mLastKeyTick = 0;
}

static BOOL TileDiffers(const CPixels& a, const CPixels& b, int tx, int ty)
{
	int x0 = tx * TILE, y0 = ty * TILE;
	int w = (x0 + TILE > a.w) ? a.w - x0 : TILE;
	int h = (y0 + TILE > a.h) ? a.h - y0 : TILE;
	for (int y = 0; y < h; y++)
		if (memcmp(a.Row(y0 + y) + x0 * 4, b.Row(y0 + y) + x0 * 4, w * 4) != 0) return TRUE;
	return FALSE;
}

BOOL CDeltaEncoder::Encode(int sessionId, const CPixels& frame, BOOL forceKey, std::string& out, BOOL& wasKey, int& bytes)
{
	out.clear();
	bytes = 0;
	DWORD now = ::GetTickCount();
	BOOL key = forceKey || mPrev.w != frame.w || mPrev.h != frame.h || mPrev.bgra.empty() || (now - mLastKeyTick > 3000);
	CPacket p;
	p.PutInt(sessionId);
	p.PutInt(frame.w);
	p.PutInt(frame.h);
	p.PutInt(key ? 1 : 0);
	if (key)
	{
		std::string jpg;
		if (!EncodeJpeg(&frame.bgra[0], frame.w, frame.h, frame.w * 4, mQuality, jpg)) return FALSE;
		p.PutInt(1);
		p.PutInt(0); p.PutInt(0); p.PutInt(frame.w); p.PutInt(frame.h);
		p.PutBytes(jpg);
		bytes = (int)jpg.size();
		mLastKeyTick = now;
	}
	else
	{
		int tw = (frame.w + TILE - 1) / TILE, th = (frame.h + TILE - 1) / TILE;
		std::vector<CRect> rects;
		for (int ty = 0; ty < th; ty++)
		{
			int run = -1;
			for (int tx = 0; tx <= tw; tx++)
			{
				BOOL diff = (tx < tw) && TileDiffers(frame, mPrev, tx, ty);
				if (diff && run < 0) run = tx;
				if (!diff && run >= 0)
				{
					int x = run * TILE, y = ty * TILE;
					int w = min(tx * TILE, frame.w) - x, h = min(TILE, frame.h - y);
					rects.push_back(CRect(x, y, x + w, y + h));
					run = -1;
				}
			}
		}
		if (rects.empty()) { mPrev = frame; return FALSE; }
		// 바뀐 데가 너무 많으면 키프레임이 더 싸다
		int changed = 0;
		for (size_t i = 0; i < rects.size(); i++) changed += rects[i].Width() * rects[i].Height();
		if (changed > frame.w * frame.h * 6 / 10)
		{
			mPrev = frame;
			return Encode(sessionId, frame, TRUE, out, wasKey, bytes);
		}
		p.PutInt((int)rects.size());
		for (size_t i = 0; i < rects.size(); i++)
		{
			const CRect& r = rects[i];
			std::string jpg;
			if (!EncodeJpeg(frame.Row(r.top) + r.left * 4, r.Width(), r.Height(), frame.w * 4, mQuality, jpg)) return FALSE;
			p.PutInt(r.left); p.PutInt(r.top); p.PutInt(r.Width()); p.PutInt(r.Height());
			p.PutBytes(jpg);
			bytes += (int)jpg.size();
		}
	}
	mPrev = frame;
	wasKey = key;
	out = p.Data();
	return TRUE;
}

// ---------------------------------------------------------------- CStreamer

CStreamer::CStreamer() : mTarget(NULL), mNotify(NULL), mSessionId(0), mRunning(FALSE), mForceKey(FALSE), mPaused(FALSE), mDone(NULL), mBytes(0), mWasKey(FALSE)
{
	::InitializeCriticalSection(&mLock);
}

CStreamer::~CStreamer()
{
	Stop();
	::DeleteCriticalSection(&mLock);
}

void CStreamer::Start(HWND target, int sessionId, HWND notify)
{
	Stop();
	mTarget = target; mSessionId = sessionId; mNotify = notify;
	mPayload.clear();
	mForceKey = false;
	mPaused = false;
	mRunning = TRUE;
	mDone = ::CreateEvent(NULL, TRUE, FALSE, NULL);
	if (!mDone || !AfxBeginThread(Thread, this, THREAD_PRIORITY_BELOW_NORMAL))
	{
		if (mDone) ::CloseHandle(mDone);
		mDone = NULL;
		mRunning = FALSE;
	}
}

void CStreamer::Stop()
{
	if (!mRunning) return;
	mRunning = FALSE;
	if (mDone) { ::WaitForSingleObject(mDone, INFINITE); ::CloseHandle(mDone); mDone = NULL; }
}

BOOL CStreamer::Take(std::string& payload, CRect& winRect, int& bytes, BOOL& wasKey)
{
	BOOL got = FALSE;
	::EnterCriticalSection(&mLock);
	if (!mPayload.empty()) { payload.swap(mPayload); mPayload.clear(); bytes = mBytes; wasKey = mWasKey; got = TRUE; }
	winRect = mRect;
	::LeaveCriticalSection(&mLock);
	return got;
}

UINT CStreamer::Thread(LPVOID param)
{
	CStreamer* self = (CStreamer*)param;
	CWindowCapture cap;
	CDeltaEncoder enc;
	CPixels frame;
	LONGLONG last = 0;
	while (self->mRunning)
	{
		LONGLONG now = CNet::NowMs();
		if (now - last < 33 || self->mPaused) { ::Sleep(5); continue; }
		last = now;
		if (!::IsWindow(self->mTarget)) { ::Sleep(50); continue; }
		CRect rc;
		if (!cap.Grab(self->mTarget, frame, rc)) { ::Sleep(50); continue; }
		std::string payload;
		BOOL wasKey = FALSE;
		int bytes = 0;
		::EnterCriticalSection(&self->mLock);
		bool pending = !self->mPayload.empty();
		::LeaveCriticalSection(&self->mLock);
		if (pending) continue;
		BOOL force = self->mForceKey.exchange(false);
		BOOL made = enc.Encode(self->mSessionId, frame, force, payload, wasKey, bytes);
		::EnterCriticalSection(&self->mLock);
		self->mRect = rc;
		if (made) { self->mPayload.swap(payload); self->mBytes = bytes; self->mWasKey = wasKey; }
		::LeaveCriticalSection(&self->mLock);
		if (made && self->mNotify) ::PostMessage(self->mNotify, WM_FRAME_READY, (WPARAM)self->mSessionId, 0);
	}
	if (self->mDone) ::SetEvent(self->mDone);
	return 0;
}

// ---------------------------------------------------------------- CDeltaDecoder

BOOL CDeltaDecoder::Apply(const std::string& payload, int& sessionId, CPixels& frame, BOOL& wasKey)
{
	CPacket p(payload);
	sessionId = p.GetInt();
	int w = p.GetInt(), h = p.GetInt();
	wasKey = p.GetInt() != 0;
	int count = p.GetInt();
	if (!p.Valid() || w <= 0 || h <= 0 || w > 2560 || h > 1600 ||
	    count <= 0 || count > ((w + TILE - 1) / TILE) * ((h + TILE - 1) / TILE)) return FALSE;
	if (wasKey ? count != 1 : (!frame.IsOk() || frame.w != w || frame.h != h)) return FALSE;

	struct Patch { int x, y; CPixels pixels; };
	std::vector<Patch> patches;
	patches.reserve(count);
	int decodedPixels = 0;
	for (int i = 0; i < count; i++)
	{
		int x = p.GetInt(), y = p.GetInt(), tw = p.GetInt(), th = p.GetInt();
		std::string jpg = p.GetBytes();
		if (!p.Valid() || x < 0 || y < 0 || tw <= 0 || th <= 0 ||
		    x >= w || y >= h || tw > w - x || th > h - y) return FALSE;
		if (wasKey && (x != 0 || y != 0 || tw != w || th != h)) return FALSE;
		if (tw * th > w * h - decodedPixels) return FALSE;
		decodedPixels += tw * th;

		Patch patch{ x, y, {} };
		if (!DecodeJpeg(jpg.data(), (int)jpg.size(), patch.pixels, tw, th) ||
		    patch.pixels.w != tw || patch.pixels.h != th) return FALSE;
		patches.push_back(std::move(patch));
	}
	if (!p.AtEnd()) return FALSE;

	frame.Create(w, h);
	for (const auto& patch : patches)
	{
		for (int row = 0; row < patch.pixels.h; ++row)
		{
			BYTE* dst = frame.Row(patch.y + row) + patch.x * 4;
			memcpy(dst, patch.pixels.Row(row), (size_t)patch.pixels.w * 4);
			for (int col = 0; col < patch.pixels.w; ++col) dst[col * 4 + 3] = 255;
		}
	}
	return TRUE;
}
