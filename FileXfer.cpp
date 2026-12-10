// FileXfer.cpp : 파일 보내기. 포탈(세 바퀴)이나 본 창의 [파일 보내기] 단추로 파일을 골라 친구 컴퓨터로 던진다.
//   보내는 쪽: OFFER(목록) → 상대 수락 → DATA 조각(256KB)을 보내기 큐가 비는 대로 → END
//   받는 쪽: 수락 창 → 다운로드\Sling 에 저장 → 다 받으면 폴더를 연다
//   창 보내기와 같은 TCP 연결을 쓴다. 조각은 UI 스레드의 타이머에서 큐 깊이를 보며 밀어 넣는다 (메모리에 다 올리지 않게)
#include "pch.h"
#include "Sling.h"
#include "MainDlg.h"
#include <knownfolders.h>
#include <fcntl.h>
#include <io.h>
#include <limits>
#include <memory>

#define TIMER_FILE      4          // MainDlg.cpp 의 것과 같다
#define FILE_CHUNK      (256 * 1024)
#define FILE_QUEUE_MAX  4          // 보내기 큐에 이만큼 쌓여 있으면 다음 틱까지 쉰다
#define FILE_MAX_COUNT 1024
#define FILE_ASK_BASE   (-100000)  // 수락 창 id: 이보다 작은 음수는 파일 물음

static CString SizeText(LONGLONG bytes)
{
	CString s;
	if (bytes < 1024) s.Format(L"%lld B", bytes);
	else if (bytes < 1024 * 1024) s.Format(L"%.0f KB", bytes / 1024.0);
	else if (bytes < 1024LL * 1024 * 1024) s.Format(L"%.1f MB", bytes / (1024.0 * 1024));
	else s.Format(L"%.2f GB", bytes / (1024.0 * 1024 * 1024));
	return s;
}

static CString NamesText(const std::vector<CString>& names)
{
	CString s = names.empty() ? CString() : names[0];
	if (names.size() > 1) { CString t; t.Format(L" 외 %d개", (int)names.size() - 1); s += t; }
	return s;
}

static CString DownloadDir()
{
	PWSTR path = NULL;
	CString dir;
	if (SUCCEEDED(::SHGetKnownFolderPath(FOLDERID_Downloads, 0, NULL, &path)) && path) { dir = path; ::CoTaskMemFree(path); }
	if (dir.IsEmpty())
	{
		WCHAR buf[MAX_PATH] = L"";
		::SHGetFolderPath(NULL, CSIDL_PERSONAL, NULL, 0, buf);
		dir = buf;
	}
	dir += L"\\Sling";
	::CreateDirectory(dir, NULL);
	return dir;
}

static bool ValidFileName(const CString& name)
{
	if (name.IsEmpty() || name.GetLength() > 255 || name[name.GetLength() - 1] == L'.' ||
	    name[name.GetLength() - 1] == L' ') return false;
	for (int i = 0; i < name.GetLength(); ++i)
		if (name[i] < 32 || wcschr(L"\\/:*?\"<>|", name[i])) return false;
	CString device = name.SpanExcluding(L".");
	device.TrimRight();
	device.MakeUpper();
	if (device == L"CON" || device == L"PRN" || device == L"AUX" || device == L"NUL" ||
	    device == L"CONIN$" || device == L"CONOUT$") return false;
	return device.GetLength() != 4 || (device.Left(3) != L"COM" && device.Left(3) != L"LPT") ||
	       wcschr(L"123456789¹²³", device[3]) == nullptr;
}

