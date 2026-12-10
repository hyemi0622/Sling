#include "pch.h"
#include "Strange.h"

using namespace Gdiplus;

CStrangeSprite::CStrangeSprite() : mHandX(0.95), mHandY(0.42), mBuiltH(0), mHand(0, 0) {}

BOOL CStrangeSprite::LoadFile(const CString& path, double handX, double handY)
{
	Bitmap* bmp = Bitmap::FromFile(path);
	return TakeBitmap(bmp, handX, handY);
}

BOOL CStrangeSprite::LoadFromResource(UINT id, double handX, double handY)
{
	HRSRC hr = ::FindResource(NULL, MAKEINTRESOURCE(id), RT_RCDATA);
	if (!hr) return FALSE;
	DWORD size = ::SizeofResource(NULL, hr);
	HGLOBAL hg = ::LoadResource(NULL, hr);
	const void* bytes = hg ? ::LockResource(hg) : NULL;
	if (!bytes || !size) return FALSE;
	HGLOBAL mem = ::GlobalAlloc(GMEM_MOVEABLE, size);
	if (!mem) return FALSE;
	memcpy(::GlobalLock(mem), bytes, size);
	::GlobalUnlock(mem);
	IStream* stream = NULL;
	if (FAILED(::CreateStreamOnHGlobal(mem, TRUE, &stream))) { ::GlobalFree(mem); return FALSE; }
	Bitmap* bmp = Bitmap::FromStream(stream);
	BOOL ok = TakeBitmap(bmp, handX, handY);
	stream->Release();
	return ok;
}

