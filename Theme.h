// Theme.h : 창들의 생김새. 생텀 느낌 — 어두운 바탕, 금빛 글자와 테두리, 불꽃색 강조, 구석의 마법진
//   모든 대화상자는 CStrangeDlg 를 상속하고, 표는 CStrangeList 를 쓴다
#pragma once
#include "Pixels.h"
#include "Strange.h"

#define TH_BG        RGB(15, 12, 23)      // 바탕 (거의 검은 적갈색)
#define TH_BG2       RGB(29, 23, 39)      // 조금 밝은 바탕 (표, 입력칸)
#define TH_PANEL     RGB(40, 29, 45)      // 단추 바탕
#define TH_GOLD      RGB(255, 192, 113)    // 금빛 (테두리, 제목)
#define TH_GOLD_DIM  RGB(122, 81, 57)     // 흐린 금빛 (마법진, 격자)
#define TH_TEXT      RGB(248, 230, 213)   // 본문 글자 (따뜻한 흰색)
#define TH_TEXT_DIM  RGB(185, 167, 148)   // 흐린 글자
#define TH_FIRE      RGB(255, 140, 30)    // 선택·강조
#define TH_FIRE_DARK RGB(120, 50, 12)     // 선택 줄 바탕
#define TH_GREEN     RGB(96, 220, 150)    // 연결됨 표시

class CStrangeList : public CListCtrl
{
public:
	void Style();                      // 색과 글꼴을 맞춘다 (Subclass 한 뒤 부른다)
protected:
	afx_msg void OnHeaderCustomDraw(NMHDR* nm, LRESULT* result);   // 머리글 (자식 헤더의 알림을 여기서 받는다)
	afx_msg void OnCustomDraw(NMHDR* nm, LRESULT* result);         // 줄 (반사)
	DECLARE_MESSAGE_MAP()
};

class CStrangeDlg : public CDialog
{
public:
	CStrangeDlg(UINT id, CWnd* parent) : CDialog(id, parent), mMandala(FALSE), mMascot(FALSE) {}
	void ShowMandala(BOOL on) { mMandala = on; }   // 오른쪽 아래 마법진
	void ShowMascot(BOOL on) { mMascot = on; }     // 마법진 옆 마스코트
	static CFont& Font();                          // 맑은 고딕 10
	static CFont& FontBold();
	static CFont& FontTitle();
	static void ApplyFonts(CWnd* wnd);             // 자식 전부에 글꼴
	static void DarkTitleBar(HWND hwnd);           // 윈도우 11 제목 표시줄을 어둡게
	static void DrawMandala(CDC& dc, CPoint center, int radius, COLORREF color);
	static void DrawButton(LPDRAWITEMSTRUCT dis);
	void SetLabel(UINT id, const CString& s);      // 투명 글자칸 글자 바꾸기 (옛 글자가 남지 않게 뒤를 지우고)

protected:
	virtual BOOL OnInitDialog();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg void OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT dis);
	afx_msg void OnMeasureItem(int nIDCtl, LPMEASUREITEMSTRUCT mis);
	DECLARE_MESSAGE_MAP()

private:
	BOOL mMandala, mMascot;
	CBrush mBgBrush, mEditBrush;
	CStrangeSprite mSprite;
	CDib mSpriteDib;
};
