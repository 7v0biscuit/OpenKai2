// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cwctype>
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <sstream>
#include <utility>
#include <vector>
#include "launcher/features.h"

namespace openkai2::launcher::ui {

inline constexpr unsigned animationFrameRate=240;

struct Cell { int x, y, width, height; };

inline Cell actionCell(int left,int width,int row,int index,int count,int height=36,int gap=10) {
    const int start=(width+gap)*index/count;
    const int end=(width+gap)*(index+1)/count;
    return {left+start,row,end-start-gap,height};
}

struct FinderLayout {
    static constexpr int panelTop=20, heading=35, hint=72, search=106, results=152;
    static constexpr int minimumHeight=290, actionHeight=38;
    int height;
    explicit FinderLayout(int viewport) : height(std::max(minimumHeight,viewport)) {}
    int footer() const {return height-59;}
    int listHeight() const {return footer()-results-12;}
};

enum class ProfileComposition { portrait, orbit, split, panorama };

inline ProfileComposition profileComposition(unsigned backdrop) {
    using Type=ProfileComposition;
    constexpr std::array layouts{Type::portrait,Type::portrait,Type::orbit,Type::split,
        Type::split,Type::panorama,Type::split,Type::portrait,Type::split,Type::orbit,
        Type::panorama,Type::panorama,Type::panorama,Type::orbit,Type::portrait,Type::orbit};
    return backdrop<layouts.size() ? layouts[backdrop] : Type::portrait;
}

inline const wchar_t* profileCompositionName(ProfileComposition composition) {
    constexpr const wchar_t* names[]{L"Portrait",L"Orbit",L"Split",L"Panorama"};
    return names[static_cast<unsigned>(composition)];
}

// Allow for the outer facets and their highlights.
constexpr int profileFrameExtent(int portraitRadius) {
    return ((portraitRadius+portraitRadius/8)*88+63)/64+3;
}

struct ProfileIdentityLayout {
    int portraitX,portraitY,radius;
    Cell copy;
    bool centered=false;

    ProfileIdentityLayout(Cell cover,ProfileComposition composition) {
        const int right=cover.x+cover.width, bottom=cover.y+cover.height;
        const int padding=std::clamp(cover.width/32,12,26);
        radius=std::clamp(std::min({(cover.height-10)/3,cover.width/9,66}),16,66);
        portraitY=cover.y+cover.height/2;
        if (composition==ProfileComposition::orbit && cover.height>=126) {
            centered=true;
            radius=std::clamp((cover.height-90)/3,16,34);
            const int extent=profileFrameExtent(radius);
            portraitX=cover.x+cover.width/2;
            portraitY=cover.y+extent+5;
            const int copyTop=portraitY+extent+5;
            copy={cover.x+padding,copyTop,cover.width-2*padding,bottom-copyTop-7};
        } else if (composition==ProfileComposition::split || composition==ProfileComposition::panorama) {
            const bool panorama=composition==ProfileComposition::panorama;
            if (panorama) radius=std::max(16,radius*4/5);
            const int extent=profileFrameExtent(radius);
            portraitX=right-padding-extent-(panorama ? cover.width/14 : 0);
            if (panorama) portraitY=bottom-extent-8;
            const int copyTop=cover.y+(panorama ? padding : std::max(9,cover.height/7));
            copy={cover.x+padding,copyTop,portraitX-extent-cover.x-padding-9,bottom-copyTop-8};
        } else {
            const int extent=profileFrameExtent(radius);
            portraitX=cover.x+padding+extent;
            const int copyLeft=portraitX+extent+9;
            const int copyTop=cover.y+std::max(8,cover.height/8);
            copy={copyLeft,copyTop,right-copyLeft-padding,bottom-copyTop-8};
        }
    }
};

struct ProfileGalleryLayout {
    static constexpr int toolbarTop=118,controlsTop=166,previewTop=252,cardHeight=260,gap=18;
    int left,width;
    bool stacked;
    explicit ProfileGalleryLayout(int x,int span):left(x),width(span),stacked(span<850) {}
    bool stackedControls() const {return width<700;}
    int toolbarBottom() const {return stackedControls() ? 274 : 224;}
    Cell control(int slot) const {
        if (stackedControls())
            return actionCell(left+8,width-16,slot<2 ? controlsTop : controlsTop+51,slot%2,2,37,10);
        const int actions=290;
        if (slot>=2) return actionCell(left+width-actions,actions-8,controlsTop,slot-2,2,37,10);
        return actionCell(left+8,width-actions-26,controlsTop,slot,2,37,12);
    }
    Cell preview(int side) const {
        const int y=previewTop+(stackedControls() ? 50 : 0);
        if (stacked) return {left,y+side*(cardHeight+gap+32),width,cardHeight};
        const int first=(width-gap)/2;
        return side==0 ? Cell{left,y,first,cardHeight} :
            Cell{left+first+gap,y,width-first-gap,cardHeight};
    }
    int height() const { const auto last=preview(1);return last.y+last.height+75; }
};

struct OnlineLayout {
    static constexpr int profileBottom=236, top=252, search=top+58, list=top+102;
    static constexpr int hostRows=top+62, directTop=hostRows+4*56+20;
    int left, right, inner, listBottom, detail, roomActions, peopleActions;