// 읽은 비트맵을 프리멀티플라이드 그림으로 옮긴다 (bmp 는 여기서 지운다)
BOOL CStrangeSprite::TakeBitmap(Gdiplus::Bitmap* bmp, double handX, double handY)
{
	if (!bmp) return FALSE;
	BOOL ok = FALSE;
	if (bmp->GetLastStatus() == Ok && bmp->GetWidth() > 0 && bmp->GetHeight() > 0)
	{
		int w = bmp->GetWidth(), h = bmp->GetHeight();
		if (h > 900) { w = w * 900 / h; h = 900; }
		Bitmap tmp(w, h, PixelFormat32bppPARGB);
		Graphics g(&tmp);
		g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
		g.Clear(Color(0, 0, 0, 0));
		g.DrawImage(bmp, RectF(0, 0, (REAL)w, (REAL)h), 0, 0, (REAL)bmp->GetWidth(), (REAL)bmp->GetHeight(), UnitPixel);
		BitmapData bd;
		Rect rc(0, 0, w, h);
		if (tmp.LockBits(&rc, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok)
		{
			mFile.Create(w, h);
			for (int y = 0; y < h; y++) memcpy(mFile.Row(y), (BYTE*)bd.Scan0 + (size_t)y * bd.Stride, (size_t)w * 4);
			tmp.UnlockBits(&bd);
			ok = TRUE;
		}
	}
	delete bmp;
	if (!ok) return FALSE;
	BOOL anyAlpha = FALSE;
	for (int y = 0; y < mFile.h && !anyAlpha; y += 7)
		for (int x = 0; x < mFile.w; x += 7)
			if (mFile.Row(y)[x * 4 + 3] < 250) { anyAlpha = TRUE; break; }
	if (!anyAlpha)
	{
		const BYTE* c = mFile.Row(0);
		int kb = c[0], kg = c[1], kr = c[2];
		for (int y = 0; y < mFile.h; y++)
		{
			BYTE* p = mFile.Row(y);
			for (int x = 0; x < mFile.w; x++, p += 4)
			{
				int d = abs(p[0] - kb) + abs(p[1] - kg) + abs(p[2] - kr);
				if (d < 60) { p[0] = p[1] = p[2] = p[3] = 0; }
				else if (d < 110) { int a = (d - 60) * 255 / 50; p[0] = (BYTE)(p[0] * a / 255); p[1] = (BYTE)(p[1] * a / 255); p[2] = (BYTE)(p[2] * a / 255); p[3] = (BYTE)a; }
			}
		}
	}
	mHandX = handX; mHandY = handY;
	mBuiltH = 0;
	return TRUE;
}

void CStrangeSprite::Build(int height)
{
	if (height < 60) height = 60;
	if (mBuiltH == height) return;
	if (mFile.IsOk()) BuildFromFile(height); else BuildDrawn(height);
	mBuiltH = height;
}

void CStrangeSprite::BuildFromFile(int height)
{
	int w = max(1, mFile.w * height / mFile.h), h = height;
	Bitmap src(mFile.w, mFile.h, mFile.w * 4, PixelFormat32bppPARGB, (BYTE*)&mFile.bgra[0]);
	Bitmap dst(w, h, PixelFormat32bppPARGB);
	Graphics g(&dst);
	g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
	g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
	g.Clear(Color(0, 0, 0, 0));
	g.DrawImage(&src, RectF(0, 0, (REAL)w, (REAL)h), 0, 0, (REAL)mFile.w, (REAL)mFile.h, UnitPixel);
	mImg.Create(w, h);
	BitmapData bd;
	Rect rc(0, 0, w, h);
	if (dst.LockBits(&rc, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok)
	{
		for (int y = 0; y < h; y++) memcpy(mImg.Row(y), (BYTE*)bd.Scan0 + (size_t)y * bd.Stride, (size_t)w * 4);
		dst.UnlockBits(&bd);
	}
	mHand = CPoint((int)(w * mHandX), (int)(h * mHandY));
}

BOOL CStrangeSprite::SavePng(const CString& path)
{
	if (!mImg.IsOk()) return FALSE;
	Bitmap bmp(mImg.w, mImg.h, mImg.w * 4, PixelFormat32bppPARGB, (BYTE*)&mImg.bgra[0]);
	CLSID png;
	UINT num = 0, size = 0;
	GetImageEncodersSize(&num, &size);
	if (!size) return FALSE;
	std::vector<BYTE> buf(size);
	ImageCodecInfo* info = (ImageCodecInfo*)&buf[0];
	GetImageEncoders(num, size, info);
	for (UINT i = 0; i < num; i++) if (wcscmp(info[i].MimeType, L"image/png") == 0) { png = info[i].Clsid; return bmp.Save(path, &png, NULL) == Ok; }
	return FALSE;
}

// ======================================================================================
// 직접 그리는 마법사. 좌표는 키 300 기준(가로 260). 세 배로 그려 줄인다.
// 그리는 순서: 바닥 그림자 → 망토 뒤판 → 다리·부츠 → 튜닉 → 허리띠·아가모토의 눈 → 팔·손 → 옷깃·걸쇠 → 목·얼굴·머리 → 테두리 빛
// ======================================================================================

namespace
{
	double K = 1.0;
	inline REAL S(double v) { return (REAL)(v * K); }
	inline PointF P(double x, double y) { return PointF(S(x), S(y)); }

	// 베지어 한 토막
	void Bz(GraphicsPath& p, double x0, double y0, double c1x, double c1y, double c2x, double c2y, double x1, double y1)
	{
		p.AddBezier(P(x0, y0), P(c1x, c1y), P(c2x, c2y), P(x1, y1));
	}
	// 부드러운 둥근 붓질 (끝이 둥근 굵은 선)
	void Stroke(Graphics& g, Color c, double w, double x0, double y0, double x1, double y1)
	{
		Pen pen(c, S(w));
		pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
		g.DrawLine(&pen, P(x0, y0), P(x1, y1));
	}
	void StrokeCurve(Graphics& g, Color c, double w, double x0, double y0, double c1x, double c1y, double c2x, double c2y, double x1, double y1)
	{
		Pen pen(c, S(w));
		pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
		g.DrawBezier(&pen, P(x0, y0), P(c1x, c1y), P(c2x, c2y), P(x1, y1));
	}
	// 경로를 가운데 밝고 가장자리 어두운 그라데이션으로 채운다
	void FillRadial(Graphics& g, GraphicsPath& path, Color center, Color edge, double cx, double cy, REAL focus = 0.0f)
	{
		PathGradientBrush b(&path);
		b.SetCenterColor(center);
		Color sc[] = { edge }; int n = 1;
		b.SetSurroundColors(sc, &n);
		b.SetCenterPoint(P(cx, cy));
		if (focus > 0) b.SetFocusScales(focus, focus);
		g.FillPath(&b, &path);
	}
	void FillLinear(Graphics& g, GraphicsPath& path, Color a, Color b, double x0, double y0, double x1, double y1)
	{
		LinearGradientBrush br(P(x0, y0), P(x1, y1), a, b);
		g.FillPath(&br, &path);
	}
	// 소프트 타원 (중심 색 → 투명)
	void SoftEllipse(Graphics& g, double x, double y, double w, double h, Color c)
	{
		GraphicsPath p;
		p.AddEllipse(S(x), S(y), S(w), S(h));
		PathGradientBrush b(&p);
		b.SetCenterColor(c);
		Color edge(0, c.GetR(), c.GetG(), c.GetB());
		Color sc[] = { edge }; int n = 1;
		b.SetSurroundColors(sc, &n);
		g.FillPath(&b, &p);
	}
}

void CStrangeSprite::BuildDrawn(int height)
{
	const int over = 3;
	K = height * over / 300.0;
	int W = (int)S(260) + 2, H = height * over + 2;

	Bitmap big(W, H, PixelFormat32bppPARGB);
	Graphics g(&big);
	g.SetSmoothingMode(SmoothingModeHighQuality);
	g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
	g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
	g.SetCompositingQuality(CompositingQualityHighQuality);
	g.Clear(Color(0, 0, 0, 0));

	// 아주 단순한 마스코트 (사용자가 고른 안): 둥근 머리, 점 눈, 망토, 한 손 들기. 색은 몇 개만, 그라데이션 없음
	Color red(255, 196, 40, 44), redDark(255, 140, 22, 30);
	Color blue(255, 52, 72, 118), blueDark(255, 34, 48, 84);
	Color skin(255, 240, 206, 180);
	Color hair(255, 44, 36, 36), grey(255, 215, 215, 218);
	Color gold(255, 236, 190, 76), green(255, 92, 226, 150);
	Color glove(255, 56, 46, 48);
	Color line(255, 40, 30, 32);

	SolidBrush bRed(red), bRedDark(redDark), bBlue(blue), bBlueDark(blueDark), bSkin(skin), bHair(hair), bGrey(grey), bGold(gold), bGreen(green), bGlove(glove), bLine(line);

	// ---- 망토: 어깨에서 종 모양으로 퍼지는 한 덩어리, 아랫단은 완만한 물결
	{
		GraphicsPath cloak;
		Bz(cloak, 84, 118, 44, 150, 22, 220, 22, 288);
		Bz(cloak, 22, 288, 50, 278, 70, 296, 96, 286);
		Bz(cloak, 96, 286, 118, 278, 136, 296, 160, 288);
		Bz(cloak, 160, 288, 184, 280, 206, 296, 232, 284);
		Bz(cloak, 232, 284, 236, 220, 214, 150, 170, 118);
		cloak.CloseFigure();
		g.FillPath(&bRed, &cloak);
		GraphicsPath shade;
		Bz(shade, 84, 118, 44, 150, 22, 220, 22, 288);
		Bz(shade, 22, 288, 50, 278, 70, 296, 96, 286);
		Bz(shade, 96, 286, 84, 230, 84, 170, 96, 124);
		shade.CloseFigure();
		g.FillPath(&bRedDark, &shade);
	}
	// ---- 몸: 둥근 기둥, 허리띠 한 줄
	{
		GraphicsPath body;
		body.AddArc(S(86), S(112), S(82), S(60), 180, 180);
		body.AddLine(P(168, 142), P(168, 262));
		body.AddArc(S(86), S(242), S(82), S(40), 0, 180);
		body.CloseFigure();
		g.FillPath(&bBlue, &body);
		StrokeCurve(g, blueDark, 3, 110, 120, 120, 150, 126, 180, 127, 200);
		g.FillRectangle(&bBlueDark, S(86), S(206), S(82), S(14));
		g.FillEllipse(&bGold, S(114), S(164), S(26), S(26));
		g.FillEllipse(&bGreen, S(121), S(171), S(12), S(12));
	}
	// ---- 발
	g.FillEllipse(&bGlove, S(96), S(272), S(30), S(14));
	g.FillEllipse(&bGlove, S(128), S(272), S(30), S(14));
	// ---- 팔: 왼팔은 내리고, 오른팔은 옆으로 들어 둥근 손
	Stroke(g, blue, 18, 96, 134, 76, 196);
	g.FillEllipse(&bGlove, S(62), S(188), S(26), S(26));
	Stroke(g, blue, 18, 160, 132, 214, 112);
	g.FillEllipse(&bGlove, S(206), S(94), S(34), S(34));
	// ---- 깃: 머리 양옆에 선 붉은 둥근 깃
	{
		GraphicsPath l, r;
		Bz(l, 70, 128, 66, 96, 80, 72, 100, 76);
		Bz(l, 100, 76, 100, 100, 98, 116, 96, 128);
		l.CloseFigure();
		Bz(r, 184, 128, 188, 96, 174, 72, 154, 76);
		Bz(r, 154, 76, 154, 100, 156, 116, 158, 128);
		r.CloseFigure();
		g.FillPath(&bRed, &l); g.FillPath(&bRed, &r);
	}
	// ---- 머리: 큰 원, 점 눈, 눈썹, 작은 염소수염, 흰 관자놀이
	{
		g.FillRectangle(&bSkin, S(116), S(96), S(22), S(22));
		g.FillEllipse(&bSkin, S(74), S(14), S(106), S(106));
		GraphicsPath hp;
		hp.AddArc(S(74), S(14), S(106), S(106), 180, 180);
		Bz(hp, 180, 67, 176, 56, 160, 46, 127, 46);
		Bz(hp, 127, 46, 94, 46, 78, 56, 74, 67);
		hp.CloseFigure();
		g.FillPath(&bHair, &hp);
		Stroke(g, grey, 5, 82, 52, 80, 70);
		Stroke(g, grey, 5, 172, 52, 174, 70);
		Stroke(g, line, 3, 100, 66, 116, 64);
		Stroke(g, line, 3, 138, 64, 154, 66);
		g.FillEllipse(&bLine, S(104), S(72), S(8), S(8));
		g.FillEllipse(&bLine, S(142), S(72), S(8), S(8));
		Stroke(g, line, 3.4, 116, 94, 138, 94);
		GraphicsPath goat;
		goat.AddLine(P(118, 100), P(136, 100));
		goat.AddLine(P(136, 100), P(127, 116));
		goat.CloseFigure();
		g.FillPath(&bLine, &goat);
	}

	// 세 배 → 원래 크기 (안티앨리어싱이 한 번 더 걸린다)
	int w = W / over, h = H / over;
	Bitmap fin(w, h, PixelFormat32bppPARGB);
	Graphics g2(&fin);
	g2.SetInterpolationMode(InterpolationModeHighQualityBicubic);
	g2.SetPixelOffsetMode(PixelOffsetModeHighQuality);
	g2.Clear(Color(0, 0, 0, 0));
	g2.DrawImage(&big, RectF(0, 0, (REAL)w, (REAL)h), 0, 0, (REAL)W, (REAL)H, UnitPixel);
	mImg.Create(w, h);
	BitmapData bd;
	Rect rc(0, 0, w, h);
	if (fin.LockBits(&rc, ImageLockModeRead, PixelFormat32bppPARGB, &bd) == Ok)
	{
		for (int y = 0; y < h; y++) memcpy(mImg.Row(y), (BYTE*)bd.Scan0 + (size_t)y * bd.Stride, (size_t)w * 4);
		fin.UnlockBits(&bd);
	}
	mHand = CPoint((int)(S(238) / over), (int)(S(106) / over));
}
