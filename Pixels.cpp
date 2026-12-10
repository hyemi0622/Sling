#include "pch.h"
#include "Pixels.h"

void CPixels::Create(int width, int height)
{
	if (w == width && h == height && !bgra.empty())
		return;
	w = width;
	h = height;
	bgra.assign((size_t)w * h * 4, 0);
}

void CPixels::Clear()
{
	if (!bgra.empty())
		memset(&bgra[0], 0, bgra.size());
}

void CPixels::Premultiply()
{
	size_t n = (size_t)w * h;
	BYTE* p = bgra.empty() ? NULL : &bgra[0];
	for (size_t i = 0; i < n; i++, p += 4)
	{
		int a = p[3];
		if (a == 255) continue;
		if (a == 0) { p[0] = p[1] = p[2] = 0; continue; }
		p[0] = (BYTE)(p[0] * a / 255);
		p[1] = (BYTE)(p[1] * a / 255);
		p[2] = (BYTE)(p[2] * a / 255);
	}
}

// ---------------------------------------------------------------- CDib

CDib::CDib() : mBmp(NULL), mOld(NULL), mBits(NULL), mW(0), mH(0) {}
CDib::~CDib() { Free(); }

BOOL CDib::Create(int w, int h)
{
	if (mBmp && mW == w && mH == h)
		return TRUE;
	Free();
	if (w <= 0 || h <= 0) return FALSE;
	CDC* screen = CDC::FromHandle(::GetDC(NULL));
	mDC.CreateCompatibleDC(screen);
	::ReleaseDC(NULL, screen->m_hDC);

	BITMAPINFO bi;
	memset(&bi, 0, sizeof(bi));
	bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = -h;        // 위에서 아래로
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bits = NULL;
	mBmp = ::CreateDIBSection(mDC.m_hDC, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
	if (!mBmp) { mDC.DeleteDC(); return FALSE; }
	mBits = (DWORD*)bits;
	mOld = (HBITMAP)::SelectObject(mDC.m_hDC, mBmp);
	mW = w;
	mH = h;
	return TRUE;
}

void CDib::Free()
{
	if (mDC.m_hDC)
	{
		if (mOld) ::SelectObject(mDC.m_hDC, mOld);
		mDC.DeleteDC();
	}
	if (mBmp) ::DeleteObject(mBmp);
	mBmp = NULL; mOld = NULL; mBits = NULL; mW = mH = 0;
}

void CDib::FillKey(COLORREF key)
{
	DWORD v = (GetRValue(key) << 16) | (GetGValue(key) << 8) | GetBValue(key);
	for (int i = 0; i < mW * mH; i++) mBits[i] = v;
}

void CDib::KeyToAlpha(COLORREF key)
{
	DWORD k = (GetRValue(key) << 16) | (GetGValue(key) << 8) | GetBValue(key);
	for (int i = 0; i < mW * mH; i++)
	{
		if ((mBits[i] & 0x00FFFFFF) == k) mBits[i] = 0;
		else mBits[i] |= 0xFF000000;
	}
}

void CDib::CopyFrom(const CPixels& src)
{
	if (src.w != mW || src.h != mH || src.bgra.empty()) return;
	memcpy(mBits, &src.bgra[0], (size_t)mW * mH * 4);
}

void CDib::Present(HWND hwnd, int x, int y, int alpha)
{
	if (!mBmp || !hwnd) return;
	::GdiFlush();
	HDC screen = ::GetDC(NULL);
	POINT dst = { x, y };
	SIZE sz = { mW, mH };
	POINT src = { 0, 0 };
	BLENDFUNCTION blend = { AC_SRC_OVER, 0, (BYTE)alpha, AC_SRC_ALPHA };
	::UpdateLayeredWindow(hwnd, screen, &dst, &sz, mDC.m_hDC, &src, 0, &blend, ULW_ALPHA);
	::ReleaseDC(NULL, screen);
}

// ---------------------------------------------------------------- JPEG (GDI+)

static CLSID gJpegClsid;
static BOOL gJpegClsidOk = FALSE;

static BOOL FindJpegEncoder()
{
	if (gJpegClsidOk) return TRUE;
	UINT num = 0, size = 0;
	Gdiplus::GetImageEncodersSize(&num, &size);
	if (size == 0) return FALSE;
	std::vector<BYTE> buf(size);
	Gdiplus::ImageCodecInfo* info = (Gdiplus::ImageCodecInfo*)&buf[0];
	Gdiplus::GetImageEncoders(num, size, info);
	for (UINT i = 0; i < num; i++)
	{
		if (wcscmp(info[i].MimeType, L"image/jpeg") == 0)
		{
			gJpegClsid = info[i].Clsid;
			gJpegClsidOk = TRUE;
			return TRUE;
		}
	}
	return FALSE;
}

BOOL EncodeJpeg(const BYTE* bgra, int w, int h, int stride, int quality, std::string& out)
{
	out.clear();
	if (!FindJpegEncoder() || w <= 0 || h <= 0) return FALSE;
	Gdiplus::Bitmap bmp(w, h, stride, PixelFormat32bppRGB, (BYTE*)bgra);
	IStream* stream = NULL;
	if (FAILED(::CreateStreamOnHGlobal(NULL, TRUE, &stream))) return FALSE;
	Gdiplus::EncoderParameters params;
	params.Count = 1;
	params.Parameter[0].Guid = Gdiplus::EncoderQuality;
	params.Parameter[0].Type = Gdiplus::EncoderParameterValueTypeLong;
	params.Parameter[0].NumberOfValues = 1;
	ULONG q = (ULONG)quality;
	params.Parameter[0].Value = &q;
	BOOL ok = (bmp.Save(stream, &gJpegClsid, &params) == Gdiplus::Ok);
	if (ok)
	{
		HGLOBAL mem = NULL;
		::GetHGlobalFromStream(stream, &mem);
		SIZE_T len = ::GlobalSize(mem);
		STATSTG st;
		if (SUCCEEDED(stream->Stat(&st, STATFLAG_NONAME))) len = (SIZE_T)st.cbSize.QuadPart;
		const char* p = (const char*)::GlobalLock(mem);
		if (p) out.assign(p, len);
		::GlobalUnlock(mem);
	}
	stream->Release();
	return ok && !out.empty();
}

BOOL DecodeJpeg(const char* data, int len, CPixels& out, int maxWidth, int maxHeight)
{
	if (!data || len < 3 || static_cast<unsigned char>(data[0]) != 0xFF ||
	    static_cast<unsigned char>(data[1]) != 0xD8 || static_cast<unsigned char>(data[2]) != 0xFF) return FALSE;
	HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, len);
	if (!mem) return FALSE;
	void* p = ::GlobalLock(mem);
	if (!p) { ::GlobalFree(mem); return FALSE; }
	memcpy(p, data, len);
	::GlobalUnlock(mem);
	IStream* stream = NULL;
	if (FAILED(::CreateStreamOnHGlobal(mem, TRUE, &stream))) { ::GlobalFree(mem); return FALSE; }
	BOOL ok = FALSE;
	{
		Gdiplus::Bitmap bmp(stream);
		if (bmp.GetLastStatus() == Gdiplus::Ok && bmp.GetWidth() > 0 && bmp.GetHeight() > 0 &&
		    bmp.GetWidth() <= static_cast<UINT>(maxWidth) && bmp.GetHeight() <= static_cast<UINT>(maxHeight))
		{
			int w = bmp.GetWidth(), h = bmp.GetHeight();
			out.Create(w, h);
			Gdiplus::BitmapData bd;
			Gdiplus::Rect rc(0, 0, w, h);
			if (bmp.LockBits(&rc, Gdiplus::ImageLockModeRead, PixelFormat32bppRGB, &bd) == Gdiplus::Ok)
			{
				for (int y = 0; y < h; y++)
					memcpy(out.Row(y), (BYTE*)bd.Scan0 + static_cast<ptrdiff_t>(y) * bd.Stride, (size_t)w * 4);
				bmp.UnlockBits(&bd);
				ok = TRUE;
			}
		}
	}
	stream->Release();
	return ok;
}