    explicit OnlineLayout(int width,int x=36,int listHeight=208)
        : left(x),right(x+width),inner(width-40),listBottom(list+listHeight),detail(listBottom+16),
          roomActions(detail+58),peopleActions(listBottom+12) {}
    Cell action(int row,int index,int count,int height=36) const {
        return actionCell(left+20,inner,row,index,count,height);
    }
    int height(int section) const {
        return section==0 ? roomActions+70 : section==2 ? directTop+126 : peopleActions+70;
    }
};

struct ToastLayout {
    static constexpr int height=100, gap=10, margin=16, preferredWidth=392, maxVisible=3;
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

struct OriginalWaveLayout {
    double anchor=0.27, row=0.29;
    int categorySpacing=156, itemSpacing=70, itemOffset=96;
    uint32_t accent=0xffe2aa;
};

inline constexpr OriginalWaveLayout originalWave{};
inline constexpr std::array<const wchar_t*,6> waveTemplates{{
    L"Original Wave",L"Glass Deck",L"Orbit",L"Prism",L"Strata",L"Midnight Console"
}};

inline constexpr size_t waveTemplateIndex(unsigned value) {
    return value < waveTemplates.size() ? value : 0;
}

enum class LayoutNavigation { left, bottom, top, right, commandRail };
struct LauncherLayout {
    LayoutNavigation navigation;
    uint32_t background, surface, accent;
    int rail, gutter, header, footer, homeColumns, settingsColumns;
};

inline constexpr std::array<LauncherLayout,5> launcherLayouts{{
    {LayoutNavigation::left,        0x081827, 0x142e43, 0xa4ebff, 168, 24, 76, 44, 2, 2},
    {LayoutNavigation::bottom,      0x191426, 0x38263b, 0xffcd9a,   0, 48, 68, 94, 3, 1},
    {LayoutNavigation::top,         0x1e102e, 0x402650, 0xe8afff,   0, 28, 118, 44, 3, 3},
    {LayoutNavigation::right,       0x101f1a, 0x22382e, 0xc1f2be, 154, 26, 70, 42, 1, 1},
    {LayoutNavigation::commandRail, 0x0b101c, 0x19253c, 0xa5bbff,  70, 32, 88, 48, 2, 3},
}};

static_assert(launcherLayouts.size()+1==waveTemplates.size());

struct LayoutViewport {
    int left, right, header, footer, rail;
    LayoutViewport(int width, const LauncherLayout& design)
        : left(design.gutter),right(design.gutter),header(design.header),footer(design.footer),
          rail(std::min(design.rail,std::max(48,width-730))) {
        if (design.navigation==LayoutNavigation::left || design.navigation==LayoutNavigation::commandRail)
            left+=rail;
        if (design.navigation==LayoutNavigation::right)
            right+=rail;
    }
};

inline Cell layoutNavigationCell(const LauncherLayout& design, const LayoutViewport& view,
                                 int width,int height,int index,int count,bool home) {
    const int top=home ? 108 : view.header+14;
    switch(design.navigation) {
    case LayoutNavigation::left: return {12,top+index*43,view.rail-18,37};
    case LayoutNavigation::right: return {width-view.rail+5,top+index*43,view.rail-17,37};
    case LayoutNavigation::commandRail: return {8,top+index*43,view.rail-16,37};
    case LayoutNavigation::bottom:
        return actionCell(view.left,width-view.left-view.right,height-79,index,count,43,8);
    case LayoutNavigation::top:
        return actionCell(view.left,width-view.left-view.right,home ? 82 : 67,index,count,40,6);
    }
    return {};
}

struct HomeLayout {
    int left,width,top,bottom,columns,tileHeight,gap,capacity,start;
    HomeLayout(const LauncherLayout& design,const LayoutViewport& view,int clientWidth,int height,int selected)
        : left(view.left),width(clientWidth-view.left-view.right),
          top(design.navigation==LayoutNavigation::top ? 212 : 178),
          bottom(height-view.footer-20),columns(design.homeColumns),
          tileHeight(design.navigation==LayoutNavigation::bottom ? 92 :
              design.navigation==LayoutNavigation::right ? 43 : 63),
          gap(design.navigation==LayoutNavigation::right ? 4 : 10),
          capacity(columns*std::max(1,(bottom-top+gap)/(tileHeight+gap))),
          start(selected/capacity*capacity) {
        if (design.navigation==LayoutNavigation::commandRail && width>=650) {
            const int preview=width/3;
            left+=preview+16;
            width-=preview+16;
        }
    }
    Cell action(int index) const {
        return actionCell(left,width,top+index/columns*(tileHeight+gap),index%columns,columns,tileHeight,gap);
    }
};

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

struct ScrollRail {
    int top, length, limit, thumbLength, thumbTop;

