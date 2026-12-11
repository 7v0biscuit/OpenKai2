// SPDX-License-Identifier: GPL-3.0-only
#include "guide.h"
#include "launcher/settings.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <tuple>
#include <dpapi.h>
#include <commctrl.h>
#include <richedit.h>

namespace openkai2::launcher {
namespace {
constexpr wchar_t window_class[] = L"OpenKai2.Guide";
constexpr int first_tab = 100, list = 110, details = 111, compose = 112, send = 113, primary = 114, secondary = 115, next = 116, search = 117, clear_search = 118, latest = 119, roster_toggle = 120, unread = 121;
constexpr COLORREF surface = RGB(14, 23, 44), field = RGB(23, 38, 66), ink = RGB(235, 242, 255);
constexpr UINT_PTR waveTimer=1;
COLORREF blend(COLORREF base,COLORREF accent,int weight) {
    return RGB((GetRValue(base)*(255-weight)+GetRValue(accent)*weight)/255,
               (GetGValue(base)*(255-weight)+GetGValue(accent)*weight)/255,
               (GetBValue(base)*(255-weight)+GetBValue(accent)*weight)/255);
}
bool people_tab(GuideTab tab) {
    return tab==GuideTab::friends || tab==GuideTab::players || tab==GuideTab::messages;
}

UINT window_dpi(HWND hwnd) {
    static auto dpi = reinterpret_cast<UINT (WINAPI *)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
    return dpi ? std::max(96u, dpi(hwnd)) : 96u;
}

std::filesystem::path message_path(const std::string &profile) {
    if (profile.size() != 64 || !online::valid_id(profile)) throw std::invalid_argument("Invalid message history profile");
    return settings_path().parent_path() / "profiles" / profile / "messages.dat";
}

DATA_BLOB blob(const std::string &data) {
    return {DWORD(data.size()), reinterpret_cast<BYTE *>(const_cast<char *>(data.data()))};
}

struct ProtectedBytes {
    DATA_BLOB value{};
    ~ProtectedBytes() { if (value.pbData) LocalFree(value.pbData); }
};
}

std::vector<online::DirectMessage> load_messages(const std::string &profile) {
    std::vector<online::DirectMessage> result;
    if (profile.empty()) return result;
    const auto path = message_path(profile);
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || !size || size > message_history_limit * (2 * online::message_limit + 192) + 4096) return result;
    std::ifstream file(path, std::ios::binary);
    std::string encrypted(size_t(size), '\0');
    if (!file.read(encrypted.data(), std::streamsize(size))) return result;
    auto input = blob(encrypted), entropy = blob(profile);
    ProtectedBytes decrypted;
    if (!CryptUnprotectData(&input, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &decrypted.value))
        throw std::runtime_error("Cannot unlock saved messages on this Windows account");
    std::istringstream stream(std::string(reinterpret_cast<const char *>(decrypted.value.pbData), decrypted.value.cbData));
    online::DirectMessage entry;
    while (result.size() < message_history_limit && stream >> entry.peer >> entry.nonce >> entry.stamp >> entry.outgoing >> entry.unread >> std::quoted(entry.text)) {
        if (entry.peer.size() == 64 && online::valid_id(entry.peer) && online::valid_id(entry.nonce) && online::valid_message(entry.text))
            result.push_back(entry);
    }
    return result;
}

void save_messages(const std::string &profile, const std::vector<online::DirectMessage> &messages) {
    const auto file = message_path(profile);
    std::ostringstream stream;
    for (const auto &entry : messages)
        stream << entry.peer << ' ' << entry.nonce << ' ' << entry.stamp << ' ' << entry.outgoing << ' ' << entry.unread << ' ' << std::quoted(entry.text) << '\n';
    const auto contents = stream.str();
    auto input = blob(contents), entropy = blob(profile);
    ProtectedBytes encrypted;
    if (!CryptProtectData(&input, L"OpenKai2 messages", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &encrypted.value))
        throw std::runtime_error("Cannot protect local message history");
    std::filesystem::create_directories(file.parent_path());
    auto temporary = file;
    temporary += ".tmp";
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char *>(encrypted.value.pbData), encrypted.value.cbData);
    out.close();
    if (!out || !MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Cannot save local message history");
}

Guide::~Guide() { close(); }

bool Guide::contains(HWND handle) const { return hwnd_ && (handle == hwnd_ || IsChild(hwnd_, handle)); }