// ---------------------------------------------------------------- 섞기

void BlendAdd(CPixels& dst, int x, int y, COLORREF color, int alpha)
{
	if (x < 0 || y < 0 || x >= dst.w || y >= dst.h || alpha <= 0) return;
	BYTE* p = dst.Row(y) + x * 4;
	int b = p[0] + GetBValue(color) * alpha / 255;
	int g = p[1] + GetGValue(color) * alpha / 255;
	int r = p[2] + GetRValue(color) * alpha / 255;
	int a = p[3] + alpha;
	p[0] = (BYTE)(b > 255 ? 255 : b);
	p[1] = (BYTE)(g > 255 ? 255 : g);
	p[2] = (BYTE)(r > 255 ? 255 : r);
	p[3] = (BYTE)(a > 255 ? 255 : a);
}

void BlendOver(CPixels& dst, int x, int y, COLORREF color, int alpha)
{
	if (x < 0 || y < 0 || x >= dst.w || y >= dst.h || alpha <= 0) return;
	BYTE* p = dst.Row(y) + x * 4;
	// 프리멀티플라이드 over
	int inv = 255 - alpha;
	p[0] = (BYTE)((GetBValue(color) * alpha + p[0] * inv) / 255);
	p[1] = (BYTE)((GetGValue(color) * alpha + p[1] * inv) / 255);
	p[2] = (BYTE)((GetRValue(color) * alpha + p[2] * inv) / 255);
	p[3] = (BYTE)(alpha + p[3] * inv / 255);
}