    ScrollRail(int viewportTop,int viewportHeight,int canvasHeight,int scroll)
        : top(viewportTop+10),length(std::max(0,viewportHeight-20)),
          limit(std::max(0,canvasHeight-viewportHeight)),
          thumbLength(std::min(length,std::max(28,int(int64_t(length)*viewportHeight/std::max(1,canvasHeight))))),
          thumbTop(top+(limit ? int(int64_t(length-thumbLength)*std::clamp(scroll,0,limit)/limit) : 0)) {}

    bool usable() const {return limit>0 && length>thumbLength;}
    int positionFor(int y,int offset) const {
        const int travel=length-thumbLength;
        if (!usable()) return 0;
        return int(int64_t(std::clamp(y-offset-top,0,travel))*limit/travel);
    }
};

inline std::vector<std::wstring> searchTerms(const std::wstring& query) {
    std::wistringstream words(query);
    std::vector<std::wstring> terms;
    for (std::wstring word;words>>word;)
        if (word!=L"open" && word!=L"go" && word!=L"to" && word!=L"change") terms.push_back(std::move(word));
    return terms;
}

inline bool matchesTerms(const std::wstring& text,const std::wstring& query) {
    const auto terms=searchTerms(query);
    return std::all_of(terms.begin(),terms.end(),[&](const auto& word){return text.find(word)!=std::wstring::npos;});
}

struct SettingsLayout {
    static constexpr int top=224, padding=24, gap=16, header=68, row=72, fieldHeight=40, listRow=56;
    int left, width, columns, column;
    bool list;
    int start=top;
    std::array<int,4> sections{};
    static constexpr int max_fields=12+int(feature_count);
    static constexpr std::array<int,4> fields{7,9,8,12+int(feature_count)};
    struct SearchField { const wchar_t *label,*terms; };
    static constexpr SearchField catalog[4][12]={
        {{L"WINDOW MODE",L"window mode fullscreen borderless windowed"},
         {L"RESOLUTION",L"resolution size dimensions 720p 1080p"},
         {L"ASPECT RATIO",L"aspect ratio widescreen 4:3 16:9"},
         {L"FRAME RATE CAP",L"frame rate cap fps limit 60 120 180 240"},
         {L"HIGH FRAME RATE",L"high frame rate fps 120 180 240 smooth interpolation"},
         {L"VSYNC",L"vsync vertical sync tearing"},
         {L"GAME AUDIO",L"game audio sound volume mute"}},
        {{L"RENDERER",L"renderer graphics backend direct3d d3d12 dx12 vulkan cpu gpu software"},
         {L"ANTI-ALIASING",L"anti-aliasing anti aliasing aa msaa jagged edges"},
         {L"TEXTURE FILTERING",L"texture filtering nearest linear anisotropic"},
         {L"UPSCALING",L"upscaling upscaler fsr fidelityfx"},
         {L"INTERNAL RESOLUTION",L"internal resolution scale native 2x 3x 4x"},
         {L"IMAGE EFFECT",L"image effect sharpen vibrant colors crt scanlines retro glow bloom rtx lighting ray tracing ambient occlusion"},
         {L"COLOR CORRECTION",L"color correction colour grading natural warm cool film vivid tone mapping"},
         {L"BRIGHTNESS",L"brightness gamma exposure"},
         {L"IMAGE PRESETS",L"image presets reset graphics defaults clear effect"}},
        {{L"CPU DIFFICULTY",L"cpu difficulty opponent level challenge"},
         {L"HD TEXTURES",L"hd textures texture pack replacements"},
         {L"MUSIC",L"music soundtrack bgm"},
         {L"FPS COUNTER",L"fps counter frame rate overlay"},
         {L"RANDOMIZER",L"randomizer fighters roster"},
         {L"PS2 LOAD TIMES",L"ps2 load times loading fast disc timing"},
         {L"RUN-AHEAD",L"run-ahead run ahead input lag latency"},
         {L"BUDOKAI 1 HUD",L"hud layout capsules safe area overscan edges budokai 1"}},
        {{L"THEME",L"theme colors palette appearance"},
         {L"ACCENT COLOR",L"accent color colour rainbow"},
         {L"START ON",L"start on start page startup default tab"},
         {L"DISCORD ACTIVITY",L"discord activity presence privacy status"},
         {L"HELP HINTS",L"help hints tooltips shortcuts"},
         {L"INTERFACE STYLE",L"interface style classic wave xmb ps3 menu"},
         {L"WAVE SKY",L"wave sky namek sunset night"},
         {L"DRAGON BALL EMBLEM",L"dragon ball emblem home stars"},
         {L"CLOCK",L"clock time 12 24 hour"},
         {L"WAVE BACKGROUND",L"wave background galaxy nebula milky way stars space"},
         {L"LAUNCHER LAYOUT",L"launcher layout templates glass deck orbit prism strata midnight console home"},
         {L"GAME COVER",L"game cover picture box art"}}
    };
    // Launcher fields past the fixed twelve are the optional feature switches.
    static constexpr SearchField entry(size_t group,size_t index) {
        if (group==3 && index>=12) return {feature_switches[index-12].label,feature_switches[index-12].terms};
        return catalog[group][index];
    }
    std::array<std::array<int,max_fields>,4> visibleFields{};
    std::array<int,4> visibleCount{};
    int results() const {
        return visibleCount[0]+visibleCount[1]+visibleCount[2]+visibleCount[3];
    }