void Guide::show(HWND anchor, bool overlay, HFONT font, COLORREF accent, GuideTab tab, View view, Action action) {
    remember_window_bounds();
    overlay_=overlay;
    anchor_ = anchor;
    view_ = std::move(view);
    action_ = std::move(action);
    font_ = font;
    accent_ = accent;
    if (!hwnd_) {
        WNDCLASSW type{};
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpfnWndProc = procedure;
        type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        type.lpszClassName = window_class;
        RegisterClassW(&type);
        hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT | (overlay ? WS_EX_TOPMOST : 0), window_class,
                                L"OpenKai2 Guide", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, 960, 580, nullptr, nullptr, type.hInstance, this);
        if (!hwnd_) return;
        build();
    }
    const auto monitor = MonitorFromWindow(anchor_, MONITOR_DEFAULTTONEAREST);
    MONITORINFO area{sizeof(area)};
    if (GetMonitorInfoW(monitor, &area)) {
        const auto scale = window_dpi(hwnd_);
        RECT work=area.rcWork, game{}, clipped{};
        if (overlay && GetWindowRect(anchor,&game) && IntersectRect(&clipped,&work,&game) &&
            clipped.right-clipped.left>=MulDiv(515,scale,96) && clipped.bottom-clipped.top>=MulDiv(330,scale,96)) work=clipped;
        const bool restore=!overlay && !IsRectEmpty(&desktopBounds_) && MonitorFromRect(&desktopBounds_,MONITOR_DEFAULTTONULL)==monitor;
        const LONG width=std::min(work.right-work.left,restore ? desktopBounds_.right-desktopBounds_.left : LONG(MulDiv(960,scale,96)));
        const LONG height=std::min(work.bottom-work.top,restore ? desktopBounds_.bottom-desktopBounds_.top : LONG(MulDiv(580,scale,96)));
        const LONG x=restore ? std::clamp(desktopBounds_.left,work.left,work.right-width) : work.left+(work.right-work.left-width)/2;
        const LONG y=restore ? std::clamp(desktopBounds_.top,work.top,work.bottom-height) : work.top+(work.bottom-work.top-height)/2;
        SetWindowPos(hwnd_,overlay ? HWND_TOPMOST : HWND_NOTOPMOST,x,y,width,height,SWP_NOACTIVATE);
    }
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    switch_to(tab);
    SetForegroundWindow(hwnd_);
    SetFocus(item(first_tab + int(tab_)));
    SetTimer(hwnd_,waveTimer,16,nullptr);
}

void Guide::remember_window_bounds() {
    if (hwnd_ && !overlay_ && !IsIconic(hwnd_) && !IsZoomed(hwnd_)) GetWindowRect(hwnd_,&desktopBounds_);
}

void Guide::close() {
    if (!hwnd_) return;
    remember_window_bounds();
    remember_transcript();
    if (!peer_.empty()) drafts_[peer_] = read_draft();
    tabQueries_[int(tab_)]=query_;
    tabSelections_[int(tab_)]=peer_;
    const bool restore = contains(GetForegroundWindow());
    DestroyWindow(hwnd_);
    shown_ = {};
    if (restore && IsWindow(anchor_) && !IsIconic(anchor_)) SetForegroundWindow(anchor_);
}

void Guide::back() {
    if (compact_people() && !showRoster_) show_roster(true);
    else close();
}

void Guide::reset() {
    close();
    peer_.clear();
    drafts_.clear();
    transcriptPositions_.clear();
    query_.clear();
    tabQueries_={};
    tabSelections_={};
}

std::wstring Guide::read_draft() const {
    wchar_t text[online::message_limit + 1]{};
    GetWindowTextW(item(compose), text, int(std::size(text)));
    return text;
}

void Guide::select_peer(std::string peer) {
    if (peer == peer_) return;
    remember_transcript();
    if (!peer_.empty()) drafts_[peer_] = read_draft();
    peer_ = std::move(peer);
    shown_.detail.clear();
    SetWindowTextW(item(compose), peer_.empty() ? L"" : drafts_[peer_].c_str());
}

void Guide::open_conversation(std::string peer) {
    if (!hwnd_) return;
    tabQueries_[int(GuideTab::messages)].clear();
    tabSelections_[int(GuideTab::messages)]=peer;
    if (tab_==GuideTab::messages) {
        query_.clear();
        restoringTab_=true;
        SetWindowTextW(item(search),L"");
        restoringTab_=false;
        select_peer(std::move(peer));
        refresh();
    } else switch_to(GuideTab::messages);
    if (compact_people()) show_roster(false);
    SetFocus(item(compose));
}

void Guide::activate_row() {
    if (peer_.empty()) return;
    if (compact_people() && tab_!=GuideTab::messages && showRoster_) {
        show_roster(false);
        return;
    }
    if (tab_ == GuideTab::players) {
        if (shown_.canAct) action_(GuideAction::primary, tab_, peer_, {});
    } else {
        open_conversation(peer_);
    }
}

void Guide::sent() {
    if (hwnd_) SetWindowTextW(item(compose), L"");
    drafts_.erase(peer_);
}

