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
#include <windowsx.h>

namespace openkai2::launcher {
namespace {
constexpr wchar_t window_class[] = L"OpenKai2.Guide";
constexpr int first_tab = 100, list = 110, details = 111, compose = 112, send = 113, primary = 114, secondary = 115, next = 116, search = 117, clear_search = 118, latest = 119, roster_toggle = 120, unread = 121, filter_button = 122, alert_button = 123, quick_shot = 124, quick_launcher = 125, quick_quit = 126;
constexpr COLORREF ink = RGB(235, 242, 255);

COLORREF blend(COLORREF base,COLORREF accent,int weight) {
    return RGB((GetRValue(base)*(255-weight)+GetRValue(accent)*weight)/255,
               (GetGValue(base)*(255-weight)+GetGValue(accent)*weight)/255,
               (GetBValue(base)*(255-weight)+GetBValue(accent)*weight)/255);
}
// Keeps a sky colour dark enough for white text, as the XMB home does under its labels.
COLORREF dim(COLORREF color,int limit) {
    const int light=(GetRValue(color)*3+GetGValue(color)*6+GetBValue(color))/10;
    if (light<=limit) return color;
    return RGB(GetRValue(color)*limit/light,GetGValue(color)*limit/light,GetBValue(color)*limit/light);
}
// Rounded corners on Windows 11 and a shadow from the window manager; older systems and Wine ignore what
// they don't support.
void borderless(HWND hwnd) {
    using Setter=HRESULT (WINAPI *)(HWND,DWORD,LPCVOID,DWORD);
    struct Margins { int left,right,top,bottom; };
    using Extender=HRESULT (WINAPI *)(HWND,const Margins*);
    static const auto module=LoadLibraryW(L"dwmapi.dll");
    static const auto set=module ? reinterpret_cast<Setter>(GetProcAddress(module,"DwmSetWindowAttribute")) : Setter{};
    static const auto extend=module ? reinterpret_cast<Extender>(GetProcAddress(module,"DwmExtendFrameIntoClientArea")) : Extender{};
    if (!hwnd) return;
    if (set) {
        const BOOL dark=TRUE;
        const int round=2;
        set(hwnd,20,&dark,sizeof(dark));
        set(hwnd,33,&round,sizeof(round));
    }
    if (extend) {
        const Margins shadow{0,0,0,1};
        extend(hwnd,&shadow);
    }
}
constexpr UINT_PTR clock_timer=41, fade_timer=42, quit_timer=43;
constexpr ULONGLONG fade_length=170;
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
    // One glittering star: where it sits, how big, and the rhythm it twinkles to.
    struct Twinkle { float x,y,size,phase,speed; int brightness; bool spark; };
    Bitmap scene, frame;
    std::vector<Twinkle> stars;
    int width=0,height=0;
    std::vector<LONG> key;
};

Guide::Guide()=default;
Guide::~Guide() {
    close();
    for (const auto font:{font_,titleFont_,labelFont_,displayFont_,headingFont_,keyFont_,clockFont_}) if (font) DeleteObject(font);
    if (fieldBrush_) DeleteObject(fieldBrush_);
    if (inputBrush_) DeleteObject(inputBrush_);
}

void Guide::set_sky(COLORREF top,COLORREF middle,COLORREF horizon) {
    if (skyTop_==top && skyMiddle_==middle && skyHorizon_==horizon) return;
    skyTop_=top;skyMiddle_=middle;skyHorizon_=horizon;
    apply_field();
    if (hwnd_) {
        InvalidateRect(hwnd_,nullptr,FALSE);
    }
}

void Guide::apply_field() {
    // Panel bodies are a dark glass of the sky's middle so text fields sit flush inside them.
    field_=blend(blend(dim(skyTop_,40),dim(skyMiddle_,92),120),RGB(3,7,18),128);
    input_=blend(field_,RGB(225,236,255),26);
    if (fieldBrush_) DeleteObject(fieldBrush_);
    if (inputBrush_) DeleteObject(inputBrush_);
    fieldBrush_=CreateSolidBrush(field_);
    inputBrush_=CreateSolidBrush(input_);
    if (!hwnd_) return;
    SendMessageW(item(details),EM_SETBKGNDCOLOR,0,field_);
    for (const int id:{int(list),int(details),int(compose),int(search)})
        if (const auto control=item(id)) InvalidateRect(control,nullptr,TRUE);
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
        // Borderless: the sky fills the whole window and the header acts as its title bar. The sizing frame
        // stays in the style so the window still snaps, resizes from its edges and keeps its shadow.
        hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_CONTROLPARENT | (overlay ? WS_EX_TOPMOST : 0), window_class,
                                L"OpenKai2 Guide", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME | WS_CLIPCHILDREN,
                                CW_USEDEFAULT, CW_USEDEFAULT, 960, 580, nullptr, nullptr, type.hInstance, this);
        if (!hwnd_) return;
        borderless(hwnd_);
        SetWindowPos(hwnd_,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        SetTimer(hwnd_,clock_timer,15000,nullptr);
        update_fonts();
        build();
        apply_field();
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
    // Opening, the Guide fades in over the launcher like an XMB panel; it is a layered window only while it fades.
    const bool fading=motion_ && !IsWindowVisible(hwnd_);
    if (fading) {
        SetWindowLongPtrW(hwnd_,GWL_EXSTYLE,GetWindowLongPtrW(hwnd_,GWL_EXSTYLE)|WS_EX_LAYERED);
        SetLayeredWindowAttributes(hwnd_,0,0,LWA_ALPHA);
    }
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    switch_to(tab);
    if (fading) {
        // Everything paints once while still clear, so the fade starts from the finished window.
        RedrawWindow(hwnd_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
        fadeStarted_=GetTickCount64();
        SetTimer(hwnd_,fade_timer,15,nullptr);
    }
    SetForegroundWindow(hwnd_);
    SetFocus(item(first_tab + int(tab_)));
    active_=contains(GetForegroundWindow());
    update_cadence(true);
}

void Guide::fade_step() {
    if (!hwnd_ || !fadeStarted_) return;
    const double t=std::clamp(double(GetTickCount64()-fadeStarted_)/double(fade_length),0.0,1.0);
    const double eased=1.0-std::pow(1.0-t,3);
    if (t>=1.0) {
        KillTimer(hwnd_,fade_timer);
        fadeStarted_=0;
        SetWindowLongPtrW(hwnd_,GWL_EXSTYLE,GetWindowLongPtrW(hwnd_,GWL_EXSTYLE)&~WS_EX_LAYERED);
        RedrawWindow(hwnd_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_FRAME);
        return;
    }
    SetLayeredWindowAttributes(hwnd_,0,BYTE(std::lround(255*eased)),LWA_ALPHA);
}

void Guide::remember_window_bounds() {
    if (!hwnd_ || overlay_ || IsIconic(hwnd_) || IsZoomed(hwnd_)) return;
    if (filled_) desktopBounds_=restoreBounds_;
    else GetWindowRect(hwnd_,&desktopBounds_);
}

void Guide::toggle_fill() {
    if (!hwnd_ || overlay_) return;
    if (filled_) {
        filled_=false;
        if (!IsRectEmpty(&restoreBounds_))
            SetWindowPos(hwnd_,nullptr,restoreBounds_.left,restoreBounds_.top,restoreBounds_.right-restoreBounds_.left,
                         restoreBounds_.bottom-restoreBounds_.top,SWP_NOZORDER|SWP_NOACTIVATE);
        return;
    }
    MONITORINFO area{sizeof(area)};
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd_,MONITOR_DEFAULTTONEAREST),&area)) return;
    GetWindowRect(hwnd_,&restoreBounds_);
    filled_=true;
    const auto& work=area.rcWork;
    SetWindowPos(hwnd_,nullptr,work.left,work.top,work.right-work.left,work.bottom-work.top,SWP_NOZORDER|SWP_NOACTIVATE);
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

// The filter button cycles through these three scopes on each tab that has one.
constexpr const wchar_t* filter_labels[guide_tab_count][3]{
    {L"",L"",L""},{L"All",L"Online",L"In a game"},{L"All",L"Unread",L"Can reply"},
    {L"All",L"In progress",L"Completed"},{L"All",L"In a game",L"Friends"}
};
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
    const auto label=filter_labels[int(tab_)][filter];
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
        WNDPROC replacement=wcscmp(kind,L"BUTTON")==0 ? key_procedure : wcscmp(kind,L"LISTBOX")==0 ? roster_procedure : nullptr;
        if (replacement) {
            const auto original=SetWindowLongPtrW(control,GWLP_WNDPROC,LONG_PTR(replacement));
            SetPropW(control,L"OpenKai2.GuideProcedure",HANDLE(original));
        }
    };
    const wchar_t *tabs[]{L"Notifications", L"Friends", L"Messages", L"Achievements", L"Players"};
    for (int i = 0; i < guide_tab_count; ++i) make(first_tab + i, L"BUTTON", tabs[i], BS_OWNERDRAW | WS_TABSTOP);
    make(search, L"EDIT", query_.c_str(), WS_TABSTOP | ES_AUTOHSCROLL);
    SendMessageW(item(search), EM_SETLIMITTEXT, 127, 0);
    SendMessageW(item(search), EM_SETCUEBANNER, TRUE, LPARAM(L"Search name or profile ID"));
    make(clear_search,L"BUTTON",L"×",BS_OWNERDRAW | WS_TABSTOP);
    make(list, L"LISTBOX", L"Friends", WS_TABSTOP | LBS_HASSTRINGS | LBS_OWNERDRAWFIXED | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT);
    SendMessageW(item(list), LB_SETITEMHEIGHT, 0, MulDiv(46,window_dpi(hwnd_),96));
    static const auto rich=LoadLibraryW(L"Msftedit.dll");
    richDetails_=rich!=nullptr;
    // ES_DISABLENOSCROLL keeps the rich text's scroll bar, and so its line width, fixed; the bar itself is cut
    // away by a window region in layout and the pane's rail stands in for it.
    make(details, rich ? L"RICHEDIT50W" : L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL |
         (rich ? ES_DISABLENOSCROLL : 0));
    if (rich) {
        const auto original=SetWindowLongPtrW(item(details),GWLP_WNDPROC,LONG_PTR(detail_procedure));
        SetPropW(item(details),L"OpenKai2.GuideProcedure",HANDLE(original));
    }
    SendMessageW(item(details), EM_SETBKGNDCOLOR,0,field_);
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
    make(quick_shot,L"BUTTON",L"Screenshot",BS_OWNERDRAW|WS_TABSTOP);
    make(quick_launcher,L"BUTTON",L"Launcher",BS_OWNERDRAW|WS_TABSTOP);
    make(quick_quit,L"BUTTON",L"Quit game",BS_OWNERDRAW|WS_TABSTOP);
}