// CREATE_NEW keeps an existing download intact even if another receiver chooses the same name.
static FILE* OpenNewDownload(const CString& dir, const CString& name, CString& path)
{
	int dot = name.ReverseFind(L'.');
	CString stem = dot > 0 ? name.Left(dot) : name;
	CString ext = dot > 0 ? name.Mid(dot) : CString();
	for (int n = 1; n < 1000; ++n)
	{
		if (n == 1) path = dir + L"\\" + name;
		else path.Format(L"%s\\%s (%d)%s", (LPCWSTR)dir, (LPCWSTR)stem, n, (LPCWSTR)ext);
		HANDLE handle = ::CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
		if (handle == INVALID_HANDLE_VALUE)
		{
			DWORD error = ::GetLastError();
			if (error == ERROR_FILE_EXISTS || error == ERROR_ALREADY_EXISTS) continue;
			return nullptr;
		}
		int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_BINARY | _O_WRONLY);
		if (fd == -1) ::CloseHandle(handle);
		else
		{
			FILE* fp = _fdopen(fd, "wb");
			if (fp) return fp;
			_close(fd);
		}
		::DeleteFileW(path);
		return nullptr;
	}
	return nullptr;
}

// ---------------------------------------------------------------- 고르기

// 파일 열기 창(여러 개). 고른 게 없으면 FALSE
BOOL CMainDlg::PickFiles(std::vector<CString>& out)
{
	out.clear();
	std::vector<WCHAR> buf(64 * 1024);
	buf[0] = 0;
	OPENFILENAME ofn;
	memset(&ofn, 0, sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = m_hWnd;
	ofn.lpstrFilter = L"모든 파일 (*.*)\0*.*\0";
	ofn.lpstrFile = &buf[0];
	ofn.nMaxFile = (DWORD)buf.size();
	ofn.lpstrTitle = L"친구 컴퓨터로 보낼 파일 고르기";
	ofn.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
	if (!::GetOpenFileName(&ofn)) return FALSE;
	// 여러 개면 "폴더\0이름1\0이름2\0\0", 하나면 "전체경로\0"
	CString first = &buf[0];
	const WCHAR* p = &buf[0] + first.GetLength() + 1;
	if (*p == 0) { out.push_back(first); return TRUE; }
	while (*p)
	{
		CString name = p;
		out.push_back(first + L"\\" + name);
		p += name.GetLength() + 1;
	}
	return !out.empty();
}

// 단추: 파일을 고른 뒤 보낼 친구를 고른다 (한 명뿐이면 바로)
void CMainDlg::OnBtnFile()
{
	if (mPortalOpen) { SetStatus(L"포탈이 열려 있어요. 먼저 그쪽을 끝내 주세요"); return; }
	std::vector<CString> names;
	mPortalPeers.clear();
	for (std::map<std::string, PeerInfo>::iterator it = mPeers.begin(); it != mPeers.end(); ++it)
		if (it->second.paired && it->second.connected) { names.push_back(it->second.name); mPortalPeers.push_back(it->first); }
	if (names.empty()) { SetStatus(L"짝 맺고 연결된 친구 컴퓨터가 없어요"); return; }
	std::vector<CString> files;
	if (!PickFiles(files)) return;
	mPendingFiles = files;
	mPortalOpen = TRUE;    // 그 사이 다른 포탈이 열리지 않게
	// 목록에서 고른 친구가 있으면 그 친구에게 바로
	std::string sel = SelectedPeerKey();
	for (size_t i = 0; i < mPortalPeers.size(); i++)
		if (mPortalPeers[i] == sel || names.size() == 1) { std::vector<std::string> one; one.push_back(mPortalPeers[i]); StartFileSend(one); return; }
	CRect rc; GetWindowRect(&rc);
	CString title; title.Format(L"파일 %d개", (int)files.size());
	mSendDlg = new CSendDlg(m_hWnd, names, title, CPoint(rc.right + 8, rc.top + 40), FALSE);
	if (!mSendDlg->CreateSend()) { mSendDlg = NULL; mPendingFiles.clear(); ClosePortal(); }
}

// 세 바퀴 포탈: 포탈을 연 채 파일을 고르고, 친구 고르기 창을 띄운다
void CMainDlg::OpenFilePortal(const GestureResult& g)
{
	std::vector<CString> names;
	mPortalPeers.clear();
	for (std::map<std::string, PeerInfo>::iterator it = mPeers.begin(); it != mPeers.end(); ++it)
		if (it->second.paired && it->second.connected) { names.push_back(it->second.name); mPortalPeers.push_back(it->first); }
	if (names.empty())
	{
		mFx.CancelTrail();
		Balloon(L"슬링 링", L"짝 맺은 친구 컴퓨터가 없어요. 먼저 짝을 맺어 주세요.");
		ShowWindow(SW_SHOW);
		return;
	}
	mGesture = g;
	mPortalOpen = TRUE;
	mFx.OpenPortal(g.center, g.radius, FALSE);
	mPet.Say(L"세 바퀴, 파일 포탈이에요! 친구에게 보낼 파일을 골라 주세요");
	std::vector<CString> files;
	if (!PickFiles(files)) { ClosePortal(); return; }
	mPendingFiles = files;
	CPoint at(g.center.x + g.radius + 16, g.center.y - 60);
	if (mFx.StrangeOnRight())
	{
		CRect sr = mFx.StrangeRect();
		at.x = g.center.x - g.radius - 16 - 230;
		if (at.x < 0) at = CPoint(sr.right + 8, sr.top);
	}
	CString title; title.Format(L"파일 %d개", (int)files.size());
	mSendDlg = new CSendDlg(m_hWnd, names, title, at, FALSE);
	if (!mSendDlg->CreateSend()) { mSendDlg = NULL; mPendingFiles.clear(); ClosePortal(); }
}

// ---------------------------------------------------------------- 보내는 쪽

void CMainDlg::StartFileSend(const std::vector<std::string>& peers)
{
	std::vector<CString> files = mPendingFiles;
	mPendingFiles.clear();
	if (files.empty() || peers.empty()) { ClosePortal(); return; }
	if (files.size() > FILE_MAX_COUNT)
	{
		SetStatus(L"파일은 한 번에 최대 1024개까지 보낼 수 있어요.");
		ClosePortal();
		return;
	}
	for (size_t k = 0; k < peers.size(); k++)
	{
		FileSend* f = new FileSend;
		f->id = mNextSessionId++ * 7919 + (rand() % 7919);
		f->peerKey = peers[k];
		f->center = mGesture.center; f->radius = mGesture.radius;
		CPacket p;
		p.PutInt(f->id);
		std::vector<CString> names;
		std::vector<LONGLONG> sizes;
		LONGLONG total = 0;
		for (size_t i = 0; i < files.size(); i++)
		{
			WIN32_FILE_ATTRIBUTE_DATA fa;
			if (!::GetFileAttributesEx(files[i], GetFileExInfoStandard, &fa) || (fa.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
			ULONGLONG sz = (static_cast<ULONGLONG>(fa.nFileSizeHigh) << 32) | fa.nFileSizeLow;
			if (sz > static_cast<ULONGLONG>((std::numeric_limits<LONGLONG>::max)() - total))
			{
				delete f;
				SetStatus(L"파일의 전체 크기가 너무 커요.");
				ClosePortal();
				return;
			}
			f->paths.push_back(files[i]);
			names.push_back(::PathFindFileName(files[i]));
			sizes.push_back(sz);
			total += sz;
		}
		if (f->paths.empty()) { delete f; SetStatus(L"보낼 수 있는 파일이 없어요 (폴더는 안 돼요)"); ClosePortal(); return; }
		f->names = names; f->sizes = sizes; f->total = total;
		p.PutInt((int)names.size());
		p.PutInt64(total);
		for (size_t i = 0; i < names.size(); i++) { p.PutStr(names[i]); p.PutInt64(sizes[i]); }
		mNet.Send(f->peerKey, MSG_FILE_OFFER, p.Data());
		f->state = FS_OFFERED;
		mFileSends.push_back(f);
		SlingLog("file offer id=%d to=%s n=%d total=%lld", f->id, f->peerKey.c_str(), (int)names.size(), total);
	}
	// 포탈은 상대가 답할 때까지 열어 둔다 (단추로 보낸 경우는 포탈이 없다)
	if (mFx.Phase() != FX_PORTAL) { mPortalOpen = FALSE; mPeekKey.clear(); }
	SetStatus(L"친구가 수락하기를 기다리는 중");
	RefreshSessionList();
}

CMainDlg::FileSend* CMainDlg::FindFileSend(int id)
{
	for (size_t i = 0; i < mFileSends.size(); i++) if (mFileSends[i]->id == id) return mFileSends[i];
	return NULL;
}

CMainDlg::FileRecv* CMainDlg::FindFileRecv(int id)
{
	for (size_t i = 0; i < mFileRecvs.size(); i++) if (mFileRecvs[i]->id == id) return mFileRecvs[i];
	return NULL;
}

void CMainDlg::OnFileAcceptMsg(const std::string& key, CPacket& p, BOOL accepted)
{
	int id = p.GetInt();
	FileSend* f = FindFileSend(id);
	if (!f || f->peerKey != key) return;
	if (!accepted)
	{
		SetStatus(PeerName(key) + L" 컴퓨터가 파일을 받지 않았어요");
		if (f->state == FS_OFFERED && mPortalOpen) { mFx.Refuse(f->center, f->radius); ClosePortal(); }
		EndFileSend(id, FALSE);
		return;
	}
	if (f->state != FS_OFFERED) return;
	f->state = FS_SENDING;
	f->index = 0; f->sent = 0;
	// 포탈이 열려 있으면 빨려 들어가는 폭발로 닫는다
	if (mPortalOpen && mFx.Phase() == FX_PORTAL) { mFx.Burst(f->center, f->radius); }
	ClosePortal();
	SetTimer(TIMER_FILE, 20, NULL);
	FileTick();
	RefreshSessionList();
}

// 타이머: 보내기 큐가 얕을 때만 다음 조각을 넣는다
void CMainDlg::FileTick()
{
	BOOL any = FALSE;
	for (size_t k = 0; k < mFileSends.size(); )
	{
		FileSend* f = mFileSends[k];
		if (f->state != FS_SENDING) { k++; continue; }
		any = TRUE;
		int pushed = 0;
		BOOL done = FALSE, failed = FALSE;
		while (pushed < 8 && mNet.QueueDepth(f->peerKey) < FILE_QUEUE_MAX)
		{
			if (!f->fp)
			{
				if (f->index >= (int)f->paths.size()) { done = TRUE; break; }
				if (_wfopen_s(&f->fp, f->paths[f->index], L"rb") != 0 || !f->fp) { failed = TRUE; break; }
			}
			std::string chunk;
			chunk.resize(FILE_CHUNK);
			size_t n = fread(&chunk[0], 1, FILE_CHUNK, f->fp);
			if (ferror(f->fp) || static_cast<LONGLONG>(n) > f->sizes[f->index] - f->fileSent)
			{ failed = TRUE; break; }
			if (n == 0)
			{
				if (f->fileSent != f->sizes[f->index]) { failed = TRUE; break; }
				f->fileSent = 0;
				fclose(f->fp); f->fp = NULL;
				f->index++;
				if (f->index >= (int)f->paths.size()) { done = TRUE; break; }
				continue;
			}
			chunk.resize(n);
			CPacket p;
			p.PutInt(f->id); p.PutInt(f->index); p.PutBytes(chunk);
			mNet.Send(f->peerKey, MSG_FILE_DATA, p.Data());
			f->sent += (LONGLONG)n;
			f->fileSent += (LONGLONG)n;
			pushed++;
		}
		if (failed)
		{
			SetStatus(L"파일을 읽을 수 없어요: " + f->names[f->index]);
			CPacket p; p.PutInt(f->id);
			mNet.Send(f->peerKey, MSG_FILE_REJECT, p.Data());
			EndFileSend(f->id, FALSE);
			continue;
		}
		if (done)
		{
			CPacket p; p.PutInt(f->id);
			mNet.Send(f->peerKey, MSG_FILE_END, p.Data());
			CString s; s.Format(L"%s 컴퓨터로 파일 %d개 (%s) 전송을 요청했어요", (LPCWSTR)PeerName(f->peerKey), (int)f->paths.size(), (LPCWSTR)SizeText(f->total));
			Balloon(L"슬링 링", s);
			SetStatus(s);
			SlingLog("file send done id=%d", f->id);
			EndFileSend(f->id, FALSE);
			continue;
		}
		DWORD now = ::GetTickCount();
		if (now - f->lastShown > 300)
		{
			f->lastShown = now;
			CString s; s.Format(L"%s 컴퓨터로 보내는 중  %s / %s", (LPCWSTR)PeerName(f->peerKey), (LPCWSTR)SizeText(f->sent), (LPCWSTR)SizeText(f->total));
			SetStatus(s);
		}
		k++;
	}
	if (!any) KillTimer(TIMER_FILE);
}

void CMainDlg::EndFileSend(int id, BOOL notifyPeer)
{
	for (size_t i = 0; i < mFileSends.size(); i++)
	{
		FileSend* f = mFileSends[i];
		if (f->id != id) continue;
		if (notifyPeer) { CPacket p; p.PutInt(id); mNet.Send(f->peerKey, MSG_FILE_REJECT, p.Data()); }
		if (f->fp) fclose(f->fp);
		delete f;
		mFileSends.erase(mFileSends.begin() + i);
		break;
	}
	RefreshSessionList();
}

// ---------------------------------------------------------------- 받는 쪽

void CMainDlg::OnFileOfferMsg(const std::string& key, CPacket& p)
{
	PeerInfo* peer = FindPeer(key);
	auto received = std::make_unique<FileRecv>();
	auto* r = received.get();
	r->id = p.GetInt();
	r->peerKey = key;
	int n = p.GetInt();
	r->total = p.GetInt64();
	bool valid = peer && peer->paired && r->id > 0 && !FindFileRecv(r->id) &&
	             n > 0 && n <= FILE_MAX_COUNT && r->total >= 0 && mFileRecvs.size() < 16;
	LONGLONG remaining = r->total;
	for (int i = 0; valid && i < n; ++i)
	{
		CString name = p.GetStr();
		LONGLONG size = p.GetInt64();
		valid = p.Valid() && ValidFileName(name) && size >= 0 && size <= remaining;
		if (!valid) break;
		remaining -= size;
		r->names.push_back(name);
		r->sizes.push_back(size);
		r->opened.push_back(FALSE);
	}
	if (!valid || !p.AtEnd() || remaining != 0)
	{
		CPacket rej; rej.PutInt(r->id);
		mNet.Send(key, MSG_FILE_REJECT, rej.Data());
		return;
	}
	r->state = FS_OFFERED;
	mFileRecvs.push_back(received.release());
	static int nextAsk = FILE_ASK_BASE;
	int askId = nextAsk--;
	mFileAsks[askId] = r->id;
	CString text;
	text.Format(L"%s 컴퓨터에서 파일을 보냈어요:\n%s (%s)", (LPCWSTR)peer->name, (LPCWSTR)NamesText(r->names), (LPCWSTR)SizeText(r->total));
	CAcceptDlg* dlg = new CAcceptDlg(m_hWnd, askId, text, 30);
	dlg->CreateAccept();
	CString say;
	say.Format(L"%s 컴퓨터가 파일 %d개 (%s) 를 보내려고 해요. 수락하면 다운로드 > Sling 폴더에 저장돼요",
	           (LPCWSTR)peer->name, (int)r->names.size(), (LPCWSTR)SizeText(r->total));
	mPet.Say(say);
	RefreshSessionList();
}

// 수락 창의 답 (OnAcceptResult 에서 id <= FILE_ASK_BASE 일 때)
BOOL CMainDlg::OnFileAskResult(int askId, BOOL accepted)
{
	std::map<int, int>::iterator it = mFileAsks.find(askId);
	if (it == mFileAsks.end()) return FALSE;
	int id = it->second;
	mFileAsks.erase(it);
	FileRecv* r = FindFileRecv(id);
	if (!r) return TRUE;
	CPacket p; p.PutInt(id);
	if (!accepted)
	{
		mNet.Send(r->peerKey, MSG_FILE_REJECT, p.Data());
		EndFileRecv(id, FALSE);
		return TRUE;
	}
	r->dir = DownloadDir();
	r->state = FS_SENDING;
	mNet.Send(r->peerKey, MSG_FILE_ACCEPT, p.Data());
	SetStatus(PeerName(r->peerKey) + L" 컴퓨터에서 파일을 받는 중");
	RefreshSessionList();
	return TRUE;
}

void CMainDlg::OnFileDataMsg(const std::string& key, CPacket& p)
{
	int id = p.GetInt();
	int index = p.GetInt();
	std::string bytes = p.GetBytes();
	FileRecv* r = FindFileRecv(id);
	if (!r || r->peerKey != key || r->state != FS_SENDING) return;
	int next = r->index + 1;
	while (next < static_cast<int>(r->sizes.size()) && r->sizes[next] == 0) ++next;
	bool continuing = index == r->index && r->fp;
	bool nextFile = index == next && (r->index < 0 || r->fileGot == r->sizes[r->index]);
	if (!p.Valid() || !p.AtEnd() || index < 0 || index >= static_cast<int>(r->names.size()) ||
	    bytes.empty() || bytes.size() > FILE_CHUNK || (!continuing && !nextFile))
	{
		SetStatus(L"파일 조각의 순서 또는 크기가 잘못됐어요.");
		EndFileRecv(id, TRUE);
		return;
	}
	if (!continuing)
	{
		if (r->fp)
		{
			int closed = fclose(r->fp);
			r->fp = NULL;
			if (closed != 0) { SetStatus(L"파일 저장을 완료할 수 없어요."); EndFileRecv(id, TRUE); return; }
		}
		r->index = index;
		r->fileGot = 0;
		CString path;
		r->fp = OpenNewDownload(r->dir, r->names[index], path);
		if (!r->fp) { SetStatus(L"파일을 저장할 수 없어요: " + r->names[index]); EndFileRecv(id, TRUE); return; }
		r->opened[index] = TRUE;
		r->saved.push_back(path);
	}
	if (static_cast<LONGLONG>(bytes.size()) > r->sizes[index] - r->fileGot ||
	    fwrite(bytes.data(), 1, bytes.size(), r->fp) != bytes.size())
	{
		SetStatus(L"파일 크기가 다르거나 저장할 수 없어요.");
		EndFileRecv(id, TRUE);
		return;
	}
	r->got += static_cast<LONGLONG>(bytes.size());
	r->fileGot += static_cast<LONGLONG>(bytes.size());
	DWORD now = ::GetTickCount();
	if (now - r->lastShown > 300)
	{
		r->lastShown = now;
		CString s; s.Format(L"%s 컴퓨터에서 받는 중  %s / %s", (LPCWSTR)PeerName(key), (LPCWSTR)SizeText(r->got), (LPCWSTR)SizeText(r->total));
		SetStatus(s);
	}
}

void CMainDlg::OnFileEndMsg(const std::string& key, CPacket& p)
{
	int id = p.GetInt();
	FileRecv* r = FindFileRecv(id);
	if (!r || r->peerKey != key || r->state != FS_SENDING) return;
	if (!p.Valid() || !p.AtEnd() || r->got != r->total)
	{
		SetStatus(L"파일을 끝까지 받지 못했어요.");
		EndFileRecv(id, TRUE);
		return;
	}
	if (r->fp)
	{
		int closed = fclose(r->fp);
		r->fp = NULL;
		if (closed != 0) { SetStatus(L"파일 저장을 완료할 수 없어요."); EndFileRecv(id, TRUE); return; }
	}
	for (size_t i = 0; i < r->names.size(); i++)
	{
		if (r->sizes[i] != 0 || r->opened[i]) continue;
		CString path;
		FILE* fp = OpenNewDownload(r->dir, r->names[i], path);
		if (!fp) { SetStatus(L"빈 파일을 만들 수 없어요."); EndFileRecv(id, TRUE); return; }
		r->saved.push_back(path);
		if (fclose(fp) != 0) { SetStatus(L"파일 저장을 완료할 수 없어요."); EndFileRecv(id, TRUE); return; }
	}
	CString s; s.Format(L"%s 컴퓨터에서 파일 %d개 (%s) 를 받았어요\n%s", (LPCWSTR)PeerName(key), (int)r->saved.size(), (LPCWSTR)SizeText(r->got), (LPCWSTR)r->dir);
	Balloon(L"슬링 링", s);
	SetStatus(L"파일을 받았어요: " + r->dir);
	SlingLog("file recv done id=%d files=%d bytes=%lld", id, (int)r->saved.size(), r->got);
	// 받은 파일을 골라 둔 채 폴더를 연다
	if (!r->saved.empty())
	{
		CString arg; arg.Format(L"/select,\"%s\"", (LPCWSTR)r->saved[0]);
		::ShellExecute(NULL, L"open", L"explorer.exe", arg, NULL, SW_SHOWNORMAL);
	}
	EndFileRecv(id, FALSE, true);
}

void CMainDlg::EndFileRecv(int id, BOOL notifyPeer, bool complete)
{
	for (size_t i = 0; i < mFileRecvs.size(); i++)
	{
		FileRecv* r = mFileRecvs[i];
		if (r->id != id) continue;
		if (notifyPeer) { CPacket p; p.PutInt(id); mNet.Send(r->peerKey, MSG_FILE_REJECT, p.Data()); }
		if (r->fp) fclose(r->fp);
		if (!complete) for (const auto& path : r->saved) ::DeleteFileW(path);
		delete r;
		mFileRecvs.erase(mFileRecvs.begin() + i);
		break;
	}
	for (std::map<int, int>::iterator it = mFileAsks.begin(); it != mFileAsks.end(); )
		if (it->second == id) mFileAsks.erase(it++); else ++it;
	RefreshSessionList();
}

// 상대와 끊겼을 때
void CMainDlg::DropFilePeer(const std::string& key)
{
	for (size_t i = 0; i < mFileSends.size(); ) if (mFileSends[i]->peerKey == key) EndFileSend(mFileSends[i]->id, FALSE); else i++;
	for (size_t i = 0; i < mFileRecvs.size(); ) if (mFileRecvs[i]->peerKey == key) EndFileRecv(mFileRecvs[i]->id, FALSE); else i++;
}

// 목록 줄 (보낸 창 / 받은 창 표 아래에 붙는다)
int CMainDlg::AddFileRows(int row)
{
	for (size_t i = 0; i < mFileSends.size(); i++)
	{
		FileSend* f = mFileSends[i];
		mSessionList->InsertItem(row, L"파일 보냄");
		mSessionList->SetItemText(row, 1, PeerName(f->peerKey));
		CString t; t.Format(L"%s  %s / %s%s", (LPCWSTR)NamesText(f->names), (LPCWSTR)SizeText(f->sent), (LPCWSTR)SizeText(f->total), f->state == FS_OFFERED ? L" (수락 대기)" : L"");
		mSessionList->SetItemText(row, 2, t);
		mSessionList->SetItemData(row, 0);
		row++;
	}
	for (size_t i = 0; i < mFileRecvs.size(); i++)
	{
		FileRecv* r = mFileRecvs[i];
		mSessionList->InsertItem(row, L"파일 받음");
		mSessionList->SetItemText(row, 1, PeerName(r->peerKey));
		CString t; t.Format(L"%s  %s / %s%s", (LPCWSTR)NamesText(r->names), (LPCWSTR)SizeText(r->got), (LPCWSTR)SizeText(r->total), r->state == FS_OFFERED ? L" (수락 대기)" : L"");
		mSessionList->SetItemText(row, 2, t);
		mSessionList->SetItemData(row, 0);
		row++;
	}
	return row;
}