void Guide::switch_to(GuideTab tab) {
    if (!shown_.title.empty() && tab_==tab) return;
    if (!shown_.title.empty()) {
        remember_transcript();
        if (!peer_.empty()) drafts_[peer_] = read_draft();
        tabQueries_[int(tab_)]=query_;
        tabSelections_[int(tab_)]=peer_;
    }
    tab_ = tab;
    showRoster_=true;
    query_=tabQueries_[int(tab)];
    peer_=tabSelections_[int(tab)];
    restoringTab_=true;
    SetWindowTextW(item(search),query_.c_str());
    restoringTab_=false;
    for(int i=0;i<guide_tab_count;++i) InvalidateRect(item(first_tab+i),nullptr,FALSE);
    for (int i = 0; i < guide_tab_count; ++i) SendMessageW(item(first_tab + i), BM_SETCHECK, i == int(tab_) ? BST_CHECKED : BST_UNCHECKED, 0);
    const auto draft=drafts_.find(peer_);
    SetWindowTextW(item(compose),draft!=drafts_.end() ? draft->second.c_str() : L"");
    SendMessageW(item(list), LB_RESETCONTENT, 0, 0);
    SetWindowTextW(item(details), L"");
    shown_.friends.clear();
    shown_.detail.clear();
    refresh();
    layout();
}

bool Guide::reading_history() const {
    if (tab_!=GuideTab::messages || shown_.detail.empty()) return false;
    SCROLLINFO scroll{sizeof(scroll),SIF_PAGE | SIF_POS | SIF_RANGE};
    return GetScrollInfo(item(details),SB_VERT,&scroll) && scroll.nPage && scroll.nPos+int(scroll.nPage)<=scroll.nMax;
}

void Guide::remember_transcript() {
    if (tab_!=GuideTab::messages || peer_.empty() || shown_.detail.empty() || !IsWindowVisible(item(details))) return;
    if (reading_history()) {
        const auto transcript=item(details);
        const auto first=SendMessageW(transcript,EM_GETFIRSTVISIBLELINE,0,0);
        const auto offset=SendMessageW(transcript,EM_LINEINDEX,first,0);
        if (offset>=0) transcriptPositions_[peer_]=offset;
    } else transcriptPositions_.erase(peer_);
}

void Guide::restore_transcript(LRESULT offset) {
    const auto edit=item(details);
    const auto line=SendMessageW(edit,EM_EXLINEFROMCHAR,0,std::min<LRESULT>(offset,GetWindowTextLengthW(edit)));
    SendMessageW(edit,EM_LINESCROLL,0,line-SendMessageW(edit,EM_GETFIRSTVISIBLELINE,0,0));
}

void Guide::jump_to_latest() {
    const auto transcript=item(details);
    const auto end=GetWindowTextLengthW(transcript);
    SendMessageW(transcript,EM_SETSEL,end,end);
    SendMessageW(transcript,EM_SCROLLCARET,0,0);
    SetFocus(transcript);
    refresh();
}

