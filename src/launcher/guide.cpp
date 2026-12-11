// SPDX-License-Identifier: GPL-3.0-only
#include "guide.h"
#include "launcher/settings.h"
#include "launcher/display_refresh.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <gdiplus.h>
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
constexpr int first_tab = 100, list = 110, details = 111, compose = 112, send = 113, primary = 114, secondary = 115, next = 116, search = 117, clear_search = 118, latest = 119, roster_toggle = 120, unread = 121, filter_button = 122, alert_button = 123;
constexpr COLORREF surface = RGB(14, 23, 44), field = RGB(23, 38, 66), ink = RGB(235, 242, 255);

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

struct Guide::Artwork {
    struct Bitmap {
        HDC dc{};
        HBITMAP bitmap{};
        HGDIOBJ original{};
        ~Bitmap() { reset(); }
        void reset() {
            if (dc) {
                if (original) SelectObject(dc,original);
                if (bitmap) DeleteObject(bitmap);
                DeleteDC(dc);
            }
            dc=nullptr;bitmap=nullptr;original=nullptr;
        }
        bool make(HDC reference,int width,int height) {
            reset();
            dc=CreateCompatibleDC(reference);
            if (!dc) return false;
            bitmap=CreateCompatibleBitmap(reference,width,height);
            if (!bitmap) {reset();return false;}
            original=SelectObject(dc,bitmap);
            return true;
        }
    };
    Bitmap base, frame;
    int width=0,height=0;
};

Guide::Guide()=default;
Guide::~Guide() {
    close();
    for (const auto font:{font_,titleFont_,labelFont_}) if (font) DeleteObject(font);
}

bool Guide::contains(HWND handle) const { return hwnd_ && (handle == hwnd_ || IsChild(hwnd_, handle)); }

void Guide::show(HWND anchor,bool overlay,HFONT font,COLORREF accent,GuideTab tab,View view,Action action,Cadence cadence, Portrait portrait) {
    remember_window_bounds();
    overlay_=overlay;
    anchor_ = anchor;
    view_ = std::move(view);
    action_ = std::move(action);
    if (font) GetObjectW(font,sizeof(textFont_),&textFont_);
    accent_=accent;
    set_cadence(0);
    cadence_=std::move(cadence);
    portrait_=std::move(portrait);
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
        update_fonts();
        build();
        layout();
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
    active_=contains(GetForegroundWindow());
    update_cadence(true);
}

void Guide::remember_window_bounds() {
    if (hwnd_ && !overlay_ && !IsIconic(hwnd_) && !IsZoomed(hwnd_)) GetWindowRect(hwnd_,&desktopBounds_);
}

void Guide::close() {
    if (!hwnd_) return;
    remember_window_bounds();
    remember_transcript();
    if (tab_==GuideTab::messages && !peer_.empty()) drafts_[peer_] = read_draft();
    tabQueries_[int(tab_)]=query_;
    tabSelections_[int(tab_)]=peer_;
    const bool restore = contains(GetForegroundWindow());
    set_cadence(0);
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
    filters_={};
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
    if (tab_==GuideTab::messages && !peer_.empty()) drafts_[peer_] = read_draft();
    peer_ = std::move(peer);
    shown_.detail.clear();
    SetWindowTextW(item(compose), peer_.empty() ? L"" : drafts_[peer_].c_str());
}

void Guide::open_conversation(std::string peer) {
    if (!hwnd_) return;
    tabQueries_[int(GuideTab::messages)].clear();
    filters_[int(GuideTab::messages)]=0;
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
        if (tab_==GuideTab::messages && !peer_.empty()) drafts_[peer_] = read_draft();
        tabQueries_[int(tab_)]=query_;
        tabSelections_[int(tab_)]=peer_;
    }
    animate_tab(tab);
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

