// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Profile frame and card design artwork, shared by the launcher and its preview tools.
// Include after <windows.h> and <gdiplus.h>.
#include "profile_choices.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <tuple>

namespace openkai2::launcher::profile_art {
namespace detail {
inline COLORREF mix(COLORREF a, COLORREF b, int t) {
    t = std::clamp(t, 0, 255);
    const auto channel = [t](int x, int y) { return x + (y - x) * t / 255; };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)), channel(GetBValue(a), GetBValue(b)));
}
}

// The larger portraits have room for the secondary facets and highlights.
inline void paint_frame(Gdiplus::Graphics& g,float x,float y,float scale,unsigned frame,COLORREF tone,
                        COLORREF tint,double clock,bool detailed) {
    if (frame>=frame_count) return;
    const auto recolor=[tint](COLORREF c) {
        if(tint==CLR_INVALID)return c;
        const double light=(GetRValue(c)*0.299+GetGValue(c)*0.587+GetBValue(c)*0.114)/255.0;
        const double base=std::min(1.0,light*1.35),white=std::max(0.0,(light-0.78)/0.22)*0.7;
        const auto channel=[&](int value){return BYTE(std::clamp(value*base*(1.0-white)+255.0*white,0.0,255.0));};
        return RGB(channel(GetRValue(tint)),channel(GetGValue(tint)),channel(GetBValue(tint)));
    };
    const auto color=[&](COLORREF c,int a){c=recolor(c);return Gdiplus::Color(BYTE(std::clamp(a,0,255)),GetRValue(c),GetGValue(c),GetBValue(c));};
    using namespace Gdiplus;
    constexpr float rad=3.14159265f/180.f;
    struct FrameFinish { COLORREF edge,light; float speed; };
    static constexpr std::array<FrameFinish,frame_count> finishes{{
        {RGB(166,187,213),RGB(241,250,255),19},{RGB(89,145,214),RGB(172,220,255),30},
        {RGB(156,165,181),RGB(249,250,255),-14},{RGB(106,75,122),RGB(255,199,149),18},
        {RGB(141,110,205),RGB(214,184,255),-27},{RGB(154,112,63),RGB(255,224,160),13},
        {RGB(161,64,126),RGB(255,183,232),-15},{RGB(99,139,197),RGB(237,248,255),17},
        {RGB(90,118,229),RGB(177,215,255),-23},{RGB(129,66,68),RGB(255,172,116),-19},
        {RGB(45,126,112),RGB(160,255,213),16},{RGB(105,144,202),RGB(208,240,255),35},
        {RGB(115,99,179),RGB(224,209,255),25},{RGB(44,78,169),RGB(165,217,255),21},
        {RGB(149,105,58),RGB(255,219,138),-21},{RGB(112,128,172),RGB(229,239,255),28}
    }};
    const auto& finish=finishes[frame];
    const float turn=float(std::fmod(clock*finish.speed/1000,360.0));
    const auto arc=[&](float radius,COLORREF hue,int alpha,float width,float start,float sweep) {
        const float r=radius*scale;
        Pen pen(color(hue,alpha),std::max(.65f,width*scale));
        pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
        g.DrawArc(&pen,x-r,y-r,r*2,r*2,start,sweep);
    };
    const auto point=[&](float radius,float angle) {
        return PointF(x+scale*radius*std::cos(angle*rad),y+scale*radius*std::sin(angle*rad));
    };
    const auto facet=[&](float radius,float angle,float size,COLORREF hue,int alpha) {
        const auto centre=point(radius,angle);
        const float r=size*scale;
        const PointF diamond[]={{centre.X,centre.Y-r},{centre.X+r*.52f,centre.Y},
            {centre.X,centre.Y+r},{centre.X-r*.52f,centre.Y}};
        SolidBrush brush(color(hue,alpha));
        g.FillPolygon(&brush,diamond,4);
        const PointF reflection[]={diamond[0],diamond[1],{centre.X,centre.Y}};
        SolidBrush shine(color(RGB(255,255,255),alpha*3/4));
        g.FillPolygon(&shine,reflection,3);
    };
    enum class FrameShape { arcs, glass, chevrons, facets, constellation, crown, lattice, streaks };
    struct FrameContour { FrameShape shape; int segments; float rotate, sweep, thickness; };
    static constexpr std::array<FrameContour,frame_count> contours{{
        {FrameShape::arcs,2,24,124,3.2f},         {FrameShape::glass,3,-81,74,3.4f},
        {FrameShape::chevrons,4,-135,37,3.5f},   {FrameShape::lattice,4,-90,46,2.5f},
        {FrameShape::streaks,2,-38,89,3.8f},     {FrameShape::arcs,3,-90,69,3.9f},
        {FrameShape::glass,4,-46,62,2.8f},       {FrameShape::crown,5,-150,24,2.5f},
        {FrameShape::facets,6,-120,41,3.f},      {FrameShape::streaks,3,-21,64,2.8f},
        {FrameShape::glass,5,-159,48,2.6f},      {FrameShape::arcs,1,-33,201,4.5f},
        {FrameShape::constellation,7,-151,21,2.f},{FrameShape::facets,4,-90,48,3.8f},
        {FrameShape::crown,7,-162,24,3.f},       {FrameShape::constellation,9,-90,23,1.8f}
    }};
    const auto& silhouette=contours[frame];
    const auto light=finish.light,edge=detail::mix(tone,finish.edge,188);
    arc(65.8f,RGB(3,6,16),215,8,0,360);
    arc(65.8f,edge,229,4.5f,0,360);
    arc(63.1f,light,154,1.2f,0,360);
    arc(68.8f,light,81,1.1f,0,360);
    arc(66.1f,light,65,3.8f,turn,48);
    arc(66.1f,light,221,1.7f,turn+13,18);
    if (!detailed) return;

    const float interval=360.f/silhouette.segments;
    for (int segment=0;segment<silhouette.segments;++segment) {
        const float start=silhouette.rotate+interval*segment;
        const float end=start+silhouette.sweep;
        const float middle=(start+end)*.5f;
        const int shimmer=int(154+65*std::cos((turn-middle)*rad));
        const auto stroke=[&](const auto& points,float width,int alpha) {
            Pen pen(color(light,alpha),std::max(.7f,width*scale));
            pen.SetLineJoin(LineJoinBevel);
            g.DrawLines(&pen,points.data(),int(points.size()));
        };
        switch (silhouette.shape) {
        case FrameShape::arcs:
            arc(73,light,60,7,start,silhouette.sweep);
            arc(73,light,shimmer,silhouette.thickness,start,silhouette.sweep);
            arc(78,edge,154,1.2f,start+9,silhouette.sweep-18);
            facet(77,end,3.9f,light,221);
            break;
        case FrameShape::glass: {
            const std::array pane{point(67,start),point(78,start+8),point(82,middle),
                point(76,end-6),point(68,end)};
            SolidBrush refraction(color(edge,110));
            g.FillPolygon(&refraction,pane.data(),int(pane.size()));
            stroke(pane,silhouette.thickness,shimmer);
            facet(82,middle,3.1f,light,210);
            break;
        }
        case FrameShape::chevrons: {
            const std::array bracket{point(66,start),point(79,start+10),point(79,end-10),point(66,end)};
            stroke(bracket,6,51);
            stroke(bracket,silhouette.thickness,shimmer);
            break;
        }
        case FrameShape::facets: {
            const std::array crystal{point(69,start),point(79,middle-7),point(76,middle+7),point(69,end)};
            stroke(crystal,5.9f,54);
            stroke(crystal,silhouette.thickness,shimmer);
            facet(78,middle,4.5f,light,221);
            break;
        }
        case FrameShape::constellation: {
            const float spread=74.f+4.f*float(segment%3);
            const std::array stars{point(72,start),point(spread,middle),point(75,end)};
            stroke(stars,silhouette.thickness,shimmer);
            facet(spread,middle,segment%2 ? 3.2f : 5.5f,light,217);
            break;
        }
        case FrameShape::crown: {
            const float peak=segment%2 ? 75.f : 83.f;
            const std::array tooth{point(70,start),point(peak,middle),point(70,end)};
            stroke(tooth,silhouette.thickness,shimmer);
            facet(peak,middle,segment%2 ? 2.2f : 4.6f,light,216);
            break;
        }
        case FrameShape::lattice: {
            const std::array facets{point(72,start),point(82,middle),point(72,end),point(67,middle),point(72,start)};
            stroke(facets,silhouette.thickness,shimmer);
            facet(74,middle,4.6f,light,219);
            break;
        }
        case FrameShape::streaks:
            arc(72,light,shimmer,silhouette.thickness,start,silhouette.sweep);
            arc(77,light,120,1.6f,start+12,silhouette.sweep*.81f);
            arc(81,light,93,1.f,start+24,silhouette.sweep*.59f);
            facet(75,start+std::fmod((turn+720.f)*.22f,silhouette.sweep),4.7f,light,222);
            break;
        }
    }
}

}