void Guide::arm_quit(bool armed) {
    if (!hwnd_) return;
    quitArmed_=armed;
    SetWindowTextW(item(quick_quit),armed ? L"Confirm quit" : L"Quit game");
    if (armed) SetTimer(hwnd_,quit_timer,4000,nullptr);
    else KillTimer(hwnd_,quit_timer);
    InvalidateRect(item(quick_quit),nullptr,FALSE);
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
    const bool quick=overlay_ && quickMenu_;
    hero_={0,0,w,p((rail ? 88 : 70)+(quick ? 14 : 0))};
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
    footer_={margin,h-p(38),w-margin,h-p(8)};
    {
        // The quick menu keys sit on the header's second line, right-aligned under the clock and close key.
        const int keyGap=p(8),keyRight=w-p(16),keyWidth=std::clamp((keyRight-std::max(p(240),w*42/100))/3-keyGap,p(74),p(112));
        quickLeft_=quick ? keyRight-3*keyWidth-2*keyGap : 0;
        for (int i=0;i<3;++i)
            place(quick_shot+i,quickLeft_+i*(keyWidth+keyGap),hero_.bottom-p(37),keyWidth,p(29),quick);
        if (!quick && quitArmed_) arm_quit(false);
    }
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
    // Wide enough for the longest scope on this tab, so the button never cuts its own label short.
    int scopeWidth=p(trophySearch ? 112 : 78);
    if (const HDC measure=GetDC(hwnd_)) {
        const auto previous=SelectObject(measure,labelFont_ ? labelFont_ : font_);
        for (const auto* scope:filter_labels[int(tab_)]) {
            SIZE size{};
            GetTextExtentPoint32W(measure,scope,int(wcslen(scope)),&size);
            scopeWidth=std::max(scopeWidth,int(size.cx)+p(30));
        }
        SelectObject(measure,previous);
        ReleaseDC(hwnd_,measure);
    }
    scopeWidth=std::min(scopeWidth,std::max(p(78),(searchRight-searchLeft)*2/5));
    const int searchEnd=searchRight-scopeWidth-p(7);
    // Text fields sit inset in rounded wells painted behind them (see build_scene).
    place(search,searchLeft+p(8),contentTop+p(5),searchEnd-searchLeft-p(31)-p(16),p(20),roster || trophySearch);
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
    if (richDetails_ && detail) {
        const int visible=std::max(0,detailRight-detailLeft-p(14)),height=std::max(0,transcriptBottom-transcriptTop);
        place(details,detailLeft,transcriptTop,visible+p(40),height,true);
        RECT outer{},inner{};
        GetWindowRect(item(details),&outer);
        GetClientRect(item(details),&inner);
        const int bar=std::max(0,int(outer.right-outer.left)-int(inner.right));
        place(details,detailLeft,transcriptTop,visible+bar,height,true);
        SetWindowRgn(item(details),CreateRectRgn(0,0,visible,height),TRUE);
        detailStrip_={detailLeft+visible,transcriptTop,detailRight,transcriptBottom};
        detailKey_=-1;
    } else {
        place(details,detailLeft,transcriptTop,detailRight-detailLeft,transcriptBottom-transcriptTop,detail);
        detailStrip_={};
    }
    place(compose,detailLeft+p(8),toolbar+p(6),detailRight-detailLeft-p(160)-p(16),p(21),detail && messages);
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
Color shade_of(COLORREF color,BYTE alpha) { return shade(color,alpha); }
struct SavedDcState {
    HDC dc;
    int saved=SaveDC(dc);
    ~SavedDcState() { RestoreDC(dc,saved); }
};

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

void rounded(GraphicsPath& path,float x,float y,float w,float h,float r) {
    r=std::min({r,w/2,h/2});
    path.AddArc(x,y,2*r,2*r,180,90);
    path.AddArc(x+w-2*r,y,2*r,2*r,270,90);
    path.AddArc(x+w-2*r,y+h-2*r,2*r,2*r,0,90);
    path.AddArc(x,y+h-2*r,2*r,2*r,90,90);
    path.CloseFigure();
}

// The XMB home's sky, reduced to its gradient: the glittering stars are drawn over it every frame.
void paint_sky(HDC dc,int width,int height,COLORREF top,COLORREF middle,COLORREF horizon) {
    Graphics art(dc);
    const float w=float(width),h=float(height);
    const COLORREF upper=dim(top,40),lower=dim(middle,92),floor=dim(blend(middle,horizon,110),118);
    LinearGradientBrush sky(PointF(0,-1),PointF(0,h+1),shade(upper),shade(floor));
    Color colors[]{shade(upper),shade(upper),shade(lower),shade(floor)};
    REAL stops[]{0.f,.08f,.62f,1.f};
    sky.SetInterpolationColors(colors,stops,4);
    art.FillRectangle(&sky,0.f,0.f,w,h);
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
    spec.lfHeight=-MulDiv(11,dpi,96);
    const auto keys=CreateFontIndirectW(&spec);
    // The launcher's display face, shared with the XMB home's category and item names.
    LOGFONTW display{};
    display.lfCharSet=DEFAULT_CHARSET;
    display.lfQuality=CLEARTYPE_QUALITY;
    lstrcpynW(display.lfFaceName,L"OpenKai2 Display",LF_FACESIZE);
    display.lfHeight=-MulDiv(28,dpi,96);
    const auto banner=CreateFontIndirectW(&display);
    display.lfHeight=-MulDiv(16,dpi,96);
    const auto section=CreateFontIndirectW(&display);
    display.lfHeight=-MulDiv(22,dpi,96);
    const auto clock=CreateFontIndirectW(&display);
    for (int id=first_tab;id<=unread;++id)
        if (const auto control=item(id)) SendMessageW(control,WM_SETFONT,WPARAM(body),FALSE);
    for (const auto font:{font_,titleFont_,labelFont_,displayFont_,headingFont_,keyFont_,clockFont_}) if (font) DeleteObject(font);
    clockFont_=clock;
    font_=body;
    labelFont_=heading;
    titleFont_=title;
    keyFont_=keys;
    displayFont_=banner;
    headingFont_=section;
    fontDpi_=dpi;
}

void Guide::set_cadence(unsigned rate) {
    if (requestedRate_==rate) return;
    requestedRate_=rate;
    animationAt_=0;
    if (cadence_) cadence_(rate);
}

void Guide::set_motion(bool enabled) {
    if (motion_==enabled) return;
    motion_=enabled;
    if (!enabled) animationSeconds_=0;
    update_cadence();
    if (hwnd_) RedrawWindow(hwnd_,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);
}

void Guide::update_cadence(bool displayChanged) {
    if (!hwnd_) return;
    const auto monitor=MonitorFromWindow(hwnd_,MONITOR_DEFAULTTONEAREST);
    if (displayChanged || monitor!=display_ || !displayRate_) {
        display_=monitor;
        displayRate_=ui::display_refresh(display_);
    }
    const bool running=motion_ && cadence_ && active_ && IsWindowVisible(hwnd_) && !IsIconic(hwnd_);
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
    // The whole sky glitters, so every frame repaints the window directly, clipped around its controls.
    // Painting here instead of invalidating keeps the window from staying dirty, which would starve the
    // controls' own paints at high frame rates.
    if (const HDC dc=GetDCEx(hwnd_,nullptr,DCX_CACHE|DCX_CLIPCHILDREN)) {
        RECT client{};
        GetClientRect(hwnd_,&client);
        paint(dc,client);
        ReleaseDC(hwnd_,dc);
    }
    // The selected tab and roster row carry a drifting light, so they redraw with the sky.
    if (const auto chosen=item(first_tab+int(tab_)))
        RedrawWindow(chosen,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
    if (const auto roster=item(list); roster && IsWindowVisible(roster)) {
        const auto at=SendMessageW(roster,LB_GETCURSEL,0,0);
        RECT row{};
        if (at!=LB_ERR && SendMessageW(roster,LB_GETITEMRECT,WPARAM(at),LPARAM(&row))!=LB_ERR)
            RedrawWindow(roster,&row,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
    }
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

// Every star keeps its own rhythm; its light swells sharply near the peak so the field glitters rather
// than pulsing together, and the brightest stars flash a four-point glint as they crest.
void Guide::paint_stars(HDC dc,double seconds,RECT area) {
    if (!art_ || art_->stars.empty()) return;
    Graphics art(dc);
    art.SetSmoothingMode(SmoothingModeAntiAlias);
    art.SetClip(Rect(area.left,area.top,area.right-area.left,area.bottom-area.top));
    for (const auto& star:art_->stars) {
        const float reach=star.size*(star.spark ? 7.f : 3.f);
        if (star.x+reach<area.left || star.x-reach>area.right || star.y+reach<area.top || star.y-reach>area.bottom) continue;
        const double wave=.5+.5*std::sin(seconds*star.speed+star.phase);
        const double glitter=wave*wave*wave*wave;
        const double light=.3+.7*glitter;
        const int alpha=int(star.brightness*light);
        if (alpha<6) continue;
        const float r=star.size*float(.75+.45*glitter);
        SolidBrush halo(Color(BYTE(alpha/4),190,215,255));
        art.FillEllipse(&halo,star.x-r*2.4f,star.y-r*2.4f,r*4.8f,r*4.8f);
        SolidBrush core(Color(BYTE(std::min(255,alpha)),236,244,255));
        art.FillEllipse(&core,star.x-r*.6f,star.y-r*.6f,r*1.2f,r*1.2f);
        if (star.spark && glitter>.35) {
            const float arm=star.size*float(1.5+5.5*glitter);
            const BYTE beam=BYTE(std::min(255.0,alpha*glitter));
            for (const bool across:{true,false}) {
                const PointF from=across ? PointF(star.x-arm,star.y) : PointF(star.x,star.y-arm);
                const PointF to=across ? PointF(star.x+arm,star.y) : PointF(star.x,star.y+arm);
                LinearGradientBrush ray(from,to,Color(0,236,244,255),Color(0,236,244,255));
                Color stops[]{Color(0,236,244,255),Color(beam,246,250,255),Color(0,236,244,255)};
                REAL at[]{0.f,.5f,1.f};
                ray.SetInterpolationColors(stops,at,3);
                Pen line(&ray,std::max(1.f,star.size*.45f));
                art.DrawLine(&line,from,to);
            }
        }
    }
}

void Guide::build_scene(HDC reference) {
    RECT client{};
    GetClientRect(hwnd_,&client);
    const int width=client.right,height=client.bottom;
    if (width<=0 || height<=0 || hero_.bottom<=0) return;
    if (!art_) art_=std::make_unique<Artwork>();
    const std::vector<LONG> key{width,height,LONG(fontDpi_),LONG(skyTop_),LONG(skyMiddle_),LONG(skyHorizon_),LONG(tab_),LONG(accent_),
        hero_.bottom,rosterPanel_.left,rosterPanel_.top,rosterPanel_.right,rosterPanel_.bottom,
        detailPanel_.left,detailPanel_.top,detailPanel_.right,detailPanel_.bottom,
        LONG(IsWindowVisible(item(search))),LONG(IsWindowVisible(item(compose))),LONG(filled_)};
    if (art_->width==width && art_->height==height && art_->key==key) return;
    art_->width=0;
    if (!art_->scene.make(reference,width,height) || !art_->frame.make(reference,width,height)) return;
    const HDC dc=art_->scene.dc;
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    paint_sky(dc,width,height,skyTop_,skyMiddle_,skyHorizon_);
    {
        // Scatter the star field over open sky only: never under the panels, the tab strip or the footer,
        // so no star is cut off by a control drawn on top of it.
        std::vector<RECT> covered{rosterPanel_,detailPanel_,navigation_,footer_};
        for (auto& r:covered) InflateRect(&r,p(6),p(6));
        const auto open=[&](float x,float y){
            const POINT at{LONG(x),LONG(y)};
            if (x<p(6) || y<p(6) || x>width-p(6) || y>height-p(6)) return false;
            for (const auto& r:covered) if (!IsRectEmpty(&r) && PtInRect(&r,at)) return false;
            return true;
        };
        art_->stars.clear();
        const float unit=std::max(1.f,float(fontDpi_)/96.f);
        const int count=std::clamp(width*height/2600,90,640);
        for (int i=1;i<=count*3 && int(art_->stars.size())<count;++i) {
            const auto hash=[i](unsigned salt){unsigned v=unsigned(i)*2654435761u^salt*40503u;v^=v>>15;v*=2246822519u;v^=v>>13;return float(v&0xffff)/65535.f;};
            const float x=hash(1)*float(width),y=hash(2)*float(height);
            if (!open(x,y)) continue;
            const float pick=hash(3);
            const bool spark=pick>.9f;
            art_->stars.push_back({x,y,unit*(spark ? 2.8f : pick>.66f ? 2.f : 1.4f),hash(4)*6.2832f,
                .7f+hash(5)*3.f,int(160+hash(6)*95),spark});
        }
    }
    const auto tab=tab_;
    struct Heading { RECT bounds; const wchar_t* title; };
    std::vector<Heading> headings;
    {
        Graphics canvas(dc);
        canvas.SetSmoothingMode(SmoothingModeAntiAlias);
        // A hairline of light under the header, brightest in the middle like the XMB's horizon.
        LinearGradientBrush line(PointF(0,0),PointF(float(width),0),Color(0,255,255,255),Color(0,255,255,255));
        Color stops[]{Color(0,255,255,255),Color(90,235,244,255),Color(0,255,255,255)};
        REAL places[]{0.f,.5f,1.f};
        line.SetInterpolationColors(stops,places,3);
        canvas.FillRectangle(&line,0.f,float(hero_.bottom-1),float(width),1.f);
        const auto panel=[&](RECT bounds,const wchar_t* title) {
            if (IsRectEmpty(&bounds)) return;
            const float x=float(bounds.left),y=float(bounds.top),w=float(bounds.right-bounds.left),h=float(bounds.bottom-bounds.top);
            const float radius=float(p(12)),head=float(p(38));
            for (int k=4;k>=1;--k) {
                // Soft depth beneath the glass, spreading as it falls away.
                GraphicsPath shadow;
                const float spread=float(p(k*2));
                rounded(shadow,x-spread*.5f,y+spread,w+spread,h,radius+spread);
                SolidBrush dropShadow(Color(BYTE(k==1 ? 60 : 20),0,3,12));
                canvas.FillPath(&dropShadow,&shadow);
            }
            GraphicsPath shape;
            rounded(shape,x,y,w,h,radius);
            SolidBrush glass(Color(78,4,10,28));
            canvas.FillPath(&glass,&shape);
            canvas.SetClip(&shape);
            SolidBrush body(Color(255,GetRValue(field_),GetGValue(field_),GetBValue(field_)));
            canvas.FillRectangle(&body,x,y+head,w,h-head);
            LinearGradientBrush sheen(PointF(0,y-1),PointF(0,y+head+1),Color(40,255,255,255),Color(6,255,255,255));
            canvas.FillRectangle(&sheen,x,y,w,head);
            LinearGradientBrush rule(PointF(x,0),PointF(x+w,0),shade_of(artwork_accent(),190),shade_of(artwork_accent(),0));
            canvas.FillRectangle(&rule,x,y+head-1,w,float(std::max(1,p(2))));
            canvas.ResetClip();
            LinearGradientBrush rimLight(PointF(0,y-1),PointF(0,y+h+1),Color(140,214,230,255),Color(46,120,170,230));
            Pen rim(&rimLight,1.f);
            canvas.DrawPath(&rim,&shape);
            Pen top(Color(96,255,255,255),1.f);
            canvas.DrawArc(&top,x+.5f,y+.5f,radius*2,radius*2,200,70);
            canvas.DrawLine(&top,x+radius,y+.5f,x+w-radius,y+.5f);
            headings.push_back({bounds,title});
        };
        panel(rosterPanel_,tab==GuideTab::messages ? L"Conversations" : tab==GuideTab::friends ? L"Your friends" : L"Player directory");
        panel(detailPanel_,tab==GuideTab::messages ? L"Conversation" : tab==GuideTab::notifications ? L"Recent alerts" :
              tab==GuideTab::achievements ? L"Progress" : L"Player details");
        // Text fields get rounded wells in the input colour so their square edges disappear.
        for (const int id:{int(search),int(compose)}) {
            const auto control=item(id);
            if (!control || !IsWindowVisible(control)) continue;
            RECT box{};
            GetWindowRect(control,&box);
            MapWindowPoints(nullptr,hwnd_,reinterpret_cast<POINT*>(&box),2);
            GraphicsPath well;
            const int lift=id==compose ? p(6) : p(5);
            rounded(well,float(box.left-p(8))+.5f,float(box.top-lift)+.5f,float(box.right-box.left+p(16))-1,float(box.bottom-box.top+2*lift)-1,float(p(8)));
            SolidBrush face(shade(input_));
            canvas.FillPath(&face,&well);
            Pen rim(Color(70,225,236,255),1.f);
            canvas.DrawPath(&rim,&well);
        }
        if (!IsRectEmpty(&footer_)) {
            // The key hints sit on a strip of dark glass so they stay readable over the bright horizon of the sky.
            const float x=float(footer_.left)+.5f,y=float(footer_.top+p(3))+.5f,w=float(footer_.right-footer_.left)-1.f,h=float(footer_.bottom-footer_.top-p(6))-1.f;
            if (w>4 && h>4) {
                GraphicsPath strip;
                rounded(strip,x,y,w,h,h*.5f);
                SolidBrush tint(Color(120,4,10,30));
                canvas.FillPath(&tint,&strip);
                LinearGradientBrush edge(PointF(0,y-1),PointF(0,y+h+1),Color(80,214,230,255),Color(24,120,170,230));
                Pen rim(&edge,1.f);
                canvas.DrawPath(&rim,&strip);
            }
        }
        if (!filled_) {
            // With no system frame, a hairline of glass marks the window's edge against whatever is behind it.
            LinearGradientBrush edgeLight(PointF(0,-1),PointF(0,float(height)+1),Color(170,214,230,255),Color(70,120,170,230));
            Pen edge(&edgeLight,1.f);
            canvas.SetSmoothingMode(SmoothingModeNone);
            canvas.DrawRectangle(&edge,0,0,width-1,height-1);
            Pen inner(Color(26,255,255,255),1.f);
            canvas.DrawLine(&inner,1,1,width-2,1);
            canvas.SetSmoothingMode(SmoothingModeAntiAlias);
        }
        for (const auto& heading:headings)
            guide_icon(canvas,tab,float(heading.bounds.left+p(13)),float(heading.bounds.top+p(10)),float(p(17)),artwork_accent());
    }
    for (const auto& heading:headings) {
        const auto& b=heading.bounds;
        label(dc,heading.title,{b.left+p(38),b.top+p(3),b.right-p(14),b.top+p(36)},headingFont_ ? headingFont_ : labelFont_,ink,DT_SINGLELINE|DT_VCENTER);
    }
    art_->width=width;
    art_->height=height;
    art_->key=key;
    // Keys and tabs copy the scene behind them, so any that painted from the old scene paint again.
    EnumChildWindows(hwnd_,[](HWND child,LPARAM)->BOOL{InvalidateRect(child,nullptr,FALSE);return TRUE;},0);
}

void Guide::paint_hints(HDC dc,RECT area) {
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    const std::wstring_view hint=shown_.hint;
    std::vector<std::wstring_view> parts;
    for (size_t start=0;start<hint.size();) {
        const auto split=hint.find(L"  ·  ",start);
        parts.push_back(hint.substr(start,split==hint.npos ? hint.npos : split-start));
        if (split==hint.npos) break;
        start=split+5;
    }
    const auto is_key=[](std::wstring_view word){
        return word.find(L'+')!=word.npos || word==L"Esc" || word==L"Enter" || word==L"Tab" || word==L"F1";
    };
    int x=area.left;
    const int middle=(area.top+area.bottom)/2;
    SavedDcState guard{dc};
    for (const auto part:parts) {
        const auto space=part.find(L' ');
        const auto word=part.substr(0,space);
        if (parts.size()==1 && !is_key(word)) {
            label(dc,part,{x,area.top,area.right,area.bottom},font_,RGB(205,218,240),DT_SINGLELINE|DT_VCENTER);
            return;
        }
        SIZE keySize{},textSize{};
        SelectObject(dc,keyFont_ ? keyFont_ : labelFont_);
        GetTextExtentPoint32W(dc,word.data(),int(word.size()),&keySize);
        const auto action=space==part.npos ? std::wstring_view{} : part.substr(space+1);
        SelectObject(dc,font_);
        GetTextExtentPoint32W(dc,action.data(),int(action.size()),&textSize);
        const int cap=keySize.cx+p(12),capHeight=p(18);
        if (x+cap+p(6)+textSize.cx>area.right) break;
        {
            Graphics art(dc);
            art.SetSmoothingMode(SmoothingModeAntiAlias);
            GraphicsPath shape;
            rounded(shape,float(x),float(middle-capHeight/2),float(cap),float(capHeight),float(p(4)));
            LinearGradientBrush face(PointF(0,float(middle-capHeight/2)),PointF(0,float(middle+capHeight/2+1)),
                Color(235,236,241,250),Color(235,184,196,218));
            art.FillPath(&face,&shape);
        }
        label(dc,word,{x,middle-capHeight/2,x+cap,middle+capHeight/2},keyFont_ ? keyFont_ : labelFont_,RGB(22,32,56),DT_SINGLELINE|DT_VCENTER|DT_CENTER);
        x+=cap+p(6);
        label(dc,action,{x,area.top,area.right,area.bottom},font_,RGB(205,218,240),DT_SINGLELINE|DT_VCENTER);
        x+=textSize.cx+p(18);
    }
}

RECT Guide::caption_button(CaptionButton which) const {
    if (!hwnd_ || which==caption_none || (which==caption_size && overlay_)) return {};
    RECT client{};
    GetClientRect(hwnd_,&client);
    const auto p=[dpi=window_dpi(hwnd_)](int n){return MulDiv(n,dpi,96);};
    const int size=p(30),top=p(14),right=client.right-p(16)-(which==caption_size ? size+p(10) : 0);
    return {right-size,top,right,top+size};
}

Guide::CaptionButton Guide::caption_at(POINT client) const {
    for (const auto which:{caption_close,caption_size}) {
        auto area=caption_button(which);
        InflateRect(&area,MulDiv(3,window_dpi(hwnd_),96),MulDiv(3,window_dpi(hwnd_),96));
        if (PtInRect(&area,client)) return which;
    }
    return caption_none;
}

LRESULT Guide::hit_test(POINT screen) const {
    POINT at=screen;
    ScreenToClient(hwnd_,&at);
    RECT client{};
    GetClientRect(hwnd_,&client);
    const auto dpi=window_dpi(hwnd_);
    if (!IsZoomed(hwnd_) && !filled_) {
        const int edge=MulDiv(6,dpi,96),corner=MulDiv(16,dpi,96);
        const bool left=at.x<edge,right=at.x>=client.right-edge,top=at.y<edge,bottom=at.y>=client.bottom-edge;
        const bool nearLeft=at.x<corner,nearRight=at.x>=client.right-corner,nearTop=at.y<corner,nearBottom=at.y>=client.bottom-corner;
        if ((top && nearLeft) || (left && nearTop)) return HTTOPLEFT;
        if ((top && nearRight) || (right && nearTop)) return HTTOPRIGHT;
        if ((bottom && nearLeft) || (left && nearBottom)) return HTBOTTOMLEFT;
        if ((bottom && nearRight) || (right && nearBottom)) return HTBOTTOMRIGHT;
        if (top) return HTTOP;
        if (bottom) return HTBOTTOM;
        if (left) return HTLEFT;
        if (right) return HTRIGHT;
    }
    if (caption_at(at)!=caption_none) return HTCLIENT;
    return at.y<hero_.bottom ? HTCAPTION : HTCLIENT;
}

void Guide::set_caption_hot(CaptionButton which) {
    if (captionHot_==which) return;
    for (const auto old:{captionHot_,which}) {
        auto area=caption_button(old);
        InflateRect(&area,MulDiv(8,window_dpi(hwnd_),96),MulDiv(8,window_dpi(hwnd_),96));
        if (!IsRectEmpty(&area)) InvalidateRect(hwnd_,&area,FALSE);
    }
    captionHot_=which;
    if (which!=caption_none) {
        TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,hwnd_,0};
        TrackMouseEvent(&leave);
    }
}

RECT Guide::clock_area() const {
    const auto sizing=caption_button(overlay_ ? caption_close : caption_size);
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    return {std::max(0L,sizing.left-p(196)),sizing.top-p(4),sizing.left-p(16),sizing.bottom+p(4)};
}

// Glass discs in the XMB style: a faint rim at rest, lit when the pointer is over them, and the close
// button warms to red as it lights.
void Guide::paint_caption(HDC dc) {
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    if (clockStyle_!=3) {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        wchar_t date[40]{},time[40]{};
        GetDateFormatEx(LOCALE_NAME_USER_DEFAULT,0,&now,L"d/M",date,40,nullptr);
        const wchar_t* format=clockStyle_==1 ? L"h:mm tt" : clockStyle_==2 ? L"HH:mm" : nullptr;
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT,format ? 0 : TIME_NOSECONDS,&now,format,time,40);
        const auto value=std::wstring(date)+L"   "+time;
        const auto area=clock_area();
        RECT measured=area;
        const auto old=SelectObject(dc,clockFont_ ? clockFont_ : labelFont_);
        DrawTextW(dc,value.c_str(),int(value.size()),&measured,DT_CALCRECT|DT_SINGLELINE|DT_NOPREFIX);
        SelectObject(dc,old);
        const int titleRight=std::max(p(160),int(hero_.right)*54/100);
        if (area.right-(measured.right-measured.left)>titleRight) {
            RECT shadow=area;
            OffsetRect(&shadow,p(2),p(2));
            label(dc,value,shadow,clockFont_,RGB(4,10,26),DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
            label(dc,value,area,clockFont_,RGB(250,246,236),DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
        }
    }
    Graphics art(dc);
    art.SetSmoothingMode(SmoothingModeAntiAlias);
    art.SetPixelOffsetMode(PixelOffsetModeHalf);
    for (const auto which:{caption_size,caption_close}) {
        const auto area=caption_button(which);
        if (IsRectEmpty(&area)) continue;
        const bool hot=captionHot_==which,down=hot && captionDown_==which;
        const float size=float(area.right-area.left),x=float(area.left),y=float(area.top);
        const float cx=x+size/2,cy=y+size/2;
        const COLORREF tone=which==caption_close ? RGB(255,120,112) : blend(artwork_accent(),RGB(214,232,255),150);
        if (hot) {
            for (int ring=3;ring>=1;--ring) {
                const float spread=float(p(ring*2));
                SolidBrush halo(shade(tone,BYTE(down ? 26 : 18)));
                art.FillEllipse(&halo,x-spread,y-spread,size+spread*2,size+spread*2);
            }
        }
        GraphicsPath disc;
        disc.AddEllipse(x,y,size,size);
        PathGradientBrush body(&disc);
        body.SetCenterPoint(PointF(cx-size*.18f,cy-size*.22f));
        body.SetCenterColor(hot ? shade(blend(tone,RGB(255,255,255),down ? 60 : 110),235) : Color(70,190,214,255));
        Color edge=hot ? shade(blend(tone,RGB(20,30,60),110),220) : Color(40,30,60,110);
        int one=1;
        body.SetSurroundColors(&edge,&one);
        art.FillPath(&body,&disc);
        LinearGradientBrush rimLight(PointF(0,y-1),PointF(0,y+size+1),Color(BYTE(hot ? 230 : 150),226,238,255),Color(BYTE(hot ? 150 : 50),120,170,230));
        Pen rim(&rimLight,1.f);
        art.DrawEllipse(&rim,x,y,size,size);
        Pen gloss(Color(BYTE(hot ? 120 : 70),255,255,255),1.f);
        art.DrawArc(&gloss,x+size*.16f,y+size*.12f,size*.68f,size*.6f,200.f,140.f);
        const COLORREF glyphTone=hot ? RGB(16,24,46) : ink;
        Pen glyph(shade(glyphTone,BYTE(hot ? 240 : 225)),std::max(1.4f,float(fontDpi_)/96.f*1.6f));
        glyph.SetStartCap(LineCapRound);
        glyph.SetEndCap(LineCapRound);
        glyph.SetLineJoin(LineJoinRound);
        const float arm=size*.17f;
        if (which==caption_close) {
            art.DrawLine(&glyph,cx-arm,cy-arm,cx+arm,cy+arm);
            art.DrawLine(&glyph,cx+arm,cy-arm,cx-arm,cy+arm);
        } else if (filled_ || IsZoomed(hwnd_)) {
            GraphicsPath front,back;
            const float s=arm*1.55f,step=arm*.55f;
            rounded(back,cx-s/2+step,cy-s/2-step,s,s,s*.22f);
            rounded(front,cx-s/2-step*.4f,cy-s/2+step*.4f,s,s,s*.22f);
            art.DrawPath(&glyph,&back);
            SolidBrush cover(hot ? shade(blend(tone,RGB(255,255,255),110),255) : Color(255,24,40,74));
            art.FillPath(&cover,&front);
            art.DrawPath(&glyph,&front);
        } else {
            GraphicsPath frame;
            rounded(frame,cx-arm,cy-arm,arm*2,arm*2,arm*.45f);
            art.DrawPath(&glyph,&frame);
        }
    }
}

Guide::Rail Guide::roster_rail() const {
    Rail rail;
    const auto roster=item(list);
    if (!roster) return rail;
    RECT client{};
    GetClientRect(roster,&client);
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    const int count=int(SendMessageW(roster,LB_GETCOUNT,0,0)),row=int(SendMessageW(roster,LB_GETITEMHEIGHT,0,0));
    if (count<=0 || row<=0 || int64_t(count)*row<=client.bottom || client.bottom<p(40)) return rail;
    rail.visible=std::max(1,int(client.bottom)/row);
    rail.limit=std::max(1,count-rail.visible);
    rail.top=std::clamp(int(SendMessageW(roster,LB_GETTOPINDEX,0,0)),0,rail.limit);
    rail.track={client.right-p(10),p(6),client.right-p(4),client.bottom-p(6)};
    const int length=rail.track.bottom-rail.track.top;
    rail.thumbLength=std::clamp(int(int64_t(length)*client.bottom/(int64_t(count)*row)),std::min(length,p(26)),length);
    if (rail.thumbLength>=length) return rail;
    rail.thumbTop=rail.track.top+int(int64_t(length-rail.thumbLength)*rail.top/rail.limit);
    rail.usable=true;
    return rail;
}

// The Friends window's rail: a faint track and a lit glass thumb that widens under the pointer.
void Guide::paint_rail(HDC dc,const RECT& clip) {
    const auto rail=roster_rail();
    if (!rail.usable) return;
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    RECT padded=rail.track,area{};
    InflateRect(&padded,p(3),p(3));
    if (!IntersectRect(&area,&padded,&clip)) return;
    const bool grabbed=railGrab_>=0,lit=grabbed || railHot_;
    Graphics art(dc);
    art.SetSmoothingMode(SmoothingModeAntiAlias);
    art.SetClip(Rect(area.left,area.top,area.right-area.left,area.bottom-area.top));
    const float x=float(rail.track.left),w=float(rail.track.right-rail.track.left);
    const float y=float(rail.track.top),h=float(rail.track.bottom-rail.track.top);
    GraphicsPath track;
    rounded(track,x+w*.35f,y,w*.3f,h,w*.15f);
    SolidBrush faint(Color(BYTE(lit ? 64 : 34),200,220,255));
    art.FillPath(&faint,&track);
    const float thumbX=lit ? x : x+w*.15f,thumbW=lit ? w : w*.7f;
    const float top=float(rail.thumbTop),length=float(rail.thumbLength);
    if (lit) {
        GraphicsPath bloom;
        rounded(bloom,thumbX-2.f,top-2.f,thumbW+4.f,length+4.f,thumbW*.5f+2.f);
        SolidBrush glow(Color(BYTE(grabbed ? 70 : 46),170,210,255));
        art.FillPath(&glow,&bloom);
    }
    GraphicsPath thumb;
    rounded(thumb,thumbX,top,thumbW,length,thumbW*.5f);
    LinearGradientBrush light(PointF(thumbX-1,0),PointF(thumbX+thumbW+1,0),
        Color(BYTE(lit ? 200 : 135),200,222,255),Color(BYTE(lit ? 250 : 210),244,250,255));
    art.FillPath(&light,&thumb);
}

void Guide::roster_moved() {
    const auto roster=item(list);
    if (!roster) return;
    RECT client{};
    GetClientRect(roster,&client);
    const auto top=SendMessageW(roster,LB_GETTOPINDEX,0,0),count=SendMessageW(roster,LB_GETCOUNT,0,0);
    const LONG_PTR key=LONG_PTR(((top&0xFFFF)<<16)|(count&0xFFFF))^(LONG_PTR(client.bottom)<<32);
    if (key==railKey_) return;
    railKey_=key;
    RECT strip{client.right-MulDiv(14,fontDpi_,96),0,client.right,client.bottom};
    InvalidateRect(roster,count ? &strip : nullptr,FALSE);
}

// An empty roster shows the tab's own icon on a lit glass disc with a line on what would fill it.
void Guide::paint_empty_roster(HDC dc,const RECT& area) {
    flat(dc,area,field_);
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    const int cx=(area.left+area.right)/2,cy=area.top+std::min(p(78),int(area.bottom-area.top)/3);
    const float r=float(p(26));
    const auto tone=artwork_accent();
    {
        Graphics art(dc);
        art.SetSmoothingMode(SmoothingModeAntiAlias);
        for (int ring=4;ring>=1;--ring) {
            const float spread=r+float(p(ring*4));
            SolidBrush halo(shade(tone,BYTE(10+4*(4-ring))));
            art.FillEllipse(&halo,float(cx)-spread,float(cy)-spread,spread*2,spread*2);
        }
        GraphicsPath disc;
        disc.AddEllipse(float(cx)-r,float(cy)-r,r*2,r*2);
        PathGradientBrush body(&disc);
        body.SetCenterPoint(PointF(float(cx)-r*.3f,float(cy)-r*.35f));
        body.SetCenterColor(Color(120,200,222,255));
        Color edge(60,30,60,120);
        int one=1;
        body.SetSurroundColors(&edge,&one);
        art.FillPath(&body,&disc);
        Pen rim(Color(150,214,232,255),1.2f);
        art.DrawEllipse(&rim,float(cx)-r,float(cy)-r,r*2,r*2);
        Pen gloss(Color(110,255,255,255),1.f);
        art.DrawArc(&gloss,float(cx)-r*.7f,float(cy)-r*.78f,r*1.4f,r*1.1f,200.f,140.f);
        const float icon=r*1.05f;
        guide_icon(art,tab_,float(cx)-icon/2,float(cy)-icon/2,icon,RGB(246,250,255));
    }
    const bool searching=!query_.empty();
    const wchar_t* title=searching ? L"No one matches" : tab_==GuideTab::messages ? L"No conversations yet" :
        tab_==GuideTab::friends ? L"No friends yet" : L"No players listed";
    const wchar_t* line=searching ? L"Try another name or profile ID." : tab_==GuideTab::messages ? L"Messages from friends appear here." :
        tab_==GuideTab::friends ? L"Add friends on Online to see them here." : L"Players appear here once you're online.";
    const int textTop=cy+int(r)+p(16);
    label(dc,title,{area.left+p(10),textTop,area.right-p(10),textTop+p(22)},labelFont_,ink,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
    label(dc,line,{area.left+p(10),textTop+p(22),area.right-p(10),textTop+p(62)},font_,RGB(176,196,228),DT_CENTER|DT_WORDBREAK);
}

LRESULT CALLBACK Guide::key_procedure(HWND handle, UINT message, WPARAM wp, LPARAM lp) {
    const auto original=reinterpret_cast<WNDPROC>(GetPropW(handle,L"OpenKai2.GuideProcedure"));
    auto *self=reinterpret_cast<Guide *>(GetWindowLongPtrW(GetParent(handle),GWLP_USERDATA));
    const int id=GetDlgCtrlID(handle);
    if (self && message==WM_MOUSEMOVE && self->hotItem_!=id) {
        const auto previous=self->hotItem_ ? self->item(self->hotItem_) : nullptr;
        self->hotItem_=id;
        TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,handle,0};
        TrackMouseEvent(&leave);
        if (previous) InvalidateRect(previous,nullptr,FALSE);
        InvalidateRect(handle,nullptr,FALSE);
    } else if (self && message==WM_MOUSELEAVE && self->hotItem_==id) {
        self->hotItem_=0;
        InvalidateRect(handle,nullptr,FALSE);
    } else if (message==WM_SETCURSOR && IsWindowEnabled(handle)) {
        SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(32649)));
        return TRUE;
    } else if (message==WM_NCDESTROY) {
        if (self && self->hotItem_==id) self->hotItem_=0;
        RemovePropW(handle,L"OpenKai2.GuideProcedure");
    }
    return original ? CallWindowProcW(original,handle,message,wp,lp) : DefWindowProcW(handle,message,wp,lp);
}

LRESULT CALLBACK Guide::roster_procedure(HWND handle, UINT message, WPARAM wp, LPARAM lp) {
    const auto original=reinterpret_cast<WNDPROC>(GetPropW(handle,L"OpenKai2.GuideProcedure"));
    auto *self=reinterpret_cast<Guide *>(GetWindowLongPtrW(GetParent(handle),GWLP_USERDATA));
    const auto call=[&]{return original ? CallWindowProcW(original,handle,message,wp,lp) : DefWindowProcW(handle,message,wp,lp);};
    if (!self || message==WM_NCDESTROY) {
        if (message==WM_NCDESTROY) RemovePropW(handle,L"OpenKai2.GuideProcedure");
        return call();
    }
    const int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
    const auto p=[dpi=self->fontDpi_](int n){return MulDiv(n,dpi,96);};
    const auto strip=[&]{
        RECT client{};
        GetClientRect(handle,&client);
        RECT area{client.right-p(14),0,client.right,client.bottom};
        InvalidateRect(handle,&area,FALSE);
    };
    const auto rowAt=[](const Rail& rail,int at,int grab){
        const int travel=(rail.track.bottom-rail.track.top)-rail.thumbLength;
        if (travel<=0) return rail.top;
        return int(std::lround(double(std::clamp(at-grab-int(rail.track.top),0,travel))*rail.limit/travel));
    };
    switch (message) {
    case WM_PAINT:
        if (SendMessageW(handle,LB_GETCOUNT,0,0)==0) {
            PAINTSTRUCT ps{};
            const auto dc=BeginPaint(handle,&ps);
            RECT client{};
            GetClientRect(handle,&client);
            self->paint_empty_roster(dc,client);
            EndPaint(handle,&ps);
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        if (SendMessageW(handle,LB_GETCOUNT,0,0)==0) return 1;
        break;
    case WM_MOUSEWHEEL: {
        const auto rail=self->roster_rail();
        if (!rail.usable) return 0;
        self->wheelRemainder_+=GET_WHEEL_DELTA_WPARAM(wp);
        const int steps=self->wheelRemainder_/WHEEL_DELTA;
        self->wheelRemainder_%=WHEEL_DELTA;
        if (steps) {
            UINT lines=3;
            SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);
            const int stride=lines==WHEEL_PAGESCROLL ? rail.visible : std::max(1,int(std::min(UINT(rail.visible),lines)));
            const int target=std::clamp(rail.top-steps*stride,0,rail.limit);
            if (target!=rail.top) SendMessageW(handle,LB_SETTOPINDEX,WPARAM(target),0);
            self->roster_moved();
        }
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: {
        const auto rail=self->roster_rail();
        if (!rail.usable || x<rail.track.left-p(4)) break;
        const bool onThumb=y>=rail.thumbTop && y<rail.thumbTop+rail.thumbLength;
        self->railGrab_=onThumb ? y-rail.thumbTop : rail.thumbLength/2;
        SetCapture(handle);
        const int target=rowAt(rail,y,self->railGrab_);
        if (target!=rail.top) SendMessageW(handle,LB_SETTOPINDEX,WPARAM(target),0);
        self->roster_moved();
        strip();
        return 0;
    }
    case WM_MOUSEMOVE: {
        const auto rail=self->roster_rail();
        if (self->railGrab_>=0 && GetCapture()==handle) {
            const int target=rowAt(rail,y,self->railGrab_);
            if (rail.usable && target!=rail.top) SendMessageW(handle,LB_SETTOPINDEX,WPARAM(target),0);
            self->roster_moved();
            return 0;
        }
        const bool lit=rail.usable && x>=rail.track.left-p(4);
        if (lit!=self->railHot_) {
            self->railHot_=lit;
            if (lit) {
                TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,handle,0};
                TrackMouseEvent(&leave);
            }
            strip();
        }
        if (lit) return 0;
        break;
    }
    case WM_MOUSELEAVE:
        if (self->railHot_) {self->railHot_=false;strip();}
        break;
    case WM_LBUTTONUP:
        if (self->railGrab_>=0) {
            self->railGrab_=-1;
            if (GetCapture()==handle) ReleaseCapture();
            strip();
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        if (self->railGrab_>=0) {self->railGrab_=-1;strip();}
        break;
    }
    const auto result=call();
    if (message!=LB_GETCOUNT && message!=LB_GETTOPINDEX && message!=LB_GETITEMHEIGHT) self->roster_moved();
    return result;
}

Guide::Rail Guide::detail_rail() const {
    Rail rail;
    const auto pane=item(details);
    if (!pane || IsRectEmpty(&detailStrip_) || !IsWindowVisible(pane)) return rail;
    SCROLLINFO scroll{sizeof(scroll),SIF_ALL};
    if (!GetScrollInfo(pane,SB_VERT,&scroll) || scroll.nPage<=0) return rail;
    const int range=scroll.nMax-scroll.nMin+1,page=int(scroll.nPage);
    if (range<=page) return rail;
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    rail.limit=range-page;
    rail.top=std::clamp(scroll.nPos-scroll.nMin,0,rail.limit);
    rail.visible=page;
    rail.track={detailStrip_.right-p(10),detailStrip_.top+p(6),detailStrip_.right-p(4),detailStrip_.bottom-p(6)};
    const int length=rail.track.bottom-rail.track.top;
    if (length<p(30)) return rail;
    rail.thumbLength=std::clamp(int(int64_t(length)*page/range),std::min(length,p(26)),length);
    if (rail.thumbLength>=length) return rail;
    rail.thumbTop=rail.track.top+int(int64_t(length-rail.thumbLength)*rail.top/rail.limit);
    rail.usable=true;
    return rail;
}

void Guide::paint_detail_rail(HDC dc,const RECT& dirty) {
    RECT area{};
    if (IsRectEmpty(&detailStrip_) || !IntersectRect(&area,&detailStrip_,&dirty)) return;
    const auto rail=detail_rail();
    if (!rail.usable) return;
    const bool grabbed=detailGrab_>=0,lit=grabbed || detailHot_;
    Graphics art(dc);
    art.SetSmoothingMode(SmoothingModeAntiAlias);
    art.SetClip(Rect(area.left,area.top,area.right-area.left,area.bottom-area.top));
    const float x=float(rail.track.left),w=float(rail.track.right-rail.track.left);
    const float y=float(rail.track.top),h=float(rail.track.bottom-rail.track.top);
    GraphicsPath track;
    rounded(track,x+w*.35f,y,w*.3f,h,w*.15f);
    SolidBrush faint(Color(BYTE(lit ? 64 : 34),200,220,255));
    art.FillPath(&faint,&track);
    const float thumbX=lit ? x : x+w*.15f,thumbW=lit ? w : w*.7f;
    const float top=float(rail.thumbTop),length=float(rail.thumbLength);
    if (lit) {
        GraphicsPath bloom;
        rounded(bloom,thumbX-2.f,top-2.f,thumbW+4.f,length+4.f,thumbW*.5f+2.f);
        SolidBrush glow(Color(BYTE(grabbed ? 70 : 46),170,210,255));
        art.FillPath(&glow,&bloom);
    }
    GraphicsPath thumb;
    rounded(thumb,thumbX,top,thumbW,length,thumbW*.5f);
    LinearGradientBrush light(PointF(thumbX-1,0),PointF(thumbX+thumbW+1,0),
        Color(BYTE(lit ? 200 : 135),200,222,255),Color(BYTE(lit ? 250 : 210),244,250,255));
    art.FillPath(&light,&thumb);
}

void Guide::detail_moved() {
    if (IsRectEmpty(&detailStrip_)) return;
    SCROLLINFO scroll{sizeof(scroll),SIF_ALL};
    if (!GetScrollInfo(item(details),SB_VERT,&scroll)) return;
    const LONG_PTR key=LONG_PTR(scroll.nPos)*1000003+LONG_PTR(scroll.nMax)*131+LONG_PTR(scroll.nPage)+(IsWindowVisible(item(details)) ? 7 : 0);
    if (key==detailKey_) return;
    detailKey_=key;
    InvalidateRect(hwnd_,&detailStrip_,FALSE);
}

bool Guide::detail_mouse(UINT message,POINT at) {
    const auto rail=detail_rail();
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    const auto moveTo=[&](int y){
        const int travel=(rail.track.bottom-rail.track.top)-rail.thumbLength;
        if (!rail.usable || travel<=0) return;
        const int offset=int(std::lround(double(std::clamp(y-detailGrab_-int(rail.track.top),0,travel))*rail.limit/travel));
        SCROLLINFO scroll{sizeof(scroll),SIF_RANGE};
        GetScrollInfo(item(details),SB_VERT,&scroll);
        POINT position{0,scroll.nMin+offset};
        SendMessageW(item(details),EM_SETSCROLLPOS,0,LPARAM(&position));
        detail_moved();
    };
    RECT hit=rail.track;
    InflateRect(&hit,p(5),0);
    const bool over=rail.usable && PtInRect(&hit,at);
    switch (message) {
    case WM_LBUTTONDOWN:
        if (!over) return false;
        detailGrab_=at.y>=rail.thumbTop && at.y<rail.thumbTop+rail.thumbLength ? at.y-rail.thumbTop : rail.thumbLength/2;
        SetCapture(hwnd_);
        moveTo(at.y);
        InvalidateRect(hwnd_,&detailStrip_,FALSE);
        return true;
    case WM_MOUSEMOVE:
        if (detailGrab_>=0) {moveTo(at.y);return true;}
        if (over!=detailHot_) {
            detailHot_=over;
            InvalidateRect(hwnd_,&detailStrip_,FALSE);
            if (over) {
                TRACKMOUSEEVENT leave{sizeof(leave),TME_LEAVE,hwnd_,0};
                TrackMouseEvent(&leave);
            }
        }
        return over;
    case WM_LBUTTONUP:
        if (detailGrab_<0) return false;
        detailGrab_=-1;
        if (GetCapture()==hwnd_) ReleaseCapture();
        InvalidateRect(hwnd_,&detailStrip_,FALSE);
        return true;
    case WM_MOUSELEAVE:
        if (detailHot_) {detailHot_=false;InvalidateRect(hwnd_,&detailStrip_,FALSE);}
        return false;
    }
    return false;
}

LRESULT CALLBACK Guide::detail_procedure(HWND handle, UINT message, WPARAM wp, LPARAM lp) {
    const auto original=reinterpret_cast<WNDPROC>(GetPropW(handle,L"OpenKai2.GuideProcedure"));
    auto *self=reinterpret_cast<Guide *>(GetWindowLongPtrW(GetParent(handle),GWLP_USERDATA));
    const auto result=original ? CallWindowProcW(original,handle,message,wp,lp) : DefWindowProcW(handle,message,wp,lp);
    if (message==WM_NCDESTROY) {RemovePropW(handle,L"OpenKai2.GuideProcedure");return result;}
    static bool checking=false;
    if (self && self->hwnd_ && !checking) {checking=true;self->detail_moved();checking=false;}
    return result;
}

void Guide::paint(HDC dc,const RECT& dirty) {
    build_scene(dc);
    const bool ready=art_ && art_->width>0;
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    RECT clip{};
    // Compose into the frame buffer and present once, so the glittering stars never flicker.
    const HDC screen=dc;
    if (ready) {
        dc=art_->frame.dc;
        BitBlt(dc,dirty.left,dirty.top,dirty.right-dirty.left,dirty.bottom-dirty.top,art_->scene.dc,dirty.left,dirty.top,SRCCOPY);
        paint_stars(dc,animationSeconds_,dirty);
    }
    if (IntersectRect(&clip,&dirty,&hero_)) {
        const int width=hero_.right;
        HDC target=dc;
        if (!ready) flat(dc,hero_,field_);
        const int textRight=std::max(p(160),width*54/100);
        const int lineRight=quickLeft_>0 ? std::min(textRight,quickLeft_-p(10)) : textRight;
        const auto title=shown_.title.empty() ? std::wstring(L"OpenKai2 Guide") : shown_.title;
        label(target,title,{p(22),p(11),textRight,p(47)},displayFont_ ? displayFont_ : titleFont_,RGB(4,10,26),DT_SINGLELINE|DT_VCENTER);
        label(target,title,{p(20),p(9),textRight,p(45)},displayFont_ ? displayFont_ : titleFont_,RGB(250,246,236),DT_SINGLELINE|DT_VCENTER);
        if (shown_.unreadCount) {
            const auto unreadLabel=std::to_wstring(shown_.unreadCount)+L" unread";
            label(target,unreadLabel,{p(22),p(47),lineRight,p(66)},labelFont_,
                  blend(RGB(220,235,255),accent_,105),DT_SINGLELINE|DT_VCENTER);
        } else {
            flat(target,{p(22),p(53),p(51),p(55)},artwork_accent());
            if (overlay_)
                label(target,L"In-game Guide",{p(62),p(47),lineRight,p(66)},font_,RGB(190,208,236),DT_SINGLELINE|DT_VCENTER);
        }
        paint_caption(target);
    }
    const auto present=[&]{
        if (dc!=screen) BitBlt(screen,dirty.left,dirty.top,dirty.right-dirty.left,dirty.bottom-dirty.top,dc,dirty.left,dirty.top,SRCCOPY);
    };
    RECT body=dirty;
    body.top=std::max(body.top,hero_.bottom);
    if (IsRectEmpty(&body)) {present();return;}
    if (!ready) flat(dc,body,field_);
    if (!compact_people() && !IsRectEmpty(&rosterPanel_) && !shown_.friends.empty()) {
        const RECT number{rosterPanel_.right-p(58),rosterPanel_.top+p(7),rosterPanel_.right-p(13),rosterPanel_.top+p(33)};
        label(dc,std::to_wstring(shown_.friends.size()),number,labelFont_,RGB(186,206,236),DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
    }
    flat(dc,tab_marker(),artwork_accent());
    paint_detail_rail(dc,body);
    if (IntersectRect(&clip,&body,&footer_)) {
        auto hint=footer_;
        hint.left+=p(8);hint.right-=p(12);
        if (tab_==GuideTab::messages && !IsRectEmpty(&detailPanel_)) {
            auto counter=hint;
            counter.left=std::max(hint.left,hint.right-p(130));
            const auto count=std::to_wstring(draftBytes_)+L" / "+std::to_wstring(online::message_limit)+L" bytes";
            label(dc,count,counter,labelFont_,size_t(draftBytes_)>online::message_limit ? RGB(255,166,134) : RGB(190,208,236),
                  DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
            hint.right=counter.left-p(8);
        }
        paint_hints(dc,hint);
    }
    present();
}

void Guide::paint_item(const DRAWITEMSTRUCT& item) {
    const bool roster=item.CtlID==list;
    if (roster && item.itemID>=shown_.friends.size()) return;
    const bool tabButton=item.CtlID>=first_tab && item.CtlID<first_tab+guide_tab_count;
    const bool active=roster ? (item.itemState&ODS_SELECTED)!=0 :
        tabButton && int(item.CtlID)==first_tab+int(tab_);
    const bool focused=(item.itemState&ODS_FOCUS)!=0,disabled=(item.itemState&ODS_DISABLED)!=0;
    const bool confirm=(item.CtlID==send || (item.CtlID==quick_quit && quitArmed_)) && !disabled;
    const bool pressed=(item.itemState&ODS_SELECTED)!=0 && !roster;
    const bool hot=!roster && int(item.CtlID)==hotItem_ && !disabled;
    const auto dc=item.hDC;
    const RECT row=item.rcItem;
    const auto tone=tabButton ? blend(tab_color(GuideTab(item.CtlID-first_tab)),accent_,90) :
                    item.CtlID==quick_quit && quitArmed_ ? RGB(255,128,104) : accent_;
    const auto p=[dpi=fontDpi_](int n){return MulDiv(n,dpi,96);};
    // Controls sit on the scene behind them, so the sky and glass show through like on the XMB.
    if (!roster && art_ && art_->width>0) {
        POINT origin{row.left,row.top};
        MapWindowPoints(item.hwndItem,hwnd_,&origin,1);
        BitBlt(dc,row.left,row.top,row.right-row.left,row.bottom-row.top,art_->scene.dc,origin.x,origin.y,SRCCOPY);
    } else flat(dc,row,roster && item.itemID%2 ? blend(field_,RGB(255,255,255),6) : field_);
    const auto band=[&](double strength) {
        // The XMB selection: a white glow that fades to the right, with fine rims above and below.
        Graphics art(dc);
        const float x=float(row.left),y=float(row.top),w=float(row.right-row.left),h=float(row.bottom-row.top);
        const auto alpha=[strength](int value){return BYTE(std::clamp(int(value*strength),0,255));};
        LinearGradientBrush glow(PointF(x-1,0),PointF(x+w+1,0),Color(alpha(78),255,255,255),Color(0,255,255,255));
        art.FillRectangle(&glow,x,y,w,h);
        LinearGradientBrush rim(PointF(x-1,0),PointF(x+w+1,0),Color(alpha(170),255,255,255),Color(0,255,255,255));
        art.FillRectangle(&rim,x,y,w,1.f);
        art.FillRectangle(&rim,x,y+h-1,w,1.f);
        SolidBrush bar(shade_of(tone,alpha(255)));
        art.FillRectangle(&bar,x,y,float(std::max(2,p(3))),h);
        // A glassy upper sheen, softly fading down and to the right.
        for (int k=0;k<6;++k) {
            const double fall=1.0-k/6.0;
            const BYTE peak=alpha(int(44*fall*fall));
            LinearGradientBrush sheen(PointF(x-1,0),PointF(x+w+1,0),Color(peak,255,255,255),Color(0,255,255,255));
            art.FillRectangle(&sheen,x,y+h*.5f/6*k,w,h*.5f/6+.5f);
        }
        if (strength>=1.0 && requestedRate_) {
            // The same drifting light as the XMB home's selected row.
            const double cycle=std::fmod(animationSeconds_*.42+double(item.CtlID%7)*.31,2.4);
            if (cycle<1.4) {
                const float centre=x+w*float(cycle/1.4)*1.2f-w*.1f,half=std::max(float(p(30)),w*.16f);
                LinearGradientBrush sweep(PointF(centre-half,0),PointF(centre+half,0),Color(0,255,255,255),Color(0,255,255,255));
                Color stops[]{Color(0,255,255,255),Color(alpha(int(60*(1.0-cycle/1.4*.6))),255,255,255),Color(0,255,255,255)};
                REAL at[]{0.f,.5f,1.f};
                sweep.SetInterpolationColors(stops,at,3);
                art.SetClip(RectF(x,y,w,h));
                art.FillRectangle(&sweep,centre-half,y,half*2,h);
                art.ResetClip();
            }
        }
    };
    RECT textRect{row.left+p(9),row.top,row.right-p(8),row.bottom};
    const auto textColor=disabled ? RGB(140,154,180) : ink;
    if (roster) {
        if (active || focused) band(active ? 1.0 : .55);
        const auto &[id,text]=shown_.friends[item.itemID];
        const auto split=text.find(L"  ");
        const auto name=std::wstring_view(text).substr(0,split);
        const COLORREF swatches[]{RGB(166,194,255),RGB(123,222,190),RGB(235,179,126),RGB(206,172,250),RGB(250,148,160)};
        const auto avatarTone=swatches[id.empty() ? 0 : unsigned(id.front())%std::size(swatches)];
        const int size=p(29),top=row.top+(row.bottom-row.top-size)/2;
        const RECT avatar{row.left+p(10),top,row.left+p(10)+size,top+size};
        {
            Graphics art(dc);
            art.SetSmoothingMode(SmoothingModeAntiAlias);
            SolidBrush avatarFace(shade(blend(field_,avatarTone,80)));
            art.FillEllipse(&avatarFace,avatar.left,avatar.top,size,size);
            Pen ring(shade(blend(field_,avatarTone,160)),1.f);
            art.DrawEllipse(&ring,avatar.left+.5f,avatar.top+.5f,size-1.f,size-1.f);
        }
        if (!portrait_ || !portrait_(dc,{avatar.left+1,avatar.top+1,avatar.right-1,avatar.bottom-1},id)) {
            const auto letter=name.empty() ? L"?" : name.substr(0,1);
            label(dc,letter,avatar,labelFont_,avatarTone,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
        }
        textRect.left=avatar.right+p(9);
        RECT nameRect=textRect;
        nameRect.bottom=split==text.npos ? row.bottom : (row.top+row.bottom)/2+2;
        label(dc,name,nameRect,labelFont_,ink,DT_SINGLELINE|DT_VCENTER);
        if (split!=text.npos) {
            textRect.top=nameRect.bottom-1;
            auto detail=std::wstring_view(text).substr(split+2);
            if (detail.rfind(L"· ",0)==0) detail.remove_prefix(2);
            label(dc,detail,textRect,font_,RGB(184,204,234),DT_SINGLELINE);
        }
        paint_rail(dc,row);
        return;
    }
    wchar_t text[96]{};
    GetWindowTextW(item.hwndItem,text,int(std::size(text)));
    if (tabButton) {
        if (active || focused || pressed || hot) band(pressed ? 1.2 : active ? 1.0 : focused ? .5 : .32);
        const auto tab=GuideTab(item.CtlID-first_tab);
        const int icon=p(16);
        textRect.left+=p(4);
        if (verticalNavigation_ || row.right-row.left>=p(109)) {
            Graphics art(dc);
            art.SetSmoothingMode(SmoothingModeAntiAlias);
            guide_icon(art,tab,float(textRect.left),float((row.top+row.bottom-icon)/2),float(icon),active ? RGB(255,255,255) : tone);
            textRect.left+=icon+p(8);
        } else if (tab==GuideTab::achievements) lstrcpyW(text,L"Trophies");
        if (tab==GuideTab::messages && shown_.unreadCount && row.right-row.left>=p(87)) {
            const auto badge=std::to_wstring(std::min<size_t>(shown_.unreadCount,99))+(shown_.unreadCount>99 ? L"+" : L"");
            RECT count{textRect.right-p(24),row.top+3,textRect.right,row.bottom-3};
            label(dc,badge,count,labelFont_,tone,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
            textRect.right=count.left-p(3);
        }
        label(dc,text,textRect,headingFont_ ? headingFont_ : labelFont_,active ? RGB(255,255,255) : RGB(196,212,238),
              DT_SINGLELINE|DT_VCENTER|DT_LEFT);
        return;
    }
    {
        // Buttons are rounded glass keys: quiet when idle, lit in the accent when focused or ready.
        Graphics art(dc);
        art.SetSmoothingMode(SmoothingModeAntiAlias);
        GraphicsPath shape;
        rounded(shape,float(row.left)+.5f,float(row.top)+.5f,float(row.right-row.left)-1,float(row.bottom-row.top)-1,float(p(7)));
        const int lift=pressed ? 150 : focused ? 112 : confirm ? (hot ? 128 : 96) : hot ? 64 : 0;
        if (lift) {
            LinearGradientBrush face(PointF(0,float(row.top)),PointF(0,float(row.bottom)),shade_of(blend(tone,RGB(255,255,255),40),BYTE(lift)),shade_of(tone,BYTE(lift*2/3)));
            art.FillPath(&face,&shape);
        } else {
            LinearGradientBrush face(PointF(0,float(row.top)),PointF(0,float(row.bottom)),Color(disabled ? 16 : 34,255,255,255),Color(disabled ? 8 : 14,255,255,255));
            art.FillPath(&face,&shape);
        }
        Pen rim(lift ? shade_of(blend(tone,RGB(255,255,255),90),220) : Color(disabled ? 40 : 78,235,242,255),1.f);
        art.DrawPath(&rim,&shape);
        if (!disabled && !pressed) {
            // A fine sheen along the top and light gathering on the lower lip, as on the launcher's keys.
            const float x=float(row.left),w=float(row.right-row.left),r=float(p(7));
            const auto line=[&](float ly,Color mid){
                LinearGradientBrush brush(PointF(x,0),PointF(x+w,0),Color(0,255,255,255),Color(0,255,255,255));
                Color stops[]{Color(0,mid.GetR(),mid.GetG(),mid.GetB()),mid,Color(0,mid.GetR(),mid.GetG(),mid.GetB())};
                REAL at[]{0.f,.5f,1.f};
                brush.SetInterpolationColors(stops,at,3);
                art.FillRectangle(&brush,x+r,ly,w-2*r,1.5f);
            };
            line(float(row.top)+1.f,Color(BYTE(lift ? 160 : 96),255,255,255));
            const auto lip=blend(RGB(150,196,255),tone,lift ? 200 : 60);
            line(float(row.bottom)-2.5f,shade_of(lip,BYTE(lift ? 220 : 120)));
        }
        if (focused) {
            Pen ring(Color(220,240,246,255),1.4f),bloom(Color(44,200,224,255),float(std::max(3,p(4))));
            GraphicsPath outer;
            rounded(outer,float(row.left)+1.5f,float(row.top)+1.5f,float(row.right-row.left)-3,float(row.bottom-row.top)-3,float(p(6)));
            art.DrawPath(&bloom,&outer);
            art.DrawPath(&ring,&outer);
        }
    }
    label(dc,text,textRect,confirm ? labelFont_ : font_,textColor,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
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
        self->filled_=false;
        self->fadeStarted_=0;
        self->captionHot_=self->captionDown_=caption_none;
        self->display_=nullptr;
        break;
    case WM_ERASEBKGND: return 1;
    case WM_NCCALCSIZE:
        // The client area takes the whole window. Maximized, it keeps to the work area rather than spilling
        // past the screen by the width of the hidden frame.
        if (wp) {
            if (IsZoomed(handle)) {
                auto& params=*reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                MONITORINFO area{sizeof(area)};
                if (GetMonitorInfoW(MonitorFromWindow(handle,MONITOR_DEFAULTTONEAREST),&area)) params.rgrc[0]=area.rcWork;
            }
            return 0;
        }
        break;
    case WM_NCACTIVATE:
        // Keeps the system from drawing a caption over the borderless window as it gains or loses focus.
        return DefWindowProcW(handle,message,wp,-1);
    case WM_NCLBUTTONDBLCLK:
        if (wp==HTCAPTION) {self->toggle_fill();return 0;}
        break;
    case WM_EXITSIZEMOVE:
        // Dragging the filled window away hands it back its own size on the next toggle.
        if (self->filled_) {
            RECT now{};
            GetWindowRect(handle,&now);
            MONITORINFO area{sizeof(area)};
            if (GetMonitorInfoW(MonitorFromWindow(handle,MONITOR_DEFAULTTONEAREST),&area) && !EqualRect(&now,&area.rcWork)) self->filled_=false;
        }
        break;
    case WM_NCHITTEST:
        return self->hit_test({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
    case WM_MOUSEMOVE:
        if (self->detail_mouse(message,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)})) {self->set_caption_hot(caption_none);return 0;}
        self->set_caption_hot(self->caption_at({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)}));
        break;
    case WM_MOUSEWHEEL: {
        POINT at{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ScreenToClient(handle,&at);
        if (PtInRect(&self->detailStrip_,at)) {SendMessageW(self->item(details),message,wp,lp);return 0;}
        break;
    }
    case WM_MOUSELEAVE:
        self->detail_mouse(message,{});
        self->captionDown_=caption_none;
        self->set_caption_hot(caption_none);
        break;
    case WM_LBUTTONDOWN:
        if (self->detail_mouse(message,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)})) return 0;
        if (const auto which=self->caption_at({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)}); which!=caption_none) {
            self->captionDown_=which;
            SetCapture(handle);
            auto area=self->caption_button(which);
            InflateRect(&area,MulDiv(8,window_dpi(handle),96),MulDiv(8,window_dpi(handle),96));
            InvalidateRect(handle,&area,FALSE);
            return 0;
        }
        break;
    case WM_LBUTTONUP:
        if (self->detail_mouse(message,{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)})) return 0;
        if (self->captionDown_!=caption_none) {
            const auto which=self->captionDown_;
            self->captionDown_=caption_none;
            if (GetCapture()==handle) ReleaseCapture();
            const bool inside=self->caption_at({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)})==which;
            self->set_caption_hot(inside ? which : caption_none);
            auto area=self->caption_button(which);
            InflateRect(&area,MulDiv(8,window_dpi(handle),96),MulDiv(8,window_dpi(handle),96));
            InvalidateRect(handle,&area,FALSE);
            if (inside && which==caption_close) {self->close();return 0;}
            if (inside && which==caption_size) self->toggle_fill();
            return 0;
        }
        break;
    case WM_TIMER:
        if (wp==fade_timer) {self->fade_step();return 0;}
        if (wp==quit_timer) {self->arm_quit(false);return 0;}
        if (wp==clock_timer) {
            const auto area=self->clock_area();
            InvalidateRect(handle,&area,FALSE);
            return 0;
        }
        break;
    case WM_CAPTURECHANGED:
        if (self->detailGrab_>=0) {self->detailGrab_=-1;InvalidateRect(handle,&self->detailStrip_,FALSE);}
        break;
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
        else if (id==quick_shot && event==BN_CLICKED) self->action_(GuideAction::quick_screenshot,self->tab_,{},L"");
        else if (id==quick_launcher && event==BN_CLICKED) self->action_(GuideAction::quick_launcher,self->tab_,{},L"");
        else if (id==quick_quit && event==BN_CLICKED) {
            // Quitting ends the fight, so the key asks for a second press within four seconds.
            if (!self->quitArmed_) self->arm_quit(true);
            else {
                self->arm_quit(false);
                self->action_(GuideAction::quick_quit,self->tab_,{},L"");
            }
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
        if (!self->fieldBrush_) self->apply_field();
        const bool input=message==WM_CTLCOLOREDIT && (HWND(lp)==self->item(search) || HWND(lp)==self->item(compose));
        SetBkColor(dc, input ? self->input_ : self->field_);
        SetBkMode(dc, OPAQUE);
        return LRESULT(input ? self->inputBrush_ : self->fieldBrush_);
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
