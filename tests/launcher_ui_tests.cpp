// SPDX-License-Identifier: GPL-3.0-only
#include "launcher/settings.h"
#include "launcher/layout.h"
#include "launcher/version.h"
#include "launcher/window.h"
#include "launcher/update.h"
#include "mods/mod_library.h"
#include "speedrun_images.h"
#include "speedrun_items.h"
#include "online.h"
#include "profile_choices.h"
#include "split_image_test_data.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "launcher/guide.h"
#include "launcher/controller_keyboard.h"
#include "win32_test_crash.h"
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <fstream>
#include <cstring>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <thread>
#include <set>
#include <cwchar>

using namespace openkai2::launcher;
namespace {
HWND found{};
std::atomic<bool> updateStarted{false}, releaseUpdate{false};
std::atomic<int> paintInterruptions{0};
std::atomic<bool> interruptNextPaint{false};
std::atomic<bool> activateDuringPaint{false};
std::atomic<HWND> paintStressWindow{nullptr};
LRESULT CALLBACK interrupt_paint(int code,WPARAM wp,LPARAM lp) {
    static thread_local bool injecting=false;
    const auto* event=reinterpret_cast<const CWPSTRUCT*>(lp);
    const auto window=paintStressWindow.load();
    if (code>=0 && !injecting && window && event->hwnd!=window &&
        GetAncestor(event->hwnd,GA_ROOT)==window &&
        GetPropW(window,L"OpenKai2.Painting") &&
        (activateDuringPaint.load() || interruptNextPaint.exchange(false))) {
        injecting=true;
        if (activateDuringPaint.exchange(false)) {
            SendMessageW(window,WM_NCACTIVATE,FALSE,0);
            SendMessageW(window,WM_ACTIVATEAPP,FALSE,0);
            SendMessageW(window,WM_ACTIVATEAPP,TRUE,0);
            SendMessageW(window,WM_NCACTIVATE,TRUE,0);
            SendMessageW(GetDlgItem(window,141),CB_SHOWDROPDOWN,TRUE,0);
            injecting=false;
            return CallNextHookEx(nullptr,code,wp,lp);
        }
        const int step=paintInterruptions.fetch_add(1);
        // Interrupt the canvas at a real native-control call, as a sent resize,
        // navigation or monitor-DPI message can do on Windows.
        SetWindowPos(window,nullptr,0,0,step%2 ? 1440 : 960,step%2 ? 960 : 600,
                     SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
        RECT proposed{};GetWindowRect(window,&proposed);
        SendMessageW(window,WM_DPICHANGED,MAKEWPARAM(96,96),reinterpret_cast<LPARAM>(&proposed));
        proposed={}; // The deferred DPI message must have copied its temporary RECT.
        const int page=step%2 ? 106 : 103;
        SendMessageW(window,WM_COMMAND,MAKEWPARAM(page,BN_CLICKED),LPARAM(GetDlgItem(window,page)));
        SendMessageW(window,WM_VSCROLL,SB_BOTTOM,0);
        InvalidateRect(window,nullptr,FALSE);
        SendMessageW(window,WM_PAINT,0,0);
        injecting=false;
    }
    return CallNextHookEx(nullptr,code,wp,lp);
}
BOOL CALLBACK find_launcher(HWND w, LPARAM) {
    DWORD pid=0;GetWindowThreadProcessId(w,&pid);
    wchar_t type[100]{};GetClassNameW(w,type,100);
    if(pid==GetCurrentProcessId() && std::wstring(type)==L"OpenKai2.Launcher") {found=w;return FALSE;}
    return TRUE;
}
BOOL page_scroll(HWND window, SCROLLINFO &scroll) {
    scroll.nMin=0;
    scroll.nPos=int(reinterpret_cast<intptr_t>(GetPropW(window,L"OpenKai2.ScrollPos")));
    scroll.nMax=int(reinterpret_cast<intptr_t>(GetPropW(window,L"OpenKai2.ScrollMax")));
    scroll.nPage=UINT(reinterpret_cast<intptr_t>(GetPropW(window,L"OpenKai2.ScrollPage")));
    scroll.nTrackPos=scroll.nPos;
    return TRUE;
}
void require(bool condition,const char *message) {
    if(!condition)throw std::runtime_error(message);
}
RECT visible_bounds(HWND window, HWND control) {
    RECT bounds{};
    GetWindowRect(control,&bounds);
    MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&bounds),2);
    const auto region=CreateRectRgn(0,0,0,0);
    if(GetWindowRgn(control,region)!=ERROR) {
        RECT clipped{};
        const auto kind=GetRgnBox(region,&clipped);
        DeleteObject(region);
        if(kind==ERROR || kind==NULLREGION)return {};
        OffsetRect(&clipped,bounds.left,bounds.top);
        IntersectRect(&bounds,&bounds,&clipped);
    } else DeleteObject(region);
    return bounds;
}
std::vector<uint32_t> window_pixels(HWND window,const RECT& area) {
    const int width=area.right-area.left,height=area.bottom-area.top;
    const auto target=GetDC(window);
    const auto copy=CreateCompatibleDC(target);
    BITMAPINFO info{};
    info.bmiHeader.biSize=sizeof(info.bmiHeader);
    info.bmiHeader.biWidth=width;
    info.bmiHeader.biHeight=-height;
    info.bmiHeader.biPlanes=1;
    info.bmiHeader.biBitCount=32;
    void* bits=nullptr;
    const auto bitmap=CreateDIBSection(target,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    std::vector<uint32_t> result;
    if (bitmap && copy) {
        const auto previous=SelectObject(copy,bitmap);
        if (BitBlt(copy,0,0,width,height,target,area.left,area.top,SRCCOPY)) {
            GdiFlush();
            const auto first=static_cast<const uint32_t*>(bits);
            result.assign(first,first+size_t(width)*height);
        }
        SelectObject(copy,previous);
    }
    if (bitmap) DeleteObject(bitmap);
    if (copy) DeleteDC(copy);
    ReleaseDC(window,target);
    return result;
}
HWND wait_launcher() {
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    while(std::chrono::steady_clock::now()<deadline) {
        EnumWindows(find_launcher,0);
        if(found && IsWindowVisible(found) && GetDlgItem(found,149)) {
            const auto user=GetModuleHandleW(L"user32.dll");
            const auto windowContext=reinterpret_cast<HANDLE(WINAPI*)(HWND)>(GetProcAddress(user,"GetWindowDpiAwarenessContext"));
            const auto threadContext=reinterpret_cast<HANDLE(WINAPI*)(HANDLE)>(GetProcAddress(user,"SetThreadDpiAwarenessContext"));
            if(windowContext && threadContext)threadContext(windowContext(found));
            return found;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    throw std::runtime_error("Launcher window did not become ready");
}
void write_test_clipboard(HWND owner,const std::wstring& value) {
    require(OpenClipboard(owner),"Could not open the clipboard");
    EmptyClipboard();
    const size_t bytes=(value.size()+1)*sizeof(wchar_t);
    const auto clipboard=GlobalAlloc(GMEM_MOVEABLE,bytes);
    const auto payload=clipboard ? GlobalLock(clipboard) : nullptr;
    if (payload) {
        std::memcpy(payload,value.c_str(),bytes);
        GlobalUnlock(clipboard);
    }
    const bool copied=payload && SetClipboardData(CF_UNICODETEXT,clipboard);
    if (clipboard && !copied) GlobalFree(clipboard);
    CloseClipboard();
    require(copied,"Could not write the test clipboard");
}
void click(HWND w,int id) {
    require(GetDlgItem(w,id)!=nullptr,"Missing launcher action");
    SendMessageW(GetDlgItem(w,id),BM_CLICK,0,0);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
    while (GetPropW(w,L"OpenKai2.PendingUi") && std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    require(!GetPropW(w,L"OpenKai2.PendingUi"),"A launcher action remained queued after painting");
}
void reveal_control(HWND control) {
    const auto window = GetAncestor(control,GA_ROOT);
    const auto dpiForWindow = reinterpret_cast<UINT(WINAPI *)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
    const int dpi = dpiForWindow ? int(dpiForWindow(window)) : 96;
    for (int attempt=0;attempt<100;++attempt) {
        RECT bounds{},client{};GetWindowRect(control,&bounds);GetClientRect(window,&client);
        MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&bounds),2);
        if (IsWindowVisible(control) && bounds.top>=MulDiv(76,dpi,96) && bounds.bottom<=client.bottom-MulDiv(116,dpi,96)) return;
        const WPARAM direction = bounds.top<MulDiv(76,dpi,96) ? SB_LINEUP : SB_LINEDOWN;
        SCROLLINFO before{sizeof(before),SIF_POS},after{sizeof(after),SIF_POS};
        page_scroll(window,before);SendMessageW(window,WM_VSCROLL,direction,0);page_scroll(window,after);
        if(before.nPos==after.nPos) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    RECT bounds{},client{};GetWindowRect(control,&bounds);GetClientRect(window,&client);
    MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&bounds),2);
    SCROLLINFO scroll{sizeof(scroll),SIF_ALL};page_scroll(window,scroll);
    throw std::runtime_error("Cannot scroll to control "+std::to_string(GetDlgCtrlID(control))+
        " visible="+std::to_string(IsWindowVisible(control))+" client="+std::to_string(client.right)+","+std::to_string(client.bottom)+
        " bounds="+std::to_string(bounds.left)+","+std::to_string(bounds.top)+","+std::to_string(bounds.right)+","+std::to_string(bounds.bottom)+
        " scroll="+std::to_string(scroll.nPos)+" range="+std::to_string(scroll.nMax));
}
POINT control_center(HWND window,int id) {
    const auto bounds=visible_bounds(window,GetDlgItem(window,id));
    require(bounds.right>bounds.left && bounds.bottom>bounds.top,"Wheel target is not visible");
    POINT point{(bounds.left+bounds.right)/2,(bounds.top+bounds.bottom)/2};
    ClientToScreen(window,&point);
    require(SetCursorPos(point.x,point.y)!=FALSE,"Cannot position the wheel over a page control");
    return point;
}
void wheel_over(HWND window,int id,short delta) {
    const auto point=control_center(window,id);
    SendMessageW(window,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(delta)),MAKELPARAM(point.x,point.y));
}
void key_press(WORD code,WORD modifier=0,WORD secondModifier=0) {
    INPUT events[6]{};
    int count=0;
    const auto key=[&](WORD pressed,DWORD flags) {
        if (!pressed) return;
        auto& event=events[count++];
        event.type=INPUT_KEYBOARD;
        event.ki.wVk=pressed;
        event.ki.dwFlags=flags;
    };
    key(modifier,0);
    key(secondModifier,0);
    key(code,0);
    key(code,KEYEVENTF_KEYUP);
    key(secondModifier,KEYEVENTF_KEYUP);
    key(modifier,KEYEVENTF_KEYUP);
    require(SendInput(count,events,sizeof(INPUT))==UINT(count),"Cannot submit native keyboard input");
}
void drop_file(HWND window,const std::filesystem::path& file) {
    const auto path=file.wstring();
    const size_t bytes=sizeof(DROPFILES)+(path.size()+2)*sizeof(wchar_t);
    auto memory=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,bytes);
    require(memory!=nullptr,"Cannot allocate a file drop");
    auto data=static_cast<unsigned char*>(GlobalLock(memory));
    require(data!=nullptr,"Cannot prepare a file drop");
    auto drop=reinterpret_cast<DROPFILES*>(data);drop->pFiles=sizeof(DROPFILES);drop->fWide=TRUE;
    std::memcpy(data+sizeof(DROPFILES),path.c_str(),(path.size()+1)*sizeof(wchar_t));
    GlobalUnlock(memory);
    SendMessageW(window,WM_DROPFILES,reinterpret_cast<WPARAM>(memory),0);
}
HWND image_picker(const wchar_t* title) {
    std::pair<const wchar_t*,HWND> picker{title,nullptr};
    EnumWindows([](HWND candidate,LPARAM result)->BOOL {
        DWORD pid{};GetWindowThreadProcessId(candidate,&pid);
        wchar_t title[128]{};GetWindowTextW(candidate,title,128);
        if(pid==GetCurrentProcessId() && std::wstring(title)==reinterpret_cast<std::pair<const wchar_t*,HWND>*>(result)->first && IsWindowVisible(candidate)) {
            reinterpret_cast<std::pair<const wchar_t*,HWND>*>(result)->second=candidate;return FALSE;
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&picker));
    return picker.second;
}
void choose_image(HWND window,const std::filesystem::path& path,int action=1022,const wchar_t* title=L"Choose a split image") {
    require(IsWindowEnabled(GetDlgItem(window,action)),"Choose image is disabled for an active category");
    PostMessageW(GetDlgItem(window,action),BM_CLICK,0,0);
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    HWND picker{};
    while(!(picker=image_picker(title)) && std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(picker!=nullptr,"Choose image did not open the native file picker");
    struct ClosePicker {
        HWND window;
        ~ClosePicker(){if(IsWindow(window))PostMessageW(window,WM_CLOSE,0,0);}
    } closePicker{picker};
    if(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"wine_get_version")) {
        // This portable Wine environment has no working shell file browser.
        // Native Windows runs exercise file selection; Wine checks opening and cancellation.
        PostMessageW(picker,WM_CLOSE,0,0);
        while(image_picker(title) && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        require(!image_picker(title),"The image picker could not be cancelled");
        SendMessageW(window,WM_NULL,0,0);
        std::cout<<"Wine shell: checked picker opening/cancellation; importing through file drop.\n";
        drop_file(window,path);
        return;
    }
    SetForegroundWindow(picker);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    key_press('N',VK_MENU);
    key_press('A',VK_CONTROL);
    // Alt+N focuses File name in both the modern and fallback Windows pickers.
    std::vector<INPUT> input;
    for(wchar_t ch:path.wstring()) {
        INPUT down{};down.type=INPUT_KEYBOARD;down.ki.wScan=ch;down.ki.dwFlags=KEYEVENTF_UNICODE;
        input.push_back(down);down.ki.dwFlags|=KEYEVENTF_KEYUP;input.push_back(down);
    }
    require(SendInput(UINT(input.size()),input.data(),sizeof(INPUT))==input.size(),"Cannot enter an image path");
    // Wait for queued keyboard input before activating the dialog's Open action.
    const auto expected=path.wstring();
    bool entered=false;
    while(!entered && std::chrono::steady_clock::now()<deadline) {
        std::pair<const std::wstring*,bool> state{&expected,false};
        EnumChildWindows(picker,[](HWND child,LPARAM value)->BOOL {
            auto& state=*reinterpret_cast<std::pair<const std::wstring*,bool>*>(value);
            wchar_t cls[32]{},text[32768]{};GetClassNameW(child,cls,32);
            if(_wcsicmp(cls,L"Edit")==0) {
                GetWindowTextW(child,text,32768);
                if(text==*state.first)state.second=true;
            }
            return TRUE;
        },reinterpret_cast<LPARAM>(&state));
        entered=state.second;
        if(!entered)std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    require(entered,"The image path did not reach the file-name field");
    HWND open{};
    EnumChildWindows(picker,[](HWND child,LPARAM result)->BOOL {
        wchar_t cls[32]{};GetClassNameW(child,cls,32);
        if(GetDlgCtrlID(child)==IDOK && _wcsicmp(cls,L"Button")==0) {
            *reinterpret_cast<HWND*>(result)=child;return FALSE;
        }
        return TRUE;
    },reinterpret_cast<LPARAM>(&open));
    require(open!=nullptr,"The image picker has no Open button");
    PostMessageW(open,BM_CLICK,0,0);
    while(image_picker(title) && std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    if(image_picker(title)) {
        PostMessageW(picker,WM_CLOSE,0,0);
        throw std::runtime_error("The native image picker did not accept the selected file");
    }
    // Wait for the UI thread to finish importing after the modal dialog closes.
    SendMessageW(window,WM_NULL,0,0);
}
void mouse_click(HWND control, int x, int y) {
    POINT point{x,y}; ClientToScreen(control,&point);
    static POINT previous{-10000,-10000};
    static auto last=std::chrono::steady_clock::now()-std::chrono::seconds(2);
    const auto interval=std::chrono::milliseconds(GetDoubleClickTime()+20);
    if(std::abs(point.x-previous.x)<=GetSystemMetrics(SM_CXDOUBLECLK) &&
       std::abs(point.y-previous.y)<=GetSystemMetrics(SM_CYDOUBLECLK)) {
        const auto elapsed=std::chrono::steady_clock::now()-last;
        if(elapsed<interval)std::this_thread::sleep_for(interval-elapsed);
    }
    previous=point;last=std::chrono::steady_clock::now();
    require(SetCursorPos(point.x,point.y)!=FALSE,"Cannot position native input");
    INPUT input[2]{};
    input[0].type=INPUT_MOUSE;input[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;
    input[1].type=INPUT_MOUSE;input[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;
    require(SendInput(2,input,sizeof(INPUT))==2,"Cannot submit native mouse input");
}
void open_dropdown(HWND combo) {
    const auto window=GetAncestor(combo,GA_ROOT);
    const auto settle=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while (GetPropW(window,L"OpenKai2.Gliding") && std::chrono::steady_clock::now()<settle)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(!GetPropW(window,L"OpenKai2.Gliding"),"Settings did not settle before opening a dropdown");
    reveal_control(combo);
    SetForegroundWindow(GetAncestor(combo,GA_ROOT));
    POINT point{};
    for (int attempt=0;attempt<5 && !SendMessageW(combo,CB_GETDROPPEDSTATE,0,0);++attempt) {
        SendMessageW(window,WM_NULL,0,0);
        const RECT visible=visible_bounds(window,combo);
        point={visible.right-10,(visible.top+visible.bottom)/2};
        ClientToScreen(window,&point);
        if (WindowFromPoint(point)==combo && GetForegroundWindow()==window) {
            auto click=point;
            ScreenToClient(combo,&click);
            mouse_click(combo,click.x,click.y);
        }
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(600);
        while (!SendMessageW(combo,CB_GETDROPPEDSTATE,0,0) && std::chrono::steady_clock::now()<deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if(!SendMessageW(combo,CB_GETDROPPEDSTATE,0,0)) {
        HWND under=WindowFromPoint(point);
        wchar_t type[64]{};GetClassNameW(under,type,64);
        std::string open;
        for(int id=100;id<260;++id){HWND c=GetDlgItem(GetAncestor(combo,GA_ROOT),id);if(c&&SendMessageW(c,CB_GETDROPPEDSTATE,0,0))open+=" "+std::to_string(id);}
        RECT r{};GetWindowRect(combo,&r);
        GUITHREADINFO gui{sizeof(gui)};GetGUIThreadInfo(GetWindowThreadProcessId(combo,nullptr),&gui);
        std::cerr<<"[ui:test] dropdown focus="<<GetDlgCtrlID(gui.hwndFocus)<<" capture="<<GetDlgCtrlID(gui.hwndCapture)
                 <<" active="<<(gui.hwndActive==GetAncestor(combo,GA_ROOT))<<" flags="<<gui.flags
                 <<" left_down="<<bool(GetAsyncKeyState(VK_LBUTTON)&0x8000)<<"\n";
        throw std::runtime_error("Dropdown did not open: "+std::to_string(GetDlgCtrlID(combo))+" under="+std::to_string(GetDlgCtrlID(under))+
            " class="+std::string(type,type+wcslen(type))+" open="+open+" visible="+std::to_string(IsWindowVisible(combo))+
            " rect="+std::to_string(r.left)+","+std::to_string(r.top)+","+std::to_string(r.right)+","+std::to_string(r.bottom));
    }
    COMBOBOXINFO info{};info.cbSize=sizeof(info);
    require(GetComboBoxInfo(combo,&info)!=FALSE,"Cannot inspect dropdown");
    RECT list{};GetClientRect(info.hwndList,&list);
    const auto count=SendMessageW(combo,CB_GETCOUNT,0,0);
    const auto item=SendMessageW(combo,CB_GETITEMHEIGHT,0,0);
    if(list.bottom-list.top<std::min<LRESULT>(count,6)*item)
        throw std::runtime_error("Dropdown popup is too short: control="+std::to_string(GetDlgCtrlID(combo))+
            " height="+std::to_string(list.bottom-list.top)+" item="+std::to_string(item));
}
void mouse_choice(HWND combo,int index) {
    open_dropdown(combo);
    COMBOBOXINFO info{};info.cbSize=sizeof(info);
    require(GetComboBoxInfo(combo,&info)!=FALSE,"Cannot inspect dropdown list");
    const auto row=SendMessageW(combo,CB_GETITEMHEIGHT,0,0);
    const auto top=SendMessageW(info.hwndList,LB_GETTOPINDEX,0,0);
    mouse_click(info.hwndList,16,int((index-top)*row+row/2));
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(SendMessageW(combo,CB_GETDROPPEDSTATE,0,0) &&
          std::chrono::steady_clock::now()<deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    const auto actual=SendMessageW(combo,CB_GETCURSEL,0,0);
    if(actual!=index)throw std::runtime_error("Native mouse selection: control="+
        std::to_string(GetDlgCtrlID(combo))+" expected="+std::to_string(index)+
        " actual="+std::to_string(actual));
}
template<class Predicate> void wait_until(Predicate ready, const char *failure, std::chrono::seconds timeout=std::chrono::seconds(10)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (!ready()) {
        if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error(failure);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}
void keyboard_choice(HWND combo,int index,int after=-1) {
    open_dropdown(combo);
    key_press(VK_HOME);
    wait_until([&]{return SendMessageW(combo,CB_GETCURSEL,0,0)==0;},"Home did not select the first option");
    for(int i=0;i<index;++i) {
        key_press(VK_DOWN);
        wait_until([&]{return SendMessageW(combo,CB_GETCURSEL,0,0)==i+1;},"Arrow did not select the next option");
    }
    if (!SendMessageW(combo,CB_GETDROPPEDSTATE,0,0))
        throw std::runtime_error("Changing a setting closed the dropdown before confirmation: control="+
            std::to_string(GetDlgCtrlID(combo))+" selection="+std::to_string(index));
    key_press(VK_RETURN);
    wait_until([&]{return !SendMessageW(combo,CB_GETDROPPEDSTATE,0,0);},"Confirm did not close the popup");
    const auto actual=SendMessageW(combo,CB_GETCURSEL,0,0);
    const int expected=after>=0 ? after : index;
    if(actual!=expected)throw std::runtime_error("Native keyboard selection: control="+
        std::to_string(GetDlgCtrlID(combo))+" expected="+std::to_string(expected)+
        " actual="+std::to_string(actual));
}
LRESULT CALLBACK focus_target_procedure(HWND window,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_APP+1) {AllowSetForegroundWindow(DWORD(wp));return 0;}
    if(message==WM_DESTROY) {PostQuitMessage(0);return 0;}
    return DefWindowProcW(window,message,wp,lp);
}
int run_focus_target() {
    WNDCLASSW type{};type.lpfnWndProc=focus_target_procedure;type.hInstance=GetModuleHandleW(nullptr);
    type.lpszClassName=L"OpenKai2.TestFocus";type.hbrBackground=HBRUSH(COLOR_WINDOW+1);
    RegisterClassW(&type);
    auto window=CreateWindowW(type.lpszClassName,L"Launcher focus test",WS_OVERLAPPEDWINDOW,
        20,20,520,260,nullptr,nullptr,type.hInstance,nullptr);
    if(!window)return 2;
    ShowWindow(window,SW_SHOW);SetForegroundWindow(window);
    MSG message{};while(GetMessageW(&message,nullptr,0,0)>0){TranslateMessage(&message);DispatchMessageW(&message);}
    return 0;
}
struct FocusTarget {
    PROCESS_INFORMATION process{};
    HWND window{};
    FocusTarget() {
        wchar_t executable[32768]{};GetModuleFileNameW(nullptr,executable,32768);
        auto command=quote_argument(executable)+L" --focus-target";
        STARTUPINFOW startup{};startup.cb=sizeof(startup);
        require(CreateProcessW(executable,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                              nullptr,nullptr,&startup,&process)!=FALSE,"Cannot start the focus test window");
        try {
            wait_until([&]{window=FindWindowW(L"OpenKai2.TestFocus",nullptr);DWORD pid=0;
                if(window)GetWindowThreadProcessId(window,&pid);return window && pid==process.dwProcessId;},
                "Focus test window did not open");
        } catch(...) {TerminateProcess(process.hProcess,2);CloseHandle(process.hThread);CloseHandle(process.hProcess);throw;}
    }
    void away() {
        SetForegroundWindow(window);
        wait_until([&]{return GetForegroundWindow()==window;},"Cannot switch away from the launcher");
    }
    void back(HWND launcher) {
        SendMessageW(window,WM_APP+1,GetCurrentProcessId(),0);
        SetForegroundWindow(launcher);
        wait_until([&]{return GetForegroundWindow()==launcher;},"Cannot return to the launcher");
        // Focus can change before the test window is restacked on a headless desktop.
        SetWindowPos(launcher,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
        SendMessageW(launcher,WM_NULL,0,0);
    }
    ~FocusTarget() {
        if(window)PostMessageW(window,WM_CLOSE,0,0);
        if(WaitForSingleObject(process.hProcess,3000)==WAIT_TIMEOUT)TerminateProcess(process.hProcess,2);
        CloseHandle(process.hThread);CloseHandle(process.hProcess);
    }
};
void check_shell_alignment(HWND launcher) {
    const auto dpiForWindow=reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
    const int dpi=dpiForWindow?int(dpiForWindow(launcher)):96;
    RECT client{},field{};GetClientRect(launcher,&client);GetWindowRect(GetDlgItem(launcher,1210),&field);
    MapWindowPoints(nullptr,launcher,reinterpret_cast<POINT*>(&field),2);
    require(std::abs(field.right-(client.right-MulDiv(36,dpi,96)))<=1,
            "Scrollbar changes left the launcher header at a stale width");
}
}
namespace openkai2::launcher {
std::optional<UpdateRelease> check_for_updates(bool) {
    updateStarted = true;
    while (!releaseUpdate.load()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    return {};
}
StagedUpdate stage_update(const UpdateRelease &, const std::function<void(const std::string &)> &) {
    throw std::runtime_error("UI test unexpectedly tried to download an update");
}
void apply_update(const StagedUpdate &) {
    throw std::runtime_error("UI test unexpectedly tried to install an update");
}
}
int main(int argc,char** argv) {
    if(argc==2 && std::string(argv[1])=="--focus-target")return run_focus_target();
    enable_test_crash_trace();
    try {
        const auto root=std::filesystem::temp_directory_path()/
            (L"OpenKai2 UI "+std::to_wstring(GetCurrentProcessId()));
        std::filesystem::create_directories(root);
        struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove_all(path,ec);}} cleanup{root};
        require(SetEnvironmentVariableW(L"LOCALAPPDATA",root.c_str())!=FALSE,"Cannot isolate settings");
        require(SetEnvironmentVariableW(L"OPENKAI2_SKIP_SIGN_IN",L"1")!=FALSE,"Cannot skip sign-in");
        if (argc==2 && std::string(argv[1])=="--controller-keyboard") {
            auto edit=CreateWindowExW(0,L"EDIT",L"",WS_POPUP|WS_VISIBLE,40,40,260,30,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            require(edit!=nullptr,"Controller text field did not open");
            SetFocus(edit);
            ControllerKeyboard keyboard;
            require(keyboard.open(edit,HFONT(GetStockObject(DEFAULT_GUI_FONT))),"Controller keyboard did not open");
            keyboard.type();
            keyboard.changePage();
            keyboard.move(1,0);
            keyboard.type();
            wchar_t result[8]{};
            GetWindowTextW(edit,result,8);
            require(std::wstring(result)==L"qW","Controller keyboard lost its selection or case");
            keyboard.erase();
            GetWindowTextW(edit,result,8);
            require(std::wstring(result)==L"q","Controller backspace did not edit the target");
            keyboard.close();
            DestroyWindow(edit);
            std::cout<<"Controller keyboard typing, case and deletion passed.\n";
            return 0;
        }
        if (argc==2 && std::string(argv[1])=="--game-guide") {
            Settings settings;
            settings.autoUpdates=false;
            settings.onlineLobby="127.0.0.1:9";
            create_first_profile(settings,"Guide Tester");
            write_settings(settings_path(),settings);
            std::exception_ptr failure;
            std::thread driver([&] {
                HWND launcher{}, game{};
                try {
                    wait_until([&]{launcher=FindWindowW(L"OpenKai2.Launcher",nullptr);return launcher!=nullptr;},"Guide host did not start");
                    require(!IsWindowVisible(launcher),"Direct play showed the background launcher");
                    game=CreateWindowExW(0,L"STATIC",L"OpenKai2 test game",WS_OVERLAPPEDWINDOW,100,100,640,440,
                                        nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
                    require(game!=nullptr,"Could not create the game window fixture");
                    SetPropW(game,L"OpenKai2.GameMode",reinterpret_cast<HANDLE>(4));
                    ShowWindow(game,SW_SHOW);
                    SetForegroundWindow(game);
                    if (GetForegroundWindow()!=game) {
                        // Hosted Windows desktops can reserve foreground activation for user input.
                        POINT previous{},point{30,30};
                        GetCursorPos(&previous);
                        ClientToScreen(game,&point);
                        SetCursorPos(point.x,point.y);
                        INPUT click[2]{};
                        click[0].type=click[1].type=INPUT_MOUSE;
                        click[0].mi.dwFlags=MOUSEEVENTF_LEFTDOWN;
                        click[1].mi.dwFlags=MOUSEEVENTF_LEFTUP;
                        require(SendInput(2,click,sizeof(INPUT))==2,"Could not activate the test game with a click");
                        wait_until([&] {
                            MSG input;
                            while (PeekMessageW(&input,game,0,0,PM_REMOVE)) {
                                TranslateMessage(&input);
                                DispatchMessageW(&input);
                            }
                            return GetForegroundWindow()==game;
                        },"The game window did not receive focus");
                        SetCursorPos(previous.x,previous.y);
                    }
                    PostMessageW(launcher,WM_HOTKEY,40,0);
                    HWND guide{};
                    wait_until([&]{guide=FindWindowW(L"OpenKai2.Guide",nullptr);return IsWindowVisible(guide);},"In-game shortcut did not show the Guide");
                    require((GetWindowLongPtrW(guide,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0,"Game Guide was not layered over the game");
                    SendMessageW(guide,WM_COMMAND,MAKEWPARAM(104,BN_CLICKED),0);
                    wait_until([&]{return IsWindowVisible(GetDlgItem(guide,117)) && !IsWindowVisible(GetDlgItem(guide,112));},
                            "Players should show a directory search without a message composer");
                    SendMessageW(guide,WM_COMMAND,MAKEWPARAM(103,BN_CLICKED),0);
                    const auto trophyText=[&] {
                        const auto view=GetDlgItem(guide,111);
                        std::wstring text(size_t(GetWindowTextLengthW(view))+1,L'\0');
                        text.resize(GetWindowTextW(view,text.data(),int(text.size())));
                        return text;
                    };
                    wait_until([&]{
                        const auto text=trophyText();
                        return text.find(L"Budokai 3 trophies")!=text.npos && text.find(L"Ready to Train")!=text.npos;
                    },"The Guide did not show the running game's trophies");
                    require(IsWindowVisible(GetDlgItem(guide,117)),"In-game achievements did not offer search");
                    SetWindowTextW(GetDlgItem(guide,117),L"ready train");
                    wait_until([&]{
                        const auto text=trophyText();
                        return text.find(L"Ready to Train")!=text.npos && text.find(L"Weekly circuit")==text.npos;
                    },"Trophy search did not narrow the running game's progress");
                    SetWindowTextW(GetDlgItem(guide,117),L"");
                    SendMessageW(GetDlgItem(guide,122),BM_CLICK,0,0);
                    SendMessageW(GetDlgItem(guide,122),BM_CLICK,0,0);
                    wait_until([&]{
                        const auto text=trophyText();
                        return text.find(L"Budokai 3 trophies")!=text.npos && text.find(L"Ready to Train")==text.npos;
                    },"Completed filter included a locked trophy");
                    SendMessageW(guide,WM_COMMAND,MAKEWPARAM(100,BN_CLICKED),0);
                    SendMessageW(GetDlgItem(guide,123),BM_CLICK,0,0);
                    wchar_t popups[80]{};
                    GetWindowTextW(GetDlgItem(guide,123),popups,80);
                    require(std::wstring(popups)==L"Resume pop-ups","Guide did not pause new pop-ups");
                    SendMessageW(GetDlgItem(guide,123),BM_CLICK,0,0);
                    PostMessageW(GetDlgItem(guide,111),WM_KEYDOWN,VK_ESCAPE,1);
                    wait_until([&]{return !IsWindow(guide);},"Escape did not return from the overlay");

                    Guide transcripts;
                    unsigned requestedFps=0;
                    std::wstring history=L"First friend\r\n";
                    for (int line=0;line<80;++line)
                        history+=L"Earlier message "+std::to_wstring(line)+L"\r\n";
                    const auto showTranscripts=[&] {
                        transcripts.show(game,false,HFONT(GetStockObject(DEFAULT_GUI_FONT)),RGB(255,174,80),GuideTab::messages,
                            [&](GuideTab,const std::string& peer,const std::wstring&,unsigned) {
                                GuideView view;
                                view.title=L"Messages";
                                view.friends={{"first",L"First friend"},{"second",L"Second friend"}};
                                view.detail=peer=="first" ? history : L"Second friend\r\nHello!";
                                return view;
                            },[](GuideAction,GuideTab,const std::string&,const std::wstring&) {},
                            [&](unsigned rate) {requestedFps=rate;});
                        return FindWindowW(L"OpenKai2.Guide",nullptr);
                    };
                    auto chat=showTranscripts();
                    SendMessageW(chat,WM_ACTIVATE,WA_ACTIVE,0);
                    require(requestedFps>0 && requestedFps<=240,"Guide did not request the active monitor's frame rate");
                    SendMessageW(chat,WM_ACTIVATE,WA_INACTIVE,0);
                    require(requestedFps==0,"Guide artwork kept animating in the background");
                    const auto scrollLine=[&] {return SendMessageW(GetDlgItem(chat,111),EM_GETFIRSTVISIBLELINE,0,0);};
                    const auto transcript=GetDlgItem(chat,111);
                    SendMessageW(transcript,WM_VSCROLL,SB_TOP,0);
                    for (int step=0;step<24;++step)
                        SendMessageW(transcript,WM_VSCROLL,SB_LINEDOWN,0);
                    const auto earlier=scrollLine();
                    require(earlier>0 && earlier<65,"Could not set a reading position in the long conversation");
                    transcripts.open_conversation("second");
                    require(scrollLine()==0,"Opening a short conversation inherited the previous scroll position");
                    transcripts.open_conversation("first");
                    require(scrollLine()==earlier,"Returning to a conversation lost the reading position");
                    transcripts.close();
                    chat=showTranscripts();
                    require(scrollLine()==earlier,"Reopening the Guide lost the conversation reading position");
                    SetWindowPos(chat,nullptr,0,0,540,390,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
                    require(IsWindowVisible(GetDlgItem(chat,110)) && !IsWindowVisible(GetDlgItem(chat,111)),
                            "The narrow Guide did not start with a full-width roster");
                    transcripts.open_conversation("first");
                    require(!IsWindowVisible(GetDlgItem(chat,110)) && IsWindowVisible(GetDlgItem(chat,112)),
                            "Opening a narrow conversation did not make room for the composer");
                    SendMessageW(GetDlgItem(chat,120),BM_CLICK,0,0);
                    require(IsWindowVisible(GetDlgItem(chat,110)) && !IsWindowVisible(GetDlgItem(chat,112)),
                            "The narrow Guide could not return to its roster");
                    RECT compactBounds{};
                    GetWindowRect(chat,&compactBounds);
                    transcripts.close();
                    chat=showTranscripts();
                    RECT reopenedBounds{};
                    GetWindowRect(chat,&reopenedBounds);
                    require(EqualRect(&compactBounds,&reopenedBounds),"The desktop Guide lost its window size or position");
                    transcripts.close();
                } catch (...) {failure=std::current_exception();}
                if (game) DestroyWindow(game);
                if (launcher) PostMessageW(launcher,WM_CLOSE,0,0);
            });
            try {run_window({},GetCurrentProcessId());} catch (...) {driver.join();throw;}
            driver.join();
            if (failure) std::rethrow_exception(failure);
            std::cout<<"Hidden Guide host, in-game window layering, game-specific trophies, and Escape return passed.\n";
            return 0;
        }
        const bool friendRequestPolicyOnly=argc==2 && std::string(argv[1])=="--friend-request-policy";
        if (friendRequestPolicyOnly || (argc==2 && std::string(argv[1])=="--online-hub")) {
            namespace online=openkai2::online;
            struct LocalService {
                std::atomic<bool> stop{false};
                std::atomic<uint16_t> port{0};
                std::thread thread;
                LocalService() : thread([this] {
                    openkai2::mqtt::serve(0,stop,[this](uint16_t value){port=value;},&online::allow_service_publish);
                }) {}
                ~LocalService() {stop=true;thread.join();}
            } broker;
            wait_until([&]{return broker.port.load()!=0;},"Test lobby service did not start");
            const auto service="127.0.0.1:"+std::to_string(broker.port.load());
            const auto owner=online::make_profile(online::new_seed(),"Launcher Tester");
            const auto friendProfile=online::make_profile(online::new_seed(),"Saved Friend");
            const auto otherFriend=online::make_profile(online::new_seed(),"Second Friend");
            const auto host=online::make_profile(online::new_seed(),"Room Host");
            const auto recipient=online::make_profile(online::new_seed(),"Request Recipient");
            std::atomic<bool> receivedRequest{false};
            online::Directory hostDirectory,recipientDirectory,chatDirectory;
            std::atomic<bool> receivedChat{false};
            chatDirectory.set_message_friends({owner.id});
            chatDirectory.on_message([&](const online::DirectMessage &message) {
                receivedChat=message.peer==owner.id && message.text=="See you at seven.";
            });
            online::Listing privateRoom,publicRoom;
            recipientDirectory.on_friend([&](const online::FriendMessage& message) {
                if (message.from_id==owner.id && message.kind==online::FriendKind::request)
                    receivedRequest=true;
            });
            std::string issue;
            require(hostDirectory.open(service,host,application_version,issue),"Test host could not connect");
            require(recipientDirectory.open(service,recipient,application_version,issue),"Friend request recipient could not connect");
            require(privateRoom.open(service,{online::new_id(),"Locked Arena",host.name,"127.0.0.1",application_version,9,true,false},issue),
                    "Locked room could not register");
            const auto publicRoomId=online::new_id();
            require(publicRoom.open(service,{publicRoomId,"Open Arena",host.name,"127.0.0.1",application_version,9,false,false},issue),
                    "Open room could not register");
            Settings wave;
            wave.autoUpdates=false;wave.discordPresence=false;wave.onlineLobby=service;
            wave.windowWidth=1060;wave.windowHeight=680;
            const auto secondary=online::make_profile(online::new_seed(),"Second Local Player");
            const auto taken=online::make_profile(online::new_seed(),host.name);
            wave.onlineName=owner.name;wave.onlineProfiles={owner.name,secondary.name,taken.name};
            wave.onlineKeys={openkai2::crypto::to_hex(owner.seed.data(),owner.seed.size()),
                             openkai2::crypto::to_hex(secondary.seed.data(),secondary.seed.size()),
                             openkai2::crypto::to_hex(taken.seed.data(),taken.seed.size())};
            wave.onlineFriends.push_back({owner.id,friendProfile.id,friendProfile.name});
            wave.onlineFriends.push_back({owner.id,otherFriend.id,otherFriend.name});
            wave.onlineFriends.push_back({taken.id,friendProfile.id,friendProfile.name});
            const auto blocked=online::make_profile(online::new_seed(),"Blocked profile");
            wave.blockedPlayers={{owner.id,blocked.id,blocked.name},{secondary.id,recipient.id,recipient.name}};
            if (friendRequestPolicyOnly) {
                Settings::ProfileStyle privateRequests;
                privateRequests.id=secondary.id;
                privateRequests.friendRequests=Settings::ProfileStyle::nobody;
                wave.profileStyles.push_back(privateRequests);
                privateRequests.id=owner.id;
                privateRequests.friendRequests=Settings::ProfileStyle::hide_repeats;
                wave.profileStyles.push_back(privateRequests);
            }
            write_settings(settings_path(),wave);
            std::exception_ptr failure;
            std::thread driver([&] {
                HWND window{};
                try {
                    window=wait_launcher();
                    constexpr int roomList=254,joinPassword=255,players=257;
                    constexpr int rooms=1400,people=1401,hostView=1402,peopleSearch=1403,directPassword=1405,friends=1462,friendScope=1409,popout=1463;
                    constexpr int fullProfile=1451,cardMatch=1453,cardAbout=1458,cardNext=1460,noticePlayer=1461;
                    constexpr int cardActivity=1476,copyRoom=1479;
                    const auto ctl=[&](int id){return GetDlgItem(window,id);};
                    const auto waitForUi=[&] {
                        wait_until([&]{return !GetPropW(window,L"OpenKai2.PendingUi");},"Online action stayed queued after painting");
                    };
                    const auto command=[&](int id,int note=BN_CLICKED) {
                        SendMessageW(window,WM_COMMAND,MAKEWPARAM(id,note),LPARAM(ctl(id)));
                        waitForUi();
                    };
                    if (friendRequestPolicyOnly) {
                        constexpr int acceptNotice=260, dismissNotice=261, notifications=1210;
                        const auto verifyInvite=[&](const std::string& id) {
                            require(hostDirectory.send_friend(id,online::FriendKind::request) &&
                                    hostDirectory.invite(id,publicRoomId,"f00dfeedcafe1234"),
                                    "Could not send the privacy test request and invite");
                            wait_until([&]{return IsWindowVisible(ctl(noticePlayer));},
                                       "The friend request policy also hid a match invitation");
                            wchar_t action[48]{};
                            GetWindowTextW(ctl(acceptNotice),action,int(std::size(action)));
                            require(std::wstring(action)==L"Join match","A filtered friend request was visible");
                            command(dismissNotice);
                            require(!IsWindowVisible(ctl(noticePlayer)),"A filtered request remained after dismissing the invite");
                        };
                        wait_until([&]{return hostDirectory.player(owner.id).has_value();},"The first profile did not connect");
                        command(notifications);
                        require(hostDirectory.send_friend(owner.id,online::FriendKind::request),
                                "Could not send the first friend request");
                        wait_until([&]{return IsWindowVisible(ctl(noticePlayer));},"The first friend request was hidden");
                        command(dismissNotice);
                        wait_until([&]{return !IsWindowVisible(ctl(noticePlayer));},"Declining left a request visible");
                        verifyInvite(owner.id);
                        command(1343);
                        SendMessageW(ctl(246),CB_SETCURSEL,1,0);
                        command(246,CBN_SELCHANGE);
                        wait_until([&]{return hostDirectory.player(secondary.id).has_value();},"The second profile did not connect");
                        command(notifications);
                        verifyInvite(secondary.id);
                        PostMessageW(window,WM_CLOSE,0,0);
                        return;
                    }
                    const auto scrollToActions=[&] {
                        SendMessageW(window,WM_VSCROLL,SB_BOTTOM,0);
                        waitForUi();
                    };
                    const auto selectRoom=[&](const wchar_t* name) {
                        const auto row=SendMessageW(ctl(roomList),LB_FINDSTRING,WPARAM(-1),LPARAM(name));
                        require(row>=0,"Online room is missing its name");
                        SendMessageW(ctl(roomList),LB_SETCURSEL,WPARAM(row),0);
                        command(roomList,LBN_SELCHANGE);
                    };
                    const auto card=[&]{return FindWindowExW(window,nullptr,L"OpenKai2.PlayerCard",nullptr);};
                    command(102);
                    wait_until([&] {
                        const auto list=ctl(roomList);
                        if (!IsWindowVisible(list) || SendMessageW(list,LB_GETCOUNT,0,0)!=2) return false;
                        // The first latency results can reorder the visible rooms.
                        for (int row=0;row<2;++row) {
                            wchar_t label[256]{};
                            if (SendMessageW(list,LB_GETTEXT,row,LPARAM(label))==LB_ERR ||
                                std::wcsstr(label,L"Checking...")) return false;
                        }
                        return true;
                    },"Online rooms and latency results did not populate");
                    selectRoom(L"Locked Arena");
                    scrollToActions();
                    wait_until([&]{return IsWindowVisible(ctl(joinPassword));},"Selecting a locked room did not reveal its password field");
                    SetWindowTextW(ctl(joinPassword),L"room secret");
                    command(253); // Refresh preserves the current room and its password.
                    require(GetWindowTextLengthW(ctl(joinPassword))==11,"Refreshing the current room cleared its password");
                    require(IsWindowEnabled(ctl(copyRoom)),"The selected room had no share action");
                    command(1471);
                    wait_until([&]{return IsWindowVisible(ctl(1101));},"Rooms actions did not open after the page transition");
                    const auto roomActions=ctl(1102);
                    require(SendMessageW(roomActions,LB_FINDSTRINGEXACT,WPARAM(-1),LPARAM(L"Join selected room"))==LB_ERR,
                            "Rooms actions offered a join without a verified disc");
                    SetWindowTextW(ctl(1101),L"copy room");
                    wait_until([&]{return SendMessageW(roomActions,LB_GETCOUNT,0,0)==1;},
                               "Rooms actions did not find Copy selected room details");
                    command(1103);
                    wait_until([&]{return IsWindowVisible(ctl(joinPassword));},
                               "Running a room action lost the selected locked room");
                    require(GetWindowTextLengthW(ctl(joinPassword))==11,"Rooms actions cleared the locked room password");
                    require(OpenClipboard(nullptr),"Could not read copied room details");
                    const auto detailsHandle=GetClipboardData(CF_UNICODETEXT);
                    const auto data=detailsHandle ? static_cast<const wchar_t*>(GlobalLock(detailsHandle)) : nullptr;
                    const std::wstring details=data ? data : L"";
                    if (data) GlobalUnlock(detailsHandle);
                    CloseClipboard();
                    require(details.find(L"Locked Arena")!=std::wstring::npos &&
                            details.find(L"Password required")!=std::wstring::npos &&
                            details.find(L"room secret")==std::wstring::npos,
                            "Copied room details omitted the room or included its password");
                    selectRoom(L"Open Arena");
                    require(GetWindowTextLengthW(ctl(joinPassword))==0 && !IsWindowVisible(ctl(joinPassword)),
                            "Changing rooms retained the first room's password");
                    command(hostView);
                    wait_until([&] {scrollToActions();return IsWindowVisible(ctl(directPassword));},
                               "Scrolling Host & Direct Join never revealed its address and password fields");
                    require(
                            SendMessageW(ctl(directPassword),EM_GETPASSWORDCHAR,0,0)!=0 &&
                            GetWindowTextLengthW(ctl(directPassword))==0,"Direct join did not get a separate masked password");
                    SetWindowTextW(ctl(243),L"192.0.2.1");
                    SetWindowTextW(ctl(directPassword),L"old room password");
                    write_test_clipboard(window,L"127.0.0.1:7350");
                    command(1489);
                    wchar_t pasted[85]{};
                    GetWindowTextW(ctl(243),pasted,int(std::size(pasted)));
                    require(std::wstring(pasted)==L"127.0.0.1:7350" && GetWindowTextLengthW(ctl(directPassword))==0,
                            "Direct Join did not paste the address or kept a password for another host");
                    require(!IsWindowVisible(ctl(1407)), "Friends still occupies an Online tab");
                    command(1585);
                    HWND social{};
                    wait_until([&]{social=FindWindowW(L"OpenKai2.Guide",nullptr);return IsWindowVisible(social);},"Social Guide did not open");
                    SendMessageW(social,WM_COMMAND,MAKEWPARAM(104,BN_CLICKED),0);
                    require(SendMessageW(GetDlgItem(social,110),LB_GETCOUNT,0,0)>0,"Guide player directory is empty");
                    SendMessageW(social,WM_CLOSE,0,0);
                    command(popout);
                    HWND popup{};
                    wait_until([&]{popup=FindWindowW(L"OpenKai2.FriendsWindow",nullptr);return IsWindowVisible(popup);},
                               "Friends window did not open from the Host page");
                    require(IsWindowVisible(ctl(directPassword)) && GetWindow(popup,GW_OWNER)==window,
                            "The Friends window changed its owner's destination");
                    const auto popupRows=GetDlgItem(popup,2);
                    RECT popupBounds{};
                    GetWindowRect(popup,&popupBounds);
                    const auto dpiForWindow=reinterpret_cast<UINT(WINAPI*)(HWND)>(
                        GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
                    const auto originalDpi=dpiForWindow ? dpiForWindow(popup) : 96u;
                    const auto initialRowHeight=SendMessageW(popupRows,LB_GETITEMHEIGHT,0,0);
                    SendMessageW(popupRows,LB_SETCURSEL,1,0);
                    SendMessageW(popup,WM_DPICHANGED,MAKEWPARAM(144,144),LPARAM(&popupBounds));
                    const auto scaled=SendMessageW(popupRows,LB_GETITEMHEIGHT,0,0);
                    require(std::abs(scaled-MulDiv(int(initialRowHeight),144,int(originalDpi)))<=1 &&
                            SendMessageW(popupRows,LB_GETCURSEL,0,0)==1,
                            "Friends row heights or selection were lost during DPI scaling");
                    SendMessageW(popup,WM_DPICHANGED,MAKEWPARAM(originalDpi,originalDpi),LPARAM(&popupBounds));
                    require(SendMessageW(popupRows,LB_GETITEMHEIGHT,0,0)==initialRowHeight &&
                            SendMessageW(popupRows,LB_GETCOUNT,0,0)==2,"Rescaling the pop-out changed its friends list");
                    const auto narrowWidth=MulDiv(500,originalDpi,96);
                    SetWindowPos(popup,nullptr,0,0,narrowWidth,popupBounds.bottom-popupBounds.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
                    RECT listBounds{},cardActionBounds{},copyBounds{};
                    GetWindowRect(popupRows,&listBounds);
                    GetWindowRect(GetDlgItem(popup,3),&cardActionBounds);
                    GetWindowRect(GetDlgItem(popup,8),&copyBounds);
                    require(cardActionBounds.top>=listBounds.bottom && copyBounds.top==cardActionBounds.top && copyBounds.left>cardActionBounds.right,
                            "Narrow Friends layout did not put the actions in a row under the list");
                    SetWindowPos(popup,nullptr,0,0,popupBounds.right-popupBounds.left,popupBounds.bottom-popupBounds.top,
                                 SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
                    SetWindowTextW(GetDlgItem(popup,1),L"saved friend");
                    require(SendMessageW(popupRows,LB_GETCOUNT,0,0)==1,"Pop-out search did not filter independently");
                    const auto clearPopupSearch=GetDlgItem(popup,6);
                    SendMessageW(clearPopupSearch,BM_CLICK,0,0);
                    require(SendMessageW(popupRows,LB_GETCOUNT,0,0)==2 && !IsWindowEnabled(clearPopupSearch),
                            "Clearing the Friends filter did not restore both rows");
                    const auto availableFilter=GetDlgItem(popup,7);
                    SendMessageW(availableFilter,BM_CLICK,0,0);
                    require(SendMessageW(popupRows,LB_GETCOUNT,0,0)==0 && !IsWindowEnabled(GetDlgItem(popup,8)),
                            "Available only included offline friends or allowed copying an empty selection");
                    SendMessageW(availableFilter,BM_CLICK,0,0);
                    require(SendMessageW(popupRows,LB_GETCOUNT,0,0)==0,"Selecting Available twice changed the filter");
                    SendMessageW(GetDlgItem(popup,12),BM_CLICK,0,0);
                    require(SendMessageW(popupRows,LB_GETCOUNT,0,0)==2,"All friends did not restore the list");
                    SendMessageW(GetDlgItem(popup,3),BM_CLICK,0,0);
                    wait_until([&]{return IsWindowVisible(card()) && !IsWindowVisible(popup);},
                               "The pop-out could not hand off to a player card");
                    SendMessageW(GetDlgItem(card(),cardNext),BM_CLICK,0,0);
                    SendMessageW(GetDlgItem(card(),1450),BM_CLICK,0,0);
                    wait_until([&]{return IsWindowVisible(popup) && !IsWindowVisible(card());},
                               "Closing the player card did not return to the pop-out");
                    require(SendMessageW(popupRows,LB_GETCURSEL,0,0)==1,"Returning from a card lost the pop-out selection");
                    const auto messageFriend=GetDlgItem(popup,11);
                    require(IsWindowVisible(messageFriend) && IsWindowEnabled(messageFriend),
                            "Friends did not offer direct access to the selected conversation");
                    SendMessageW(messageFriend,BM_CLICK,0,0);
                    wait_until([&]{social=FindWindowW(L"OpenKai2.Guide",nullptr);return IsWindowVisible(social);},
                               "Message from Friends did not open the Guide");
                    require(IsWindowVisible(popup) && IsWindowVisible(GetDlgItem(social,112)),
                            "Messaging replaced Friends or did not show the composer");
                    SendMessageW(social,WM_CLOSE,0,0);
                    const std::wstring recipientId(recipient.id.begin(),recipient.id.end());
                    write_test_clipboard(window,recipientId);
                    SendMessageW(GetDlgItem(popup,10),BM_CLICK,0,0);
                    const auto addById=GetDlgItem(popup,5);
                    require(IsWindowEnabled(addById),"The pop-out did not recognize a full profile ID");
                    SendMessageW(addById,BM_CLICK,0,0);
                    wait_until([&]{return receivedRequest.load();},"The pop-out did not send a friend request by ID");
                    PostMessageW(popup,WM_CLOSE,0,0);
                    wait_until([&]{return !IsWindow(popup);},"Closing the Friends window did not dismiss it");
                    command(popout);
                    wait_until([&]{popup=FindWindowW(L"OpenKai2.FriendsWindow",nullptr);return IsWindowVisible(popup);},
                               "Friends pop-out did not reopen");
                    wchar_t lastQuery[128]{};
                    GetWindowTextW(GetDlgItem(popup,1),lastQuery,int(std::size(lastQuery)));
                    require(lastQuery==recipientId,"Reopening Friends cleared its search");
                    PostMessageW(popup,WM_CLOSE,0,0);
                    wait_until([&]{return !IsWindow(popup);},"The reopened Friends window did not close");
                    command(people);
                    SendMessageW(ctl(1408),CB_SETCURSEL,2,0);
                    command(1408,CBN_SELCHANGE);
                    require(read_settings(settings_path()).views.players==2,"The online player view did not save");
                    command(1595);
                    require(read_settings(settings_path()).views.players==0,"Reset did not restore the default online player view");
                    require(!IsWindowVisible(ctl(directPassword)) && !IsWindowVisible(ctl(friendScope)),
                            "Online Players showed the Host or Friends interface");
                    command(1601);
                    wait_until([&]{return IsWindowVisible(ctl(players)) && SendMessageW(ctl(players),LB_GETCOUNT,0,0)==1;},
                               "Blocked players did not show the active profile's saved block list");
                    require(read_settings(settings_path()).views.players==4,"Blocked players did not persist as a selectable view");
                    SendMessageW(ctl(players),LB_SETCURSEL,0,0);
                    command(1602);
                    const auto remainingBlocks=read_settings(settings_path()).blockedPlayers;
                    require(remainingBlocks.size()==1 && remainingBlocks[0].owner==secondary.id &&
                            SendMessageW(ctl(players),LB_GETCOUNT,0,0)==0,"Unblocking affected another profile or left a stale row");
                    command(1595);
                    command(1046);
                    const auto peopleSearchFocused=[&]{
                        GUITHREADINFO info{sizeof(info)};
                        return GetGUIThreadInfo(GetWindowThreadProcessId(window,nullptr),&info) &&
                               info.hwndFocus==ctl(peopleSearch);
                    };
                    wait_until(peopleSearchFocused,"Player search did not receive focus");
                    command(1471);
                    wait_until([&]{return IsWindowVisible(ctl(1101));},"Player actions did not open");
                    command(1470);
                    wait_until(peopleSearchFocused,"Closing Player actions did not restore search focus");
                    SetWindowTextW(ctl(peopleSearch),L"unmatched directory query");
                    command(friends);
                    command(1470); // Back restores the directory's search and page, independently of Friends.
                    wait_until([&] {
                        wchar_t title[128]{},query[128]{};
                        GetWindowTextW(window,title,128);
                        GetWindowTextW(ctl(peopleSearch),query,128);
                        return std::wcsstr(title,L"Online Players") && std::wstring(query)==L"unmatched directory query";
                    },"Back did not restore the Online Players page and query");
                    command(friends);
                    wait_until([&]{return IsWindowVisible(ctl(players)) && SendMessageW(ctl(players),LB_GETCOUNT,0,0)==2;},
                               "All friends did not include the saved offline friend");
                    SetWindowTextW(ctl(peopleSearch),L"friend saved");
                    command(1240); // Help leaves Friends without using the network subnav.
                    command(1470);
                    wait_until([&]{return IsWindowVisible(ctl(players)) && SendMessageW(ctl(players),LB_GETCOUNT,0,0)==1;},
                               "Back from Help lost the Friends filter or the saved offline friend");
                    SendMessageW(ctl(players),LB_SETCURSEL,0,0);
                    command(players,LBN_SELCHANGE);
                    PostMessageW(ctl(players),WM_KEYDOWN,VK_RETURN,1);
                    wait_until([&]{return card() && IsWindowVisible(card());},"Enter did not open the selected friend card");
                    require(IsWindowVisible(ctl(players)) && !IsWindowEnabled(GetDlgItem(card(),cardMatch)),
                            "The card replaced the list or allowed an invite to an offline friend");
                    RECT cardClient{};
                    GetClientRect(card(),&cardClient);
                    const RECT cardArt{cardClient.right/2,cardClient.bottom/6,cardClient.right-6,cardClient.bottom/3};
                    const auto firstCardArt=window_pixels(card(),cardArt);
                    require(!firstCardArt.empty(),"Could not sample the profile card artwork");
                    wait_until([&]{return window_pixels(card(),cardArt)!=firstCardArt;},
                               "The online profile card stopped animating");
                    PostMessageW(GetDlgItem(card(),fullProfile),WM_KEYDOWN,VK_ESCAPE,1);
                    wait_until([&]{return !IsWindowVisible(card());},"Escape did not close the friend card");
                    command(players,LBN_DBLCLK);
                    wait_until([&]{return IsWindowVisible(card());},"Double-click did not open the friend card");
                    SendMessageW(GetDlgItem(card(),fullProfile),BM_CLICK,0,0);
                    wait_until([&]{return !IsWindowVisible(ctl(peopleSearch));},"Full profile did not leave the hub");
                    PostMessageW(window,WM_KEYDOWN,VK_ESCAPE,1);
                    wait_until([&]{return IsWindowVisible(ctl(peopleSearch));},"Back did not return to the Friends destination");
                    require(SendMessageW(ctl(players),LB_GETCURSEL,0,0)==0,"Returning from the profile lost the selected friend");
                    SetWindowTextW(ctl(peopleSearch),L"");
                    wait_until([&]{return SendMessageW(ctl(players),LB_GETCOUNT,0,0)==2;},"Clearing People search lost a friend");
                    command(players,LBN_DBLCLK);
                    wait_until([&]{return IsWindowVisible(card());},"Friend card did not reopen");
                    require(IsWindowEnabled(GetDlgItem(card(),cardNext)),"The next saved friend could not be browsed");
                    SendMessageW(GetDlgItem(card(),cardNext),BM_CLICK,0,0);
                    require(SendMessageW(ctl(players),LB_GETCURSEL,0,0)==1,"Browsing the next card did not select the next friend");
                    SendMessageW(GetDlgItem(card(),cardAbout),BM_CLICK,0,0);
                    require(IsWindowVisible(GetDlgItem(card(),cardAbout)),"The About tab was unavailable");
                    const RECT cardBody{16,cardClient.bottom/2,cardClient.right-16,cardClient.bottom*4/5};
                    const auto aboutPixels=window_pixels(card(),cardBody);
                    SendMessageW(GetDlgItem(card(),cardActivity),BM_CLICK,0,0);
                    wait_until([&]{return window_pixels(card(),cardBody)!=aboutPixels;},
                               "The card's Activity tab did not draw its own content");
                    require(hostDirectory.send_friend(owner.id,online::FriendKind::request),"The test friend request could not be sent");
                    const auto toast=[&]{return FindWindowExW(window,nullptr,L"OpenKai2.Notification",nullptr);};
                    wait_until([&]{return IsWindowVisible(toast());},"The friend request did not pop out");
                    RECT cardBounds{},toastBounds{},overlap{};
                    GetWindowRect(card(),&cardBounds);
                    GetWindowRect(toast(),&toastBounds);
                    require(!IntersectRect(&overlap,&cardBounds,&toastBounds),"A notification overlapped the open friend card");
                    POINT away{12,12};
                    ClientToScreen(window,&away);
                    require(SetCursorPos(away.x,away.y)!=FALSE,"Could not move the pointer away from the notification");
                    const auto toastAccentRow=[&] {
                        const auto popup=toast();
                        RECT bounds{};GetClientRect(popup,&bounds);
                        if (bounds.right<48 || bounds.bottom<12) return std::vector<uint32_t>{};
                        const RECT sample{bounds.right/4,bounds.bottom-7,bounds.right*3/4,bounds.bottom-3};
                        return window_pixels(popup,sample);
                    };
                    std::vector<uint32_t> firstAccent;
                    auto stableSince=std::chrono::steady_clock::now();
                    wait_until([&]{
                        auto current=toastAccentRow();
                        const auto now=std::chrono::steady_clock::now();
                        if (current!=firstAccent || current.empty()) {
                            firstAccent=std::move(current);
                            stableSince=now;
                        }
                        return now-stableSince>=std::chrono::milliseconds(275);
                    },"The notification accent did not settle",std::chrono::seconds(4));
                    std::this_thread::sleep_for(std::chrono::milliseconds(275));
                    require(firstAccent==toastAccentRow(),"A settled notification continued to change its pixels");
                    SendMessageW(toast(),WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(20,45));
                    wait_until([&]{return IsWindowVisible(ctl(noticePlayer));},"Clicking the request did not open the inbox");
                    require(!IsWindowVisible(toast()),"The notification was still open inside the inbox");
                    command(noticePlayer);
                    wait_until([&]{return IsWindowVisible(card());},"The inbox could not show the sender's card");
                    PostMessageW(GetDlgItem(card(),cardAbout),WM_KEYDOWN,VK_ESCAPE,1);
                    wait_until([&]{return !IsWindowVisible(card());},"Escape did not close the sender's card");
                    command(1493); // Pause session pop-ups without hiding incoming requests.
                    require(recipientDirectory.send_friend(owner.id,online::FriendKind::request),"A second request could not be sent");
                    wait_until([&]{return IsWindowVisible(ctl(1491)) && IsWindowEnabled(ctl(1491));},
                               "A paused pop-up hid an incoming request from the inbox");
                    require(!IsWindowVisible(toast()),"The session pause showed a pop-up");
                    command(1491);
                    command(noticePlayer);
                    wait_until([&]{return IsWindowVisible(card());},"Next request could not open the new sender");
                    SendMessageW(GetDlgItem(card(),1452),BM_CLICK,0,0);
                    require(OpenClipboard(nullptr),"Could not read the next request's sender");
                    const auto nextSender=GetClipboardData(CF_UNICODETEXT);
                    const auto senderText=nextSender ? static_cast<const wchar_t*>(GlobalLock(nextSender)) : nullptr;
                    const std::wstring sender=senderText ? senderText : L"";
                    if (senderText) GlobalUnlock(nextSender);
                    CloseClipboard();
                    require(sender==recipientId,"Next request showed the wrong sender's card");
                    SendMessageW(GetDlgItem(card(),1450),BM_CLICK,0,0);
                    SendMessageW(ctl(1492),CB_SETCURSEL,2,0);
                    command(1492,CBN_SELCHANGE);
                    require(ctl(1344) && !IsWindowEnabled(ctl(1344)) && IsWindowVisible(ctl(1491)),
                            "History filtering hid pending requests or enabled Clear for an empty category");
                    command(rooms);
                    wait_until([&]{return IsWindowVisible(ctl(roomList)) && SendMessageW(ctl(roomList),LB_GETCOUNT,0,0)==2;},
                               "People search affected the room results");
                    command(friends);
                    wait_until([&]{return IsWindowVisible(ctl(players)) && SendMessageW(ctl(players),LB_GETCOUNT,0,0)==2;},
                               "The saved friends list did not reopen");
                    SendMessageW(ctl(players),LB_SETCURSEL,0,0);
                    command(players,LBN_DBLCLK);
                    wait_until([&]{return IsWindowVisible(card());},"The saved friend's card did not open");
                    const auto removeFriend=GetDlgItem(card(),1472);
                    require(IsWindowEnabled(removeFriend),"The offline friend could not be removed from their card");
                    require(chatDirectory.open(service,friendProfile,application_version,issue),"Chat friend could not connect");
                    wait_until([&]{return chatDirectory.can_message(owner.id);},"Chat friend did not receive the launcher's encryption key");
                    require(chatDirectory.send_message(owner.id,"Sparring later?").has_value(),"Chat friend could not send a message");
                    const auto messageButton=GetDlgItem(card(),1588);
                    require(IsWindowVisible(messageButton) && IsWindowEnabled(messageButton),
                            "The saved friend's card has no Message action");
                    SendMessageW(messageButton,BM_CLICK,0,0);
                    HWND guide{};
                    wait_until([&]{guide=FindWindowW(L"OpenKai2.Guide",nullptr);return IsWindowVisible(guide);},"Messages did not open the Guide");
                    wait_until([&]{
                        wchar_t transcript[1024]{};
                        GetWindowTextW(GetDlgItem(guide,111),transcript,1024);
                        return std::wcsstr(transcript,L"Sparring later?")!=nullptr;
                    },"The Guide did not show the incoming conversation");
                    const auto draft=GetDlgItem(guide,112), send=GetDlgItem(guide,113), filter=GetDlgItem(guide,117);
                    require(!IsWindowEnabled(send),"An empty message enabled Send");
                    const std::wstring tooLong(200,L'界');
                    SetWindowTextW(draft,tooLong.c_str());
                    require(!IsWindowEnabled(send),"The composer accepted an over-limit UTF-8 draft");
                    SetWindowTextW(draft,L"See you at seven.");
                    SetWindowTextW(filter,L"Nobody by this name");
                    require(SendMessageW(GetDlgItem(guide,110),LB_GETCOUNT,0,0)==0 && !IsWindowEnabled(send),
                            "A filtered-out conversation was still available to message");
                    const std::wstring prefix(friendProfile.id.begin(),friendProfile.id.begin()+14);
                    SetWindowTextW(filter,prefix.c_str());
                    wchar_t restored[64]{};
                    GetWindowTextW(draft,restored,int(std::size(restored)));
                    require(SendMessageW(GetDlgItem(guide,110),LB_GETCOUNT,0,0)==1 && IsWindowEnabled(send) &&
                            std::wstring(restored)==L"See you at seven.","Searching by ID did not restore the friend's draft");
                    SendMessageW(guide,WM_COMMAND,MAKEWPARAM(104,BN_CLICKED),0);
                    require(!GetWindowTextLengthW(filter),"Players inherited the message search");
                    SetWindowTextW(filter,L"Separate player filter");
                    SendMessageW(guide,WM_COMMAND,MAKEWPARAM(102,BN_CLICKED),0);
                    GetWindowTextW(draft,restored,int(std::size(restored)));
                    require(GetWindowTextLengthW(filter)==int(prefix.size()) &&
                            std::wstring(restored)==L"See you at seven.","Switching Guide tabs lost the conversation draft or search");
                    SendMessageW(guide,WM_COMMAND,MAKEWPARAM(113,BN_CLICKED),0);
                    wait_until([&]{return receivedChat.load();},"The launcher did not send the typed reply");
                    const auto stored=load_messages(owner.id);
                    require(stored.size()==2 && !stored.front().outgoing && stored.back().outgoing && stored.back().text=="See you at seven.",
                            "The encrypted local conversation did not round-trip");
                    PostMessageW(guide,WM_CLOSE,0,0);
                    wait_until([&]{return !IsWindow(guide);},"The Guide did not close");
                    command(1210);
                    SendMessageW(ctl(1492),CB_SETCURSEL,0,0);
                    command(1492,CBN_SELCHANGE);
                    const auto alertCount=SendMessageW(ctl(1590),LB_GETCOUNT,0,0);
                    require(alertCount>0,"Notification history is empty");
                    command(1344);
                    wait_until([&]{return !IsWindowVisible(ctl(1590)) && IsWindowVisible(ctl(1594));},
                               "Clearing history did not offer Undo");
                    command(1594);
                    require(SendMessageW(ctl(1590),LB_GETCOUNT,0,0)==alertCount,"Undo did not restore cleared alerts");
                    const auto messageAlert=SendMessageW(ctl(1590),LB_FINDSTRINGEXACT,WPARAM(-1),LPARAM(L"New message"));
                    require(messageAlert>=0,"Message alert did not appear in history");
                    SendMessageW(ctl(1590),LB_SETCURSEL,WPARAM(messageAlert),0);
                    for (const int filterValue:{2,0}) {
                        SendMessageW(ctl(1492),CB_SETCURSEL,filterValue,0);
                        command(1492,CBN_SELCHANGE);
                    }
                    require(SendMessageW(ctl(1590),LB_GETCURSEL,0,0)==messageAlert,
                            "Switching alert filters lost the selected alert");
                    command(1591);
                    wait_until([&]{
                        guide=FindWindowW(L"OpenKai2.Guide",nullptr);
                        wchar_t conversation[256]{};
                        if (guide) GetWindowTextW(GetDlgItem(guide,111),conversation,int(std::size(conversation)));
                        return std::wcsstr(conversation,L"Sparring later?")!=nullptr;
                    },"Message alert did not reopen the original conversation");
                    SendMessageW(guide,WM_CLOSE,0,0);
                    command(1470);
                    auto fullHistory=std::vector<online::DirectMessage>(message_history_limit,stored.front());
                    for (auto &message:fullHistory) message.text=std::string(online::message_limit,'"');
                    save_messages(recipient.id,fullHistory);
                    require(load_messages(recipient.id).size()==message_history_limit,"Full protected history could not be reloaded");
                    chatDirectory.close();
                    command(players,LBN_DBLCLK);
                    wait_until([&]{return IsWindowVisible(card());},"Returning from Messages did not allow the friend card to reopen");
                    SendMessageW(GetDlgItem(card(),1472),BM_CLICK,0,0);
                    wait_until([&]{return SendMessageW(ctl(players),LB_GETCOUNT,0,0)==1;},"Removing a friend did not refresh the list");
                    command(1210);
                    SendMessageW(ctl(1492),CB_SETCURSEL,0,0);
                    command(1492,CBN_SELCHANGE);
                    require(IsWindowEnabled(ctl(1344)),"Original profile had no notification history for the switch test");
                    const auto switchProfile=[&](int index,const std::string& name) {
                        command(1343); // Users
                        SendMessageW(ctl(246),CB_SETCURSEL,index,0);
                        command(246,CBN_SELCHANGE);
                        wait_until([&]{return read_settings(settings_path()).onlineName==name;},
                                   "Selecting a local profile did not activate it");
                        command(1210);
                    };
                    switchProfile(1,secondary.name);
                    require(!IsWindowEnabled(ctl(1344)) && !IsWindowVisible(ctl(noticePlayer)),
                            "Another local profile could see the original profile's notification data");
                    switchProfile(0,owner.name);
                    require(IsWindowEnabled(ctl(1344)),"Switching back discarded the original profile's history");
                    switchProfile(2,taken.name);
                    command(102);
                    SendMessageW(window,WM_VSCROLL,SB_TOP,0);
                    waitForUi();
                    wait_until([&] {
                        wchar_t label[64]{};
                        GetWindowTextW(ctl(1000),label,int(std::size(label)));
                        return IsWindowVisible(ctl(1000)) && std::wstring(label)==L"Fix profile name";
                    },"Online did not surface the name conflict");
                    command(1000);
                    wait_until([&] {
                        wchar_t name[64]{};
                        GetWindowTextW(ctl(240),name,int(std::size(name)));
                        return IsWindowVisible(ctl(240)) && std::wstring(name)==L"Room Host";
                    },"Fix profile name did not open the existing identity for rename");
                    SetWindowTextW(ctl(240),L"Renamed Challenger");
                    command(1309); // Rename
                    wait_until([&]{return read_settings(settings_path()).onlineName=="Renamed Challenger";},
                        "The verified rename did not save",std::chrono::seconds(15));
                    wait_until([&] {
                        const auto player=hostDirectory.player(taken.id);
                        return player && player->name=="Renamed Challenger" && !player->impostor;
                    },"The renamed profile did not come online under its existing identity",std::chrono::seconds(20));
                    const auto renamed=read_settings(settings_path());
                    require(renamed.onlineName=="Renamed Challenger" && renamed.onlineKeys==wave.onlineKeys &&
                            std::any_of(renamed.onlineFriends.begin(),renamed.onlineFriends.end(),[&](const auto& entry) {
                                return entry.owner==taken.id && entry.id==friendProfile.id;
                            }),"Name repair removed the profile key or saved friends");
                } catch (...) {failure=std::current_exception();}
                if (window) PostMessageW(window,WM_CLOSE,0,0);
            });
            try {run_window();} catch (...) {driver.join();throw;}
            driver.join();
            if (failure) std::rethrow_exception(failure);
            if (friendRequestPolicyOnly)
                std::cout<<"Per-profile friend request filters preserved match invitations.\n";
            else
                std::cout<<"Separate network pages, live rooms, passwords, friend cards and the Friends window passed.\n";
            return 0;
        }
        if (argc==2 && std::string(argv[1])=="--wave-templates") {
            constexpr int templatePicker=1335, preview=1336, launcher=1204, emblem=1315;
            constexpr int finder=1100, finderSearch=1101, finderList=1102, settingsSearch=1110;
            constexpr int focusSearch=1046, firstBinding=410;
            Settings wave;
            wave.autoUpdates=false;
            wave.onlineLobby="127.0.0.1:9";
            wave.discordPresence=false;
            wave.waveRibbons=2;
            wave.gettingStarted=8; // The onboarding tile would shift the Controls hit target.
            wave.homeItems[0]=7;
            write_settings(settings_path(),wave);
            std::exception_ptr failure;
            std::thread driver([&] {
                HWND w{};
                try {
                    w=wait_launcher();
                    const auto command=[&](int id, int notification=BN_CLICKED) {
                        SendMessageW(w,WM_COMMAND,MAKEWPARAM(id,notification),LPARAM(GetDlgItem(w,id)));
                    };
                    const auto getDpi=reinterpret_cast<UINT(WINAPI*)(HWND)>(
                        GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
                    const auto focused=[&](int id) {
                        GUITHREADINFO info{sizeof(info)};
                        return GetGUIThreadInfo(GetWindowThreadProcessId(w,nullptr),&info) &&
                               info.hwndFocus==GetDlgItem(w,id);
                    };
                    command(1000); // An empty Profile should open directly to the name field.
                    wait_until([&]{return focused(240);},"A new user could not reach the name field on the Wave profile page");
                    PostMessageW(GetDlgItem(w,240),WM_KEYDOWN,VK_ESCAPE,1);
                    wait_until([&]{return !IsWindowVisible(GetDlgItem(w,240));},"Escape did not return from the empty profile");
                    for (const int play:{112,113,1480,1481,1482,1483,1484}) {
                        command(play);
                        wait_until([&]{return focused(240);},"A Play action skipped profile setup");
                        require(!active_profile_index(read_settings(settings_path())),
                                "Opening setup quietly created a profile");
                    }
                    SetWindowTextW(GetDlgItem(w,240),L"...");
                    command(247);
                    require(!active_profile_index(read_settings(settings_path())),"Setup accepted a blank name claim");
                    SetWindowTextW(GetDlgItem(w,240),L"First player");
                    require(SendMessageW(GetDlgItem(w,1569),CB_GETCOUNT,0,0)==11,
                            "First-run setup is missing a starter look");
                    SendMessageW(GetDlgItem(w,1569),CB_SETCURSEL,7,0);
                    command(1569,CBN_SELCHANGE);
                    require(!GetDlgItem(w,1570),"Setup still offers a hidden profile option");
                    command(1575); // Create offline without waiting for the lobby.
                    wait_until([&]{return active_profile_index(read_settings(settings_path())).has_value();},
                               "The unreachable lobby blocked local profile creation");
                    wait_until([&]{
                        wchar_t title[128]{};
                        GetWindowTextW(w,title,int(std::size(title)));
                        return std::wstring(title).find(L" — Profile")!=std::wstring::npos;
                    },"Setup did not open the new profile");
                    const auto continuePlay=GetDlgItem(w,1576);
                    wait_until([&] {
                        wchar_t caption[64]{};
                        GetWindowTextW(continuePlay,caption,int(std::size(caption)));
                        return IsWindowVisible(continuePlay) && std::wstring(caption)==L"Continue to Budokai 3";
                    },"Setup forgot the requested game");
                    require(read_settings(settings_path()).gameplay==0,"Setup selected a game before confirmation");
                    PostMessageW(w,WM_COMMAND,MAKEWPARAM(1576,BN_CLICKED),LPARAM(continuePlay));
                    HWND disc{};
                    wait_until([&]{disc=FindWindowW(L"#32770",L"Choose your Budokai 3 USA ISO");return disc!=nullptr;},
                               "Budokai 3 did not ask for its disc image");
                    PostMessageW(disc,WM_COMMAND,IDCANCEL,0);
                    wait_until([&]{return !IsWindow(disc);},"The disc picker stayed open after Cancel");
                    SendMessageW(w,WM_NULL,0,0);
                    wait_until([&]{return read_settings(settings_path()).gameplay==3;},
                               "Continue did not resume the selected game");
                    command(1000);
                    command(1572); // Compare saved and candidate card designs.
                    const auto galleryDesign=GetDlgItem(w,1573);
                    wait_until([&]{return IsWindowVisible(galleryDesign);},"The card gallery did not open");
                    require(SendMessageW(galleryDesign,CB_GETCOUNT,0,0)==openkai2::backdrop_count,"The gallery omitted card designs");
                    const auto galleryFrame=GetDlgItem(w,1662);
                    require(IsWindowVisible(galleryFrame) && SendMessageW(galleryFrame,CB_GETCOUNT,0,0)==openkai2::frame_count,
                            "The card gallery omitted frame previews");
                    SendMessageW(galleryDesign,CB_SETCURSEL,13,0);
                    command(1573,CBN_SELCHANGE);
                    require(!IsWindowEnabled(GetDlgItem(w,1574)),"The gallery allowed an unchanged look");
                    SendMessageW(galleryFrame,CB_SETCURSEL,openkai2::public_frame_count,0);
                    command(1662,CBN_SELCHANGE);
                    require(SendMessageW(galleryFrame,CB_GETCURSEL,0,0)==13 &&
                            !IsWindowEnabled(GetDlgItem(w,1574)),
                            "An unverified profile could equip an exclusive gallery frame");
                    SendMessageW(galleryFrame,CB_SETCURSEL,4,0);
                    command(1662,CBN_SELCHANGE);
                    require(IsWindowEnabled(GetDlgItem(w,1574)),"A frame-only change did not enable Apply");
                    SendMessageW(galleryDesign,CB_SETCURSEL,6,0);
                    command(1573,CBN_SELCHANGE);
                    const auto storedCard=read_settings(settings_path()).profileStyles[0];
                    require(storedCard.backdrop==13 && storedCard.frame==13,
                            "Comparing a banner and frame changed the saved profile");
                    command(1577);
                    const auto galleryPopout=FindWindowExW(w,nullptr,L"OpenKai2.PlayerCard",nullptr);
                    require(IsWindowVisible(galleryPopout),"The gallery did not open its pop-out preview");
                    wchar_t back[64]{};
                    GetWindowTextW(GetDlgItem(galleryPopout,1453),back,int(std::size(back)));
                    require(std::wstring(back)==L"Back to gallery" && SendMessageW(GetDlgItem(w,1329),CB_GETCURSEL,0,0)==13 &&
                            SendMessageW(GetDlgItem(w,1328),CB_GETCURSEL,0,0)==13,
                            "Pop-out preview edited the profile or lost its return path");
                    SendMessageW(GetDlgItem(galleryPopout,1450),BM_CLICK,0,0);
                    command(1574);
                    wait_until([&]{return !IsWindowVisible(galleryDesign);},"Applying a card design did not return to the editor");
                    require(SendMessageW(GetDlgItem(w,1329),CB_GETCURSEL,0,0)==6 &&
                            SendMessageW(GetDlgItem(w,1328),CB_GETCURSEL,0,0)==4 &&
                            read_settings(settings_path()).profileStyles[0].backdrop==13,
                            "The gallery did not stage both choices as one draft");
                    command(1641);
                    wait_until([&]{return IsWindowVisible(GetDlgItem(w,1650));},"Appearance Studio did not open from Profile");
                    SetWindowTextW(GetDlgItem(w,1643),L"Training preset");
                    command(1644);
                    auto savedLooks=read_settings(settings_path()).savedLooks;
                    require(savedLooks.size()==1 && savedLooks[0].name=="Training preset" && savedLooks[0].style.backdrop==6,
                            "Appearance Studio did not save the current draft in its named slot");
                    command(1652);
                    require(SendMessageW(GetDlgItem(w,1329),CB_GETCURSEL,0,0)!=6,"Card shuffle did not change the draft");
                    command(1645);
                    require(SendMessageW(GetDlgItem(w,1329),CB_GETCURSEL,0,0)==6,"Loading a look did not restore the saved card");
                    command(1647);
                    require(read_settings(settings_path()).savedLooks.empty(),"Clearing a look failed");
                    command(1470);
                    wait_until([&]{return !IsWindowVisible(GetDlgItem(w,1650));},"Back did not return from Appearance Studio");
                    command(1571);
                    wait_until([&]{
                        wchar_t title[128]{};
                        GetWindowTextW(w,title,int(std::size(title)));
                        return std::wstring(title).find(L"Player profile")!=std::wstring::npos;
                    },"The saved public view did not open its own page");
                    const auto created=read_settings(settings_path());
                    require(created.onlineName=="First player" && created.profileStyles.size()==1 &&
                            created.profileStyles[0].frame==13 && created.profileStyles[0].backdrop==13 && created.profileStyles[0].sharing==0,
                            "Setup did not save the chosen public starter look");
                    command(finder);
                    wait_until([&]{return focused(finderSearch);},"Wave finder did not receive focus after its transition");
                    SetWindowTextW(GetDlgItem(w,finderSearch),L"no matching entry at all");
                    wait_until([&]{return !IsWindowVisible(GetDlgItem(w,finderList));},"Finder showed an empty result list");
                    SetWindowTextW(GetDlgItem(w,finderSearch),L"developer render report");
                    require(SendMessageW(GetDlgItem(w,finderList),LB_GETCOUNT,0,0)==0,
                            "Developer tools appeared without a verified developer profile");
                    SetWindowTextW(GetDlgItem(w,finderSearch),L"Developer Studio");
                    require(SendMessageW(GetDlgItem(w,finderList),LB_GETCOUNT,0,0)==0,
                            "Developer Studio appeared in search for an unverified profile");
                    command(1560);
                    command(1605);
                    command(1606);
                    require(IsWindowVisible(GetDlgItem(w,finderSearch)) && !IsWindowVisible(GetDlgItem(w,1561)),
                            "An unverified profile opened Developer Studio directly");
                    SetWindowTextW(GetDlgItem(w,finderSearch),L"home layout templates");
                    wait_until([&]{return IsWindowVisible(GetDlgItem(w,finderList));},"Finder results stayed hidden after clearing a failed search");
                    require(SendMessageW(GetDlgItem(w,finderList),LB_GETCOUNT,0,0)==1,"Home layouts and Launcher settings still appear as separate destinations");
                    SetWindowTextW(GetDlgItem(w,finderSearch),L"skip soundtrack");
                    require(SendMessageW(GetDlgItem(w,finderList),LB_GETCOUNT,0,0)==1,"Finder did not offer the next soundtrack track action");
                    SetWindowTextW(GetDlgItem(w,finderSearch),L"resume home music");
                    require(SendMessageW(GetDlgItem(w,finderList),LB_GETCOUNT,0,0)==1,"Finder did not offer the pause or resume home music action");
                    const auto firstFinderRow=[&] {
                        wchar_t row[256]{};
                        if (SendMessageW(GetDlgItem(w,finderList),LB_GETTEXTLEN,0,0)>=LRESULT(std::size(row))) return std::wstring();
                        SendMessageW(GetDlgItem(w,finderList),LB_GETTEXT,0,LPARAM(row));
                        return std::wstring(row);
                    };
                    for (const auto &[query,expected]:std::initializer_list<std::pair<const wchar_t*,const wchar_t*>>{
                             {L"online lobby",L"Online"},{L"speedrun mode",L"Speedrun"},{L"mod manager",L"Mods"},
                             {L"profile",L"Customize profile"},{L"system update",L"Updates"},{L"release notes",L"Release notes"},{L"load state",L"Load state"}}) {
                        SetWindowTextW(GetDlgItem(w,finderSearch),query);
                        require(firstFinderRow()==expected,"Finder did not rank a Home item first for its Home name");
                    }
                    PostMessageW(GetDlgItem(w,finderSearch),WM_KEYDOWN,VK_ESCAPE,1);
                    wait_until([&]{return !IsWindowVisible(GetDlgItem(w,finderSearch));},"Escape did not close the Wave finder");
                    command(1560); // The new page actions view must respect the same role checks.
                    command(1000);
                    wait_until([&]{return IsWindowVisible(GetDlgItem(w,1471));},"Profile actions button was hidden");
                    command(1471);
                    wait_until([&]{return focused(finderSearch);},"Profile actions did not focus their search");
                    SetWindowTextW(GetDlgItem(w,finderSearch),L"developer");
                    require(SendMessageW(GetDlgItem(w,finderList),LB_GETCOUNT,0,0)==0,
                            "Profile actions exposed Developer Studio without a verified developer profile");
                    command(1100);
                    wait_until([&]{
                        wchar_t title[128]{};
                        GetWindowTextW(w,title,int(std::size(title)));
                        return std::wcsstr(title,L"Find an action")!=nullptr;
                    },"Switching to Quick Access did not restore the global finder");
                    command(1470);
                    wait_until([&]{return !IsWindowVisible(GetDlgItem(w,finderSearch));},"Back did not leave Quick Access");
                    const std::array<int,4> settingFields{143,140,151,302};
                    for (size_t section=0;section<settingFields.size();++section) {
                        command(1201+int(section));
                        wait_until([&]{return IsWindowVisible(GetDlgItem(w,settingFields[section]));},
                                   "A Settings tab did not open its own controls");
                        for (size_t other=0;other<settingFields.size();++other)
                            if (other!=section) require(!IsWindowVisible(GetDlgItem(w,settingFields[other])),
                                                       "Settings destinations shared another section's controls");
                    }
                    const auto emblemPicker=GetDlgItem(w,emblem);
                    require(SendMessageW(emblemPicker,CB_GETCOUNT,0,0)==8,"The emblem picker is missing a Dragon Ball");
                    for (const int choice : {1,2,3,5,6,7,0,4}) {
                        SendMessageW(emblemPicker,CB_SETCURSEL,choice,0);
                        command(emblem,CBN_SELCHANGE);
                        const auto look=read_settings(settings_path());
                        require(look.waveEmblem==(choice!=0) && (!choice || look.waveBallStars==unsigned(choice)),
                                "The selected home emblem was not saved");
                    }
                    for (unsigned choice=0;choice<ui::waveTemplates.size();++choice) {
                        std::cout<<"[ui:stage] wave template "<<choice<<std::endl;
                        command(launcher);
                        const auto picker=GetDlgItem(w,templatePicker);
                        const auto pickerFailure="Launcher settings did not show the picker at choice "+std::to_string(choice);
                        SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                        wait_until([&]{
                            if (IsWindowVisible(picker)) return true;
                            SendMessageW(w,WM_VSCROLL,SB_LINEDOWN,0);
                            return IsWindowVisible(picker)!=FALSE;
                        },pickerFailure.c_str());
                        require(SendMessageW(picker,CB_GETCOUNT,0,0)==LRESULT(ui::waveTemplates.size()),"Template picker is missing a layout");
                        SendMessageW(picker,CB_SETCURSEL,choice,0);
                        command(templatePicker,CBN_SELCHANGE);
                        require(read_settings(settings_path()).waveTemplate==choice,"Choosing a layout did not save it");
                        if (choice==1) {
                            command(focusSearch);
                            wait_until([&]{return focused(settingsSearch);},"Wave Settings search did not receive focus");
                        }
                        command(preview);
                        wait_until([&]{return !IsWindowVisible(picker);},"Preview did not return to Wave home");
                        std::this_thread::sleep_for(std::chrono::milliseconds(350));
                        InvalidateRect(w,nullptr,FALSE);
                        RECT client{};
                        GetClientRect(w,&client);
                        const auto& look=ui::originalWave;
                        const UINT dpi=getDpi ? getDpi(w) : 96;
                        const auto scale=[&](int x){return MulDiv(x,int(dpi),96);};
                        const RECT sky{client.right/3,scale(8),client.right*2/3,scale(64)};
                        const auto firstSky=window_pixels(w,sky);
                        require(!firstSky.empty(),"Could not sample the launcher background");
                        wait_until([&]{return window_pixels(w,sky)!=firstSky;},
                                   "The selected home layout background stopped animating");
                        const double rail=std::max(double(scale(122)),client.bottom*look.row);
                        int x=int(client.right*look.anchor);
                        int y=int(std::min(rail+scale(look.itemOffset),double(client.bottom-scale(94))))+scale(6);
                        if (choice) {
                            const auto& design=ui::launcherLayouts[choice-1];
                            const int width=MulDiv(client.right,96,int(dpi)),height=MulDiv(client.bottom,96,int(dpi));
                            const ui::LayoutViewport view(width,design);
                            const ui::HomeLayout home(design,view,width,height,7);
                            const auto cell=home.action(7-home.start);
                            x=scale(cell.x+cell.width/2);y=scale(cell.y+cell.height/2);
                        }
                        SendMessageW(w,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
                        const auto clickFailure="Clicking the home tile did not open Controls for layout "+std::to_string(choice);
                        wait_until([&] {
                            SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                            return IsWindowVisible(GetDlgItem(w,firstBinding));
                        },clickFailure.c_str());
                        if (choice) {
                            const auto dock=GetDlgItem(w,101);
                            RECT before{},after{};GetWindowRect(dock,&before);
                            require(IsWindowVisible(dock),"The selected design has no persistent navigation");
                            SendMessageW(w,WM_VSCROLL,SB_BOTTOM,0);
                            GetWindowRect(dock,&after);
                            require(EqualRect(&before,&after),"Page scrolling moved the navigation rail");
                        }
                        PostMessageW(w,WM_KEYDOWN,VK_ESCAPE,1);
                        wait_until([&]{return !IsWindowVisible(GetDlgItem(w,firstBinding)) &&
                            (!choice || !IsWindowVisible(GetDlgItem(w,101)));},"Escape did not return to Wave home");
                    }
                } catch (...) {failure=std::current_exception();}
                if (w) PostMessageW(w,WM_CLOSE,0,0);
            });
            try {run_window();} catch (...) {driver.join();throw;}
            driver.join();
            if (failure) std::rethrow_exception(failure);
            std::cout<<"Wave template selection, preview, mouse navigation and keyboard focus passed.\n";
            return 0;
        }
        if (argc==2 && std::string(argv[1])=="--settings-preferences") {
            Settings initial;
            initial.autoUpdates=false;initial.discordPresence=false;initial.launcherInterface=0;
            initial.launcherTheme=3;initial.onlineLobby="127.0.0.1:9";initial.volume=67;
            initial.randomizer=true;initial.music=false;
            initial.features[feature_index("game_presets")]=1;
            auto preset=initial.display_preset();
            preset.fps=117;preset.width=1440;preset.height=810;preset.highFrameRate=3;
            initial.gamePresets[3]=preset;
            create_first_profile(initial,"Settings Tester");
            write_settings(settings_path(),initial);
            std::exception_ptr failure;
            std::thread driver([&] {
                HWND window{};
                try {
                    window=wait_launcher();
                    constexpr int renderer=140,fps=141,resolution=142,aa=144,audio=150,music=154;
                    constexpr int gamePicker=327,highRate=328,search=1110,clear=1111,resetDisplay=1112,resetGame=1113;
                    constexpr int undo=1114,redo=1596,resetGraphics=170,resetLauncher=3012;
                    const auto ctl=[&](int id){return GetDlgItem(window,id);};
                    const auto command=[&](int id,int event=BN_CLICKED){
                        SendMessageW(window,WM_COMMAND,MAKEWPARAM(id,event),LPARAM(ctl(id)));
                    };
                    const auto choose=[&](int id,int value) {
                        require(SendMessageW(ctl(id),CB_SETCURSEL,value,0)==value,"Test could not select a settings value");
                        command(id,CBN_SELCHANGE);
                    };
                    const auto saved=[] {return read_settings(settings_path());};
                    command(106);
                    command(1201);
                    SetWindowTextW(ctl(search),L"music");
                    require(IsWindowVisible(ctl(1487)),"A scoped search hid its search-all action");
                    command(1203);
                    wchar_t query[32]{};
                    GetWindowTextW(ctl(search),query,int(std::size(query)));
                    require(std::wstring(query)==L"music" && IsWindowVisible(ctl(music)) && !IsWindowVisible(ctl(fps)),
                            "Changing settings tabs lost the query or showed unrelated controls");
                    command(clear);
                    command(1201);
                    choose(fps,3);
                    require(saved().fps==120 && saved().volume==67,"Changing FPS rewrote a custom volume");
                    choose(gamePicker,3);
                    wait_until([&] {
                        const auto game=saved();
                        return game.gameplay==3 && game.displayGame==3 && game.fps==117 && game.width==1440 &&
                            game.highFrameRate==3 && SendMessageW(ctl(fps),CB_GETCURSEL,0,0)!=CB_ERR &&
                            SendMessageW(ctl(resolution),CB_GETCURSEL,0,0)!=CB_ERR &&
                            SendMessageW(ctl(highRate),CB_GETCURSEL,0,0)==2;
                    },"Custom display preset was not applied");
                    auto game=saved();
                    command(1202);
                    choose(aa,1);
                    require(saved().antialiasing==1 && saved().fps==117,"A custom preset prevented a graphics edit");
                    command(undo);
                    command(undo);
                    game=saved();
                    require(game.gamePresets[0].fps==240 && game.fps==117 && game.highFrameRate==3 && game.antialiasing==0,
                            "Undo applied an edit to the wrong game preset");
                    command(redo);
                    require(saved().gamePresets[0].fps==120 && saved().fps==117,"Redo applied an edit to the wrong game preset");
                    choose(renderer,2);
                    require(saved().renderer=="cpu","Choosing Software did not save the CPU renderer");
                    command(resetGraphics);
                    game=saved();
                    require(game.renderer=="d3d12" && game.fps==117 && game.width==1440 && game.volume==67,
                            "Reset graphics also changed display or sound");
                    command(1201);
                    choose(audio,4);
                    require(saved().volume==60,"The 60% audio level was not saved");
                    command(resetDisplay);
                    require(saved().fps==240 && saved().highFrameRate==1 && saved().volume==100 && !saved().music,
                            "Reset display did not restore only display and master sound");
                    command(undo);
                    require(saved().fps==117 && saved().highFrameRate==3 && saved().volume==60,
                            "Undo did not restore the display preset and master sound");
                    command(1203);
                    command(resetGame);
                    require(!saved().randomizer && saved().music && saved().fps==117,"Reset game changed another settings section");
                    command(1204);
                    command(resetLauncher);
                    game=saved();
                    require(game.launcherTheme==Settings{}.launcherTheme && game.launcherInterface==Settings{}.launcherInterface &&
                            game.fps==117 && game.onlineLobby==initial.onlineLobby && game.onlineProfiles==initial.onlineProfiles,
                            "Launcher reset changed game settings, profiles or the lobby");
                    for (const auto key:{"reduce_motion","status_colors","high_contrast","seasonal_sky","profile_sky","text_size","coldboot","clean_feed","controller_glyphs","home_music"}) {
                        const int control=3100+int(feature_index(key));
                        choose(control,1);
                        require(saved().feature(key)==1,"The launcher feature switch did not persist");
                        command(undo);
                        require(saved().feature(key)==0,"Undo did not restore the prior feature switch");
                    }
                    const int waveSpeed=3100+int(feature_index("wave_speed"));
                    const auto slider=ctl(waveSpeed);
                    require(SendMessageW(slider,TBM_GETPOS,0,0)==2,"Wave speed did not start at its default position");
                    SendMessageW(slider,TBM_SETPOS,TRUE,4);
                    SendMessageW(window,WM_HSCROLL,MAKEWPARAM(TB_THUMBTRACK,4),LPARAM(slider));
                    require(saved().feature("wave_speed")==0,"Live preview wrote settings before the slider was released");
                    SendMessageW(window,WM_HSCROLL,MAKEWPARAM(TB_ENDTRACK,0),LPARAM(slider));
                    require(saved().feature("wave_speed")==2,"Wave speed did not persist on release");
                    command(undo);
                    require(saved().feature("wave_speed")==0 && SendMessageW(slider,TBM_GETPOS,0,0)==2,
                            "Undo did not restore Wave speed and its slider");
                    const auto beforeScan=saved();
                    command(3070);
                    wait_until([&] {
                        SendMessageW(window,WM_VSCROLL,SB_BOTTOM,0);
                        return IsWindowVisible(ctl(3071)) && IsWindowVisible(ctl(3072)) && IsWindowVisible(ctl(3073));
                    },"Disc health did not expose a picker for each title");
                    const auto afterScan=saved();
                    require(afterScan.iso==beforeScan.iso && afterScan.budokai1Iso==beforeScan.budokai1Iso &&
                            afterScan.importIso==beforeScan.importIso,"Checking disc health changed saved ISO paths");
                    command(3074);
                    wait_until([&]{return !IsWindowVisible(ctl(3071));},
                               "Play history did not open its own launcher page");
                    constexpr int modProfile=3218, modProfileName=3219, saveModProfile=3220, applyModProfile=3221;
                    const auto modFolder=openkai2::mods::default_mods_directory();
                    openkai2::mods::create_mod(modFolder,"Test Mod","","");
                    command(104);
                    wait_until([&]{
                        SendMessageW(window,WM_VSCROLL,SB_BOTTOM,0);
                        return IsWindowVisible(ctl(modProfileName));
                    },"Mod profiles could not be reached on the Mods page");
                    SetWindowTextW(ctl(modProfileName),L"Test load order");
                    command(saveModProfile);
                    wait_until([&]{return saved().modProfiles.size()==1;},"Saving a mod profile did not persist it");
                    require(SendMessageW(ctl(modProfile),CB_SETCURSEL,0,0)==0,"Vanilla profile was missing");
                    command(applyModProfile);
                    wait_until([&]{return openkai2::mods::enabled_mod_folders(modFolder).empty();},
                               "Applying Vanilla kept a mod enabled");
                    require(SendMessageW(ctl(modProfile),CB_SETCURSEL,1,0)==1,"Custom mod profile was missing");
                    command(applyModProfile);
                    wait_until([&]{return openkai2::mods::enabled_mod_folders(modFolder).size()==1;},
                               "Applying a saved profile did not restore its active mods");
                    constexpr int requestPolicy=3224, saveProfile=1010;
                    command(1342);
                    wait_until([&]{
                        SendMessageW(window,WM_VSCROLL,SB_BOTTOM,0);
                        return IsWindowVisible(ctl(requestPolicy));
                    },"The incoming friend request setting could not be reached from Profile privacy");
                    choose(requestPolicy,2);
                    command(saveProfile);
                    wait_until([&]{
                        const auto copy=saved();
                        return !copy.profileStyles.empty() && copy.profileStyles.front().friendRequests==Settings::ProfileStyle::nobody;
                    },"The No one friend request policy did not stick after saving the profile");

                } catch (...) {failure=std::current_exception();}
                if (window) PostMessageW(window,WM_CLOSE,0,0);
            });
            try {run_window({});} catch (...) {driver.join();throw;}
            driver.join();
            if (failure) std::rethrow_exception(failure);
            std::cout<<"Settings search, custom values, per-game history, and all four scoped resets passed.\n";
            return 0;
        }
        Settings initial;initial.autoUpdates=true;initial.discordPresence=false;initial.launcherInterface=0;
        initial.onlineName="UI test";initial.onlineProfiles={"UI test"};initial.onlineKeys={std::string(64,'a')};
        initial.onlineLobby="127.0.0.1:9";
        write_settings(settings_path(),initial);
        std::exception_ptr failure;
        std::thread driver([&] {
            HWND w{};
            try {
                w=wait_launcher();
                std::cout<<"[ui:stage] lounge layout and filtering"<<std::endl;
                wait_until([] { return updateStarted.load(); }, "Background update did not start");
                require(IsWindowEnabled(GetDlgItem(w,110)) != FALSE,
                        "Background update check blocked choosing an ISO");
                const auto findButton=GetDlgItem(w,1100);
                wchar_t findClass[16]{};
                GetClassNameW(findButton,findClass,16);
                require(IsWindowVisible(findButton) && _wcsicmp(findClass,L"Button")==0,
                        "The header should show a Find button");
                {
                    click(w,106);SCROLLINFO page{sizeof(page),SIF_ALL};page_scroll(w,page);
                    require((GetWindowLongPtrW(w,GWL_STYLE)&WS_VSCROLL)==0,"The launcher shows a page scroll bar");
                    require(page.nMax+1>int(page.nPage),"The settings page is not taller than the window");
                    SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                    RECT railBounds{};GetClientRect(w,&railBounds);
                    const auto dpiForRail=reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
                    const auto railDpi=dpiForRail ? dpiForRail(w) : 96;
                    const auto railPosition=MAKELPARAM(railBounds.right-MulDiv(7,railDpi,96),MulDiv(76+int(page.nPage)-14,railDpi,96));
                    SendMessageW(w,WM_LBUTTONDOWN,MK_LBUTTON,railPosition);
                    SendMessageW(w,WM_LBUTTONUP,0,railPosition);
                    const auto scrolled=reinterpret_cast<intptr_t>(GetPropW(w,L"OpenKai2.ScrollPos"));
                    require(scrolled>0,"Clicking the page scroll rail did not move the content");
                    RECT findBefore{},findAfter{};
                    GetWindowRect(findButton,&findBefore);
                    SendMessageW(w,WM_COMMAND,MAKEWPARAM(1471,BN_CLICKED),0);
                    wait_until([&]{return IsWindowVisible(GetDlgItem(w,1101));},"Settings actions did not open");
                    require(!IsWindowVisible(GetDlgItem(w,1593)),"Page actions allowed pins for contextual commands");
                    click(w,1470);
                    require(reinterpret_cast<intptr_t>(GetPropW(w,L"OpenKai2.ScrollPos"))==scrolled,
                            "Closing Settings actions lost the original scroll position");
                    click(w,101);
                    click(w,1470);
                    require(reinterpret_cast<intptr_t>(GetPropW(w,L"OpenKai2.ScrollPos"))==scrolled,
                            "Back did not restore the Settings scroll position");
                    GetWindowRect(findButton,&findAfter);
                    require(EqualRect(&findBefore,&findAfter),"The header moved with the scrolling page");
                    SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                    const auto top=reinterpret_cast<intptr_t>(GetPropW(w,L"OpenKai2.ScrollPos"));
                    RECT client{};GetClientRect(w,&client);
                    POINT middle{client.right/2,client.bottom/2};ClientToScreen(w,&middle);
                    SendMessageW(w,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(short(-WHEEL_DELTA))),MAKELPARAM(middle.x,middle.y));
                    require(reinterpret_cast<intptr_t>(GetPropW(w,L"OpenKai2.ScrollPos"))>top,"The mouse wheel did not scroll the page");
                    {
                        const auto palette=make_theme(initial.launcherTheme,initial.launcherAccent,initial.launcherColors);
                        const auto dpiForWindow=reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
                        const int dpi=dpiForWindow?int(dpiForWindow(w)):96;
                        int examined=0;
                        for(int step=0;step<4;++step) {
                            SendMessageW(w,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(short(step<2?-WHEEL_DELTA:WHEEL_DELTA))),MAKELPARAM(middle.x,middle.y));
                            wait_until([&]{return GetPropW(w,L"OpenKai2.Gliding")==nullptr;},"Smooth scrolling did not settle");
                            struct Scan{HWND w;int dpi;COLORREF field;int checked;HWND bad;} scan{w,dpi,RGB(palette.field.r,palette.field.g,palette.field.b),0,nullptr};
                            EnumChildWindows(w,[](HWND child,LPARAM data)->BOOL{
                                auto& s=*reinterpret_cast<Scan*>(data);
                                wchar_t kind[32]{};GetClassNameW(child,kind,32);
                                if(_wcsicmp(kind,L"ComboBox")!=0 || !IsWindowVisible(child) || !IsWindowEnabled(child) || GetFocus()==child)return TRUE;
                                RECT box{},client{};GetWindowRect(child,&box);GetClientRect(s.w,&client);
                                MapWindowPoints(nullptr,s.w,reinterpret_cast<POINT*>(&box),2);
                                if(box.top<MulDiv(80,s.dpi,96) || box.bottom>client.bottom-MulDiv(120,s.dpi,96))return TRUE;
                                RECT screen{};GetWindowRect(child,&screen);POINT cursor{};
                                if(GetCursorPos(&cursor) && PtInRect(&screen,cursor))return TRUE;
                                RECT field{};GetClientRect(child,&field);
                                const auto dc=GetDC(child);const auto pixel=GetPixel(dc,MulDiv(8,s.dpi,96),field.bottom/2);ReleaseDC(child,dc);
                                ++s.checked;
                                if(pixel!=s.field && !s.bad) {
                                    s.bad=child;
                                    std::cerr<<"[ui:scroll] control="<<GetDlgCtrlID(child)<<" top="<<box.top
                                             <<" sampled="<<pixel<<" expected="<<s.field<<std::endl;
                                }
                                return TRUE;
                            },reinterpret_cast<LPARAM>(&scan));
                            require(!scan.bad,"A dropdown showed stale page content right after a wheel scroll");
                            examined+=scan.checked;
                        }
                        require(examined>0,"No dropdown was in view to check after scrolling");
                        SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                    }
                    SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                    require(reinterpret_cast<intptr_t>(GetPropW(w,L"OpenKai2.ScrollPos"))==0,"Scrolling to the top did not reach the top");
                    click(w,101);
                }
                {
                    const auto field=GetDlgItem(w,140);const auto dc=GetDC(field);
                    const auto previous=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(field,WM_GETFONT,0,0)));
                    wchar_t face[80]{};GetTextFaceW(dc,80,face);TEXTMETRICW metrics{};GetTextMetricsW(dc,&metrics);SelectObject(dc,previous);ReleaseDC(field,dc);
                    const auto windowDpi=reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
                    require(metrics.tmHeight<=MulDiv(22,windowDpi?windowDpi(w):96,96),"Launcher font line metrics exceed the field height");
                    require(std::wstring(face)==L"Inter","The Inter launcher font was not loaded");
                }
                key_press(VK_NEXT,VK_CONTROL);wait_until([&]{return IsWindowVisible(GetDlgItem(w,1042));},"Next-tab shortcut did not open Online");
                key_press(VK_PRIOR,VK_CONTROL);wait_until([&]{return IsWindowVisible(GetDlgItem(w,112));},"Previous-tab shortcut did not return to Play");
                key_press(VK_F1);wait_until([&]{
                    wchar_t title[100]{};
                    GetWindowTextW(w,title,100);
                    return std::wstring(title).find(L"Help")!=std::wstring::npos && IsWindowVisible(GetDlgItem(w,1470));
                },"F1 did not open Help with a Back action");
                key_press(VK_END,VK_CONTROL);reveal_control(GetDlgItem(w,1248));click(w,1248);
                std::wstring summary;
                wait_until([&] {
                    if(!OpenClipboard(nullptr))return false;
                    const auto data=GetClipboardData(CF_UNICODETEXT);
                    if(data)if(const auto value=static_cast<const wchar_t*>(GlobalLock(data))) {summary=value;GlobalUnlock(data);}
                    CloseClipboard();return summary.find(L"OpenKai2 v")!=std::wstring::npos;
                },"The setup summary was not copied");
                require(summary.find(L"Renderer:")!=std::wstring::npos && summary.find(L"UI test")==std::wstring::npos && summary.find(std::wstring(64,L'a'))==std::wstring::npos &&
                        summary.find(L":\\")==std::wstring::npos,"The support summary is incomplete or contains private profile data");
                key_press(VK_LEFT,VK_MENU);wait_until([&]{return IsWindowVisible(GetDlgItem(w,112));},"Help did not return to Play");
                RECT windowed{};GetWindowRect(w,&windowed);
                const auto coversMonitor=[&]{
                    MONITORINFO monitor{sizeof(monitor)};RECT now{};
                    return GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&monitor) && GetWindowRect(w,&now) &&
                           EqualRect(&now,&monitor.rcMonitor) && !(GetWindowLongPtrW(w,GWL_STYLE)&WS_CAPTION);
                };
                key_press(VK_F11);wait_until(coversMonitor,"F11 did not make the launcher fullscreen");
                key_press(VK_F11);wait_until([&]{RECT now{};GetWindowRect(w,&now);return (GetWindowLongPtrW(w,GWL_STYLE)&WS_CAPTION)!=0 && EqualRect(&now,&windowed);},
                                             "F11 did not return the launcher to its window");

                std::cout<<"[ui:stage] resize and application focus recovery"<<std::endl;
                {
                    std::cout<<"[ui:stage] navigation and DPI changes during painting"<<std::endl;
                    click(w,106);
                    paintStressWindow=w;paintInterruptions=0;
                    const auto hook=SetWindowsHookExW(WH_CALLWNDPROC,interrupt_paint,nullptr,GetWindowThreadProcessId(w,nullptr));
                    require(hook!=nullptr,"Cannot install the native repaint stress hook");
                    struct Unhook {HHOOK hook;~Unhook(){UnhookWindowsHookEx(hook);paintStressWindow=nullptr;}} unhook{hook};
                    for (int pass=1;pass<=12;++pass) {
                        interruptNextPaint=true;
                        InvalidateRect(w,nullptr,FALSE);
                        wait_until([&]{return paintInterruptions.load()==pass && !GetPropW(w,L"OpenKai2.PendingUi");},
                                   "Reentrant resize, navigation and DPI changes did not finish");
                    }
                    SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                    wait_until([&]{return IsWindowVisible(GetDlgItem(w,1200));},"The final deferred navigation was lost");
                    RECT bounds{};GetWindowRect(w,&bounds);
                    require(bounds.right-bounds.left>=960 && bounds.bottom-bounds.top>=600,
                            "A deferred DPI change retained an expired rectangle");
                    reveal_control(GetDlgItem(w,141));
                    activateDuringPaint=true;
                    InvalidateRect(w,nullptr,FALSE);
                    wait_until([&]{return !activateDuringPaint.load() && !GetPropW(w,L"OpenKai2.PendingUi") &&
                        SendMessageW(GetDlgItem(w,141),CB_GETDROPPEDSTATE,0,0)!=0;},
                        "A stale deactivation closed the dropdown opened after activation");
                    SendMessageW(GetDlgItem(w,141),CB_SHOWDROPDOWN,FALSE,0);
                }
                click(w,101);
                for(int height:{600,960,600,960}) {
                    SetWindowPos(w,nullptr,0,0,1440,height,SWP_NOZORDER|SWP_NOACTIVATE);
                    SendMessageW(w,WM_NULL,0,0);check_shell_alignment(w);
                }
                {
                    FocusTarget other;other.back(w);
                    for(int page:{106,103,102,101}) {
                        click(w,page);SendMessageW(w,WM_VSCROLL,SB_BOTTOM,0);
                        SCROLLINFO before{sizeof(before),SIF_POS},after{sizeof(after),SIF_POS};page_scroll(w,before);
                        other.away();other.back(w);
                        page_scroll(w,after);
                        require(before.nPos==after.nPos,"Switching applications lost the launcher scroll position");
                        check_shell_alignment(w);
                    }
                    click(w,106);
                    const auto fps=GetDlgItem(w,141);
                    {
                        SetFocus(fps);RECT box{};GetWindowRect(fps,&box);
                        const auto chosen=SendMessageW(fps,CB_GETCURSEL,0,0);
                        const LPARAM at=MAKELPARAM((box.left+box.right)/2,(box.top+box.bottom)/2);
                        for(const int delta:{-WHEEL_DELTA,WHEEL_DELTA})SendMessageW(fps,WM_MOUSEWHEEL,MAKEWPARAM(0,delta),at);
                        require(SendMessageW(fps,CB_GETCURSEL,0,0)==chosen && read_settings(settings_path()).fps==240,
                                "The mouse wheel changed a closed dropdown");
                    }
                    open_dropdown(fps);key_press(VK_HOME);
                    wait_until([&]{return SendMessageW(fps,CB_GETCURSEL,0,0)==0;},"The dropdown preview did not receive Home");
                    SendMessageW(w,WM_NCACTIVATE,FALSE,0);
                    require(!SendMessageW(fps,CB_GETDROPPEDSTATE,0,0) && read_settings(settings_path()).fps==240,
                            "Nonclient deactivation committed a dropdown preview");
                    SendMessageW(w,WM_NCACTIVATE,TRUE,0);
                    open_dropdown(fps);key_press(VK_HOME);
                    wait_until([&]{return SendMessageW(fps,CB_GETCURSEL,0,0)==0;},"The focus test did not receive its dropdown preview");
                    other.away();
                    wait_until([&]{return !SendMessageW(fps,CB_GETDROPPEDSTATE,0,0) &&
                                           !GetPropW(w,L"OpenKai2.PendingUi");},
                               "Switching applications left the dropdown open");
                    other.back(w);
                    require(!SendMessageW(fps,CB_GETDROPPEDSTATE,0,0) && read_settings(settings_path()).fps==240,
                            "Switching applications saved an unconfirmed dropdown choice or left its popup open");
                    SendMessageW(w,WM_VSCROLL,SB_BOTTOM,0);SCROLLINFO before{sizeof(before),SIF_POS},after{sizeof(after),SIF_POS};
                    page_scroll(w,before);ShowWindow(w,SW_MINIMIZE);
                    wait_until([&]{return IsIconic(w)!=FALSE;},"Launcher did not minimize");
                    ShowWindow(w,SW_RESTORE);other.back(w);page_scroll(w,after);
                    require(before.nPos==after.nPos,"Minimizing lost the launcher scroll position");check_shell_alignment(w);
                    click(w,101);
                }
                for (auto size : {std::pair{960,600},std::pair{1000,680},std::pair{1440,960}}) {
                    SetWindowPos(w,nullptr,0,0,size.first,size.second,SWP_NOZORDER|SWP_NOACTIVATE);
                    RECT client{};GetClientRect(w,&client);
                    for (int id=101;id<=108;++id) {
                        auto tab=GetDlgItem(w,id);RECT bounds{};GetWindowRect(tab,&bounds);
                        if (id==105 || id==108) {require(!IsWindowVisible(tab),"A Play tool remains in the dock");continue;}
                        MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&bounds),2);
                        require(IsWindowVisible(tab) && bounds.left>=0 && bounds.right<=client.right && bounds.top>=0 && bounds.bottom<=client.bottom-26,
                                "A dock tab extends beyond the launcher border");
                        wchar_t label[64]{};GetWindowTextW(tab,label,64);auto dc=GetDC(tab);
                        auto old=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(tab,WM_GETFONT,0,0)));SIZE text{};
                        GetTextExtentPoint32W(dc,label,int(wcslen(label)),&text);SelectObject(dc,old);ReleaseDC(tab,dc);
                        require(text.cx+8<=bounds.right-bounds.left,"A dock tab's label is clipped");
                    }
                }
                for(auto size:{std::pair{960,680},std::pair{1440,960}}) {
                    SetWindowPos(w,nullptr,0,0,size.first,size.second,SWP_NOZORDER|SWP_NOACTIVATE);
                    for(int id:{1000,1003,1004,1060,1061,1062,1063,1042,1043,1045,111,112,256,114}) {
                        reveal_control(GetDlgItem(w,id));
                        RECT bounds{},client{};GetWindowRect(GetDlgItem(w,id),&bounds);GetClientRect(w,&client);
                        MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&bounds),2);
                        require(bounds.left>=0 && bounds.right<=client.right,("A lounge control leaves the window: "+std::to_string(id)).c_str());
                    }
                    SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                }
                RedrawWindow(w,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
                auto edgeDc=GetDC(GetDlgItem(w,1043));std::set<COLORREF> edgeColors;
                for(int y=0;y<10;++y)for(int x=0;x<10;++x)edgeColors.insert(GetPixel(edgeDc,x,y));
                ReleaseDC(GetDlgItem(w,1043),edgeDc);
                require(edgeColors.size()>5,"Rounded launcher edges have no fractional color coverage");
                require(!IsWindowEnabled(GetDlgItem(w,256)),"Join is enabled with no room selected");
                require(!IsWindowEnabled(GetDlgItem(w,1062)),"Invite is enabled with no online friend selected");
                wchar_t isoAction[40]{};GetWindowTextW(GetDlgItem(w,111),isoAction,40);
                require(std::wstring(isoAction)==L"Verify ISO" && !IsWindowVisible(GetDlgItem(w,110)),
                        "The Play page still exposes Change ISO");
                key_press('K',VK_CONTROL,VK_SHIFT);
                wait_until([&]{return IsWindowVisible(GetDlgItem(w,1101)) && IsWindowVisible(GetDlgItem(w,1102));},
                           "Ctrl+Shift+K did not open Play actions");
                wait_until([&]{return IsWindowVisible(GetDlgItem(w,1103));},
                           "The Page Actions run button required scrolling the page");
                SCROLLINFO actionsView{sizeof(actionsView),SIF_ALL};
                page_scroll(w,actionsView);
                require(actionsView.nMax+1<=int(actionsView.nPage),"The actions page was taller than its viewport");
                require(SendMessageW(GetDlgItem(w,1102),LB_FINDSTRINGEXACT,WPARAM(-1),LPARAM(L"Controls"))!=LB_ERR,
                        "Play actions did not contain their Controls shortcut");
                require(SendMessageW(GetDlgItem(w,1102),LB_FINDSTRINGEXACT,WPARAM(-1),LPARAM(L"Play Budokai 2.5"))!=LB_ERR,
                        "Play actions did not offer selection by title");
                click(w,1100); // Use Find all here. Ctrl+K is exercised independently from the Controls page.
                wait_until([&]{
                    wchar_t title[128]{};
                    GetWindowTextW(w,title,int(std::size(title)));
                    return std::wcsstr(title,L"Find an action")!=nullptr;
                },"Find all did not switch to Quick Access");
                require(IsWindowVisible(GetDlgItem(w,1593)),"Quick Access pins were clipped at the bottom of the page");
                SetWindowTextW(GetDlgItem(w,1101),L"controls");
                require(SendMessageW(GetDlgItem(w,1102),LB_GETCOUNT,0,0)==1,"Action search did not narrow the results");
                reveal_control(GetDlgItem(w,1593));
                click(w,1593);
                require(read_settings(settings_path()).launcherPins==std::vector<unsigned>{1003},
                        "The finder did not save the pinned tool");
                SetWindowTextW(GetDlgItem(w,1101),L"");
                wchar_t pinned[64]{};
                SendMessageW(GetDlgItem(w,1102),LB_GETTEXT,0,LPARAM(pinned));
                require(std::wstring(pinned)==L"★  Controls","The pinned tool did not appear first");
                reveal_control(GetDlgItem(w,1593));
                click(w,1593);
                require(read_settings(settings_path()).launcherPins.empty(),"Unpin did not update settings");
                key_press('K',VK_CONTROL);
                SetWindowTextW(GetDlgItem(w,1101),L"controls");
                key_press(VK_RETURN);
                wait_until([&]{return IsWindowVisible(GetDlgItem(w,1470)) && IsWindowVisible(GetDlgItem(w,410));},
                           "The action finder did not open Controls");
                key_press('K',VK_CONTROL);
                wait_until([&]{return IsWindowVisible(GetDlgItem(w,1102));},"Finder did not reopen from Controls");
                wchar_t recent[128]{};
                SendMessageW(GetDlgItem(w,1102),LB_GETTEXT,0,LPARAM(recent));
                require(std::wstring(recent)==L"Controls","Finder did not put the recently used tool first");
                SetWindowTextW(GetDlgItem(w,1101),L"graphics");
                click(w,1486);
                require(GetWindowTextLengthW(GetDlgItem(w,1101))==0 && !IsWindowEnabled(GetDlgItem(w,1486)),
                        "Finder did not clear its search");
                key_press(VK_ESCAPE);
                wait_until([&]{return IsWindowVisible(GetDlgItem(w,410));},"Finder Escape did not return to Controls");
                click(w,1100);
                SetWindowTextW(GetDlgItem(w,1101),L"renderer");
                wchar_t resultLabel[128]{};
                SendMessageW(GetDlgItem(w,1102),LB_GETTEXT,0,LPARAM(resultLabel));
                require(std::wstring(resultLabel)==L"Renderer  ·  Graphics settings","Finder did not rank the matching setting first");
                reveal_control(GetDlgItem(w,1103));
                click(w,1103);
                wait_until([&] {
                    wchar_t title[128]{};
                    GetWindowTextW(w,title,128);
                    return std::wcsstr(title,L"Graphics settings") && IsWindowVisible(GetDlgItem(w,140));
                },"Opening the Renderer result did not reveal its setting");
                click(w,1470);
                const auto beforeCancel=read_settings(settings_path()).controls;
                click(w,410);key_press(VK_ESCAPE);
                wait_until([&]{wchar_t label[100]{};GetWindowTextW(GetDlgItem(w,410),label,100);return std::wstring(label).find(L"Press a key")==std::wstring::npos;},"Escape did not cancel binding capture");
                require(read_settings(settings_path()).controls.keys==beforeCancel.keys,"Canceling capture changed a binding");
                for(int id=450;id<466;++id) {
                    const auto control=GetDlgItem(w,id);reveal_control(control);
                    wchar_t label[200]{};GetWindowTextW(control,label,200);RECT bounds{};GetClientRect(control,&bounds);
                    auto dc=GetDC(control);auto old=SelectObject(dc,reinterpret_cast<HFONT>(SendMessageW(control,WM_GETFONT,0,0)));
                    SIZE extent{};GetTextExtentPoint32W(dc,label,int(wcslen(label)),&extent);SelectObject(dc,old);ReleaseDC(control,dc);
                    require(extent.cx+40<=bounds.right,"A controller binding label is clipped");
                }
                click(w,1470);
                require(IsWindowVisible(GetDlgItem(w,1004)) && !IsWindowVisible(GetDlgItem(w,108)),
                        "Back to Play restored a removed dock tab");
                keyboard_choice(GetDlgItem(w,1060),1);keyboard_choice(GetDlgItem(w,1060),0);
                SetWindowTextW(GetDlgItem(w,1042),L"Kame");click(w,1045);
                require(!IsWindowEnabled(GetDlgItem(w,1045)),"The lounge search did not clear");
                SetWindowPos(w,nullptr,0,0,1280,900,SWP_NOZORDER|SWP_NOACTIVATE);
                require(GetDlgItem(w,1002)==nullptr,"Settings is duplicated in the header");
                require(GetDlgItem(w,1001)==nullptr,"Profile is still in the header");
                HWND hints{};
                while ((hints=FindWindowExW(nullptr,hints,TOOLTIPS_CLASSW,nullptr)))
                    if (GetWindow(hints,GW_OWNER)==w)break;
                require(hints!=nullptr,"Launcher hover hints are missing");
                wchar_t hint[512]{};
                TOOLINFOW tool{UINT(TTTOOLINFOW_V2_SIZE)};tool.uFlags=TTF_IDISHWND;tool.hwnd=w;
                tool.uId=reinterpret_cast<UINT_PTR>(GetDlgItem(w,101));tool.lpszText=hint;
                SendMessageW(hints,TTM_GETTEXTW,512,reinterpret_cast<LPARAM>(&tool));
                require(std::wstring(hint).find(L"Ctrl+1")!=std::wstring::npos,"Dock hints do not show the matching keyboard shortcut");
                click(w,1000);
                require(IsWindowVisible(GetDlgItem(w,1007)),"Profile customization did not open");
                {
                    const auto combo=GetDlgItem(w,1009);RECT field{};GetClientRect(combo,&field);
                    const auto palette=make_theme(initial.launcherTheme,initial.launcherAccent,initial.launcherColors);
                    const auto dc=GetDC(combo);const auto pixel=GetPixel(dc,field.right/2,field.bottom/2);ReleaseDC(combo,dc);
                    require(pixel==RGB(palette.field.r,palette.field.g,palette.field.b),
                            "Changing pages exposed a control background from the previous page");
                }

                SetWindowTextW(GetDlgItem(w,1007),L"UT");SetWindowTextW(GetDlgItem(w,1008),L"Local appearance");
                keyboard_choice(GetDlgItem(w,1009),3);key_press('S',VK_CONTROL);
                wait_until([&]{const auto saved=read_settings(settings_path());return !saved.profileStyles.empty() && saved.profileStyles[0].tagline=="Local appearance";},"Ctrl+S did not save the profile");
                const auto style=read_settings(settings_path());
                require(style.profileStyles.size()==1 && style.profileStyles[0].initials=="UT" &&
                            style.profileStyles[0].tagline=="Local appearance" && style.profileStyles[0].accent==3 &&
                            style.onlineKeys==initial.onlineKeys && style.onlineName==initial.onlineName,
                        "Profile customization changed identity or did not persist");
                {
                    const auto tab=GetDlgItem(w,101);RECT bounds{};GetClientRect(tab,&bounds);
                    const auto palette=make_theme(initial.launcherTheme,initial.launcherAccent,initial.launcherColors);
                    const auto dc=GetDC(tab);const auto pixel=GetPixel(dc,bounds.right/2,bounds.bottom-6);ReleaseDC(tab,dc);
                    require(pixel!=RGB(palette.accent.r,palette.accent.g,palette.accent.b),"The selected dock tab still has an underline");
                }
                std::cout<<"[ui:stage] profile image selection"<<std::endl;
                const auto portrait=root/L"My profile animation.gif";
                {std::ofstream out(portrait,std::ios::binary);out.write(reinterpret_cast<const char*>(openkai2::test_images::gif),sizeof(openkai2::test_images::gif));}
                SetWindowTextW(GetDlgItem(w,1008),L"Draft tagline");
                require(!GetDlgItem(w,1231),"The local-only picture setting is still present");
                choose_image(w,portrait,1040,L"Choose a profile picture");
                auto picture=read_settings(settings_path());
                require(picture.profileStyles[0].image.empty() && picture.profileStyles[0].sharing==0 &&
                        picture.profileStyles[0].tagline=="Local appearance","Choosing a picture saved unrelated profile edits");
                click(w,101);click(w,1000);
                wchar_t tagline[64]{};
                GetWindowTextW(GetDlgItem(w,1008),tagline,int(std::size(tagline)));
                require(std::wstring(tagline)==L"Draft tagline" &&
                        IsWindowEnabled(GetDlgItem(w,1041)) && IsWindowEnabled(GetDlgItem(w,1485)),
                        "Navigating away lost the profile draft");
                click(w,1485);
                GetWindowTextW(GetDlgItem(w,1008),tagline,int(std::size(tagline)));
                require(std::wstring(tagline)==L"Local appearance" && !IsWindowEnabled(GetDlgItem(w,1041)) &&
                        !IsWindowEnabled(GetDlgItem(w,1485)),"Discard did not restore the saved profile");
                drop_file(w,portrait);
                click(w,1010);
                picture=read_settings(settings_path());
                require(picture.profileStyles.size()==1 && !picture.profileStyles[0].image.empty() &&
                        picture.profileStyles[0].imageName=="My profile animation.gif" && std::filesystem::exists(portrait),
                        "Choosing a profile picture failed or removed the original");
                const auto copied=settings_path().parent_path()/"profiles"/"images"/picture.profileStyles[0].image;
                require(openkai2::speedrun::load_split_image(copied).frames.size()==4,"A profile GIF lost its animation");
                click(w,1010);
                require(read_settings(settings_path()).profileStyles[0].image==picture.profileStyles[0].image,
                        "Saving profile text discarded its picture");
                click(w,1041);
                require(read_settings(settings_path()).profileStyles[0].image==picture.profileStyles[0].image,
                        "Removing a picture published the edit before Save");
                click(w,1010);
                require(read_settings(settings_path()).profileStyles[0].image.empty() && std::filesystem::exists(portrait) &&
                        !IsWindowEnabled(GetDlgItem(w,1041)),"Removing a profile picture deleted the original or stayed enabled");
                drop_file(w,portrait);
                require(IsWindowEnabled(GetDlgItem(w,1041)) && IsWindowEnabled(GetDlgItem(w,1485)),
                        "Dropping a picture did not update the profile draft");
                keyboard_choice(GetDlgItem(w,1220),1);keyboard_choice(GetDlgItem(w,1221),1);keyboard_choice(GetDlgItem(w,1228),2);click(w,1010);
                picture=read_settings(settings_path());
                require(picture.profileStyles[0].pictureFit==1 && !picture.profileStyles[0].notifications && picture.profileStyles[0].availability==2,
                        "Profile picture framing or quiet mode was not saved");
                const auto savedStyle=read_settings(settings_path()).profileStyles[0];
                SendMessageW(w,WM_VSCROLL,SB_BOTTOM,0);
                keyboard_choice(GetDlgItem(w,1477),3,0);
                require(SendMessageW(GetDlgItem(w,1328),CB_GETCURSEL,0,0)==8 &&
                        read_settings(settings_path()).profileStyles[0].frame==savedStyle.frame,
                        "A profile preset did not preview its frame or saved before confirmation");
                click(w,1478);
                require(SendMessageW(GetDlgItem(w,1328),CB_GETCURSEL,0,0)==savedStyle.frame,
                        "Undo did not restore the old profile look");
                SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                click(w,1011);click(w,1010);
                const auto resetLook=read_settings(settings_path()).profileStyles[0];
                require(resetLook.sharing==0 && resetLook.image==savedStyle.image &&
                        resetLook.tagline==savedStyle.tagline && !resetLook.notifications && resetLook.availability==2,
                        "Resetting and saving a look changed the profile's picture or bio");
                Settings recovered;recovered.onlineName="Recovered profile";recovered.onlineProfiles={recovered.onlineName};recovered.onlineKeys={std::string(64,'c')};
                const auto recoveryPath=settings_path().parent_path()/"profiles"/"recovery"/"last-removed.ini";
                std::filesystem::create_directories(recoveryPath.parent_path());write_settings(recoveryPath,recovered);
                click(w,1000);require(IsWindowEnabled(GetDlgItem(w,1224)),"Profile recovery is unavailable");click(w,1224);
                auto restored=read_settings(settings_path());
                require(restored.onlineName=="Recovered profile" && restored.onlineKeys.back()==std::string(64,'c') && !std::filesystem::exists(recoveryPath),
                        "Profile recovery did not restore the original identity");
                keyboard_choice(GetDlgItem(w,1222),0);click(w,1223);
                require(read_settings(settings_path()).profileStyles.size()==1,"Copying a look saved it before confirmation");
                click(w,1010);
                restored=read_settings(settings_path());
                require(restored.profileStyles.size()==2 && restored.profileStyles.back().image==picture.profileStyles[0].image && restored.profileStyles.back().notifications && restored.profileStyles.back().availability==0,
                        "Copying appearance lost its picture or overwrote notification preferences");
                keyboard_choice(GetDlgItem(w,246),0);
                require(read_settings(settings_path()).onlineName==initial.onlineName,"The profile page cannot switch identities");
                click(w,1210);require(IsWindowVisible(GetDlgItem(w,1470)),"Notification inbox has no return action");
                require(!IsWindowVisible(GetDlgItem(w,1110)),"Settings search appeared in the notification inbox");
                click(w,1470);click(w,101);click(w,1000);
                key_press(VK_LEFT,VK_MENU);
                wait_until([&]{return IsWindowVisible(GetDlgItem(w,112)) && !IsWindowVisible(GetDlgItem(w,1007));},
                           "Alt+Left did not return from profile customization");
                click(w,102);
                SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                for(int id:{1000,1012,1042,1043,1044,1045})
                    require(IsWindowVisible(GetDlgItem(w,id)),"Online profile or browse controls are missing");
                for(int id:{240,246,247,248,1309})
                    require(!IsWindowVisible(GetDlgItem(w,id)),"Profile management is still on the Online page");
                std::cout<<"[ui:stage] safe profile removal and recovery"<<std::endl;
                click(w,1000);
                for(int id:{240,246,247,248,1309})
                    require(IsWindowVisible(GetDlgItem(w,id)),"Profile management is missing from the Profile page");
                const auto beforeRemoval=read_settings(settings_path());
                for(int answer:{IDNO,IDYES}) {
                    PostMessageW(GetDlgItem(w,248),BM_CLICK,0,0);
                    HWND confirm{};wait_until([&]{confirm=FindWindowW(L"#32770",L"Remove profile");return confirm!=nullptr;},"Profile removal did not ask for confirmation");
                    wait_until([&] {
                        const auto keep=GetDlgItem(confirm,IDNO);GUITHREADINFO info{sizeof info};
                        GetGUIThreadInfo(GetWindowThreadProcessId(confirm,nullptr),&info);
                        return keep && ((GetWindowLongPtrW(keep,GWL_STYLE)&BS_TYPEMASK)==BS_DEFPUSHBUTTON || info.hwndFocus==keep);
                    },"Profile deletion does not default to keeping the profile");
                    SendMessageW(GetDlgItem(confirm,answer),BM_CLICK,0,0);
                    wait_until([&]{return !IsWindow(confirm);},"Profile removal confirmation stayed open");
                    SendMessageW(w,WM_NULL,0,0);
                    require(read_settings(settings_path()).onlineProfiles.size()==beforeRemoval.onlineProfiles.size()-(answer==IDYES ? 1u : 0u),
                            "Profile removal ignored the confirmation choice");
                }
                click(w,1224);
                require(read_settings(settings_path()).onlineKeys.back()==beforeRemoval.onlineKeys[0],"Undo removal replaced the profile identity");
                click(w,102);SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                SetWindowTextW(GetDlgItem(w,1042),L"Kame House");
                require(IsWindowEnabled(GetDlgItem(w,1045)),"Online search cannot be cleared");
                click(w,1045);
                wchar_t query[128]{};GetWindowTextW(GetDlgItem(w,1042),query,128);
                require(!*query && !IsWindowEnabled(GetDlgItem(w,1045)),"Clearing online search left stale text or controls");
                keyboard_choice(GetDlgItem(w,1043),2);keyboard_choice(GetDlgItem(w,1044),1);
                require(read_settings(settings_path()).onlineRoomFilter==2 && read_settings(settings_path()).onlinePlayerFilter==1,
                        "Online room and friend filters did not save");
                const auto currentDpi=[](HWND window) {
                    const auto getDpi=reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
                    return getDpi ? getDpi(window) : 96u;
                }(w);
                for(int height:{680,960}) {
                    SetWindowPos(w,nullptr,0,0,MulDiv(1100,currentDpi,96),MulDiv(height,currentDpi,96),SWP_NOZORDER|SWP_NOACTIVATE);
                    for(int id:{1000,1012,1042,1043,1044,1045,243,244,245,256,258,259}) {
                        bool reachable=false;
                        for(int position:{SB_TOP,SB_BOTTOM}) {
                            SendMessageW(w,WM_VSCROLL,position,0);
                            if(!IsWindowVisible(GetDlgItem(w,id)))continue;
                            RECT bounds{},client{};GetWindowRect(GetDlgItem(w,id),&bounds);GetClientRect(w,&client);
                            MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&bounds),2);
                            if(bounds.top>=MulDiv(76,currentDpi,96) && bounds.bottom<=client.bottom-MulDiv(116,currentDpi,96))reachable=true;
                        }
                        require(reachable,"An Online action cannot be reached above the dock");
                    }
                }
                SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                click(w,1000);
                require(IsWindowVisible(GetDlgItem(w,1040)),"Online has no direct route to profile pictures");
                mouse_click(GetDlgItem(w,106),16,16);
                wait_until([&]{
                    wchar_t title[80]{};
                    GetWindowTextW(w,title,80);
                    return std::wstring(title).find(L"Settings")!=std::wstring::npos;
                },"Settings did not open before the search shortcut");
                key_press('F',VK_CONTROL);
                wait_until([&]{GUITHREADINFO info{sizeof info};GetGUIThreadInfo(GetWindowThreadProcessId(w,nullptr),&info);return info.hwndFocus==GetDlgItem(w,1110);},"Ctrl+F did not focus settings search");
                click(w,1201);
                SetWindowTextW(GetDlgItem(w,1110),L"music");
                require(IsWindowVisible(GetDlgItem(w,1487)),"A search with results elsewhere had no way to search all settings");
                click(w,1487);
                wchar_t allQuery[64]{};
                GetWindowTextW(GetDlgItem(w,1110),allQuery,int(std::size(allQuery)));
                require(std::wstring(allQuery)==L"music" && IsWindowVisible(GetDlgItem(w,154)) &&
                        !IsWindowVisible(GetDlgItem(w,151)),"Searching all settings lost its query or showed unrelated controls");
                click(w,1111);
                SendMessageW(w,WM_VSCROLL,SB_BOTTOM,0);
                click(w,106);
                const auto discordActivity=GetDlgItem(w,174);
                require(discordActivity!=nullptr,"The saved Discord preference has no launcher control");
                require(!read_settings(settings_path()).discordPresence,"Startup ignored the saved Discord preference");
                keyboard_choice(discordActivity,1);
                require(read_settings(settings_path()).discord_activity_choice()==1,"Game-only activity did not save from its dropdown");
                keyboard_choice(discordActivity,2);
                require(read_settings(settings_path()).discord_activity_choice()==2,"Launcher and game activity did not save from its dropdown");
                keyboard_choice(discordActivity,0);
                require(read_settings(settings_path()).discord_activity_choice()==0,"Turning activity off did not save from its dropdown");
                require(!GetDlgItem(w,1226),"Launcher settings still include Reduced motion");
                keyboard_choice(GetDlgItem(w,1227),1);
                require(!read_settings(settings_path()).helpHints,"Help hints were not saved");
                const auto undoHints=GetDlgItem(w,1114);
                require(IsWindowEnabled(undoHints),"Undo did not enable after changing help hints");
                reveal_control(undoHints);click(w,1114);
                require(read_settings(settings_path()).helpHints,"Undo did not restore help hints");
                click(w,1114);
                require(read_settings(settings_path()).discord_activity_choice()==2,"Second Undo did not restore Discord activity");
                click(w,1596);
                require(read_settings(settings_path()).discord_activity_choice()==0,"Redo did not reapply Discord activity");
                key_press('Z',VK_CONTROL,VK_SHIFT);
                wait_until([]{return !read_settings(settings_path()).helpHints;},"Ctrl+Shift+Z did not redo help hints");
                click(w,1114);
                keyboard_choice(GetDlgItem(w,1227),1);
                require(!IsWindowEnabled(GetDlgItem(w,1596)),"A new preference change did not clear Redo");
                click(w,1114);
                click(w,1200);

                SetWindowTextW(GetDlgItem(w,1110),L"graphics");
                require(IsWindowVisible(GetDlgItem(w,140)) && !IsWindowVisible(GetDlgItem(w,143)),
                        "Settings search did not filter and reflow sections");
                SetWindowTextW(GetDlgItem(w,1110),L"nothing matches");
                require(!IsWindowVisible(GetDlgItem(w,140)),"An unmatched settings search leaves controls visible");
                click(w,1111);
                for(int id=140;id<=150;++id) {
                    if(id==148)continue;
                    auto combo=GetDlgItem(w,id);
                    open_dropdown(combo);
                    SendMessageW(combo,CB_SHOWDROPDOWN,FALSE,0);
                }
                keyboard_choice(GetDlgItem(w,141),3);
                require(read_settings(settings_path()).fps==120,"FPS was not persisted by native interaction");
                SendMessageW(w,WM_COMMAND,MAKEWPARAM(141,CBN_SELCHANGE),LPARAM(GetDlgItem(w,141)));
                key_press('Z',VK_CONTROL);wait_until([&]{return read_settings(settings_path()).fps==240;},"Ctrl+Z did not undo the settings change");
                require(read_settings(settings_path()).fps==240 && !read_settings(settings_path()).discordPresence,
                        "Undo settings failed or changed unrelated preferences");
                wait_until([&]{return IsWindowEnabled(GetDlgItem(w,1114)) && IsWindowEnabled(GetDlgItem(w,1596));},
                           "Undo lost earlier preferences or did not enable Redo");
                keyboard_choice(GetDlgItem(w,141),3);
                open_dropdown(GetDlgItem(w,141));key_press(VK_HOME);
                wait_until([&]{return SendMessageW(GetDlgItem(w,141),CB_GETCURSEL,0,0)==0;},"A dropdown could not be previewed");
                require(read_settings(settings_path()).fps==120,"An unconfirmed dropdown choice was saved");
                SendMessageW(w,WM_APP+30,0,0);
                require(SendMessageW(GetDlgItem(w,141),CB_GETDROPPEDSTATE,0,0)!=0,
                        "An online list refresh closed an open settings dropdown");
                key_press(VK_ESCAPE);
                wait_until([&]{return !SendMessageW(GetDlgItem(w,141),CB_GETDROPPEDSTATE,0,0);},"Escape did not close the dropdown");
                require(read_settings(settings_path()).fps==120 && SendMessageW(GetDlgItem(w,141),CB_GETCURSEL,0,0)==3,
                        "Canceling a dropdown changed the saved preference");
                mouse_choice(GetDlgItem(w,144),1);
                require(read_settings(settings_path()).antialiasing==1,"Mouse anti-aliasing selection was not saved");
                mouse_choice(GetDlgItem(w,150),5);
                require(read_settings(settings_path()).audio && read_settings(settings_path()).volume==50,
                        "Audio preference was not persisted");
                keyboard_choice(GetDlgItem(w,149),1);
                require(read_settings(settings_path()).aspect==1,"Aspect ratio was not persisted");
                keyboard_choice(GetDlgItem(w,143),1);
                require(!IsWindowEnabled(GetDlgItem(w,142)),"Borderless resolution should follow the desktop");
                keyboard_choice(GetDlgItem(w,143),0);
                require(IsWindowEnabled(GetDlgItem(w,142))!=FALSE,"Windowed resolution remained disabled");
                mouse_choice(GetDlgItem(w,146),3);
                require(read_settings(settings_path()).upscaler==3,"FSR selection was not persisted");
                keyboard_choice(GetDlgItem(w,145),2);
                require(read_settings(settings_path()).textureFilter==2,"Texture filtering was not saved");
                click(w,101);click(w,1004);
                auto saves = GetDlgItem(w,126);
                require((GetWindowLongPtrW(saves,GWL_STYLE) & LBS_EXTENDEDSEL) != 0,
                        "Save list does not allow multiple selections");
                require(!IsWindowEnabled(GetDlgItem(w,128)), "Delete is enabled without any saves");
                keyboard_choice(GetDlgItem(w,175),1);
                wait_until([&]{return !IsWindowVisible(GetDlgItem(w,123));}, "Restore is visible in game-save view");
                keyboard_choice(GetDlgItem(w,175),0);
                keyboard_choice(GetDlgItem(w,148),0);
                require(!read_settings(settings_path()).autoBackups,"Backup preference did not persist");
                releaseUpdate = true;
                click(w,107);
                wait_until([&] { return IsWindowEnabled(GetDlgItem(w,161)) != FALSE; },
                           "Update preferences did not unlock after the check completed");
                keyboard_choice(GetDlgItem(w,161),0);
                keyboard_choice(GetDlgItem(w,160),0);
                require(read_settings(settings_path()).updateChannel==0,"Release channel was not persisted");
                auto persisted=read_settings(settings_path());
                require(!persisted.autoUpdates,"Changing another preference re-enabled automatic updates");
            } catch(...) {failure=std::current_exception();}
            releaseUpdate = true;
            if(w)PostMessageW(w,WM_CLOSE,0,0);
        });
        try {run_window();}catch(...) {driver.join();throw;}
        driver.join();
        if(failure)std::rethrow_exception(failure);
        std::thread reopened([&] {
            HWND w{};
            try {
                w = wait_launcher(); click(w,106);
                require(SendMessageW(GetDlgItem(w,141),CB_GETCURSEL,0,0)==3,
                        "Saved FPS was not restored when reopening the launcher");
                require(SendMessageW(GetDlgItem(w,144),CB_GETCURSEL,0,0)==1,
                        "Saved anti-aliasing was not restored");
                require(SendMessageW(GetDlgItem(w,149),CB_GETCURSEL,0,0)==1,
                        "Saved aspect ratio was not restored");
                require(SendMessageW(GetDlgItem(w,146),CB_GETCURSEL,0,0)==3,
                        "Saved FSR preference was not restored");
                click(w,173);
                const auto clear=read_settings(settings_path());
                require(clear.antialiasing==0 && clear.textureFilter==0 && clear.upscaler==2,
                        "Clear image preset was not saved");
                require(clear.fps==120 && clear.aspect==1 && !clear.autoBackups && !clear.autoUpdates,
                        "Clear image preset changed display pacing or save preferences");
                click(w,170);
                auto reset = read_settings(settings_path());
                require(reset.fps==120 && reset.aspect==1 && reset.antialiasing==0 &&
                        reset.width==1280 && reset.height==720 && reset.renderer=="d3d12",
                        "Graphics defaults did not reset");
                require(!reset.autoBackups && !reset.autoUpdates && reset.updateChannel==0,
                        "Reset graphics changed save/update preferences");
                require(!reset.discordPresence,"Reset graphics changed the Discord preference");
                require(reset.audio && reset.volume==50,"Reset graphics changed the audio preference");
                const auto dpiForWindow = reinterpret_cast<UINT(WINAPI *)(HWND)>(
                    GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"));
                const int dpi = dpiForWindow ? int(dpiForWindow(w)) : 96;
                for (int height : {860, 920, 1000}) {
                    SetWindowPos(w,nullptr,0,0,MulDiv(1000,dpi,96),MulDiv(height,dpi,96),
                                 SWP_NOZORDER|SWP_NOACTIVATE);
                    for(int id : {140,141,142,143,144,145,146,147,149,150,151,152,153,154,
                                  170,171,173,179,1210,1110,1111,1112,1113,1114}) {
                        if (id!=1210) reveal_control(GetDlgItem(w,id));
                        RECT bounds{},client{};GetWindowRect(GetDlgItem(w,id),&bounds);GetClientRect(w,&client);
                        MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&bounds),2);
                        require(bounds.left>=0 && bounds.top>=0 && bounds.right<=client.right &&
                                bounds.bottom<=client.bottom-MulDiv(110,dpi,96),
                                "A settings control overlaps the status footer or leaves the window");
                    }
                }
                keyboard_choice(GetDlgItem(w,303),7);keyboard_choice(GetDlgItem(w,302),2);
                require(read_settings(settings_path()).launcherTheme==2 && read_settings(settings_path()).launcherAccent==0 &&
                        read_settings(settings_path()).launcherColors==no_custom_colors(),"Choosing a named theme retained a different accent palette");
                click(w,1114);require(read_settings(settings_path()).launcherTheme==0 && read_settings(settings_path()).launcherAccent==7,
                        "Undo did not restore the previous theme and accent");
                keyboard_choice(GetDlgItem(w,302),0);
                const auto beforePaste=read_settings(settings_path());
                auto colors=no_custom_colors();
                colors[1]=0x72a8ff;
                const auto colorCode=look_code(2,1,colors);
                write_test_clipboard(w,std::wstring(colorCode.begin(),colorCode.end()));
                click(w,318);
                click(w,324);
                require(read_settings(settings_path()).launcherColors==colors,"Pasting a palette did not apply its colors");
                click(w,1471);
                SetWindowTextW(GetDlgItem(w,1101),L"undo settings");
                require(SendMessageW(GetDlgItem(w,1102),LB_GETCOUNT,0,0)==1,"Theme colors did not offer Undo");
                reveal_control(GetDlgItem(w,1103));
                click(w,1103);
                const auto afterUndo=read_settings(settings_path());
                require(afterUndo.launcherTheme==beforePaste.launcherTheme && afterUndo.launcherAccent==beforePaste.launcherAccent &&
                        afterUndo.launcherColors==beforePaste.launcherColors,"Undo did not restore the palette before paste");
                click(w,103);
                auto rules = GetDlgItem(w,290);
                require(rules && IsWindowVisible(rules), "Speedrun timing rules are missing");
                require((GetWindowLongPtrW(rules,GWL_STYLE)&ES_READONLY)!=0,
                        "Speedrun timing rules can be edited");
                wchar_t rulesText[4096]{};
                GetWindowTextW(rules,rulesText,4096);
                require(std::wstring(rulesText).find(L"logs\\speedruns")!=std::wstring::npos &&
                            std::wstring(rulesText).find(L"moderators")!=std::wstring::npos,
                        "The end of the timing rules was discarded");
                require(!IsWindowVisible(GetDlgItem(w,263)),"The split list covers its empty-state message");
                for(int height : {768,800,860,920,1000}) {
                    SetWindowPos(w,nullptr,0,0,MulDiv(1000,dpi,96),MulDiv(height,dpi,96),
                                 SWP_NOZORDER|SWP_NOACTIVATE);
                    SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                    for(int id : {177,178,236,222,264,265,266,267,268,290}) {
                        RECT client{};GetClientRect(w,&client);
                        const auto bounds=visible_bounds(w,GetDlgItem(w,id));
                        const auto message="A speedrun control overlaps the dock: id="+std::to_string(id)+
                            " requested="+std::to_string(height)+" dpi="+std::to_string(dpi)+
                            " client="+std::to_string(client.right)+","+std::to_string(client.bottom)+
                            " visible="+std::to_string(bounds.left)+","+std::to_string(bounds.top)+","+
                            std::to_string(bounds.right)+","+std::to_string(bounds.bottom);
                        wait_until([&] {
                            if(id==290 && !IsWindowVisible(GetDlgItem(w,id)))return true;
                            RECT actualClient{};GetClientRect(w,&actualClient);
                            const auto actual=visible_bounds(w,GetDlgItem(w,id));
                            return IsWindowVisible(GetDlgItem(w,id)) && actual.right>actual.left && actual.bottom>actual.top &&
                                actual.left>=0 && actual.top>=MulDiv(76,dpi,96) && actual.right<=actualClient.right &&
                                actual.bottom<=actualClient.bottom-MulDiv(116,dpi,96);
                        },message.c_str());
                    }
                    SendMessageW(w,WM_VSCROLL,SB_BOTTOM,0);
                    RECT bounds{},client{};GetWindowRect(rules,&bounds);GetClientRect(w,&client);
                    MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&bounds),2);
                    require(IsWindowVisible(rules) && bounds.top>=MulDiv(76,dpi,96) &&
                                bounds.bottom<=client.bottom-MulDiv(116,dpi,96),
                            "The full timing-rules field cannot be reached by scrolling");
                    SCROLLINFO pageBefore{sizeof(pageBefore),SIF_POS},pageAfter{sizeof(pageAfter),SIF_POS};
                    page_scroll(w,pageBefore);
                    wheel_over(w,290,-WHEEL_DELTA);page_scroll(w,pageAfter);
                    require(SendMessageW(rules,EM_GETFIRSTVISIBLELINE,0,0)>0 && pageBefore.nPos==pageAfter.nPos,
                            "Scrolling timing rules moved the launcher page");
                    SendMessageW(rules,EM_LINESCROLL,0,10000);
                    require(SendMessageW(rules,EM_GETFIRSTVISIBLELINE,0,0)>0,
                            "The remaining timing rules cannot be scrolled into view");
                    SendMessageW(rules,EM_LINESCROLL,0,-10000);
                }
                SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                SetWindowPos(w,nullptr,0,0,MulDiv(1000,dpi,96),MulDiv(680,dpi,96),SWP_NOZORDER|SWP_NOACTIVATE);
                SCROLLINFO wheel{sizeof(wheel),SIF_POS};page_scroll(w,wheel);
                require(wheel.nPos==0,"A resized page started at the wrong scroll position");
                SendMessageW(w,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(short(-60))),0);page_scroll(w,wheel);
                require(wheel.nPos==0,"A partial mouse-wheel step moved too far");
                SendMessageW(w,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(short(-60))),0);page_scroll(w,wheel);
                require(wheel.nPos>0,"High-resolution mouse-wheel steps were discarded");
                SendMessageW(w,WM_VSCROLL,SB_BOTTOM,0);
                require(IsWindowVisible(GetDlgItem(w,290)),"Timing rules cannot be reached in a short window");
                click(w,222);
                require(IsWindowVisible(GetDlgItem(w,1020)),"The split appearance list disappeared in a short window");
                require(IsWindowEnabled(GetDlgItem(w,1020)) && !IsWindowEnabled(GetDlgItem(w,294)),
                        "Split browsing requires activating a speedrun, or editing is enabled without a category");
                wheel_over(w,1020,-WHEEL_DELTA);
                page_scroll(w,wheel);
                require(SendMessageW(GetDlgItem(w,1020),LB_GETTOPINDEX,0,0)>0 && wheel.nPos==0,
                        "Scrolling the split list moved the launcher page");
                SendMessageW(w,WM_VSCROLL,SB_BOTTOM,0);
                require(IsWindowVisible(GetDlgItem(w,1020)) && IsWindowVisible(GetDlgItem(w,294)),
                        "Overlay controls cannot be reached by scrolling");
                for (int id : {1020,234}) {
                    auto clipped=CreateRectRgn(0,0,0,0);
                    RECT visiblePart{};
                    require(GetWindowRgn(GetDlgItem(w,id),clipped)!=ERROR && GetRgnBox(clipped,&visiblePart)!=NULLREGION && visiblePart.top>0,
                            "A list or dropdown overlaps the fixed header while scrolling");
                    DeleteObject(clipped);
                }
                SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                SetWindowPos(w,nullptr,0,0,MulDiv(1100,dpi,96),MulDiv(920,dpi,96),SWP_NOZORDER|SWP_NOACTIVATE);
                require(IsWindowVisible(GetDlgItem(w,177)),"Overlay editing has no category selector");
                keyboard_choice(GetDlgItem(w,177),1);
                for(int id:{294,1021,1022,1025})
                    require(IsWindowEnabled(GetDlgItem(w,id)),"Choosing a category in the overlay did not enable editing");
                require(!GetDlgItem(w,224) && !GetDlgItem(w,225),"The removed visibility checklist is still present");
                require(SendMessageW(GetDlgItem(w,1020),LB_GETCOUNT,0,0)==12,"Split customization has no editable rows");
                mouse_choice(GetDlgItem(w,226),1);
                require(read_settings(settings_path()).overlayCorner==1,"The overlay position was not saved");
                const auto list=GetDlgItem(w,1020);
                SendMessageW(list,LB_SETTOPINDEX,0,0);
                const auto point=control_center(w,1020);
                PostMessageW(GetDlgItem(w,226),WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(short(-WHEEL_DELTA))),MAKELPARAM(point.x,point.y));
                wait_until([&]{page_scroll(w,wheel);return SendMessageW(list,LB_GETTOPINDEX,0,0)>0 || wheel.nPos!=0;},
                           "The split list did not receive a wheel event sent to another control");
                require(wheel.nPos==0 && read_settings(settings_path()).overlayCorner==1 && SendMessageW(list,LB_GETCURSEL,0,0)==0,
                        "Scrolling splits changed the page, selected row or focused dropdown value");
                SendMessageW(list,LB_SETTOPINDEX,11,0);
                const auto lastTop=SendMessageW(list,LB_GETTOPINDEX,0,0);
                wheel_over(w,1020,-WHEEL_DELTA);page_scroll(w,wheel);
                require(SendMessageW(list,LB_GETTOPINDEX,0,0)==lastTop && wheel.nPos==0,
                        "The launcher scrolls when the split list reaches its end");
                SendMessageW(list,LB_SETTOPINDEX,0,0);
                wheel_over(w,1020,-60);wheel_over(w,1020,-60);page_scroll(w,wheel);
                require(SendMessageW(list,LB_GETTOPINDEX,0,0)>0 && wheel.nPos==0,
                        "Partial wheel steps do not scroll splits independently");
                SendMessageW(list,LB_SETTOPINDEX,0,0);
                SetWindowTextW(GetDlgItem(w,294),L"Raditz · Arrival");click(w,1025);
                auto appearance=read_settings(settings_path());
                require(appearance.splitStyles.size()==1 && appearance.splitStyles[0].name=="Raditz · Arrival" &&
                            appearance.splitStyles[0].run=="any.txt","A split name did not save under its category");
                require(!std::filesystem::exists(settings_path().parent_path()/"splits"/"any.txt"),"Editing a split name changed recorded times");
                const auto userImage=root/L"Owned animation.gif";
                {std::ofstream out(userImage,std::ios::binary);out.write(reinterpret_cast<const char*>(openkai2::test_images::gif),sizeof(openkai2::test_images::gif));}
                require(std::filesystem::exists(userImage) && std::filesystem::file_size(userImage)>0,"The picker fixture was not written");
                choose_image(w,userImage);
                appearance=read_settings(settings_path());
                require(appearance.splitStyles.size()==1 && openkai2::speedrun::valid_image_file(appearance.splitStyles[0].image) &&
                            !appearance.splitStyles[0].image.empty() && std::filesystem::exists(userImage),"A user's GIF was not attached or its original was removed");
                const auto media=settings_path().parent_path()/"overlay"/"images"/appearance.splitStyles[0].image;
                require(openkai2::speedrun::load_split_image(media).frames.size()==4,"Imported GIF animation was lost");
                const auto protectedItems=openkai2::speedrun::overlay_bit(openkai2::speedrun::show_ps2_time)|openkai2::speedrun::overlay_bit(openkai2::speedrun::show_status);
                require((appearance.overlayItems&protectedItems)==protectedItems,"PS2 time or verification could be hidden by customization");
                keyboard_choice(GetDlgItem(w,177),3);
                wchar_t customName[200]{};GetWindowTextW(GetDlgItem(w,294),customName,200);
                require(!*customName && !IsWindowEnabled(GetDlgItem(w,1023)),"Tournament splits inherited Dragon World names or images");
                keyboard_choice(GetDlgItem(w,177),1);
                GetWindowTextW(GetDlgItem(w,294),customName,200);
                require(std::wstring(customName)==L"Raditz · Arrival","Returning to a category lost its split appearance");
                click(w,1023);
                require(read_settings(settings_path()).splitStyles[0].image.empty() && std::filesystem::exists(userImage),"Removing an image deleted the original");
                click(w,1024);click(w,1021);
                require(SendMessageW(list,LB_GETCOUNT,0,0)==13,"A new split appearance row was not added");
                RECT added{},listClient{};GetClientRect(list,&listClient);
                SendMessageW(list,LB_GETITEMRECT,12,reinterpret_cast<LPARAM>(&added));
                require(SendMessageW(list,LB_GETCURSEL,0,0)==12 && added.top>=0 && added.bottom<=listClient.bottom,
                        "The new split row is selected but hidden below the list");
                SetWindowTextW(GetDlgItem(w,294),L"Bonus split");click(w,1025);
                drop_file(w,userImage);
                appearance=read_settings(settings_path());
                require(appearance.splitStyles.size()==1 && appearance.splitStyles[0].index==12 &&
                            appearance.splitStyles[0].name=="Bonus split" && !appearance.splitStyles[0].image.empty(),
                        "A newly added split cannot save its name and image");
                click(w,1470);
                reveal_control(GetDlgItem(w,222));click(w,222);
                require(SendMessageW(list,LB_GETCOUNT,0,0)==13,"Reopening the editor lost an added split");
                keyboard_choice(GetDlgItem(w,177),0);
                require(!IsWindowEnabled(GetDlgItem(w,1021)) && !IsWindowEnabled(GetDlgItem(w,1022)),
                        "Editing remains enabled without a category");
                keyboard_choice(GetDlgItem(w,177),1);
                SendMessageW(list,LB_SETCURSEL,12,0);
                SendMessageW(w,WM_COMMAND,MAKEWPARAM(1020,LBN_SELCHANGE),reinterpret_cast<LPARAM>(list));
                click(w,1024);
                require(SendMessageW(GetDlgItem(w,1020),LB_GETCOUNT,0,0)==12,"Resetting an added row left it behind");
                click(w,1470);
                reveal_control(GetDlgItem(w,266));
                SetWindowTextW(GetDlgItem(w,264),L"1:00:00.123");
                click(w,266);
                require(SendMessageW(GetDlgItem(w,263),LB_GETCOUNT,0,0)==1 &&
                            IsWindowVisible(GetDlgItem(w,263)),"An added split stays hidden");
                SendMessageW(GetDlgItem(w,263),LB_SETCURSEL,0,0);
                click(w,267);
                require(!IsWindowVisible(GetDlgItem(w,263)),"The empty split list was not hidden after removal");
                require(SendMessageW(GetDlgItem(w,177),CB_GETCOUNT,0,0)==9,
                        "Published speedrun categories are missing");
                keyboard_choice(GetDlgItem(w,177),3);
                GetWindowTextW(rules,rulesText,4096);
                require(std::wstring(rulesText).find(L"F9")!=std::wstring::npos &&
                            std::wstring(rulesText).find(L"manual")!=std::wstring::npos &&
                            !IsWindowEnabled(GetDlgItem(w,178)),
                        "Tournament timing controls or permadeath state are incorrect");
                SetWindowTextW(GetDlgItem(w,264),L"0:20.123");click(w,266);
                require(SendMessageW(GetDlgItem(w,263),LB_GETCOUNT,0,0)==1,"Tournament split was not saved");
                keyboard_choice(GetDlgItem(w,177),4);
                require(SendMessageW(GetDlgItem(w,263),LB_GETCOUNT,0,0)==0,"Tournament difficulties share splits");
                keyboard_choice(GetDlgItem(w,177),3);
                require(SendMessageW(GetDlgItem(w,263),LB_GETCOUNT,0,0)==1,"Tournament split was lost");
                SendMessageW(GetDlgItem(w,263),LB_SETCURSEL,0,0);click(w,267);
                for(int category : {6,7,8}) {
                    keyboard_choice(GetDlgItem(w,177),category);
                    require(IsWindowEnabled(GetDlgItem(w,178)),"Dragon World permadeath remained disabled");
                    require(read_settings(settings_path()).speedrun==unsigned(category),
                            "New category preference was not persisted");
                }
                keyboard_choice(GetDlgItem(w,177),0);
                SetWindowPos(w,nullptr,0,0,MulDiv(1000,dpi,96),MulDiv(768,dpi,96),SWP_NOZORDER|SWP_NOACTIVATE);
                for(auto route : {std::pair<WORD,int>{'1',112},{'6',160},{'4',185},{'5',1110},{'3',177},{'2',1042}}) {
                    SetForegroundWindow(w);
                    INPUT keys[4]{};
                    for(auto& key:keys)key.type=INPUT_KEYBOARD;
                    keys[0].ki.wVk=VK_CONTROL;keys[1].ki.wVk=route.first;
                    keys[2].ki.wVk=route.first;keys[2].ki.dwFlags=KEYEVENTF_KEYUP;
                    keys[3].ki.wVk=VK_CONTROL;keys[3].ki.dwFlags=KEYEVENTF_KEYUP;
                    require(SendInput(4,keys,sizeof(INPUT))==4,"Cannot submit page shortcut");
                    wait_until([&]{return IsWindowVisible(GetDlgItem(w,route.second))!=FALSE;},
                        ("Ctrl+"+std::string(1,char(route.first))+" did not show page control "+std::to_string(route.second)).c_str());
                }
                click(w,106);click(w,301);
                SendMessageW(GetDlgItem(w,295),LB_SETCURSEL,2,0);click(w,297);
                require(read_settings(settings_path()).tabOrder[3]==2,"Dock tabs cannot be moved freely across the old groups");
                key_press('4',VK_CONTROL);
                wait_until([&]{return IsWindowVisible(GetDlgItem(w,177));},"A moved tab's keyboard shortcut did not follow the dock");
                click(w,106);click(w,301);click(w,299);click(w,300);
                click(w,101);click(w,1004);
                RECT previous{};
                for(int id : {121,120,122,127}) {
                    RECT bounds{},client{};GetWindowRect(GetDlgItem(w,id),&bounds);GetClientRect(w,&client);
                    MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&bounds),2);
                    require(IsWindowVisible(GetDlgItem(w,id)) && bounds.left>=previous.right &&
                            bounds.right<=client.right && bounds.bottom<=client.bottom,
                            "Save tools overlap or are clipped at the minimum size");
                    previous=bounds;
                }
                require(!IsWindowEnabled(GetDlgItem(w,127)),"Unlocks were enabled without a verified disc");
                SetWindowTextW(GetDlgItem(w,1107),L"old backup");
                keyboard_choice(GetDlgItem(w,1108),1);
                keyboard_choice(GetDlgItem(w,175),1);
                require(GetWindowTextLengthW(GetDlgItem(w,1107))==0,"Game saves inherited the backup filter");
                SetWindowTextW(GetDlgItem(w,1107),L"my save");
                keyboard_choice(GetDlgItem(w,175),0);
                wchar_t backupQuery[64]{};
                GetWindowTextW(GetDlgItem(w,1107),backupQuery,int(std::size(backupQuery)));
                require(std::wstring(backupQuery)==L"old backup" && SendMessageW(GetDlgItem(w,1108),CB_GETCURSEL,0,0)==1,
                        "Switching views lost the backup search or sort");
                key_press('R',VK_CONTROL);
                require(GetWindowTextLengthW(GetDlgItem(w,1107))==10 && !IsWindowEnabled(GetDlgItem(w,1488)),
                        "Refreshing an empty backup list cleared its filter or enabled Show in folder");
                click(w,104);
                SetWindowTextW(GetDlgItem(w,186),L"Test mod");
                click(w,187);
                require(SendMessageW(GetDlgItem(w,180),LB_GETCOUNT,0,0)==1 && IsWindowVisible(GetDlgItem(w,180)),
                        "A created mod was not listed");
                SendMessageW(GetDlgItem(w,180),LB_SETCURSEL,0,0);
                click(w,181);
                const auto mods=openkai2::mods::scan_mods(openkai2::mods::default_mods_directory());
                require(mods.size()==1 && mods[0].name=="Test mod" && !mods[0].enabled,"Disabling a mod was not saved");
                // The mod contents and profiles can occupy separate scroll positions in the compact layout.
                const auto inside=[&](int id,const char* message) {
                    const auto control=GetDlgItem(w,id);
                    reveal_control(control);
                    RECT bounds{},client{};
                    GetWindowRect(control,&bounds);
                    GetClientRect(w,&client);
                    MapWindowPoints(nullptr,w,reinterpret_cast<POINT*>(&bounds),2);
                    if (bounds.left<0 || bounds.right>client.right)
                        throw std::runtime_error(std::string(message)+": id="+std::to_string(id));
                };
                for (int id=181;id<=192;++id) inside(id,"A mods control is clipped at the minimum window size");
                require(SendMessageW(GetDlgItem(w,189),LB_GETCOUNT,0,0)==1 && !IsWindowEnabled(GetDlgItem(w,192)),
                        "An empty mod's contents were not listed, or Remove character was enabled");
                SetWindowTextW(GetDlgItem(w,186),L"Renamed mod");
                click(w,190);
                require(openkai2::mods::scan_mods(openkai2::mods::default_mods_directory())[0].name=="Renamed mod",
                        "Renaming a mod was not saved");
                click(w,181);
                SetWindowTextW(GetDlgItem(w,186),L"Second mod");
                click(w,187);
                SetWindowTextW(GetDlgItem(w,1494),L"mod Second");
                require(SendMessageW(GetDlgItem(w,180),LB_GETCOUNT,0,0)==1,"Mod search did not narrow the load order");
                SendMessageW(GetDlgItem(w,180),LB_SETCURSEL,0,0);
                SendMessageW(w,WM_COMMAND,MAKEWPARAM(180,LBN_SELCHANGE),LPARAM(GetDlgItem(w,180)));
                click(w,181);
                const auto filteredMods=openkai2::mods::scan_mods(openkai2::mods::default_mods_directory());
                require(filteredMods.size()==2 && filteredMods[0].name=="Renamed mod" && filteredMods[0].enabled &&
                        filteredMods[1].name=="Second mod" && !filteredMods[1].enabled,
                        "Toggling a filtered mod changed the wrong load-order entry");
                click(w,1496);
                require(SendMessageW(GetDlgItem(w,180),LB_GETCOUNT,0,0)==2,"Clearing mod search did not restore the full load order");
                SendMessageW(GetDlgItem(w,1495),CB_SETCURSEL,3,0);
                SendMessageW(w,WM_COMMAND,MAKEWPARAM(1495,CBN_SELCHANGE),LPARAM(GetDlgItem(w,1495)));
                require(SendMessageW(GetDlgItem(w,180),LB_GETCOUNT,0,0)==0,"Conflict filter included non-conflicting mods");
                click(w,1496);
                require(SendMessageW(GetDlgItem(w,180),LB_GETCOUNT,0,0)==2,"Resetting the conflict filter did not show every mod");
                SendMessageW(w,WM_VSCROLL,SB_TOP,0);
                click(w,188);
                SendMessageW(GetDlgItem(w,205),CB_SETCURSEL,2,0);
                auto reordered=filteredMods;
                std::swap(reordered[0],reordered[1]);
                openkai2::mods::save_load_order(openkai2::mods::default_mods_directory(),reordered);
                SendMessageW(w,WM_COMMAND,MAKEWPARAM(184,BN_CLICKED),0);
                require(SendMessageW(GetDlgItem(w,205),CB_GETCURSEL,0,0)==1,
                        "Refreshing after a load order change selected a different import target");
                for(int id : {200,201,214,215,216,219,220})
                    inside(id,"An import tool control is clipped at the minimum window size");
                require(!IsWindowVisible(GetDlgItem(w,202)) && !IsWindowVisible(GetDlgItem(w,210)),
                        "Character lists were shown without a verified disc");
                require(!IsWindowEnabled(GetDlgItem(w,200)) && !IsWindowEnabled(GetDlgItem(w,220)),
                        "Reading or reporting was enabled without a disc");
                click(w,215);
                require(!IsWindowVisible(GetDlgItem(w,202)),"Stages showed the character list");
                click(w,214);
                require(IsWindowVisible(GetDlgItem(w,1470)),"The import tool has no Back action");
                click(w,1470);
                require(IsWindowVisible(GetDlgItem(w,180))!=FALSE,"Back to mods did not return to the mods page");
                std::cout<<"[ui:stage] display scale and work-area bounds"<<std::endl;
                MONITORINFO screen{sizeof screen};require(GetMonitorInfoW(MonitorFromWindow(w,MONITOR_DEFAULTTONEAREST),&screen)!=FALSE,"Cannot read the display work area");
                RECT original{};GetWindowRect(w,&original);
                const auto getDpi=reinterpret_cast<UINT(WINAPI*)(HWND)>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow"));
                const UINT originalDpi=getDpi ? getDpi(w) : 96;
                RECT suggested{screen.rcWork.left+16,screen.rcWork.top+16,screen.rcWork.right+640,screen.rcWork.bottom+640};
                SendMessageW(w,WM_DPICHANGED,MAKEWPARAM(192,192),LPARAM(&suggested));
                MINMAXINFO limits{};SendMessageW(w,WM_GETMINMAXINFO,0,LPARAM(&limits));
                RECT scaled{};GetWindowRect(w,&scaled);
                require(scaled.left>=screen.rcWork.left && scaled.top>=screen.rcWork.top && scaled.right<=screen.rcWork.right && scaled.bottom<=screen.rcWork.bottom,
                        "Changing display scale pushed the launcher outside its monitor");
                require(limits.ptMinTrackSize.x<=screen.rcWork.right-screen.rcWork.left && limits.ptMinTrackSize.y<=screen.rcWork.bottom-screen.rcWork.top,
                        "The minimum launcher size exceeds the monitor at 200% scale");
                SendMessageW(w,WM_DPICHANGED,MAKEWPARAM(originalDpi,originalDpi),LPARAM(&original));

            } catch (...) { failure=std::current_exception(); }
            if(w)PostMessageW(w,WM_CLOSE,0,0);
        });
        try { run_window(); } catch (...) { reopened.join();throw; }
        reopened.join();
        if(failure)std::rethrow_exception(failure);
        std::cout<<"Launcher native interaction passed: popup height, mouse/keyboard selection, background checks, persistence across restart, reset and minimum-size layout.\n";
        return 0;
    }catch(const std::exception &e) {std::cerr<<"::error title=Launcher interaction::"<<e.what()<<'\n';return 1;}
}
