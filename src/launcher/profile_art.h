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

// Draws frame `frame` around a portrait of radius 64*scale centred on (x, y). `clock` is in milliseconds;
// `orbits` adds the wide orbit lines shown on large portraits; `tint` recolours the frame (CLR_INVALID keeps it).
inline void paint_frame(Gdiplus::Graphics& g, float x, float y, float scale, unsigned frame, COLORREF tone,
                    COLORREF tint, double clock, bool orbits) {
    if (frame >= frame_count) return;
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
    bool glow=false;
    const auto arc=[&](float radius,COLORREF hue,int alpha,float width,float start,float sweep) {
        const float r=radius*scale;
        if (glow && hue && width<=4.f && alpha>=100) {
            // XMB light: every bright stroke carries a soft bloom of its own colour.
            Pen bloom(color(hue,alpha/6),std::max(1.5f,width*3.4f*scale));
            bloom.SetStartCap(LineCapRound);bloom.SetEndCap(LineCapRound);
            g.DrawArc(&bloom,x-r,y-r,r*2,r*2,start,sweep);
        }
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
        GraphicsPath halo;
        halo.AddEllipse(centre.X-r*2.4f,centre.Y-r*2.4f,r*4.8f,r*4.8f);
        PathGradientBrush bloom(&halo);
        bloom.SetCenterColor(color(hue,alpha/3));
        Color clear=color(hue,0);
        int stops=1;
        bloom.SetSurroundColors(&clear,&stops);
        g.FillPath(&bloom,&halo);
        if (size>=4.f) {
            Pen glint(color(RGB(255,255,255),alpha/2),std::max(.6f,.7f*scale));
            glint.SetStartCap(LineCapRound);glint.SetEndCap(LineCapRound);
            g.DrawLine(&glint,centre.X-r*2.f,centre.Y,centre.X+r*2.f,centre.Y);
            g.DrawLine(&glint,centre.X,centre.Y-r*1.6f,centre.X,centre.Y+r*1.6f);
        }
        const PointF diamond[]={{centre.X,centre.Y-r},{centre.X+r*.52f,centre.Y},
            {centre.X,centre.Y+r},{centre.X-r*.52f,centre.Y}};
        SolidBrush brush(color(hue,alpha));
        g.FillPolygon(&brush,diamond,4);
        const PointF reflection[]={diamond[0],diamond[1],{centre.X,centre.Y}};
        SolidBrush shine(color(RGB(255,255,255),alpha*3/4));
        g.FillPolygon(&shine,reflection,3);
    };
    const auto orbit=[&](float width,float height,float tilt,float start,float sweep,int alpha,float weight) {
        const auto state=g.Save();
        g.TranslateTransform(x,y);
        g.RotateTransform(tilt);
        Pen bloom(color(finish.light,alpha/6),std::max(1.5f,weight*3.4f*scale));
        bloom.SetStartCap(LineCapRound);bloom.SetEndCap(LineCapRound);
        g.DrawArc(&bloom,-width*scale,-height*scale,width*scale*2,height*scale*2,start,sweep);
        Pen pen(color(finish.light,alpha),std::max(.65f,weight*scale));
        pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
        g.DrawArc(&pen,-width*scale,-height*scale,width*scale*2,height*scale*2,start,sweep);
        g.Restore(state);
    };
    const auto& light=finish.light;
    const auto edge=detail::mix(tone,finish.edge,188);
    if (orbits) {
        const float tilt=float(int(frame%7)*9-28);
        orbit(79,49,tilt,turn,125,81,1.1f);
        orbit(79,49,tilt,turn+180,66,101,1.2f);
        facet(74,turn*.8f+tilt,4.2f,light,232);
        facet(76,turn*.8f+tilt+16,1.8f,light,181);
    }
    // Glass bezel in the XMB style: a soft shadow and halo, a lit-from-above gradient band,
    // fine rims and a slow specular sweep.
    arc(66.5f,RGB(1,6,20),84,7.5f,0,360);
    arc(70.5f,light,24,7,0,360);
    {
        const float r=66*scale;
        LinearGradientBrush bezel(PointF(x-r,y-r),PointF(x+r,y+r),
            color(detail::mix(edge,RGB(255,255,255),120),232),color(detail::mix(edge,RGB(2,8,26),70),228));
        Pen band(&bezel,std::max(1.f,5.4f*scale));
        g.DrawEllipse(&band,x-r,y-r,r*2,r*2);
    }
    glow=true;
    arc(63.1f,light,155,1.25f,0,360);
    arc(69.3f,light,96,1,0,360);
    arc(66.8f,RGB(255,255,255),150,1.8f,218,76);
    arc(67,light,40,5.2f,turn,78);
    arc(67,light,231,1.8f,turn+20,42);

    switch (frame) {
    case 1:
        orbit(90,36,-25,0,360,106,1);
        orbit(90,36,-25,turn,108,224,2.4f);
        facet(81,-42,7,light,244);facet(82,142,4,light,194);
        break;
    case 2:
        for (const float angle:{-155.f,-65.f,25.f,115.f})
            arc(71,light,171,2.7f,angle,29);
        facet(72,-68,6,light,235);
        break;
    case 3:
        arc(73,light,56,10,23,135);arc(73,light,241,2.8f,28,124);
        arc(76,light,159,1.2f,51,76);facet(77,90,8,light,249);
        break;
    case 4:
        orbit(88,39,-32,turn,312,178,1.8f);
        orbit(86,46,27,-turn,302,108,1.2f);
        facet(85,-30,8,RGB(255,206,158),240);facet(85,150,8,light,240);
        break;
    case 5:
        orbit(93,28,-15,186,171,103,2);
        orbit(93,28,-15,10,162,247,5);
        orbit(86,34,-15,18,152,167,1.5f);
        break;
    case 6:
        for (int layer=0;layer<3;++layer)
            arc(73+layer*4.f,light,168-layer*38,3.8f-layer*.9f,turn+layer*43.f,91);
        facet(78,-34,6,light,223);facet(76,144,5,light,218);
        break;
    case 7:
        arc(77,light,191,2,-145,110);arc(81,light,133,1,-132,84);
        for (int tile=-2;tile<=2;++tile) facet(79,-90+tile*22.f,tile ? 5.f : 10.f,light,244);
        break;
    case 8:
        for (int band=0;band<3;++band) {
            PointF curve[26];
            for (size_t i=0;i<std::size(curve);++i) {
                const float angle=float(i)*360.f/float(std::size(curve));
                curve[i]=point(74+band*4.f+3.5f*std::sin((angle*3.f+turn+band*48.f)*rad),angle);
            }
            Pen beam(color(light,174-band*40),(1.65f-band*.2f)*scale);
            g.DrawClosedCurve(&beam,curve,int(std::size(curve)));
        }
        break;
    case 9:
        arc(74,light,73,8,-27,225);arc(75,light,248,2.5f,-18,200);
        arc(79,light,123,1,11,158);facet(75,turn+60,4,light,195);
        break;
    case 10:
        orbit(81,69,-33,turn+165,156,131,1.6f);
        orbit(86,73,-28,turn+170,130,178,2.5f);
        orbit(92,78,-23,turn+181,105,98,1.1f);
        break;
    case 11:
        for (int streak=0;streak<6;++streak)
            arc(80,light,44+streak*32,1+streak*.44f,turn+streak*12.f,17);
        facet(80,turn+77,8,light,255);
        break;
    case 12: {
        PointF stars[6];
        for (size_t i=0;i<std::size(stars);++i) stars[i]=point(i%2 ? 81.f : 74.f,-155+26.f*float(i));
        Pen thread(color(light,144),std::max(.65f,scale));
        g.DrawLines(&thread,stars,int(std::size(stars)));
        for (size_t i=0;i<std::size(stars);++i) facet(i%2 ? 81.f : 74.f,-155+26.f*float(i),4+float(i%3),light,225);
        break;
    }
    case 13:
        arc(76,light,178,4,-148,92);arc(76,light,178,4,32,92);
        arc(79,light,103,1,-160,140);arc(79,light,103,1,20,140);
        facet(78,turn,7,light,247);facet(78,turn+180,5,light,209);
        break;
    case 14:
        for (unsigned tick=0;tick<12;++tick) {
            const float angle=turn+float(tick)*30.f;
            const float r=tick%3 ? 79.f : 85.f;
            Pen beam(color(light,tick%3 ? 132 : 232),std::max(.7f,1.6f*scale));
            g.DrawLine(&beam,point(73,angle),point(r,angle));
            if (tick%3==0) facet(r,angle,5,light,220);
        }
        break;
    case 15:
        for (unsigned speck=0;speck<11;++speck)
            facet(74+float(speck%3)*4,turn+float(speck)*32.7f,2+float(speck%4),light,92+int(speck%4)*38);
        break;
    default:
        break;
    }
    }

