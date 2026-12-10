// Pixels.h : 32비트 BGRA 픽셀 버퍼와 JPEG 압축/해제, 레이어드 창에 올리기
#pragma once

// B, G, R, A 순서, 위에서 아래로. 스트라이드 = w * 4
struct CPixels
{
	int w, h;
	std::vector<BYTE> bgra;

	CPixels() : w(0), h(0) {}
	void Create(int width, int height);          // 크기가 다르면 다시 만들고 0으로 채운다
	BOOL IsOk() const { return w > 0 && h > 0; }
	BYTE* Row(int y) { return &bgra[(size_t)y * w * 4]; }
	const BYTE* Row(int y) const { return &bgra[(size_t)y * w * 4]; }
	DWORD* Pix(int x, int y) { return (DWORD*)(Row(y) + x * 4); }
	void Clear();                                // 전부 투명
	void Premultiply();                          // 알파를 색에 곱한다 (UpdateLayeredWindow 가 요구)
};

// DIB 섹션을 고른 메모리 DC. GDI 로 그린 뒤 픽셀을 바로 만질 수 있다.
class CDib
{
public:
	CDib();
	~CDib();
	BOOL Create(int w, int h);
	void Free();
	CDC& DC() { return mDC; }
	DWORD* Bits() { return mBits; }
	int W() const { return mW; }
	int H() const { return mH; }
	void FillKey(COLORREF key);                            // 전부 키 색으로
	void KeyToAlpha(COLORREF key);                         // 키 색은 투명, 나머지는 불투명
	void CopyFrom(const CPixels& src);                     // 같은 크기여야 한다
	void Present(HWND hwnd, int x, int y, int alpha = 255); // 레이어드 창에 올린다 (픽셀은 프리멀티플라이드 상태여야 한다)

private:
	HBITMAP mBmp;
	HBITMAP mOld;
	DWORD* mBits;
	CDC mDC;
	int mW, mH;
};

// JPEG
BOOL EncodeJpeg(const BYTE* bgra, int w, int h, int stride, int quality, std::string& out);
BOOL DecodeJpeg(const char* data, int len, CPixels& out, int maxWidth = 4096, int maxHeight = 4096);

// 작은 도우미
inline int ClampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
void BlendAdd(CPixels& dst, int x, int y, COLORREF color, int alpha);        // 더하기 섞기 (불꽃)
void BlendOver(CPixels& dst, int x, int y, COLORREF color, int alpha);       // 보통 섞기
void FillSoftDisc(CPixels& dst, double cx, double cy, double r, COLORREF color, int alpha, BOOL additive);
// 빠른 불꽃: 반지름별 둥근 빛 마스크를 한 번 만들어 두고 더하기로 찍는다 (sqrt 없이)
void AddGlow(CPixels& dst, int cx, int cy, int r, COLORREF color, int alpha);
// 두 점 사이를 불꽃으로 잇는다 (움직임 번짐)
void AddGlowLine(CPixels& dst, double x0, double y0, double x1, double y1, int r, COLORREF color, int alpha);
// 프리멀티플라이드 그림을 dst 위에 얹는다 (알파 0~255 배율)
void BlitOver(CPixels& dst, const CPixels& src, int x, int y, int alpha, BOOL flipX = FALSE);
