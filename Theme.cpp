#include "pch.h"
#include "Theme.h"
#include "resource.h"
#include <uxtheme.h>
#pragma comment(lib, "uxtheme.lib")

#ifndef DWMWA_CAPTION_COLOR
#define DWMWA_CAPTION_COLOR 35
#define DWMWA_TEXT_COLOR 36
#define DWMWA_BORDER_COLOR 34
#endif

// ---------------------------------------------------------------- 글꼴

static CFont* MakeFont(int size, int weight, LPCWSTR face = L"맑은 고딕")
{
	CFont* f = new CFont;
	f->CreateFont(size, 0, 0, 0, weight, FALSE, FALSE, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
	              CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
	return f;
}
CFont& CStrangeDlg::Font() { static CFont* f = MakeFont(15, FW_NORMAL); return *f; }
CFont& CStrangeDlg::FontBold() { static CFont* f = MakeFont(15, FW_BOLD); return *f; }
CFont& CStrangeDlg::FontTitle() { static CFont* f = MakeFont(30, FW_SEMIBOLD, L"Georgia"); return *f; }

static BOOL CALLBACK ApplyFontProc(HWND child, LPARAM lParam)
{
	::SendMessage(child, WM_SETFONT, (WPARAM)lParam, TRUE);
	return TRUE;
}

void CStrangeDlg::ApplyFonts(CWnd* wnd)
{
	::EnumChildWindows(wnd->m_hWnd, ApplyFontProc, (LPARAM)Font().m_hObject);
}

void CStrangeDlg::DarkTitleBar(HWND hwnd)
{
	COLORREF cap = TH_BG, text = TH_GOLD, border = TH_GOLD_DIM;
	::DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR, &cap, sizeof(cap));
	::DwmSetWindowAttribute(hwnd, DWMWA_TEXT_COLOR, &text, sizeof(text));
	::DwmSetWindowAttribute(hwnd, DWMWA_BORDER_COLOR, &border, sizeof(border));
}

// ---------------------------------------------------------------- 마법진 (동심원 + 눈금 + 작은 룬 표식)

void CStrangeDlg::DrawMandala(CDC& dc, CPoint c, int r, COLORREF color)
{
	CPen thin(PS_SOLID, 1, color);
	CPen* old = dc.SelectObject(&thin);
	CBrush* oldB = (CBrush*)dc.SelectStockObject(NULL_BRUSH);
	dc.Ellipse(c.x - r, c.y - r, c.x + r, c.y + r);
	int r2 = r * 82 / 100, r3 = r * 55 / 100, r4 = r * 30 / 100;
	dc.Ellipse(c.x - r2, c.y - r2, c.x + r2, c.y + r2);
	dc.Ellipse(c.x - r3, c.y - r3, c.x + r3, c.y + r3);
	dc.Ellipse(c.x - r4, c.y - r4, c.x + r4, c.y + r4);
	// 바깥 고리 눈금 48개, 12개마다 길게
	for (int i = 0; i < 48; i++)
	{
		double a = i * 6.2831853 / 48;
		int len = (i % 12 == 0) ? 10 : (i % 4 == 0 ? 6 : 3);
		dc.MoveTo(c.x + (int)(cos(a) * r), c.y + (int)(sin(a) * r));
		dc.LineTo(c.x + (int)(cos(a) * (r - len)), c.y + (int)(sin(a) * (r - len)));
	}
	// 가운데 고리 사이의 삼각 룬 (6개)
	for (int i = 0; i < 6; i++)
	{
		double a = i * 6.2831853 / 6 + 0.3;
		int rm = (r2 + r3) / 2;
		CPoint p(c.x + (int)(cos(a) * rm), c.y + (int)(sin(a) * rm));
		dc.MoveTo(p.x, p.y - 4); dc.LineTo(p.x + 4, p.y + 3); dc.LineTo(p.x - 4, p.y + 3); dc.LineTo(p.x, p.y - 4);
	}
	// 안쪽 육각 별 (두 삼각형)
	for (int t = 0; t < 2; t++)
	{
		CPoint pts[3];
		for (int i = 0; i < 3; i++)
		{
			double a = i * 6.2831853 / 3 + (t ? 3.14159265 / 3 : 0) - 3.14159265 / 2;
			pts[i] = CPoint(c.x + (int)(cos(a) * r3), c.y + (int)(sin(a) * r3));
		}
		dc.Polygon(pts, 3);
	}
	dc.SelectObject(old);
	dc.SelectObject(oldB);
}

