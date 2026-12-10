// Strange.h : 포탈 옆에 서는 마법사 (닥터 스트레인지 느낌). GDI+ 로 한 번 그려 프리멀티플라이드 그림으로 들고 있는다
#pragma once
#include "Pixels.h"

class CStrangeSprite
{
public:
	CStrangeSprite();
	// 그림 파일(PNG, 배경 투명)을 캐릭터로 쓴다. 성공하면 Build 는 이 그림을 키에 맞춰 줄인다.
	// 그림은 오른쪽을 보고 서 있어야 한다(포탈이 오른쪽에 있을 때). 손끝은 handX/handY (0~1 비율) 로 알려 준다
	BOOL LoadFile(const CString& path, double handX, double handY);
	BOOL LoadFromResource(UINT id, double handX, double handY);   // exe 에 넣어 둔 PNG (RCDATA)
	BOOL HasFile() const { return mFile.IsOk(); }
	// 키(픽셀)에 맞춰 그린다. 파일이 없으면 GDI+ 로 그린 기본 마법사
	void Build(int height);
	int W() const { return mImg.w; }
	int H() const { return mImg.h; }
	int Height() const { return mBuiltH; }
	const CPixels& Image() const { return mImg; }
	// 뻗은 손끝 위치 (그림 좌표). 불꽃이 여기서 나간다
	CPoint HandTip() const { return mHand; }
	BOOL SavePng(const CString& path);     // 확인용
	// 망토 자락 흔들림 단계 (0~2) 별로 그림을 바꿔 들고 있을 수도 있지만, 지금은 한 장
private:
	CPixels mImg;
	CPixels mFile;        // 불러온 원본 (프리멀티플라이드)
	double mHandX, mHandY;
	int mBuiltH;
	CPoint mHand;
	BOOL TakeBitmap(Gdiplus::Bitmap* bmp, double handX, double handY);
	void BuildFromFile(int height);
	void BuildDrawn(int height);
};