void Guide::cycle_filter() {
    if (tab_==GuideTab::notifications) return;
    auto& scope=filters_[int(tab_)];
    scope=(scope+1)%3;
    refresh();
}
void Guide::refresh() {
    if (!hwnd_ || !view_) return;
    EnableWindow(item(clear_search),!query_.empty());
    const auto filter=filters_[int(tab_)];
    static constexpr const wchar_t* labels[guide_tab_count][3]{
        {L"",L"",L""},{L"All friends",L"Online",L"In a game"},{L"All chats",L"Unread",L"Can reply"},
        {L"All progress",L"In progress",L"Completed"},{L"All players",L"In a game",L"Friends"}
    };
    const auto label=labels[int(tab_)][filter];
    wchar_t previous[40]{};
    GetWindowTextW(item(filter_button),previous,int(std::size(previous)));
    if (std::wstring_view(previous)!=label) SetWindowTextW(item(filter_button),label);
    auto model = view_(tab_, peer_, query_,filter);
    const auto row = [&] { return std::find_if(model.friends.begin(), model.friends.end(), [&](const auto &friendRow) { return friendRow.first == peer_; }); };
    const bool people=people_tab(tab_);
    if (people && row() == model.friends.end() && (!peer_.empty() || !model.friends.empty())) {
        select_peer(model.friends.empty() ? std::string{} : model.friends.front().first);
        model = view_(tab_, peer_, query_,filter);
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
    const bool repaint = model.title != shown_.title || model.hint != shown_.hint || model.unreadCount!=shown_.unreadCount;
    for (const auto &[id, label, old] : {std::tuple{primary, &model.primary, &shown_.primary}, {secondary, &model.secondary, &shown_.secondary}, {next, &model.next, &shown_.next}, {alert_button,&model.alertControl,&shown_.alertControl}})
        if (*label != *old) SetWindowTextW(item(id), label->c_str());
    EnableWindow(item(primary), model.canAct);
    EnableWindow(item(unread), model.canOpenUnread);
    const bool listChanged=shown_.friends!=model.friends;
    shown_ = std::move(model);
    if (tab_==GuideTab::messages && !reading_history() && !peer_.empty() &&
        IsWindowVisible(item(details)) && contains(GetForegroundWindow()) && GetFocus()!=item(search))
        action_(GuideAction::select,tab_,peer_,{});
    EnableWindow(item(latest),reading_history());
    if (listChanged || (portrait_ && people)) InvalidateRect(item(list),nullptr,FALSE);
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
    make(filter_button,L"BUTTON",L"All",BS_OWNERDRAW|WS_TABSTOP);
    make(alert_button,L"BUTTON",L"Pause pop-ups",BS_OWNERDRAW|WS_TABSTOP);
}

bool Guide::compact_people() const {
    RECT bounds{};
    GetClientRect(hwnd_,&bounds);
    return people_tab(tab_) && bounds.right<MulDiv(705,window_dpi(hwnd_),96);
}

void Guide::show_roster(bool show) {
    if (!compact_people() || showRoster_==show) return;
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
    hero_={0,0,w,p(rail ? 88 : 70)};
    navigation_={margin,hero_.bottom+gap,0,0};
    const int railWidth=rail ? p(164) : 0;
    const int tabHeight=p(rail ? 43 : 38);
    const int tabY=navigation_.top;
    verticalNavigation_=rail;
    markerStep_=(rail ? tabHeight : tabWidth)+gap;
    markerLength_=rail ? tabHeight : tabWidth;
    navigation_.right=rail ? margin+railWidth-gap : w-margin;
    navigation_.bottom=rail ? tabY+4*(tabHeight+gap)+tabHeight : tabY+tabHeight+p(6);
    for (int i=0;i<guide_tab_count;++i) {
        if (rail) place(first_tab+i,margin,tabY+i*(tabHeight+gap),railWidth-gap,tabHeight);
        else place(first_tab+i,margin+i*(tabWidth+gap),tabY,tabWidth,tabHeight);
    }
    footer_={margin,h-p(26),w-margin,h};
    const bool messages=tab_==GuideTab::messages, people=people_tab(tab_);
    const bool trophySearch=tab_==GuideTab::achievements;
    const bool compact=compact_people(), roster=people && (!compact || showRoster_);
    const bool detail=!compact || !showRoster_;
    if (messages && !detail && IsWindowVisible(item(details))) remember_transcript();
    const int left=margin+railWidth, right=w-margin, panelTop=rail ? tabY : navigation_.bottom+p(7), panelBottom=footer_.top-p(3);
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
    const int scopeWidth=p(trophySearch ? 112 : 78);
    const int searchEnd=searchRight-scopeWidth-p(7);
    place(search,searchLeft,contentTop,searchEnd-searchLeft-p(31),p(30),roster || trophySearch);
    place(clear_search,searchEnd-p(27),contentTop,p(27),p(30),roster || trophySearch);
    place(filter_button,searchRight-scopeWidth,contentTop,scopeWidth,p(30),roster || trophySearch);
    place(alert_button,detailRight-p(128),panelTop+p(7),p(128),p(27),tab_==GuideTab::notifications);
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
    } else if (ctrl && message.wParam==VK_TAB) {
        cycle(GetKeyState(VK_SHIFT)<0 ? -1 : 1);
    } else if (ctrl && message.wParam=='R' && tab_==GuideTab::messages && !peer_.empty()) {
        show_roster(false);
        SetFocus(item(compose));
    } else if (ctrl && message.wParam==VK_END && tab_==GuideTab::messages && message.hwnd==item(details)) {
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
    } else if (key && message.wParam==VK_DOWN && message.hwnd==item(search) && people_tab(tab_) &&
               SendMessageW(item(list),LB_GETCOUNT,0,0)>0) {
        SetFocus(item(list));
    } else if (message.message==WM_SYSKEYDOWN && message.wParam==VK_LEFT && GetKeyState(VK_MENU)<0) {
        back();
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

namespace {
using namespace Gdiplus;

ULONGLONG visual_time() {
    return static_cast<ULONGLONG>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

Color shade(COLORREF color,BYTE alpha=255) {
    return {alpha,GetRValue(color),GetGValue(color),GetBValue(color)};
}

void flat(HDC dc,const RECT& area,COLORREF color) {
    SetDCBrushColor(dc,color);
    FillRect(dc,&area,HBRUSH(GetStockObject(DC_BRUSH)));
}

void label(HDC dc,std::wstring_view value,RECT area,HFONT font,COLORREF color,UINT flags) {
    const auto old=SelectObject(dc,font ? font : GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc,TRANSPARENT);
    SetTextColor(dc,color);
    DrawTextW(dc,value.data(),int(value.size()),&area,flags|DT_NOPREFIX|DT_END_ELLIPSIS);
    SelectObject(dc,old);
}

COLORREF tab_color(GuideTab tab) {
    constexpr COLORREF colors[]{RGB(255,183,102),RGB(111,220,192),RGB(129,185,255),RGB(255,220,131),RGB(190,158,247)};
    return colors[int(tab)];
}

void guide_icon(Graphics& canvas,GuideTab tab,float x,float y,float size,COLORREF tone) {
    GraphicsState state=canvas.Save();
    canvas.TranslateTransform(x,y);
    canvas.ScaleTransform(size/24.f,size/24.f);
    Pen pen(shade(tone),1.6f);
    pen.SetLineJoin(LineJoinRound);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    switch (tab) {
    case GuideTab::notifications:
        canvas.DrawArc(&pen,6.f,3.f,12.f,13.f,180.f,180.f);
        canvas.DrawLine(&pen,6.f,9.f,5.f,17.f);
        canvas.DrawLine(&pen,18.f,9.f,19.f,17.f);
        canvas.DrawLine(&pen,5.f,17.f,19.f,17.f);
        canvas.DrawArc(&pen,10.f,18.f,4.f,3.f,0.f,180.f);
        break;
    case GuideTab::friends:
        canvas.DrawEllipse(&pen,5.f,4.f,7.f,7.f);
        canvas.DrawArc(&pen,2.f,13.f,13.f,10.f,180.f,180.f);
        canvas.DrawArc(&pen,12.f,5.f,7.f,7.f,260.f,180.f);
        canvas.DrawArc(&pen,13.f,14.f,10.f,8.f,260.f,100.f);
        break;
    case GuideTab::messages: {
        const PointF points[]{{4,5},{20,5},{20,16},{10,16},{5,20},{5,16},{4,16},{4,5}};
        canvas.DrawLines(&pen,points,int(std::size(points)));
        canvas.DrawLine(&pen,8.f,9.f,16.f,9.f);
        canvas.DrawLine(&pen,8.f,12.f,13.f,12.f);
        break;
    }
    case GuideTab::achievements:
        canvas.DrawArc(&pen,7.f,4.f,10.f,11.f,0.f,180.f);
        canvas.DrawLine(&pen,7.f,4.f,17.f,4.f);
        canvas.DrawArc(&pen,3.f,5.f,5.f,7.f,70.f,120.f);
        canvas.DrawArc(&pen,16.f,5.f,5.f,7.f,350.f,120.f);
        canvas.DrawLine(&pen,12.f,15.f,12.f,20.f);
        canvas.DrawLine(&pen,8.f,20.f,16.f,20.f);
        break;
    case GuideTab::players:
        canvas.DrawEllipse(&pen,4.f,4.f,11.f,11.f);
        canvas.DrawLine(&pen,13.f,13.f,20.f,20.f);
        break;
    default: break;
    }
    canvas.Restore(state);
}

void paint_atmosphere(HDC dc,int width,int height) {
    Graphics art(dc);
    art.SetSmoothingMode(SmoothingModeAntiAlias);
    LinearGradientBrush sky(PointF(0,0),PointF(float(width),float(height)),Color(13,21,41),Color(31,53,92));
    art.FillRectangle(&sky,0,0,width,height);
    const float w=float(width),h=float(height);
    const PointF center(w*.81f,h*.56f);
    GraphicsPath aura;
    aura.AddEllipse(center.X-h*1.45f,center.Y-h*.96f,h*2.9f,h*1.92f);
    PathGradientBrush glow(&aura);
    glow.SetCenterPoint(center);
    glow.SetCenterColor(Color(106,83,126,205));
    int count=1;
    const Color clear(0,42,65,112);
    glow.SetSurroundColors(&clear,&count);
    art.FillPath(&glow,&aura);

    SolidBrush dust(Color(105,188,209,255));
    for (int star=1;star<68;++star) {
        const float x=w*(.39f+.6f*float((star*541)%101)/101.f);
        const float y=h*(.06f+.88f*float((star*157)%113)/113.f);
        const float size=star%11==0 ? h*.024f : h*.012f;
        art.FillEllipse(&dust,x,y,size,size);
    }
}

void paint_energy(HDC dc,int width,int height,COLORREF accent,double seconds) {
    Graphics art(dc);
    art.SetSmoothingMode(SmoothingModeAntiAlias);
    const float w=float(width),h=float(height);
    const float pulse=float(std::sin(seconds*.72));
    const PointF center(w*.82f,h*.53f);
    const float radius=h*.27f;
    const Color tone=shade(accent);
    GraphicsPath orbit;
    orbit.AddEllipse(-h*.67f,-h*.13f,h*1.34f,h*.26f);
    Matrix transform;
    transform.Translate(center.X,center.Y);
    transform.Rotate(-19.f+3.f*pulse);
    orbit.Transform(&transform);
    Pen orbitLight(shade(accent,118),std::max(1.f,h*.010f));
    art.DrawPath(&orbitLight,&orbit);

    GraphicsPath orb;
    orb.AddEllipse(center.X-radius,center.Y-radius,2*radius,2*radius);
    PathGradientBrush core(&orb);
    core.SetCenterPoint(PointF(center.X-radius*.22f,center.Y-radius*.31f));
    core.SetCenterColor(shade(blend(accent,RGB(255,249,219),180)));
    int count=1;
    const auto rim=shade(blend(RGB(40,29,54),accent,143));
    core.SetSurroundColors(&rim,&count);
    art.FillPath(&core,&orb);
    Pen edge(shade(accent,170),std::max(1.f,h*.011f));
    art.DrawPath(&edge,&orb);

    for (int layer=0;layer<3;++layer) {
        const float drift=float(std::sin(seconds*1.18+layer*.82))*h*.075f;
        GraphicsPath ribbon;
        ribbon.AddBezier(PointF(w*.29f,h*.91f+drift),PointF(w*.52f,h*1.20f+drift),
                         PointF(w*.57f,-h*.08f+drift),PointF(w*.76f,h*.58f+drift));
        ribbon.AddBezier(PointF(w*.76f,h*.58f+drift),PointF(w*.87f,h*.92f-drift),
                         PointF(w*.94f,h*.31f-drift),PointF(w*1.02f,h*.24f-drift));
        Pen haze(shade(accent,BYTE(25-layer*6)),h*(.14f-layer*.027f));
        Pen filament(shade(accent,BYTE(133-layer*26)),std::max(1.f,h*(.022f-layer*.005f)));
        art.DrawPath(&haze,&ribbon);
        art.DrawPath(&filament,&ribbon);
    }
    for (int spark=0;spark<7;++spark) {
        const double angle=seconds*.34+spark*.8975979;
        const float x=center.X+std::cos(angle)*h*.60f;
        const float y=center.Y+std::sin(angle)*h*.19f-std::cos(angle)*h*.20f;
        const float size=h*(spark%3==0 ? .031f : .018f);
        SolidBrush light(shade(blend(accent,RGB(255,245,225),160),BYTE(101+int(62*std::sin(angle+spark)))));
        art.FillEllipse(&light,x,y,size,size);
    }
}
}

void Guide::update_fonts() {
    const UINT dpi=window_dpi(hwnd_);
    if (dpi==fontDpi_) return;
    auto spec=textFont_;
    if (!spec.lfFaceName[0]) lstrcpynW(spec.lfFaceName,L"Segoe UI",LF_FACESIZE);
    spec.lfHeight=-MulDiv(15,dpi,96);
    spec.lfWidth=0;
    spec.lfQuality=CLEARTYPE_QUALITY;
    const auto body=CreateFontIndirectW(&spec);
    spec.lfWeight=FW_SEMIBOLD;
    const auto heading=CreateFontIndirectW(&spec);
    spec.lfHeight=-MulDiv(27,dpi,96);
    const auto title=CreateFontIndirectW(&spec);
    for (int id=first_tab;id<=unread;++id)
        if (const auto control=item(id)) SendMessageW(control,WM_SETFONT,WPARAM(body),FALSE);
    for (const auto font:{font_,titleFont_,labelFont_}) if (font) DeleteObject(font);
    font_=body;
    labelFont_=heading;
    titleFont_=title;
    fontDpi_=dpi;
}

void Guide::set_cadence(unsigned rate) {
    if (requestedRate_==rate) return;
    requestedRate_=rate;
    animationAt_=0;
    if (cadence_) cadence_(rate);
}

void Guide::update_cadence(bool displayChanged) {
    if (!hwnd_) return;
    const auto monitor=MonitorFromWindow(hwnd_,MONITOR_DEFAULTTONEAREST);
    if (displayChanged || monitor!=display_ || !displayRate_) {
        display_=monitor;
        displayRate_=ui::display_refresh(display_);
    }
    const bool running=cadence_ && active_ && IsWindowVisible(hwnd_) && !IsIconic(hwnd_);
    if (!running) {
        markerSlot_=int(tab_);
        animationStarted_=0;
    }
    set_cadence(running ? displayRate_ : 0);
}

COLORREF Guide::artwork_accent() const {
    const auto current=blend(tab_color(tab_),accent_,100);
    if (!animationStarted_) return current;
    const double t=std::clamp(double(visual_time()-animationStarted_)/245000.0,0.0,1.0);
    return blend(accentFrom_,current,int(255*(1-std::pow(1-t,3))));
}

void Guide::animate_tab(GuideTab tab) {
    if (shown_.title.empty() || !requestedRate_) {
        markerSlot_=int(tab);
        animationStarted_=0;
        return;
    }
    accentFrom_=artwork_accent();
    markerFrom_=markerSlot_;
    animationStarted_=visual_time();
}

RECT Guide::tab_marker() const {
    if (verticalNavigation_) {
        const LONG top=navigation_.top+LONG(std::lround(markerStep_*markerSlot_));
        return {navigation_.left-MulDiv(6,fontDpi_,96),top,navigation_.left-MulDiv(3,fontDpi_,96),top+markerLength_};
    }
    const LONG left=navigation_.left+LONG(std::lround(markerStep_*markerSlot_));
    return {left,navigation_.bottom-2,left+markerLength_,navigation_.bottom};
}

void Guide::animation_frame() {
    if (!hwnd_ || !requestedRate_) return;
    if (!contains(GetForegroundWindow()) || IsIconic(hwnd_) || !IsWindowVisible(hwnd_)) {
        active_=false;
        update_cadence();
        return;
    }
    const auto now=visual_time();
    if (animationAt_) animationSeconds_+=std::min(.12,double(now-animationAt_)/1'000'000.0);
    animationAt_=now;
    InvalidateRect(hwnd_,&hero_,FALSE);
    if (animationStarted_) {
        const auto before=tab_marker();
        const double t=std::clamp(double(now-animationStarted_)/245000.0,0.0,1.0);
        markerSlot_=markerFrom_+(int(tab_)-markerFrom_)*(1-std::pow(1-t,3));
        if (t>=1) animationStarted_=0;
        const auto after=tab_marker();
        if (!EqualRect(&before,&after)) {
            InvalidateRect(hwnd_,&before,FALSE);
            InvalidateRect(hwnd_,&after,FALSE);
        }
    }
}

void Guide::paint(HDC dc,const RECT& dirty) {
    RECT clip{};
    if (IntersectRect(&clip,&dirty,&hero_)) {
        const int width=hero_.right,height=hero_.bottom;
        if (width>0 && height>0) {
            if (!art_) art_=std::make_unique<Artwork>();
            if (art_->width!=width || art_->height!=height) {
                art_->width=0;
                if (art_->base.make(dc,width,height) && art_->frame.make(dc,width,height)) {
                    paint_atmosphere(art_->base.dc,width,height);
                    art_->width=width;
                    art_->height=height;
                }
            }
            HDC target=dc;
            if (art_->width==width) {
                target=art_->frame.dc;
                BitBlt(target,0,0,width,height,art_->base.dc,0,0,SRCCOPY);
            } else flat(dc,hero_,surface);
            const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
            paint_energy(target,width,height,artwork_accent(),animationSeconds_);
            const int textRight=std::max(p(160),width*54/100);
            label(target,shown_.title.empty() ? L"OpenKai2 Guide" : shown_.title,{p(20),p(10),textRight,p(45)},
                  titleFont_,ink,DT_SINGLELINE|DT_VCENTER);
            if (shown_.unreadCount) {
                const auto unreadLabel=std::to_wstring(shown_.unreadCount)+L" unread";
                label(target,unreadLabel,{p(22),p(47),textRight,p(66)},labelFont_,
                      blend(RGB(220,235,255),accent_,105),DT_SINGLELINE|DT_VCENTER);
            } else {
                flat(target,{p(22),p(53),p(51),p(55)},artwork_accent());
                if (overlay_)
                    label(target,L"In-game Guide",{p(62),p(47),textRight,p(66)},font_,RGB(169,193,228),DT_SINGLELINE|DT_VCENTER);
            }
            flat(target,{0,height-1,width,height},RGB(50,73,111));
            if (target!=dc) BitBlt(dc,clip.left,clip.top,clip.right-clip.left,clip.bottom-clip.top,
                                   target,clip.left,clip.top,SRCCOPY);
        }
    }
    RECT body=dirty;
    body.top=std::max(body.top,hero_.bottom);
    if (IsRectEmpty(&body)) return;
    flat(dc,body,surface);
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    const auto panel=[&](RECT bounds,const wchar_t* title,GuideTab icon) {
        RECT overlap{};
        if (!IntersectRect(&overlap,&body,&bounds)) return;
        flat(dc,bounds,RGB(18,30,54));
        SetDCBrushColor(dc,RGB(47,69,106));
        FrameRect(dc,&bounds,HBRUSH(GetStockObject(DC_BRUSH)));
        flat(dc,{bounds.left+1,bounds.top+1,bounds.right-1,bounds.top+p(38)},RGB(23,38,66));
        {
            Graphics canvas(dc);
            canvas.SetSmoothingMode(SmoothingModeAntiAlias);
            guide_icon(canvas,icon,float(bounds.left+p(11)),float(bounds.top+p(10)),float(p(17)),accent_);
        }
        label(dc,title,{bounds.left+p(35),bounds.top+p(4),bounds.right-p(14),bounds.top+p(34)},
              labelFont_,ink,DT_SINGLELINE|DT_VCENTER);
    };
    const bool compact=compact_people();
    const auto tab=tab_;
    panel(rosterPanel_,tab==GuideTab::messages ? L"Conversations" : tab==GuideTab::friends ? L"Your friends" : L"Player directory",tab);
    panel(detailPanel_,tab==GuideTab::messages ? L"Conversation" : tab==GuideTab::notifications ? L"Recent alerts" :
          tab==GuideTab::achievements ? L"Progress" : L"Player details",tab);
    if (!compact && !IsRectEmpty(&rosterPanel_) && !shown_.friends.empty()) {
        const RECT number{rosterPanel_.right-p(58),rosterPanel_.top+p(7),rosterPanel_.right-p(13),rosterPanel_.top+p(33)};
        label(dc,std::to_wstring(shown_.friends.size()),number,labelFont_,RGB(164,189,227),DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    }
    flat(dc,tab_marker(),artwork_accent());
    if (IntersectRect(&clip,&body,&footer_)) {
        flat(dc,{footer_.left,footer_.top,footer_.right,footer_.top+1},RGB(55,76,102));
        auto hint=footer_;
        hint.top+=p(3);
        if (tab==GuideTab::messages && !IsRectEmpty(&detailPanel_)) {
            auto counter=hint;
            counter.left=std::max(hint.left,hint.right-p(130));
            const auto count=std::to_wstring(draftBytes_)+L" / "+std::to_wstring(online::message_limit)+L" bytes";
            label(dc,count,counter,labelFont_,size_t(draftBytes_)>online::message_limit ? RGB(255,166,134) : RGB(169,193,228),
                  DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
            hint.right=counter.left-p(8);
        }
        label(dc,shown_.hint,hint,font_,RGB(174,193,220),DT_SINGLELINE|DT_VCENTER);
    }
}

void Guide::paint_item(const DRAWITEMSTRUCT& item) {
    const bool roster=item.CtlID==list;
    if (roster && item.itemID>=shown_.friends.size()) return;
    const bool tabButton=item.CtlID>=first_tab && item.CtlID<first_tab+guide_tab_count;
    const bool active=roster ? (item.itemState&ODS_SELECTED)!=0 :
        tabButton && int(item.CtlID)==first_tab+int(tab_);
    const bool focused=(item.itemState&ODS_FOCUS)!=0,disabled=(item.itemState&ODS_DISABLED)!=0;
    const bool confirm=item.CtlID==send && !disabled;
    const bool pressed=(item.itemState&ODS_SELECTED)!=0 && !roster;
    const auto dc=item.hDC;
    const RECT row=item.rcItem;
    const auto tone=tabButton ? blend(tab_color(GuideTab(item.CtlID-first_tab)),accent_,90) : accent_;
    const auto idle=roster ? (item.itemID%2 ? RGB(22,35,59) : RGB(17,29,51)) : RGB(25,39,65);
    const auto face=active || focused || confirm || pressed ? blend(idle,tone,pressed ? 95 : focused ? 63 : 43) : idle;
    flat(dc,row,face);
    flat(dc,{row.left,row.bottom-1,row.right,row.bottom},RGB(51,72,112));
    if (active || focused || confirm) flat(dc,{row.left,row.top,row.left+3,row.bottom},tone);
    if (focused) {
        RECT ring=row;
        InflateRect(&ring,-2,-2);
        SetDCBrushColor(dc,blend(face,tone,144));
        FrameRect(dc,&ring,HBRUSH(GetStockObject(DC_BRUSH)));
    }
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    RECT textRect{row.left+p(9),row.top,row.right-p(8),row.bottom};
    const auto textColor=disabled ? RGB(151,165,187) : ink;
    if (roster) {
        const auto &[id,text]=shown_.friends[item.itemID];
        const auto split=text.find(L"  ");
        const auto name=std::wstring_view(text).substr(0,split);
        const COLORREF swatches[]{RGB(166,194,255),RGB(123,222,190),RGB(235,179,126),RGB(206,172,250),RGB(250,148,160)};
        const auto avatarTone=swatches[id.empty() ? 0 : unsigned(id.front())%std::size(swatches)];
        const int size=p(29),top=row.top+(row.bottom-row.top-size)/2;
        const RECT avatar{row.left+p(8),top,row.left+p(8)+size,top+size};
        {
            Graphics art(dc);
            art.SetSmoothingMode(SmoothingModeAntiAlias);
            SolidBrush avatarFace(shade(blend(idle,avatarTone,80)));
            art.FillEllipse(&avatarFace,avatar.left,avatar.top,size,size);
            Pen ring(shade(blend(idle,avatarTone,140)),1.f);
            art.DrawEllipse(&ring,avatar.left,avatar.top,size-1,size-1);
        }
        if (!portrait_ || !portrait_(dc,{avatar.left+1,avatar.top+1,avatar.right-1,avatar.bottom-1},id)) {
            const auto letter=name.empty() ? L"?" : name.substr(0,1);
            label(dc,letter,avatar,labelFont_,avatarTone,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        }
        textRect.left=avatar.right+p(8);
        RECT nameRect=textRect;
        nameRect.bottom=split==text.npos ? row.bottom : (row.top+row.bottom)/2+2;
        label(dc,name,nameRect,labelFont_,ink,DT_SINGLELINE|DT_VCENTER);
        if (split!=text.npos) {
            textRect.top=nameRect.bottom-1;
            auto detail=std::wstring_view(text).substr(split+2);
            if (detail.rfind(L"· ",0)==0) detail.remove_prefix(2);
            label(dc,detail,textRect,font_,RGB(175,197,231),DT_SINGLELINE);
        }
        return;
    }
    wchar_t text[96]{};
    GetWindowTextW(item.hwndItem,text,int(std::size(text)));
    if (tabButton) {
        const auto tab=GuideTab(item.CtlID-first_tab);
        const int icon=p(15);
        if (verticalNavigation_ || row.right-row.left>=p(109)) {
            Graphics art(dc);
            art.SetSmoothingMode(SmoothingModeAntiAlias);
            guide_icon(art,tab,float(textRect.left),float((row.top+row.bottom-icon)/2),float(icon),tone);
            textRect.left+=icon+p(7);
        } else if (tab==GuideTab::achievements) lstrcpyW(text,L"Trophies");
        if (tab==GuideTab::messages && shown_.unreadCount && row.right-row.left>=p(87)) {
            const auto badge=std::to_wstring(std::min<size_t>(shown_.unreadCount,99))+(shown_.unreadCount>99 ? L"+" : L"");
            RECT count{textRect.right-p(24),row.top+3,textRect.right,row.bottom-3};
            label(dc,badge,count,labelFont_,tone,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
            textRect.right=count.left-p(3);
        }
    }
    label(dc,text,textRect,tabButton || confirm ? labelFont_ : font_,textColor,
          DT_SINGLELINE|DT_VCENTER|(tabButton ? DT_LEFT : DT_CENTER));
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
    case WM_NCDESTROY:
        self->set_cadence(0);
        self->active_=false;
        self->hwnd_=nullptr;
        self->display_=nullptr;
        break;
    case WM_ERASEBKGND: return 1;
    case WM_ACTIVATE:
        self->active_=LOWORD(wp)!=WA_INACTIVE;
        self->update_cadence();
        break;
    case WM_SHOWWINDOW:
        if (!wp) self->set_cadence(0);
        break;
    case WM_WINDOWPOSCHANGED:
        self->update_cadence();
        break;
    case WM_DISPLAYCHANGE:
        self->update_cadence(true);
        break;
    case WM_SIZE:
        if (wp==SIZE_MINIMIZED) self->set_cadence(0);
        else if (self->hwnd_ && self->item(details)) {
            self->layout();
            self->update_cadence();
        }
        return 0;
    case WM_DPICHANGED: {
        const auto &rect=*reinterpret_cast<const RECT *>(lp);
        self->update_fonts();
        SendMessageW(self->item(list),LB_SETITEMHEIGHT,0,MulDiv(46,LOWORD(wp),96));
        SetWindowPos(handle,nullptr,rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top,SWP_NOACTIVATE|SWP_NOZORDER);
        self->update_cadence(true);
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
        else if (id==filter_button && event==BN_CLICKED) self->cycle_filter();
        else if (id==alert_button && event==BN_CLICKED) {
            self->action_(GuideAction::toggle_alerts,self->tab_,{},L"");
            self->refresh();
        }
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
    case WM_DRAWITEM:
        self->paint_item(*reinterpret_cast<const DRAWITEMSTRUCT *>(lp));
        return TRUE;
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
        const auto dc=BeginPaint(handle,&ps);
        self->paint(dc,ps.rcPaint);
        EndPaint(handle,&ps);
        return 0;
    }
    }
    return DefWindowProcW(handle, message, wp, lp);
}
}