    explicit SettingsLayout(int contentWidth,int contentLeft=36,bool listMode=false,int startTop=top,int preferredColumns=0) : left(contentLeft),width(contentWidth),
        columns(listMode ? 1 : std::min(preferredColumns ? preferredColumns : contentWidth<1040 ? 2 : 3,
                                        std::max(1,(contentWidth-2*padding+gap)/235))),
        column((contentWidth-2*padding-(columns-1)*gap)/columns),list(listMode),start(startTop) {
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
    void filter(const std::wstring& query,int section=-1) {
        static constexpr const wchar_t* names[]={L"display",L"graphics",L"game",L"launcher"};
        const auto terms=searchTerms(query);
        int next=start;
        for (size_t group=0;group<sections.size();++group) {
            auto& count=visibleCount[group];
            count=0;
            sections[group]=-1;
            if (section>=0 && group!=size_t(section)) continue;
            const std::wstring_view category=names[group];
            for (int index=0;index<fields[group];++index) {
                const auto field=entry(group,size_t(index));
                const std::wstring_view words=field.terms;
                // The label counts too, so a search for a setting's own name always finds it.
                std::wstring label(field.label);
                for (auto& letter:label) letter=wchar_t(std::towlower(letter));
                if (std::all_of(terms.begin(),terms.end(),[&](const auto& term) {
                    return category.find(term)!=std::wstring_view::npos || words.find(term)!=std::wstring_view::npos ||
                           label.find(term)!=std::wstring::npos;
                })) visibleFields[group][count++]=index;
            }
            if (count>0) {
                sections[group]=next;
                next=bottom(next,count)+20;
            }
        }
    }
    int height() const {
        int result=start+196;
        for(size_t i=0;i<sections.size();++i)
            if(sections[i]>=0)result=std::max(result,bottom(sections[i],visibleCount[i])+56);
        return result;
    }
};

struct DockLayout {
    int cell, left, top;
    DockLayout(int width,int height,int count) : cell(std::min(112,(width-88)/std::max(1,count))),
        left((width-cell*count)/2),top(height-112) {}
};

}