// Draws card design `backdrop` into `area`, clipped to corners of radius `corner`. `unit` is one scaled pixel.
inline void paint_backdrop(Gdiplus::Graphics& g, Gdiplus::RectF area, float corner, float unit, unsigned backdrop) {
    if (!backdrop || backdrop >= backdrop_count) return;
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    const float r=corner,x=area.X,y=area.Y,w=area.Width,h=area.Height;
    Gdiplus::GraphicsPath rounded;
    rounded.AddArc(x,y,r*2,r*2,180,90);rounded.AddArc(x+w-r*2,y,r*2,r*2,270,90);
    rounded.AddArc(x+w-r*2,y+h-r*2,r*2,r*2,0,90);rounded.AddArc(x,y+h-r*2,r*2,r*2,90,90);rounded.CloseFigure();
    g.SetClip(&rounded);
    const auto color=[](COLORREF c,int a){return Gdiplus::Color(BYTE(std::clamp(a,0,255)),GetRValue(c),GetGValue(c),GetBValue(c));};
            const auto hash=[](uint32_t v){v^=v>>16;v*=0x7feb352du;v^=v>>15;v*=0x846ca68bu;v^=v>>16;return v;};
    const auto unitRandom=[&](uint32_t seed){return float(hash(seed)&0xffffu)/65535.f;};
    const auto sky=[&](COLORREF top,COLORREF bottom,int alpha){
        Gdiplus::LinearGradientBrush b(Gdiplus::PointF(0,y-1),Gdiplus::PointF(0,y+h+1),color(top,alpha),color(bottom,alpha));g.FillRectangle(&b,x,y,w,h);
    };
    const auto glowAt=[&](float nx,float ny,float rx,float ry,COLORREF c,int alpha){
        Gdiplus::GraphicsPath cloud;cloud.AddEllipse(nx-rx,ny-ry,rx*2,ry*2);
        Gdiplus::PathGradientBrush b(&cloud);b.SetCenterColor(color(c,alpha));Gdiplus::Color edge=color(c,0);int n=1;b.SetSurroundColors(&edge,&n);
        g.FillPath(&b,&cloud);
    };
    // Nebulae are layered like the XMB home's galaxy: a wide haze, the cloud itself and a brighter heart.
    const auto nebula=[&](float nx,float ny,float rx,float ry,COLORREF c,int alpha){
        glowAt(nx,ny,rx*1.55f,ry*1.45f,c,alpha*2/5);
        glowAt(nx+rx*.08f,ny-ry*.05f,rx,ry,c,alpha);
        glowAt(nx-rx*.12f,ny+ry*.08f,rx*.45f,ry*.4f,RGB((GetRValue(c)+255)/2,(GetGValue(c)+255)/2,(GetBValue(c)+255)/2),alpha*3/5);
    };
    const auto stars=[&](uint32_t seed,int count,COLORREF tint,float bigChance){
        for(int i=0;i<count;++i){
            const float sx=x+unitRandom(seed+uint32_t(i)*3u)*w,sy=y+unitRandom(seed+uint32_t(i)*3u+1u)*h,roll=unitRandom(seed+uint32_t(i)*3u+2u);
            const float size=unit*(roll>1.f-bigChance ? 2.4f : roll>0.6f ? 1.6f : 1.0f);
            Gdiplus::SolidBrush star(color(tint,roll>0.5f ? 230 : 150));g.FillEllipse(&star,sx-size/2,sy-size/2,size,size);
            if(roll>0.985f){Gdiplus::SolidBrush halo(color(tint,50));g.FillEllipse(&halo,sx-size*2,sy-size*2,size*4,size*4);}
        }
    };
    const auto shootingStar=[&](float sx,float sy,float length,float angle,COLORREF tint){
        const float ex=sx+std::cos(angle)*length,ey=sy+std::sin(angle)*length;
        Gdiplus::LinearGradientBrush tail(Gdiplus::PointF(sx,sy),Gdiplus::PointF(ex,ey),color(tint,0),color(tint,240));
        Gdiplus::Pen pen(&tail,unit*2.4f);pen.SetStartCap(Gdiplus::LineCapRound);pen.SetEndCap(Gdiplus::LineCapRound);
        g.DrawLine(&pen,sx,sy,ex,ey);
        glowAt(ex,ey,unit*7.f,unit*7.f,tint,90);
        Gdiplus::SolidBrush head(color(RGB(255,255,255),240));g.FillEllipse(&head,ex-unit*1.6f,ey-unit*1.6f,unit*3.2f,unit*3.2f);
    };
    const COLORREF ice=RGB(150,215,240);
    const int density=std::clamp(int(w*h/(unit*unit)/2600.f),40,420);
    switch(backdrop) {
    case 1:
        sky(RGB(4,18,36),RGB(2,12,26),235);
        stars(11u,density,ice,0.04f);
        shootingStar(x+w*0.16f,y+h*0.3f,w*0.16f,0.28f,ice);
        break;
    case 2:
        sky(RGB(12,10,40),RGB(4,4,20),235);
        nebula(x+w*0.62f,y+h*0.45f,w*0.34f,h*0.22f,RGB(120,90,255),110);
        nebula(x+w*0.62f,y+h*0.45f,w*0.12f,h*0.08f,RGB(230,220,255),150);
        stars(22u,density,RGB(210,200,255),0.04f);
        shootingStar(x+w*0.2f,y+h*0.2f,w*0.12f,0.35f,RGB(210,200,255));
        break;
    case 3:
        sky(RGB(30,6,30),RGB(10,2,16),235);
        nebula(x+w*0.7f,y+h*0.3f,w*0.3f,h*0.5f,RGB(255,80,170),110);
        nebula(x+w*0.35f,y+h*0.75f,w*0.25f,h*0.35f,RGB(255,150,90),80);
        stars(33u,density,RGB(255,210,230),0.04f);
        break;
    case 4:
        sky(RGB(2,24,22),RGB(2,10,14),235);
        nebula(x+w*0.55f,y+h*0.55f,w*0.38f,h*0.4f,RGB(40,220,150),100);
        nebula(x+w*0.8f,y+h*0.25f,w*0.18f,h*0.25f,RGB(120,255,220),80);
        stars(44u,density,RGB(190,255,230),0.04f);
        shootingStar(x+w*0.1f,y+h*0.55f,w*0.14f,-0.3f,RGB(190,255,230));
        break;
    case 5:
        sky(RGB(36,16,4),RGB(12,4,2),235);
        nebula(x+w*0.6f,y+h*0.5f,w*0.36f,h*0.45f,RGB(255,160,40),110);
        nebula(x+w*0.6f,y+h*0.5f,w*0.1f,h*0.14f,RGB(255,240,180),170);
        stars(55u,density,RGB(255,225,170),0.04f);
        break;
    case 6:
        sky(RGB(30,2,6),RGB(8,0,4),235);
        nebula(x+w*0.4f,y+h*0.4f,w*0.42f,h*0.5f,RGB(220,30,40),100);
        stars(66u,density,RGB(255,190,180),0.04f);
        shootingStar(x+w*0.55f,y+h*0.2f,w*0.18f,0.4f,RGB(255,200,190));
        break;
    case 7:
        sky(RGB(6,26,44),RGB(2,12,24),235);
        nebula(x+w*0.65f,y+h*0.4f,w*0.34f,h*0.4f,RGB(120,230,255),90);
        stars(77u,int(density*1.4f),RGB(220,248,255),0.05f);
        break;
    case 8:
        sky(RGB(20,6,40),RGB(6,2,16),235);
        nebula(x+w*0.3f,y+h*0.4f,w*0.3f,h*0.45f,RGB(170,80,255),110);
        nebula(x+w*0.75f,y+h*0.6f,w*0.28f,h*0.4f,RGB(80,120,255),100);
        stars(88u,density,RGB(225,205,255),0.04f);
        shootingStar(x+w*0.45f,y+h*0.15f,w*0.15f,0.25f,RGB(225,205,255));
        break;
    case 9: {
        sky(RGB(6,10,26),RGB(2,4,14),235);
        Gdiplus::Matrix tilt;tilt.RotateAt(-14.f,Gdiplus::PointF(x+w/2,y+h/2));g.SetTransform(&tilt);
        nebula(x+w*0.5f,y+h*0.5f,w*0.7f,h*0.16f,RGB(170,170,220),90);
        nebula(x+w*0.5f,y+h*0.5f,w*0.5f,h*0.07f,RGB(255,240,220),110);
        g.ResetTransform();
        stars(99u,int(density*1.6f),RGB(230,235,255),0.04f);
        break;
    }
    case 10: {
        sky(RGB(10,14,34),RGB(4,6,16),235);
        for(const auto [sx,sy,c]:{std::tuple{0.7f,0.35f,RGB(255,190,90)},{0.82f,0.55f,RGB(255,120,80)}}){
            nebula(x+w*sx,y+h*sy,w*0.14f,w*0.14f,c,120);
            Gdiplus::SolidBrush sun(color(RGB(255,250,230),240));const float sr=unit*(sx>0.75f ? 7.f : 10.f);g.FillEllipse(&sun,x+w*sx-sr,y+h*sy-sr,sr*2,sr*2);
        }
        stars(101u,density,ice,0.04f);
        break;
    }
    case 11:
        sky(RGB(4,30,40),RGB(40,24,10),235);
        nebula(x+w*0.5f,y+h*1.05f,w*0.6f,h*0.5f,RGB(255,180,80),110);
        stars(111u,density,RGB(220,240,255),0.04f);
        shootingStar(x+w*0.25f,y+h*0.25f,w*0.13f,0.2f,RGB(220,240,255));
        break;
    case 12: {
        sky(RGB(8,6,24),RGB(2,2,10),235);
        const float bx=x+w*0.66f,by=y+h*0.45f;
        nebula(bx,by,w*0.3f,w*0.3f,RGB(255,120,200),90);
        nebula(bx,by,w*0.12f,w*0.12f,RGB(160,220,255),130);
        for(int i=0;i<24;++i){const float a=i*3.14159f/12,len=w*(i%2 ? 0.1f : 0.18f);const float ex=bx+std::cos(a)*len,ey=by+std::sin(a)*len;
            Gdiplus::LinearGradientBrush fade(Gdiplus::PointF(bx,by),Gdiplus::PointF(ex+std::cos(a),ey+std::sin(a)),color(RGB(255,240,250),i%2 ? 70 : 140),color(RGB(255,240,250),0));
            Gdiplus::Pen bloom(color(RGB(255,170,220),i%2 ? 10 : 22),unit*(i%2 ? 4.f : 7.f));g.DrawLine(&bloom,bx,by,ex,ey);
            Gdiplus::Pen ray(&fade,unit*(i%2 ? 1.f : 1.8f));g.DrawLine(&ray,bx,by,ex,ey);}
        Gdiplus::SolidBrush core(color(RGB(255,255,255),250));g.FillEllipse(&core,bx-unit*5,by-unit*5,unit*10,unit*10);
        stars(121u,density,RGB(255,220,240),0.04f);
        break;
    }
    case 13: {
        sky(RGB(10,10,30),RGB(2,4,14),235);
        stars(131u,density,ice,0.04f);
        const float px=x+w*0.72f,py=y+h*0.5f,pr=std::min(w,h)*0.24f;
        Gdiplus::Pen backRing(color(RGB(230,200,150),150),unit*4);g.DrawArc(&backRing,px-pr*2,py-pr*0.5f,pr*4,pr,180.f,180.f);
        glowAt(px,py,pr*1.6f,pr*1.6f,RGB(255,200,140),70);
        Gdiplus::GraphicsPath planet;planet.AddEllipse(px-pr,py-pr,pr*2,pr*2);
        Gdiplus::PathGradientBrush shade(&planet);shade.SetCenterPoint(Gdiplus::PointF(px-pr*0.4f,py-pr*0.4f));shade.SetCenterColor(color(RGB(250,200,130),255));
        Gdiplus::Color rim=color(RGB(120,60,40),255);int n=1;shade.SetSurroundColors(&rim,&n);g.FillPath(&shade,&planet);
        Gdiplus::Pen frontRing(color(RGB(250,225,180),220),unit*4);g.DrawArc(&frontRing,px-pr*2,py-pr*0.5f,pr*4,pr,0.f,180.f);
        break;
    }
    case 14:
        sky(RGB(4,14,34),RGB(2,6,18),235);
        stars(141u,density,ice,0.04f);
        for(int i=0;i<6;++i)shootingStar(x+w*(0.05f+0.15f*i),y+h*(0.1f+0.12f*float(i%3)),w*(0.08f+0.03f*float(i%2)),0.45f,ice);
        break;
    case 15: {
        sky(RGB(4,4,10),RGB(0,0,4),240);
        stars(151u,density,RGB(220,220,240),0.04f);
        const float hx=x+w*0.66f,hy=y+h*0.5f,hr=std::min(w,h)*0.14f;
        Gdiplus::Matrix tilt;tilt.RotateAt(-12.f,Gdiplus::PointF(hx,hy));g.SetTransform(&tilt);
        for(int i=0;i<5;++i){Gdiplus::Pen disk(color(i%2 ? RGB(255,170,60) : RGB(255,220,140),150-i*20),unit*(6-i));g.DrawEllipse(&disk,hx-hr*(2.6f+0.25f*i),hy-hr*(0.55f+0.06f*i),hr*(5.2f+0.5f*i),hr*(1.1f+0.12f*i));}
        g.ResetTransform();
        nebula(hx,hy,hr*1.8f,hr*1.8f,RGB(255,170,80),90);
        Gdiplus::SolidBrush hole(color(RGB(0,0,0),255));g.FillEllipse(&hole,hx-hr,hy-hr,hr*2,hr*2);
        Gdiplus::Pen lensing(color(RGB(255,190,110),60),unit*6.f);g.DrawEllipse(&lensing,hx-hr*1.08f,hy-hr*1.08f,hr*2.16f,hr*2.16f);
        Gdiplus::Pen photon(color(RGB(255,230,180),220),unit*1.5f);g.DrawEllipse(&photon,hx-hr,hy-hr,hr*2,hr*2);
        break;
    }
    default: break;
    }
    // Shared XMB finish: soft light particles, two translucent wave sheets in the design's own
    // light and a glass sheen across the top, so every design sits in the launcher's theme.
    static constexpr COLORREF lights[backdrop_count]{
        RGB(194,220,255),RGB(150,215,240),RGB(199,170,255),RGB(255,154,197),RGB(129,244,202),RGB(255,218,153),
        RGB(255,140,131),RGB(170,232,255),RGB(215,164,255),RGB(215,228,255),RGB(255,188,126),RGB(255,211,160),
        RGB(255,166,217),RGB(242,207,157),RGB(164,218,255),RGB(251,191,148)};
    const COLORREF glowTone=lights[backdrop];
    for(int i=0;i<7;++i){
        const float bx=x+w*(.08f+.84f*unitRandom(backdrop*97u+uint32_t(i)*5u)),by=y+h*(.12f+.76f*unitRandom(backdrop*97u+uint32_t(i)*5u+1u));
        const float br=unit*(5.f+11.f*unitRandom(backdrop*97u+uint32_t(i)*5u+2u));
        glowAt(bx,by,br,br,glowTone,i%3==0 ? 58 : 34);
    }
    for(int sheet=0;sheet<2;++sheet){
        const float crest=y+h*(sheet ? .74f : .6f),lift=h*(sheet ? .26f : .34f);
        const float sway=float(int(backdrop%5)-2)*.04f;
        Gdiplus::GraphicsPath wave;
        wave.AddBezier(Gdiplus::PointF(x-1,crest+lift*.4f),Gdiplus::PointF(x+w*(.3f+sway),crest-lift),
                       Gdiplus::PointF(x+w*(.62f-sway),crest+lift),Gdiplus::PointF(x+w+1,crest-lift*.5f));
        wave.AddLine(Gdiplus::PointF(x+w+1,crest-lift*.5f),Gdiplus::PointF(x+w+1,y+h+1));
        wave.AddLine(Gdiplus::PointF(x+w+1,y+h+1),Gdiplus::PointF(x-1,y+h+1));
        wave.CloseFigure();
        Gdiplus::LinearGradientBrush sheetFill(Gdiplus::PointF(0,crest-lift*1.6f),Gdiplus::PointF(0,y+h+2),
            color(glowTone,sheet ? 30 : 22),color(glowTone,0));
        g.FillPath(&sheetFill,&wave);
        Gdiplus::Pen rim(color(glowTone,sheet ? 70 : 52),unit*(sheet ? 1.2f : .9f));
        g.DrawBezier(&rim,Gdiplus::PointF(x-1,crest+lift*.4f),Gdiplus::PointF(x+w*(.3f+sway),crest-lift),
                     Gdiplus::PointF(x+w*(.62f-sway),crest+lift),Gdiplus::PointF(x+w+1,crest-lift*.5f));
    }
    Gdiplus::LinearGradientBrush sheen(Gdiplus::PointF(0,y-1),Gdiplus::PointF(0,y+h*.46f),
        Gdiplus::Color(18,255,255,255),Gdiplus::Color(0,255,255,255));
    g.FillRectangle(&sheen,x,y,w,h*.45f);
    g.ResetClip();
    }
}