// 반지름 r 의 둥근 빛 마스크 (0~255). (1-d)^2 모양
static std::vector<BYTE>* GlowMask(int r)
{
	static std::vector<BYTE>* cache[65] = { 0 };
	if (r < 1) r = 1;
	if (r > 64) r = 64;
	if (!cache[r])
	{
		int n = 2 * r + 1;
		std::vector<BYTE>* m = new std::vector<BYTE>((size_t)n * n);
		for (int y = 0; y < n; y++)
			for (int x = 0; x < n; x++)
			{
				double dx = x - r, dy = y - r;
				double d = sqrt(dx * dx + dy * dy) / r;
				double v = d >= 1.0 ? 0 : (1.0 - d) * (1.0 - d);
				(*m)[(size_t)y * n + x] = (BYTE)(v * 255);
			}
		cache[r] = m;
	}
	return cache[r];
}

void AddGlow(CPixels& dst, int cx, int cy, int r, COLORREF color, int alpha)
{
	if (alpha <= 0) return;
	if (r < 1) r = 1;
	if (r > 64) r = 64;
	std::vector<BYTE>& m = *GlowMask(r);
	int n = 2 * r + 1;
	int x0 = cx - r, y0 = cy - r;
	int cr = GetRValue(color) * alpha, cg = GetGValue(color) * alpha, cb = GetBValue(color) * alpha;
	for (int y = 0; y < n; y++)
	{
		int py = y0 + y;
		if (py < 0 || py >= dst.h) continue;
		const BYTE* mr = &m[(size_t)y * n];
		BYTE* p = dst.Row(py);
		for (int x = 0; x < n; x++)
		{
			int px = x0 + x;
			if (px < 0 || px >= dst.w) continue;
			int a = mr[x];
			if (!a) continue;
			BYTE* q = p + px * 4;
			int ab = cb * a >> 16, ag = cg * a >> 16, ar = cr * a >> 16;
			// 알파는 더해진 밝기만큼만 올린다 (어두운 빛이 겹쳐도 검은 띠가 되지 않게)
			int lum = ar > ag ? (ar > ab ? ar : ab) : (ag > ab ? ag : ab);
			int b = q[0] + ab, g = q[1] + ag, rr = q[2] + ar, aa = q[3] + lum;
			q[0] = (BYTE)(b > 255 ? 255 : b);
			q[1] = (BYTE)(g > 255 ? 255 : g);
			q[2] = (BYTE)(rr > 255 ? 255 : rr);
			q[3] = (BYTE)(aa > 255 ? 255 : aa);
		}
	}
}

void AddGlowLine(CPixels& dst, double x0, double y0, double x1, double y1, int r, COLORREF color, int alpha)
{
	double dx = x1 - x0, dy = y1 - y0;
	double len = sqrt(dx * dx + dy * dy);
	int n = (int)(len / (r > 2 ? r * 0.7 : 1.5)) + 1;
	if (n > 24) n = 24;
	for (int i = 0; i <= n; i++)
	{
		double t = (double)i / n;
		AddGlow(dst, (int)(x0 + dx * t), (int)(y0 + dy * t), r, color, alpha);
	}
}

void BlitOver(CPixels& dst, const CPixels& src, int x, int y, int alpha, BOOL flipX)
{
	if (!src.IsOk() || alpha <= 0) return;
	for (int sy = 0; sy < src.h; sy++)
	{
		int py = y + sy;
		if (py < 0 || py >= dst.h) continue;
		const BYTE* s = src.Row(sy);
		BYTE* d = dst.Row(py);
		for (int sx = 0; sx < src.w; sx++)
		{
			int px = x + (flipX ? src.w - 1 - sx : sx);
			if (px < 0 || px >= dst.w) continue;
			const BYTE* sp = s + sx * 4;
			int sa = sp[3] * alpha / 255;
			if (!sa) continue;
			BYTE* q = d + px * 4;
			int inv = 255 - sa;
			q[0] = (BYTE)((sp[0] * alpha / 255) + q[0] * inv / 255);
			q[1] = (BYTE)((sp[1] * alpha / 255) + q[1] * inv / 255);
			q[2] = (BYTE)((sp[2] * alpha / 255) + q[2] * inv / 255);
			q[3] = (BYTE)(sa + q[3] * inv / 255);
		}
	}
}

void FillSoftDisc(CPixels& dst, double cx, double cy, double r, COLORREF color, int alpha, BOOL additive)
{
	int x0 = (int)floor(cx - r), x1 = (int)ceil(cx + r);
	int y0 = (int)floor(cy - r), y1 = (int)ceil(cy + r);
	for (int y = y0; y <= y1; y++)
	{
		if (y < 0 || y >= dst.h) continue;
		for (int x = x0; x <= x1; x++)
		{
			if (x < 0 || x >= dst.w) continue;
			double dx = x + 0.5 - cx, dy = y + 0.5 - cy;
			double d = sqrt(dx * dx + dy * dy) / r;
			if (d >= 1.0) continue;
			int a = (int)(alpha * (1.0 - d) * (1.0 - d));
			if (additive) BlendAdd(dst, x, y, color, a);
			else BlendOver(dst, x, y, color, a);
		}
	}
}
