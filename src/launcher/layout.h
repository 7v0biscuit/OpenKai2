// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <sstream>

namespace openkai2::launcher::ui {

struct Cell { int x, y, width, height; };

inline Cell actionCell(int left,int width,int row,int index,int count,int height=36,int gap=10) {
    const int start=(width+gap)*index/count;
    const int end=(width+gap)*(index+1)/count;
    return {left+start,row,end-start-gap,height};
}

struct OnlineLayout {
    static constexpr int profileBottom=228, sectionNav=244, top=296;
    static constexpr int search=top+58, list=top+102, listBottom=list+208, detail=listBottom+16;
    static constexpr int roomActions=detail+58, peopleActions=listBottom+12;
    static constexpr int hostRows=top+62, directTop=hostRows+4*56+20;
    int left, right, inner;

    explicit OnlineLayout(int width,int x=36) : left(x),right(x+width),inner(width-40) {}
    Cell action(int row,int index,int count,int height=36) const {
        return actionCell(left+20,inner,row,index,count,height);
    }
    static constexpr int height(int section) {
        return section==0 ? roomActions+70 : section==1 ? peopleActions+70 : directTop+126;
    }
};

struct ToastLayout {
    static constexpr int height=88, gap=10, margin=16, preferredWidth=392, maxVisible=3;
    int right, width, top, visible;

    ToastLayout(int clientWidth,int start,int bottom,const Cell& card={})
        : right(clientWidth-margin),width(std::min(preferredWidth,clientWidth-2*margin)),top(start),visible(0) {
        if (card.width>0) {
            if (card.x-margin-gap>=300) {
                right=card.x-gap;
                width=std::min(preferredWidth,right-margin);
            } else {
                top=std::max(top,card.y+card.height+gap);
            }
        }
        if (width>=220) visible=std::clamp((bottom-top+gap)/(height+gap),0,maxVisible);
    }
};

enum class WaveLayout { original, glassDeck, orbit, prism, strata, midnightConsole };
struct WaveTemplate {
    const wchar_t* name;
    double anchor, row;
    int categorySpacing, itemSpacing, itemOffset;
    uint32_t accent;
};
inline constexpr std::array<WaveTemplate,6> waveTemplates{{
    {L"Original Wave",    0.27, 0.29, 156, 70,  96, 0xffe2aa},
    {L"Glass Deck",       0.22, 0.26, 134, 69, 108, 0xa4ebff},
    {L"Orbit",            0.48, 0.24, 106, 73, 112, 0xffce9a},
    {L"Prism",            0.31, 0.31, 142, 77, 110, 0xe5b4ff},
    {L"Strata",           0.19, 0.23, 118, 60,  87, 0xbdf9c6},
    {L"Midnight Console", 0.37, 0.36, 120, 69,  92, 0x9cbcff},
}};

inline constexpr size_t waveTemplateIndex(unsigned value) {
    return value < waveTemplates.size() ? value : 0;
}

// Restrict a canvas scroll copy to both the bitmap and the visible client.
// Tiny/minimized windows and DPI rounding must never produce a negative byte count.
struct ScrollCopy {
    int source, destination, rows;
    ScrollCopy(int canvasHeight,int sourceTop,int destinationTop,int requestedRows,int clientHeight)
        : source(std::clamp(sourceTop,0,std::max(0,canvasHeight))),
          destination(std::clamp(destinationTop,0,std::max(0,canvasHeight))),
          rows(std::max(0,std::min({requestedRows,canvasHeight-source,canvasHeight-destination,
                                   clientHeight-destination}))) {}
};

inline bool matchesTerms(const std::wstring& text,const std::wstring& query) {
    std::wistringstream words(query);std::wstring word;
    while(words>>word) {
        if(word==L"open" || word==L"go" || word==L"to" || word==L"change")continue;
        if(text.find(word)==std::wstring::npos)return false;
    }
    return true;
}

struct SettingsLayout {
    static constexpr int top=224, padding=24, gap=16, header=68, row=72, fieldHeight=40, listRow=56;
    int left, width, columns, column;
    bool list;
    int start=top;
    std::array<int,4> sections{};
    static constexpr std::array<int,4> fields{6,8,7,13};

    explicit SettingsLayout(int contentWidth,int contentLeft=36,bool listMode=false,int startTop=top) : left(contentLeft),width(contentWidth),
        columns(listMode ? 1 : contentWidth<1040 ? 2 : 3),column((contentWidth-2*padding-(columns-1)*gap)/columns),list(listMode),start(startTop) {
        filter(L"");
    }
    int rowHeight() const {return list ? listRow : row;}
    int rows(int count) const {return (count+columns-1)/columns;}
    int bottom(int y,int count) const {return y+header+rows(count)*rowHeight()+(list ? 4 : 12);}
    int labelWidth() const {return std::clamp(width*2/5,96,420);}
    Cell field(int y,int index) const {
        if(list) return {left+padding+labelWidth(),y+header+index*listRow+8,width-2*padding-labelWidth(),fieldHeight};
        return {left+padding+(index%columns)*(column+gap),y+header+(index/columns)*row+20,column,fieldHeight};
    }
    Cell label(int y,int index) const {
        if(list) return {left+padding,y+header+index*listRow+20,labelWidth()-16,16};
        auto c=field(y,index);c.y-=20;c.height=16;return c;
    }
    void filter(const std::wstring& query) {
        static const wchar_t* words[]={
            L"display window mode resolution aspect ratio frame rate cap fps vsync audio volume",
            L"graphics renderer anti aliasing texture filtering upscaling presets fsr internal resolution image effect sharpen vibrant colors crt scanlines retro glow brightness gamma",
            L"game cpu difficulty hd textures music randomizer ps2 load times counter run ahead input lag latency",
            L"launcher theme accent colors tabs start page appearance discord activity privacy animation reduced motion help hints tooltips interface style wave home layout templates glass deck orbit prism strata midnight console ps3 menu sky namek sunset night emblem dragon ball clock time 12 24 hour background galaxy nebula milky way stars space game cover picture box art"};
        int next=start;
        for(size_t i=0;i<sections.size();++i) {
            const bool match=matchesTerms(words[i],query);
            sections[i]=match ? next : -1;
            if(match)next=bottom(next,fields[i])+20;
        }
    }
    int height() const {
        int result=680;
        for(size_t i=0;i<sections.size();++i)
            if(sections[i]>=0)result=std::max(result,bottom(sections[i],fields[i])+56);
        return result;
    }
};

struct DockLayout {
    int cell, left, top;
    DockLayout(int width,int height,int count) : cell(std::min(112,(width-88)/std::max(1,count))),
        left((width-cell*count)/2),top(height-112) {}
};

}