void Guide::refresh() {
    if (!hwnd_ || !view_) return;
    EnableWindow(item(clear_search),!query_.empty());
    auto model = view_(tab_, peer_, query_);
    const auto row = [&] { return std::find_if(model.friends.begin(), model.friends.end(), [&](const auto &friendRow) { return friendRow.first == peer_; }); };
    const bool people=people_tab(tab_);
    if (people && row() == model.friends.end() && (!peer_.empty() || !model.friends.empty())) {
        select_peer(model.friends.empty() ? std::string{} : model.friends.front().first);
        model = view_(tab_, peer_, query_);
    }
    const bool readingBack=reading_history();
    const auto resume=shown_.detail.empty() ? transcriptPositions_.find(peer_) : transcriptPositions_.end();
    if (model.friends != shown_.friends) {
        const auto box = item(list);
        const auto top = SendMessageW(box, LB_GETTOPINDEX, 0, 0);
        const auto anchor=top>=0 && size_t(top)<shown_.friends.size() ? shown_.friends[size_t(top)].first : std::string{};
        SendMessageW(box, WM_SETREDRAW, FALSE, 0);
        SendMessageW(box, LB_RESETCONTENT, 0, 0);
        for (auto &friendRow : model.friends) SendMessageW(box, LB_ADDSTRING, 0, LPARAM(friendRow.second.c_str()));
        const auto selected = row();
        SendMessageW(box, LB_SETCURSEL, selected == model.friends.end() ? WPARAM(-1) : WPARAM(selected - model.friends.begin()), 0);
        const auto match=std::find_if(model.friends.begin(),model.friends.end(),[&](const auto &entry){return entry.first==anchor;});
        if (match!=model.friends.end()) SendMessageW(box,LB_SETTOPINDEX,WPARAM(match-model.friends.begin()),0);
        SendMessageW(box, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(box, nullptr, TRUE);
    }
    if (model.detail != shown_.detail) {
        const auto edit = item(details);
        const auto firstLine = SendMessageW(edit, EM_GETFIRSTVISIBLELINE, 0, 0);
        DWORD begin = 0, end = 0;
        SendMessageW(edit, EM_GETSEL, WPARAM(&begin), LPARAM(&end));
        SendMessageW(edit,WM_SETREDRAW,FALSE,0);
        SetWindowTextW(edit, model.detail.c_str());
        CHARFORMATW format{};
        format.cbSize=sizeof(format);
        format.dwMask=CFM_COLOR|CFM_BOLD;
        format.crTextColor=ink;
        SendMessageW(edit,EM_SETCHARFORMAT,SCF_ALL,LPARAM(&format));
        const auto lines=SendMessageW(edit,EM_GETLINECOUNT,0,0);
        for (int line=0;line<lines;++line) {
            wchar_t sample[160]{};
            sample[0]=159;
            const auto count=SendMessageW(edit,EM_GETLINE,line,LPARAM(sample));
            const std::wstring_view value(sample,size_t(std::clamp<LRESULT>(count,0,159)));
            const bool heading=line==0 || (tab_==GuideTab::messages && value.find(L"  ·  ")!=value.npos);
            if (!heading) continue;
            const auto start=SendMessageW(edit,EM_LINEINDEX,line,0);
            SendMessageW(edit,EM_SETSEL,start,start+count);
            format.dwEffects=CFE_BOLD;
            format.crTextColor=line==0 ? RGB(239,209,153) : RGB(157,210,251);
            SendMessageW(edit,EM_SETCHARFORMAT,SCF_SELECTION,LPARAM(&format));
        }
        SendMessageW(edit,EM_SETSEL,0,0);
        SendMessageW(edit,WM_SETREDRAW,TRUE,0);
        InvalidateRect(edit,nullptr,FALSE);
        if (readingBack) {
            SendMessageW(edit, EM_SETSEL, begin, end);
            SendMessageW(edit, EM_LINESCROLL, 0, firstLine - SendMessageW(edit, EM_GETFIRSTVISIBLELINE, 0, 0));
        } else if (tab_ == GuideTab::messages) {
            if (resume!=transcriptPositions_.end()) {
                restore_transcript(resume->second);
            } else {
                SendMessageW(edit, EM_SETSEL, model.detail.size(), model.detail.size());
                SendMessageW(edit, EM_SCROLLCARET, 0, 0);
            }
        }
    }
    const bool reposition = model.primary.empty() != shown_.primary.empty() || model.secondary.empty() != shown_.secondary.empty() || model.next.empty() != shown_.next.empty();
    const bool repaint = model.title != shown_.title || model.hint != shown_.hint;
    for (const auto &[id, label, old] : {std::tuple{primary, &model.primary, &shown_.primary}, {secondary, &model.secondary, &shown_.secondary}, {next, &model.next, &shown_.next}})
        if (*label != *old) SetWindowTextW(item(id), label->c_str());
    EnableWindow(item(primary), model.canAct);
    EnableWindow(item(unread), model.canOpenUnread);
    const bool listChanged=shown_.friends!=model.friends;
    shown_ = std::move(model);
    if (tab_==GuideTab::messages && !reading_history() && !peer_.empty() &&
        IsWindowVisible(item(details)) && contains(GetForegroundWindow()) && GetFocus()!=item(search))
        action_(GuideAction::select,tab_,peer_,{});
    EnableWindow(item(latest),reading_history());
    if(listChanged) InvalidateRect(item(list),nullptr,FALSE);
    update_composer();
    if (reposition) layout();
    if (repaint) InvalidateRect(hwnd_, nullptr, FALSE);
}

void Guide::update_composer() {
    if (tab_ != GuideTab::messages || !item(send)) return;
    const auto draft = read_draft();
    const int bytes = draft.empty() ? 0 : WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, draft.data(),
        int(draft.size()), nullptr, 0, nullptr, nullptr);
    const bool valid = bytes > 0 && size_t(bytes) <= online::message_limit &&
        draft.find_first_not_of(L" \t\r\n") != std::wstring::npos;
    EnableWindow(item(send), shown_.canSend && valid);
    if (bytes != draftBytes_) {
        draftBytes_ = bytes;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void Guide::build() {
    auto make = [&](int id, const wchar_t *kind, const wchar_t *title, DWORD style) {
        const auto control = CreateWindowExW(0, kind, title, WS_CHILD | style, 0, 0, 0, 0,
                                             hwnd_, HMENU(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
        SendMessageW(control, WM_SETFONT, WPARAM(font_), TRUE);
    };
    const wchar_t *tabs[]{L"Notifications", L"Friends", L"Messages", L"Achievements", L"Players"};
    for (int i = 0; i < guide_tab_count; ++i) make(first_tab + i, L"BUTTON", tabs[i], BS_OWNERDRAW | WS_TABSTOP);
    make(search, L"EDIT", query_.c_str(), WS_TABSTOP | ES_AUTOHSCROLL);
    SendMessageW(item(search), EM_SETLIMITTEXT, 127, 0);
    SendMessageW(item(search), EM_SETCUEBANNER, TRUE, LPARAM(L"Search name or profile ID"));
    make(clear_search,L"BUTTON",L"×",BS_OWNERDRAW | WS_TABSTOP);
    make(list, L"LISTBOX", L"Friends", WS_TABSTOP | WS_VSCROLL | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT);
    SendMessageW(item(list), LB_SETITEMHEIGHT, 0, MulDiv(46,window_dpi(hwnd_),96));
    static const auto rich=LoadLibraryW(L"Msftedit.dll");
    make(details, rich ? L"RICHEDIT50W" : L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL);
    SendMessageW(item(details), EM_SETBKGNDCOLOR,0,RGB(18,31,53));
    SendMessageW(item(details), EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(14,14));
    SendMessageW(item(details), EM_SETLIMITTEXT, 360000, 0);
    make(compose, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL);
    SendMessageW(item(compose), EM_SETLIMITTEXT, online::message_limit, 0);
    SendMessageW(item(compose), EM_SETCUEBANNER, TRUE, LPARAM(L"Write a message"));
    make(send, L"BUTTON", L"Send", BS_OWNERDRAW | WS_TABSTOP);
    make(latest,L"BUTTON",L"Latest",BS_OWNERDRAW | WS_TABSTOP);
    make(primary, L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP);
    make(secondary, L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP);
    make(next, L"BUTTON", L"", BS_OWNERDRAW | WS_TABSTOP);
    make(roster_toggle,L"BUTTON",L"",BS_OWNERDRAW|WS_TABSTOP);
    make(unread,L"BUTTON",L"Next unread",BS_OWNERDRAW|WS_TABSTOP);
}

bool Guide::compact_people() const {
    RECT bounds{};
    GetClientRect(hwnd_,&bounds);
    return people_tab(tab_) && bounds.right<MulDiv(705,window_dpi(hwnd_),96);
}

void Guide::show_roster(bool show) {
    if (!compact_people() || showRoster_==show) return;
    if (show) remember_transcript();
    showRoster_=show;
    layout();
    SetFocus(item(show ? search : tab_==GuideTab::messages ? compose : details));
    if (!show && tab_==GuideTab::messages) {
        if (const auto position=transcriptPositions_.find(peer_);position!=transcriptPositions_.end())
            restore_transcript(position->second);
        else {
            const auto edit=item(details);
            const auto end=GetWindowTextLengthW(edit);
            SendMessageW(edit,EM_SETSEL,end,end);
            SendMessageW(edit,EM_SCROLLCARET,0,0);
        }
        refresh();
    }
}

void Guide::layout() {
    RECT rect{};
    GetClientRect(hwnd_, &rect);
    const int w = rect.right, h = rect.bottom;
    const auto p = [dpi = window_dpi(hwnd_)](int value) { return MulDiv(value, dpi, 96); };
    const int margin = p(18), gap = p(8), tabWidth = (w - margin * 2 - gap * (guide_tab_count-1)) / guide_tab_count;
    auto place = [&](int id, int x, int y, int width, int height, bool show = true) {
        SetWindowPos(item(id), nullptr, x, y, std::max(0, width), std::max(0, height),
                     SWP_NOZORDER | SWP_NOACTIVATE | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    };
    const bool rail=w>=p(900);
    const int railWidth=rail ? p(156) : 0;
    for (int i=0;i<guide_tab_count;++i) {
        if (rail) place(first_tab+i,margin,p(78)+i*p(49),railWidth-gap,p(43));
        else place(first_tab+i,margin+i*(tabWidth+gap),p(52),tabWidth,p(34));
    }
    const bool messages=tab_==GuideTab::messages, people=people_tab(tab_);
    const bool trophySearch=tab_==GuideTab::achievements;
    const bool compact=compact_people(), roster=people && (!compact || showRoster_);
    const bool detail=!compact || !showRoster_;
    const int left=margin+railWidth, right=w-margin, panelTop=p(rail ? 78 : 99), panelBottom=h-p(29);
    const int rosterWidth=compact ? right-left : std::clamp((right-left)/3,p(180),p(260));
    const int textLeft=left+(!compact && roster ? rosterWidth+gap : 0);
    rosterPanel_=roster ? RECT{left,panelTop,left+rosterWidth,panelBottom} : RECT{};
    detailPanel_=detail ? RECT{textLeft,panelTop,right,panelBottom} : RECT{};
    const int inset=p(11), contentTop=panelTop+p(40), contentBottom=panelBottom-inset;
    const int rosterLeft=left+inset, rosterRight=left+rosterWidth-inset;
    const int detailLeft=textLeft+inset, detailRight=right-inset;
    const int toggleRight=(roster ? left+rosterWidth : right)-inset;
    SetWindowTextW(item(roster_toggle),showRoster_ ? L"Details" : messages ? L"Conversations" : L"Player list");
    place(roster_toggle,toggleRight-p(120),panelTop+p(7),p(120),p(27),compact);
    const int searchLeft=trophySearch ? detailLeft : rosterLeft;
    const int searchRight=trophySearch ? detailRight : rosterRight;
    SendMessageW(item(search),EM_SETCUEBANNER,TRUE,LPARAM(trophySearch ? L"Search trophies and challenges" : L"Search name or profile ID"));
    place(search,searchLeft,contentTop,searchRight-searchLeft-p(36),p(30),roster || trophySearch);
    place(clear_search,searchRight-p(30),contentTop,p(30),p(30),roster || trophySearch);
    const int listTop=contentTop+p(37);
    const int listBottom=contentBottom-(messages ? p(39) : 0);
    place(list,rosterLeft,listTop,rosterRight-rosterLeft,listBottom-listTop,roster);
    place(unread,rosterLeft,contentBottom-p(31),rosterRight-rosterLeft,p(31),roster && messages);
    const std::array<const std::wstring*,3> labels{&shown_.primary,&shown_.secondary,&shown_.next};
    const int actions=int(std::count_if(labels.begin(),labels.end(),[](const auto* label){return !label->empty();}));
    const int toolbar=contentBottom-p(33);
    const int transcriptBottom=messages || actions ? toolbar-gap : contentBottom;
    const int transcriptTop=trophySearch ? contentTop+p(37) : contentTop;
    place(details,detailLeft,transcriptTop,detailRight-detailLeft,transcriptBottom-transcriptTop,detail);
    place(compose,detailLeft,toolbar,detailRight-detailLeft-p(160),p(33),detail && messages);
    place(latest,detailRight-p(152),toolbar,p(66),p(33),detail && messages);
    place(send,detailRight-p(78),toolbar,p(78),p(33),detail && messages);
    const int actionWidth=std::min(p(160),(detailRight-detailLeft-(actions-1)*gap)/std::max(1,actions));
    int slot=0;
    for (int i = 0; i < 3; ++i) {
        const bool show=detail && !messages && !labels[size_t(i)]->empty();
        place(primary+i,detailLeft+slot*(actionWidth+gap),toolbar,actionWidth,p(33),show);
        slot+=show;
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

bool Guide::route(MSG &message) {
    if (!contains(message.hwnd)) return false;
    const bool key = message.message == WM_KEYDOWN;
    const bool ctrl = key && GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
    if (ctrl && message.wParam >= '1' && message.wParam < '1' + guide_tab_count) {
        switch_to(GuideTab(message.wParam - '1'));
        SetFocus(item(first_tab + int(tab_)));
    } else if (ctrl && message.wParam == VK_END && tab_==GuideTab::messages && message.hwnd==item(details)) {
        jump_to_latest();
    } else if (ctrl && message.wParam == 'U' && tab_ == GuideTab::messages) {
        action_(GuideAction::next, tab_, peer_, {});
    } else if (ctrl && message.wParam == 'C' && message.hwnd==item(list) && !peer_.empty()) {
        action_(GuideAction::secondary,tab_,peer_,{});
        refresh();
    } else if (ctrl && message.wParam == 'F' && (people_tab(tab_) || tab_==GuideTab::achievements)) {
        show_roster(true);
        SetFocus(item(search));
        SendMessageW(item(search), EM_SETSEL, 0, -1);
    } else if (key && message.wParam == VK_RETURN && message.hwnd == item(list)) {
        activate_row();
    } else if (key && message.wParam == VK_ESCAPE && message.hwnd == item(search) && !query_.empty()) {
        SetWindowTextW(item(search), L"");
    } else if (key && message.wParam == VK_ESCAPE) back();
    else if (message.message == WM_KEYDOWN && message.hwnd == item(compose) && message.wParam == VK_RETURN) {
        if (IsWindowEnabled(item(send))) {
            action_(GuideAction::send, tab_, peer_, read_draft());
            refresh();
        }
    } else if (!IsDialogMessageW(hwnd_, &message)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return true;
}

LRESULT CALLBACK Guide::procedure(HWND handle, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_NCCREATE) {
        auto *self = static_cast<Guide *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(handle, GWLP_USERDATA, LONG_PTR(self));
        return TRUE;
    }
    auto *self = reinterpret_cast<Guide *>(GetWindowLongPtrW(handle, GWLP_USERDATA));
    if (!self) return DefWindowProcW(handle, message, wp, lp);
    switch (message) {
    case WM_CLOSE: self->close(); return 0;
    case WM_NCDESTROY: self->hwnd_ = nullptr; break;
    case WM_ERASEBKGND: return 1;
    case WM_TIMER:
        if (wp==waveTimer && !IsIconic(handle) && self->contains(GetForegroundWindow())) {
            RECT header{};
            GetClientRect(handle,&header);
            header.bottom=MulDiv(49,window_dpi(handle),96);
            InvalidateRect(handle,&header,FALSE);
        }
        return 0;
    case WM_SIZE: if (self->hwnd_ && self->item(details)) self->layout(); return 0;
    case WM_DPICHANGED: {
        const auto &rect = *reinterpret_cast<const RECT *>(lp);
        SendMessageW(self->item(list),LB_SETITEMHEIGHT,0,MulDiv(46,LOWORD(wp),96));
        SetWindowPos(handle, nullptr, rect.left, rect.top, rect.right-rect.left, rect.bottom-rect.top, SWP_NOACTIVATE|SWP_NOZORDER);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto *limits = reinterpret_cast<MINMAXINFO *>(lp);
        const auto dpi = window_dpi(handle);
        limits->ptMinTrackSize = {MulDiv(515, dpi, 96), MulDiv(330, dpi, 96)};
        return 0;
    }
    case WM_COMMAND: {
        const int id = LOWORD(wp), event = HIWORD(wp);
        if (id >= first_tab && id < first_tab + guide_tab_count && event == BN_CLICKED) self->switch_to(GuideTab(id - first_tab));
        else if (id == compose && event == EN_CHANGE) self->update_composer();
        else if (id==latest && event==BN_CLICKED) self->jump_to_latest();
        else if (id==clear_search && event==BN_CLICKED) {
            SetWindowTextW(self->item(search),L"");
            SetFocus(self->item(search));
        } else if (id == search && event == EN_CHANGE && self->item(send) && !self->restoringTab_) {
            wchar_t query[128]{};
            GetWindowTextW(self->item(search), query, int(std::size(query)));
            self->query_ = query;
            self->refresh();
        } else if (id == list && event == LBN_SELCHANGE) {
            const auto row = SendMessageW(self->item(list), LB_GETCURSEL, 0, 0);
            if (row >= 0 && size_t(row) < self->shown_.friends.size())
                self->select_peer(self->shown_.friends[size_t(row)].first);
            self->refresh();
        } else if (id == list && event == LBN_DBLCLK) {
            self->activate_row();
        } else if (id==roster_toggle && event==BN_CLICKED) {
            self->show_roster(!self->showRoster_);
        } else if (id==unread && event==BN_CLICKED) {
            self->action_(GuideAction::next,self->tab_,self->peer_,{});
        } else if (event == BN_CLICKED && id >= send && id <= next) {
            self->action_(id == send ? GuideAction::send : id == primary ? GuideAction::primary :
                          id == secondary ? GuideAction::secondary : GuideAction::next, self->tab_, self->peer_, self->read_draft());
            self->refresh();
        }
        return 0;
    }
    case WM_DRAWITEM: {
        const auto &d=*reinterpret_cast<DRAWITEMSTRUCT *>(lp);
        const bool roster=d.CtlID==list;
        const bool active=roster ? (d.itemState&ODS_SELECTED)!=0 : int(d.CtlID)==first_tab+int(self->tab_);
        if (roster && d.itemID==UINT(-1)) return TRUE;
        RECT row=d.rcItem;
        const auto fill=[&](RECT r,COLORREF color) {
            SetDCBrushColor(d.hDC,color);
            FillRect(d.hDC,&r,HBRUSH(GetStockObject(DC_BRUSH)));
        };
        const int unit=MulDiv(8,window_dpi(handle),96);
        const bool focus=(d.itemState&ODS_FOCUS)!=0;
        const bool tabButton=d.CtlID>=first_tab && d.CtlID<first_tab+guide_tab_count;
        const bool confirm=d.CtlID==send && !(d.itemState&ODS_DISABLED);
        const auto idle=roster ? RGB(18,29,49) : RGB(26,38,62);
        const auto face=focus ? blend(RGB(38,64,101),self->accent_,48) :
            active ? blend(RGB(33,53,85),self->accent_,36) : confirm ? blend(idle,self->accent_,52) : idle;
        fill(row,face);
        RECT line=row;line.top=line.bottom-1;fill(line,RGB(53,75,102));
        if (active || focus || confirm) {
            line=row;
            if (tabButton) line.top=line.bottom-std::max(2,unit/3);
            else line.right=line.left+std::max(2,unit/3);
            fill(line,self->accent_);
        }
        if (focus) {
            RECT ring=row;
            InflateRect(&ring,-2,-2);
            SetDCBrushColor(d.hDC,blend(face,self->accent_,140));
            FrameRect(d.hDC,&ring,HBRUSH(GetStockObject(DC_BRUSH)));
        }
        std::wstring label;
        if (roster && d.itemID<self->shown_.friends.size()) label=self->shown_.friends[d.itemID].second;
        else {wchar_t name[96]{};GetWindowTextW(d.hwndItem,name,96);label=name;}
        SetBkMode(d.hDC,TRANSPARENT);SelectObject(d.hDC,self->font_);
        SetTextColor(d.hDC,d.itemState&ODS_DISABLED ? RGB(138,150,167) : ink);
        row.left+=unit*2;row.right-=unit;
        if (roster) {
            const auto split=label.find(L"  ");
            RECT name=row;name.bottom=(row.top+row.bottom)/2+2;
            DrawTextW(d.hDC,label.c_str(),int(split==label.npos ? label.size():split),&name,DT_BOTTOM|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
            if (split!=label.npos) {row.top=name.bottom;SetTextColor(d.hDC,RGB(161,196,222));DrawTextW(d.hDC,label.c_str()+split+2,-1,&row,DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);}
        } else DrawTextW(d.hDC,label.c_str(),-1,&row,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        return TRUE;
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: case WM_CTLCOLORLISTBOX: {
        const auto dc = HDC(wp);
        SetTextColor(dc, ink);
        SetBkColor(dc, field);
        SetBkMode(dc, OPAQUE);
        static auto brush = CreateSolidBrush(field);
        return LRESULT(brush);
    }
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(handle, &ps);
        RECT view{};
        GetClientRect(handle, &view);
        auto brush = CreateSolidBrush(surface);
        FillRect(dc, &view, brush);
        DeleteObject(brush);
        const auto p = [dpi = window_dpi(handle)](int value) { return MulDiv(value, dpi, 96); };
        const double phase=double(GetTickCount64()%16000)/16000.0*6.283185307;
        const auto headerAccent=blend(RGB(110,155,218),self->accent_,94);
        for (int y=0;y<p(64) && ps.rcPaint.top<p(64);++y) {
            RECT band{0,y,view.right,y+1};
            SetDCBrushColor(dc,RGB(17+y*9/p(64),30+y*15/p(64),56+y*21/p(64)));
            FillRect(dc,&band,HBRUSH(GetStockObject(DC_BRUSH)));
        }
        for (int star=0;star<28 && ps.rcPaint.top<p(49);++star) {
            const int x=view.right/2+(star*7919) % std::max(1L,view.right/2);
            const int y=p(5+(star*53)%46);
            SetPixelV(dc,x,y,blend(RGB(68,100,151),headerAccent,112+int(72*std::sin(phase*2+star))));
        }
        // Layer two broad curves and a narrow accent over the star field.
        const LONG right=view.right;
        const int drift=int(7*std::sin(phase));
        const POINT wave[]{{right/4,p(40)},{right/2,p(64-drift)},{right*3/4,p(8+drift)},{right,p(28)}};
        const POINT flare[]{{right/2,p(48)},{right*2/3,p(38+drift)},{right*4/5,p(19-drift)},{right,p(35)}};
        const auto curve=[&](const POINT (&points)[4], COLORREF color, int width) {
            const auto pen=CreatePen(PS_SOLID,width,color);
            const auto previous=SelectObject(dc,pen);
            PolyBezier(dc,points,4);
            SelectObject(dc,previous);
            DeleteObject(pen);
        };
        if (ps.rcPaint.top<p(49)) {
            curve(wave,blend(surface,headerAccent,69),p(10));
            curve(wave,blend(surface,headerAccent,145),p(2));
            curve(flare,blend(surface,self->accent_,160),std::max(1,p(1)));
        }
        const auto panel=[&](RECT bounds,const wchar_t* title) {
            if (IsRectEmpty(&bounds)) return;
            const auto brush=HBRUSH(GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc,RGB(18,30,54));
            FillRect(dc,&bounds,brush);
            SetDCBrushColor(dc,RGB(54,78,113));
            FrameRect(dc,&bounds,brush);
            RECT heading{bounds.left+p(12),bounds.top+p(5),bounds.right-p(12),bounds.top+p(35)};
            SelectObject(dc,self->font_);
            SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,RGB(177,208,237));
            DrawTextW(dc,title,-1,&heading,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        };
        const auto tab=self->tab_;
        panel(self->rosterPanel_,tab==GuideTab::messages ? L"Conversations" : tab==GuideTab::friends ? L"Your friends" : L"Player directory");
        panel(self->detailPanel_,tab==GuideTab::messages ? L"Conversation" : tab==GuideTab::notifications ? L"Recent alerts" :
              tab==GuideTab::achievements ? L"Progress" : L"Player details");
        const RECT accentRect{p(18),p(46),p(44),p(48)};
        SetDCBrushColor(dc,self->accent_);
        FillRect(dc,&accentRect,HBRUSH(GetStockObject(DC_BRUSH)));
        const RECT footer{p(18),view.bottom-p(23),view.right-p(18),view.bottom-p(22)};
        SetDCBrushColor(dc,RGB(55,76,102));
        FillRect(dc,&footer,HBRUSH(GetStockObject(DC_BRUSH)));
        SelectObject(dc, self->font_);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, ink);
        RECT header{p(18), p(14), view.right-p(18), p(43)};
        DrawTextW(dc, self->shown_.title.c_str(), -1, &header, DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
        SetTextColor(dc, RGB(174, 193, 220));
        RECT hint{p(18), view.bottom-p(20), view.right-p(18), view.bottom};
        if (self->tab_ == GuideTab::messages) {
            RECT counter = hint;
            counter.left = std::max(hint.left, hint.right - p(130));
            const auto count = std::to_wstring(self->draftBytes_) + L" / " + std::to_wstring(online::message_limit) + L" bytes";
            if (size_t(self->draftBytes_) > online::message_limit) SetTextColor(dc, RGB(255, 171, 138));
            DrawTextW(dc, count.c_str(), -1, &counter, DT_RIGHT|DT_SINGLELINE|DT_NOPREFIX);
            hint.right = counter.left - p(6);
            SetTextColor(dc, RGB(174, 193, 220));
        }
        DrawTextW(dc, self->shown_.hint.c_str(), -1, &hint, DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        EndPaint(handle, &ps);
        return 0;
    }
    }
    return DefWindowProcW(handle, message, wp, lp);
}
}
