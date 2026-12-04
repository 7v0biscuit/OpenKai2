// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <windows.h>
#include <algorithm>
#include <cwctype>
#include <string>

namespace openkai2::launcher {

// The edit retains focus, including its selection and password masking.
class ControllerKeyboard {
    HWND popup_{}, edit_{};
    HFONT font_{};
    int key_=0, page_=0;
    static constexpr int cols=10, rows=4;
    static constexpr const wchar_t *letters=L"1234567890qwertyuiopasdfghjkl-zxcvbnm., ";
    static constexpr const wchar_t *symbols=L"1234567890!@#$%&*()_+=[]{}:;?/\\~`^|<>.' ";
    static_assert(std::char_traits<wchar_t>::length(letters)==rows*cols);
    static_assert(std::char_traits<wchar_t>::length(symbols)==rows*cols);
    wchar_t character() const {
        const wchar_t value=(page_==2 ? symbols : letters)[key_];
        return page_==1 ? wchar_t(std::towupper(value)) : value;
    }
    static LRESULT CALLBACK proc(HWND w,UINT msg,WPARAM wp,LPARAM lp) {
        if (msg==WM_NCCREATE) SetWindowLongPtrW(w,GWLP_USERDATA,LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
        auto *self=reinterpret_cast<ControllerKeyboard*>(GetWindowLongPtrW(w,GWLP_USERDATA));
        if (msg==WM_NCDESTROY && self) self->popup_=nullptr;
        if (!self || msg!=WM_PAINT) return DefWindowProcW(w,msg,wp,lp);
        PAINTSTRUCT ps{};const auto dc=BeginPaint(w,&ps);
        RECT area{};GetClientRect(w,&area);
        const auto fill=[&](RECT r,COLORREF c){SetDCBrushColor(dc,c);FillRect(dc,&r,HBRUSH(GetStockObject(DC_BRUSH)));};
        fill(area,RGB(13,25,47));SetBkMode(dc,TRANSPARENT);SelectObject(dc,self->font_);
        for (int i=0;i<cols*rows;++i) {
            const int row=i/cols,col=i%cols;
            RECT cell{6+(area.right-12)*col/cols,5+(area.bottom-42)*row/rows,
                      4+(area.right-12)*(col+1)/cols,3+(area.bottom-42)*(row+1)/rows};
            fill(cell,i==self->key_ ? RGB(59,104,149) : RGB(29,48,73));
            const wchar_t c=(self->page_==2 ? symbols : letters)[i];
            wchar_t label[2]{self->page_==1 ? wchar_t(std::towupper(c)) : c,0};
            SetTextColor(dc,RGB(231,241,255));
            DrawTextW(dc,c==L' ' ? L"␣":label,-1,&cell,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        }
        RECT footer{6,area.bottom-36,area.right-6,area.bottom-3};
        DrawTextW(dc,L"A  Type     X  Delete     Y  Case / symbols     B  Done",-1,&footer,DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
        EndPaint(w,&ps);return 0;
    }
public:
    ~ControllerKeyboard(){close();}
    void close(){if(popup_)DestroyWindow(popup_);popup_=nullptr;edit_=nullptr;}
    bool active() const {return popup_!=nullptr;}
    bool valid() const {return edit_ && GetFocus()==edit_ && IsWindowVisible(edit_) && IsWindowEnabled(edit_);}
    bool open(HWND edit,HFONT font) {
        wchar_t kind[16]{};GetClassNameW(edit,kind,16);
        if (_wcsicmp(kind,L"Edit") || (GetWindowLongPtrW(edit,GWL_STYLE)&ES_READONLY)) return false;
        close();edit_=edit;font_=font;key_=10;page_=0;
        WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.hInstance=GetModuleHandleW(nullptr);wc.lpszClassName=L"OpenKai2.ControllerKeyboard";
        RegisterClassW(&wc);
        RECT field{};GetWindowRect(edit,&field);
        MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(edit,MONITOR_DEFAULTTONEAREST),&monitor);
        const auto& bounds=monitor.rcWork;
        const int width=std::min(520L,bounds.right-bounds.left),height=std::min(202L,bounds.bottom-bounds.top);
        const int x=std::clamp(field.left,bounds.left,bounds.right-width);
        const int y=std::clamp(field.bottom+height<=bounds.bottom ? field.bottom : field.top-height,bounds.top,bounds.bottom-height);
        popup_=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,L"Controller keyboard",WS_POPUP|WS_BORDER,
            x,y,width,height,GetAncestor(edit,GA_ROOT),nullptr,wc.hInstance,this);
        if(popup_)ShowWindow(popup_,SW_SHOWNOACTIVATE);
        return active();
    }
    void move(int dx,int dy) {key_=((key_/cols+dy+rows)%rows)*cols+(key_%cols+dx+cols)%cols;InvalidateRect(popup_,nullptr,FALSE);}
    void changePage(){page_=(page_+1)%3;InvalidateRect(popup_,nullptr,FALSE);}
    void type(){SendMessageW(edit_,WM_CHAR,character(),1);}
    void erase(){SendMessageW(edit_,WM_CHAR,VK_BACK,1);}
};
}