// ---------------------------------------------------------------- 단추 (오너드로)

void CStrangeDlg::DrawButton(LPDRAWITEMSTRUCT dis)
{
	CDC* dc = CDC::FromHandle(dis->hDC);
	CRect rc = dis->rcItem;
	BOOL pressed = (dis->itemState & ODS_SELECTED) != 0;
	BOOL disabled = (dis->itemState & ODS_DISABLED) != 0;
	BOOL def = (dis->itemState & ODS_DEFAULT) != 0;
	BOOL focus = (dis->itemState & ODS_FOCUS) != 0;
	COLORREF fill = pressed ? TH_FIRE_DARK : TH_PANEL;
	COLORREF edge = disabled ? TH_GOLD_DIM : (def || focus ? TH_FIRE : TH_GOLD_DIM);
	CBrush b(fill);
	CPen p(PS_SOLID, def ? 2 : 1, edge);
	CBrush* oldB = dc->SelectObject(&b);
	CPen* oldP = dc->SelectObject(&p);
	dc->RoundRect(rc, CPoint(8, 8));
	dc->SelectObject(oldB);
	dc->SelectObject(oldP);
	CString text;
	::GetWindowText(dis->hwndItem, text.GetBuffer(128), 128);
	text.ReleaseBuffer();
	dc->SetBkMode(TRANSPARENT);
	dc->SetTextColor(disabled ? TH_TEXT_DIM : (pressed ? RGB(255, 236, 200) : TH_TEXT));
	CFont* oldF = dc->SelectObject(&FontBold());
	if (pressed) rc.OffsetRect(1, 1);
	dc->DrawText(text, rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	dc->SelectObject(oldF);
}

// ---------------------------------------------------------------- CStrangeDlg

BEGIN_MESSAGE_MAP(CStrangeDlg, CDialog)
	ON_WM_ERASEBKGND()
	ON_WM_CTLCOLOR()
	ON_WM_DRAWITEM()
	ON_WM_MEASUREITEM()
END_MESSAGE_MAP()

void CStrangeDlg::OnMeasureItem(int nIDCtl, LPMEASUREITEMSTRUCT mis)
{
	if (mis->CtlType == ODT_LISTBOX) { mis->itemHeight = 22; return; }
	CDialog::OnMeasureItem(nIDCtl, mis);
}

static BOOL CALLBACK UnthemeProc(HWND child, LPARAM)
{
	WCHAR cls[64] = L"";
	::GetClassName(child, cls, 64);
	if (_wcsicmp(cls, L"Button") == 0)
	{
		LONG style = ::GetWindowLong(child, GWL_STYLE);
		int type = style & BS_TYPEMASK;
		if (type == BS_AUTOCHECKBOX || type == BS_CHECKBOX || type == BS_AUTORADIOBUTTON || type == BS_RADIOBUTTON || type == BS_GROUPBOX)
			::SetWindowTheme(child, L"", L"");          // 고전 모양이어야 글자색이 먹는다
	}
	return TRUE;
}

BOOL CStrangeDlg::OnInitDialog()
{
	CDialog::OnInitDialog();
	mBgBrush.CreateSolidBrush(TH_BG);
	mEditBrush.CreateSolidBrush(TH_BG2);
	ApplyFonts(this);
 if (CWnd* title = GetDlgItem(IDC_THEME_TITLE)) title->SetFont(&FontTitle());
	DarkTitleBar(m_hWnd);
	::EnumChildWindows(m_hWnd, UnthemeProc, 0);
	return TRUE;
}

BOOL CStrangeDlg::OnEraseBkgnd(CDC* pDC)
{
	CRect rc;
	GetClientRect(&rc);
	// 위에서 아래로 아주 살짝 밝아지는 바탕
	for (int y = rc.top; y < rc.bottom; y += 4)
	{
		int t = (y - rc.top) * 255 / max(1, rc.Height());
		COLORREF c = RGB(31 - t * 16 / 255, 16 - t * 4 / 255, 39 - t * 16 / 255);
		pDC->FillSolidRect(rc.left, y, rc.Width(), 4, c);
	}
	if (mMandala)
	{
		int r = min(rc.Width(), rc.Height()) * 2 / 5;
		if (r > 150) r = 150;
		DrawMandala(*pDC, CPoint(rc.right - r / 3, rc.bottom - r / 3), r, RGB(47, 33, 53));
		CRect heading(0, 0, 316, 55);
		MapDialogRect(&heading);
		pDC->FillSolidRect(0, heading.bottom, rc.Width(), 1, TH_GOLD_DIM);
	}
	if (mMascot)
	{
		int h = min(140, rc.Height() / 3);
		mSprite.Build(h);
		const CPixels& img = mSprite.Image();
		if (img.IsOk() && mSpriteDib.Create(img.w, img.h))
		{
			mSpriteDib.CopyFrom(img);
			BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
			int x = rc.right - img.w - 8, y = rc.bottom - img.h - 26;
			::AlphaBlend(pDC->m_hDC, x, y, img.w, img.h, mSpriteDib.DC().m_hDC, 0, 0, img.w, img.h, bf);
		}
	}
	// 아래 금빛 선 하나
	pDC->FillSolidRect(rc.left, rc.bottom - 1, rc.Width(), 1, TH_GOLD_DIM);
	return TRUE;
}

// 글자칸이 투명(HOLLOW_BRUSH)이라 글자만 바꾸면 옛 글자 위에 겹쳐 그려진다.
// 바뀔 때마다 그 자리의 대화상자 바탕부터 다시 그리게 한다
void CStrangeDlg::SetLabel(UINT id, const CString& s)
{
	CWnd* w = GetDlgItem(id);
	if (!w) return;
	CString old; w->GetWindowText(old);
	if (old == s) return;
	w->SetWindowText(s);
	CRect r; w->GetWindowRect(&r); ScreenToClient(&r);
	RedrawWindow(&r, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

HBRUSH CStrangeDlg::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	switch (nCtlColor)
	{
	case CTLCOLOR_EDIT:
	case CTLCOLOR_LISTBOX:
		pDC->SetTextColor(TH_TEXT);
		pDC->SetBkColor(TH_BG2);
		return (HBRUSH)mEditBrush.GetSafeHandle();
	case CTLCOLOR_STATIC:
		if (pWnd->GetDlgCtrlID() == IDC_EDIT_LOCAL_ADDRESS)
		{
			pDC->SetTextColor(TH_GOLD);
			pDC->SetBkColor(TH_BG2);
			return (HBRUSH)mEditBrush.GetSafeHandle();
		}
		if (pWnd->GetDlgCtrlID() == IDC_THEME_TITLE || pWnd->GetDlgCtrlID() == IDC_THEME_SUBTITLE)
		{
			pDC->SetTextColor(pWnd->GetDlgCtrlID() == IDC_THEME_TITLE ? TH_GOLD : TH_TEXT_DIM);
			pDC->SetBkMode(TRANSPARENT);
			return (HBRUSH)::GetStockObject(HOLLOW_BRUSH);
		}
		[[fallthrough]];
	case CTLCOLOR_BTN:
		pDC->SetTextColor(TH_TEXT);
		pDC->SetBkMode(TRANSPARENT);
		return (HBRUSH)::GetStockObject(HOLLOW_BRUSH);
	case CTLCOLOR_DLG:
		return (HBRUSH)mBgBrush.GetSafeHandle();
	}
	return CDialog::OnCtlColor(pDC, pWnd, nCtlColor);
}

void CStrangeDlg::OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT dis)
{
	if (dis->CtlType == ODT_STATIC && nIDCtl == IDC_THEME_SEAL)
	{
		CDC* dc = CDC::FromHandle(dis->hDC);
		CRect r = dis->rcItem;
		dc->FillSolidRect(r, RGB(29, 16, 37));
		CPoint center = r.CenterPoint();
		int radius = min(r.Width(), r.Height()) / 2 - 3;
		DrawMandala(*dc, center, radius, TH_GOLD);
		DrawMandala(*dc, center, radius / 2, TH_GOLD_DIM);
		return;
	}
	if (dis->CtlType == ODT_BUTTON) { DrawButton(dis); return; }
	if (dis->CtlType == ODT_LISTBOX)
	{
		// 목록 상자 한 줄: 고른 줄은 불꽃색 바탕
		CDC* dc = CDC::FromHandle(dis->hDC);
		CRect rc = dis->rcItem;
		BOOL sel = (dis->itemState & ODS_SELECTED) != 0;
		dc->FillSolidRect(rc, sel ? TH_FIRE_DARK : TH_BG2);
		if ((int)dis->itemID >= 0)
		{
			CString text;
			LRESULT len = ::SendMessage(dis->hwndItem, LB_GETTEXTLEN, dis->itemID, 0);
			if (len != LB_ERR)
			{
				::SendMessage(dis->hwndItem, LB_GETTEXT, dis->itemID, (LPARAM)text.GetBuffer(static_cast<int>(len)));
				text.ReleaseBuffer();
			}
			dc->SetBkMode(TRANSPARENT);
			dc->SetTextColor(sel ? RGB(255, 236, 200) : TH_TEXT);
			CFont* old = dc->SelectObject(&Font());
			rc.DeflateRect(8, 0);
			dc->DrawText(text, rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
			dc->SelectObject(old);
		}
		if (dis->itemState & ODS_FOCUS) { CRect f = dis->rcItem; f.DeflateRect(1, 1); CPen p(PS_SOLID, 1, TH_GOLD); CPen* op = dc->SelectObject(&p); dc->SelectStockObject(NULL_BRUSH); dc->Rectangle(f); dc->SelectObject(op); }
		return;
	}
	CDialog::OnDrawItem(nIDCtl, dis);
}

// ---------------------------------------------------------------- CStrangeList

BEGIN_MESSAGE_MAP(CStrangeList, CListCtrl)
	ON_NOTIFY(NM_CUSTOMDRAW, 0, OnHeaderCustomDraw)
	ON_NOTIFY_REFLECT(NM_CUSTOMDRAW, OnCustomDraw)
END_MESSAGE_MAP()

void CStrangeList::Style()
{
	SetBkColor(TH_BG2);
	SetTextBkColor(TH_BG2);
	SetTextColor(TH_TEXT);
	SetFont(&CStrangeDlg::Font());
	SetExtendedStyle((GetExtendedStyle() & ~LVS_EX_GRIDLINES) | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
	::SetWindowTheme(m_hWnd, L"", L"");
	CHeaderCtrl* hdr = GetHeaderCtrl();
	if (hdr) { ::SetWindowTheme(hdr->m_hWnd, L"", L""); hdr->SetFont(&CStrangeDlg::FontBold()); }
}

void CStrangeList::OnHeaderCustomDraw(NMHDR* nm, LRESULT* result)
{
	NMCUSTOMDRAW* cd = (NMCUSTOMDRAW*)nm;
	*result = CDRF_DODEFAULT;
	if (cd->dwDrawStage == CDDS_PREPAINT)
	{
		// 머리글 전체 바탕을 먼저 어둡게 (마지막 칸 오른쪽 빈자리까지)
		CDC* dc = CDC::FromHandle(cd->hdc);
		CRect all; GetHeaderCtrl()->GetClientRect(&all);
		dc->FillSolidRect(all, TH_BG);
		dc->FillSolidRect(all.left, all.bottom - 1, all.Width(), 1, TH_GOLD_DIM);
		*result = CDRF_NOTIFYITEMDRAW | CDRF_NOTIFYPOSTPAINT;
		return;
	}
	if (cd->dwDrawStage == CDDS_POSTPAINT)
	{
		// 컨트롤이 마지막 칸 오른쪽 빈자리를 흰색으로 덧칠하므로 끝나고 다시 어둡게
		CDC* dc = CDC::FromHandle(cd->hdc);
		CHeaderCtrl* hdr = GetHeaderCtrl();
		CRect all; hdr->GetClientRect(&all);
		int n = hdr->GetItemCount();
		CRect last(0, 0, 0, 0);
		if (n > 0) hdr->GetItemRect(n - 1, &last);
		CRect rest(last.right, all.top, all.right, all.bottom);
		if (rest.Width() > 0)
		{
			dc->FillSolidRect(rest, TH_BG);
			dc->FillSolidRect(rest.left, rest.bottom - 1, rest.Width(), 1, TH_GOLD_DIM);
		}
		return;
	}
	if (cd->dwDrawStage != CDDS_ITEMPREPAINT) return;
	CDC* dc = CDC::FromHandle(cd->hdc);
	CRect rc = cd->rc;
	dc->FillSolidRect(rc, TH_BG);
	dc->FillSolidRect(rc.left, rc.bottom - 1, rc.Width(), 1, TH_GOLD_DIM);
	dc->FillSolidRect(rc.right - 1, rc.top + 4, 1, rc.Height() - 8, TH_GOLD_DIM);
	CHeaderCtrl* hdr = GetHeaderCtrl();
	HDITEM hi;
	WCHAR text[128] = L"";
	hi.mask = HDI_TEXT | HDI_FORMAT;
	hi.pszText = text;
	hi.cchTextMax = 128;
	hdr->GetItem((int)cd->dwItemSpec, &hi);
	dc->SetBkMode(TRANSPARENT);
	dc->SetTextColor(TH_GOLD);
	CFont* old = dc->SelectObject(&CStrangeDlg::FontBold());
	UINT align = (hi.fmt & HDF_RIGHT) ? DT_RIGHT : ((hi.fmt & HDF_CENTER) ? DT_CENTER : DT_LEFT);
	rc.DeflateRect(6, 0);
	dc->DrawText(text, rc, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
	dc->SelectObject(old);
	*result = CDRF_SKIPDEFAULT;
}

void CStrangeList::OnCustomDraw(NMHDR* nm, LRESULT* result)
{
	NMLVCUSTOMDRAW* cd = (NMLVCUSTOMDRAW*)nm;
	*result = CDRF_DODEFAULT;
	if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) { *result = CDRF_NOTIFYITEMDRAW; return; }
	if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT)
	{
		int row = (int)cd->nmcd.dwItemSpec;
		BOOL sel = (GetItemState(row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
		// 포커스가 있을 때 컨트롤이 파란 시스템 강조색으로 덧칠하지 않게 선택/포커스 비트를 지우고 우리 색으로만 칠한다
		cd->nmcd.uItemState &= ~(CDIS_SELECTED | CDIS_FOCUS);
		if (sel) { cd->clrTextBk = TH_FIRE_DARK; cd->clrText = RGB(255, 236, 200); }
		else { cd->clrTextBk = (row % 2) ? TH_BG2 : RGB(42, 30, 30); cd->clrText = TH_TEXT; }
		*result = CDRF_NEWFONT | CDRF_NOTIFYSUBITEMDRAW;
		return;
	}
	if (cd->nmcd.dwDrawStage == (CDDS_ITEMPREPAINT | CDDS_SUBITEM))
	{
		// 상태 칸: 연결됨은 초록, 보임은 금빛
		CString t = GetItemText((int)cd->nmcd.dwItemSpec, cd->iSubItem);
		if (t == L"연결됨") cd->clrText = TH_GREEN;
		else if (t == L"맺음" || t.Find(L"찾았음") == 0 || t.Find(L"주소로") == 0) cd->clrText = TH_GOLD;
		*result = CDRF_NEWFONT;
	}
}
