
#pragma once
#include "profile_choices.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <utility>
#include <vector>

namespace openkai2::launcher::profile_art {
namespace detail {
inline COLORREF mix(COLORREF a, COLORREF b, int t) {
    t = std::clamp(t, 0, 255);
    const auto channel = [t](int x, int y) { return x + (y - x) * t / 255; };
    return RGB(channel(GetRValue(a), GetRValue(b)), channel(GetGValue(a), GetGValue(b)), channel(GetBValue(a), GetBValue(b)));
}
}

inline void paint_frame(Gdiplus::Graphics& g,float x,float y,float scale,unsigned frame,COLORREF tone,
                        COLORREF tint,double clock,bool detailed,int layers=3) {
    if (frame>=frame_count) return;
    const bool still=(layers&1)!=0,moving=(layers&2)!=0;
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
    struct FrameFinish { COLORREF edge,light,hot; float speed; };
    static constexpr std::array<FrameFinish,frame_count> finishes{{
        {RGB(190,150,82),RGB(255,236,190),RGB(255,196,96),16},
        {RGB(150,84,168),RGB(255,226,246),RGB(255,150,90),22},
        {RGB(196,112,48),RGB(255,232,170),RGB(255,170,64),-12},
        {RGB(178,64,48),RGB(255,206,160),RGB(255,112,58),14},
        {RGB(92,132,206),RGB(228,240,255),RGB(255,200,140),30},
        {RGB(70,150,186),RGB(214,250,255),RGB(170,236,255),34},
        {RGB(96,96,214),RGB(226,232,255),RGB(170,240,255),90},
        {RGB(78,112,190),RGB(220,236,255),RGB(255,160,110),18},
        {RGB(112,128,176),RGB(236,242,255),RGB(255,236,190),-10},
        {RGB(80,104,160),RGB(234,244,255),RGB(255,222,170),24},
        {RGB(150,78,150),RGB(255,214,240),RGB(214,170,255),-8},
        {RGB(176,128,68),RGB(255,240,206),RGB(255,210,120),20},
        {RGB(138,112,150),RGB(250,238,226),RGB(255,206,150),-14},
        {RGB(196,150,74),RGB(255,244,214),RGB(255,224,140),12},
        {RGB(116,82,186),RGB(236,222,255),RGB(255,190,230),-9},
        {RGB(138,170,206),RGB(246,252,255),RGB(214,240,255),26},
        {RGB(193,112,45),RGB(255,235,180),RGB(255,173,54),17},
        {RGB(46,103,177),RGB(224,250,255),RGB(111,205,255),-19},
        {RGB(165,108,71),RGB(255,232,190),RGB(255,163,95),12},
        {RGB(134,80,205),RGB(244,222,255),RGB(203,146,255),16},
        {RGB(95,83,188),RGB(217,228,255),RGB(144,174,255),-15},
        {RGB(156,72,170),RGB(255,223,255),RGB(234,131,231),21},
        {RGB(185,49,77),RGB(255,223,228),RGB(255,111,129),24},
        {RGB(182,70,45),RGB(255,234,207),RGB(255,150,94),-18},
        {RGB(142,46,85),RGB(255,213,238),RGB(249,123,186),14},
        {RGB(45,142,118),RGB(218,255,240),RGB(91,237,190),13},
        {RGB(32,121,167),RGB(219,250,255),RGB(93,213,255),-21},
        {RGB(64,140,119),RGB(226,255,223),RGB(144,231,165),18},
        {RGB(77,153,57),RGB(235,255,204),RGB(156,250,93),21},
        {RGB(35,161,116),RGB(213,255,232),RGB(112,244,157),-17},
        {RGB(85,146,89),RGB(231,255,221),RGB(191,255,137),25},
    }};
    const auto& finish=finishes[frame];
    const double seconds=clock/1000.0;
    const auto spin=[&](float rate) { return float(std::fmod(seconds*finish.speed*rate,360.0)); };
    const float turn=spin(1.f);
    const auto at=[&](float radius,float angle) {
        return PointF(x+scale*radius*std::cos(angle*rad),y+scale*radius*std::sin(angle*rad));
    };
    const auto arc=[&](float radius,COLORREF hue,int alpha,float width,float start,float sweep) {
        if (alpha<=0) return;
        const float r=radius*scale;
        Pen pen(color(hue,alpha),std::max(.65f,width*scale));
        pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
        g.DrawArc(&pen,x-r,y-r,r*2,r*2,start,sweep);
    };
    const auto glowDot=[&](PointF centre,float radius,COLORREF hue,int alpha) {
        if (alpha<=0) return;
        const float r=std::max(.8f,radius*scale);
        for (const auto& [share,part]:{std::pair{1.f,.2f},std::pair{.5f,.42f},std::pair{.2f,1.f}}) {
            if (share<.5f && r<2.f) continue;
            SolidBrush disc(color(hue,int(float(alpha)*part)));
            g.FillEllipse(&disc,centre.X-r*share,centre.Y-r*share,r*share*2,r*share*2);
        }
    };
    const auto halo=[&](COLORREF hue,int alpha,float reach) {
        for (int step=0;step<6;++step) {
            const float t=float(step)/6.f;
            arc(67.5f+t*reach,hue,int(float(alpha)*(1.f-t)*(1.f-t)),reach/5.f,0,360);
        }
    };
    const auto sparkle=[&](PointF centre,float size,COLORREF hue,int alpha) {
        if (alpha<=0) return;
        glowDot(centre,size*1.1f,hue,alpha/2);
        const float r=size*scale,w=std::max(.45f,size*scale*.16f);
        SolidBrush brush(color(RGB(255,255,255),alpha));
        const PointF vertical[]={{centre.X,centre.Y-r},{centre.X+w,centre.Y},{centre.X,centre.Y+r},{centre.X-w,centre.Y}};
        const PointF across[]={{centre.X-r,centre.Y},{centre.X,centre.Y-w},{centre.X+r,centre.Y},{centre.X,centre.Y+w}};
        g.FillPolygon(&brush,vertical,4);
        g.FillPolygon(&brush,across,4);
    };
    const auto outsidePortrait=[&](auto&& draw) {
        const auto state=g.Save();
        GraphicsPath face;const float r=64.f*scale;face.AddEllipse(x-r,y-r,r*2,r*2);
        g.SetClip(&face,CombineModeExclude);
        draw();
        g.Restore(state);
    };
    const auto edge=detail::mix(tone,finish.edge,196),light=finish.light,hot=finish.hot;

    if (still) {
        arc(66.f,RGB(3,6,16),200,8.4f,0,360);
        const float r=65.8f*scale;
        LinearGradientBrush metal(PointF(x-r*.35f,y-r-1.f),PointF(x+r*.35f,y+r+1.f),Color(),Color());
        const Color stops[]{color(detail::mix(edge,light,170),250),color(detail::mix(edge,light,40),245),color(edge,240),
                            color(detail::mix(edge,light,90),240),color(detail::mix(edge,RGB(10,14,34),110),240)};
        const REAL at[]{0.f,.24f,.48f,.7f,1.f};
        metal.SetInterpolationColors(stops,at,5);
        Pen ring(&metal,std::max(1.f,5.4f*scale));
        g.DrawEllipse(&ring,x-r,y-r,r*2,r*2);
        const COLORREF groove=detail::mix(edge,RGB(6,8,20),150);
        arc(65.8f,groove,detailed ? 120 : 70,.65f,0,360);
        arc(68.4f,detail::mix(light,RGB(255,255,255),120),150,.8f,180,180);
        arc(68.4f,groove,120,.8f,0,180);
        arc(63.2f,groove,150,.8f,180,180);
        arc(63.2f,light,130,.9f,0,360);
        arc(63.2f,hot,70,1.f,30,120);
        arc(65.8f,RGB(255,255,255),120,1.5f,-158.f,62.f);
        arc(65.8f,RGB(255,255,255),200,1.f,-142.f,26.f);
        arc(63.6f,detail::mix(edge,light,110),105,.8f,51,70);
        arc(69.4f,light,60,.9f,0,360);
        if (!detailed) halo(hot,40,5.f);
        else if (frame>=public_frame_count) halo(hot,44,9.f);
        else {
            struct Glow { unsigned char hue; unsigned char alpha; float reach; };
            static constexpr std::array<Glow,16> glows{{{2,55,10.f},{2,70,14.f},{0,0,0.f},{2,60,10.f},{1,40,8.f},{0,0,0.f},{2,45,8.f},{2,40,8.f},
                                                        {1,35,8.f},{0,0,0.f},{0,60,12.f},{2,60,10.f},{1,35,8.f},{2,45,8.f},{0,55,12.f},{1,30,8.f}}};
            const auto& glow=glows[frame];
            if (glow.alpha) halo(glow.hue==2 ? hot : glow.hue==1 ? light : edge,glow.alpha,glow.reach);
        }
    }
    if (!moving) return;
    const double cycle=std::fmod(seconds+double(frame)*.71,7.0);
    {
        const float sheen=spin(.22f)+200.f;
        for (int layer=0;layer<2;++layer) {
            const float spread=14.f+float(layer)*16.f;
            arc(65.8f,RGB(255,255,255),44-layer*16,5.f,sheen-spread/2.f,spread);
            arc(65.8f,RGB(255,255,255),28-layer*10,5.f,sheen+180.f-spread/2.f,spread);
        }
    }
    arc(65.9f,hot,80,5.f,turn,46);
    arc(65.9f,light,220,1.6f,turn+12,20);
    if (cycle<1.1) {
        const float t=float(cycle/1.1),ease=1.f-(1.f-t)*(1.f-t);
        const float head=-90.f+ease*360.f,fade=std::sin(t*3.14159265f);
        for (int step=0;step<6;++step)
            arc(65.8f,step ? hot : RGB(255,255,255),int((230-step*34)*fade),step ? 4.6f-float(step)*.5f : 2.f,head-float(step+1)*6.f,6.f);
        glowDot(at(65.8f,head),6.f,RGB(255,250,236),int(230*fade));
    }
    if (!detailed) {
        glowDot(at(65.9f,turn+22),5.f,hot,170);
        return;
    }

    const auto pulse=[&](double rate,double offset) { return float(.5+.5*std::sin(seconds*rate+offset)); };
    if (frame>=public_frame_count) {
        const unsigned variant=(frame-public_frame_count)%exclusive_frames_per_role;
        const auto role=*frame_role(frame);
        const int marks=role==identity::Tag::developer ? 8 : role==identity::Tag::twitch ? 6 :
            role==identity::Tag::youtube ? 3 : role==identity::Tag::tob ? 4 : 5;
        for (int mark=0;mark<marks;++mark) {
            const float step=360.f/float(marks);
            const float angle=float(mark)*step-90.f;
            const float drift=spin(variant==1 ? -.5f : .5f);
            if (variant==0) {
                arc(73.f,edge,170,2.5f,angle+5.f,step*.63f);
                sparkle(at(76.f,angle),mark==0 ? 4.6f : 2.f,light,int(155+65*pulse(1.5,mark)));
            } else if (variant==1) {
                arc(72.f,light,118,1.2f,angle+drift,step*.75f);
                arc(77.f,hot,90,2.3f,angle-drift,step*.52f);
                glowDot(at(77.f,angle-drift+step*.45f),5.f,hot,180);
            } else {
                const PointF crest=at(83.f,angle);
                const PointF left=at(72.f,angle-step*.22f);
                const PointF right=at(72.f,angle+step*.22f);
                Pen wire(color(light,138),std::max(.75f,1.15f*scale));
                wire.SetLineJoin(LineJoinRound);
                const PointF points[]{left,crest,right};
                g.DrawLines(&wire,points,3);
                sparkle(crest,4.f,hot,int(135+95*pulse(1.8,mark*.9)));
            }
        }
        return;
    }
    switch (frame) {
    case 0: {
        outsidePortrait([&] {
            const float tilt=-22.f;
            const auto state=g.Save();
            g.TranslateTransform(x,y);g.RotateTransform(tilt);
            const float rx=84.f*scale,ry=30.f*scale;
            Pen orbit(color(light,120),std::max(.7f,1.2f*scale));
            g.DrawEllipse(&orbit,-rx,-ry,rx*2,ry*2);
            Pen wide(color(hot,40),std::max(1.f,4.f*scale));
            g.DrawEllipse(&wide,-rx,-ry,rx*2,ry*2);
            g.Restore(state);
            const float t=float(seconds*.9);
            for (int trail=6;trail>=0;--trail) {
                const float a=t-float(trail)*.07f;
                const float ex=84.f*std::cos(a),ey=30.f*std::sin(a);
                const float c=std::cos(tilt*rad),s=std::sin(tilt*rad);
                const PointF p(x+scale*(ex*c-ey*s),y+scale*(ex*s+ey*c));
                glowDot(p,trail ? 4.f-float(trail)*.4f : 7.f,trail ? hot : RGB(255,250,236),trail ? 120-trail*15 : 255);
            }
        });
        glowDot(at(72.f,-90.f),9.f,hot,90);
        sparkle(at(72.f,-90.f),5.f,hot,230);
        break;
    }
    case 1: {
        outsidePortrait([&] {
            for (int ray=0;ray<22;++ray) {
                const float angle=float(ray)*360.f/22.f+spin(.25f)+(ray%2 ? 6.f : 0.f);
                const float length=5.f+14.f*pulse(1.7+ray*.61,ray*1.9)*(ray%3==0 ? 1.f : .55f);
                LinearGradientBrush beam(at(66.f,angle),at(67.f+length,angle),color(RGB(255,250,240),230),color(hot,0));beam.SetWrapMode(WrapModeTileFlipXY);
                Pen pen(&beam,std::max(.6f,(ray%3==0 ? 1.7f : 1.f)*scale));pen.SetEndCap(LineCapRound);
                g.DrawLine(&pen,at(66.5f,angle),at(67.f+length,angle));
            }
            for (int piece=0;piece<9;++piece) {
                const float start=float(piece)*40.f-spin(.6f);
                arc(78.f+2.f*std::sin(float(piece)*1.7f),light,int(70+110*pulse(1.3,piece)),1.2f,start,22.f);
            }
        });
        glowDot(at(66.f,turn),10.f,hot,200);
        sparkle(at(66.f,turn),6.f,light,240);
        break;
    }
    case 2: {
        outsidePortrait([&] {
            for (int layer=0;layer<3;++layer) {
                std::array<PointF,120> edgePoints{};
                const float swell=1.f-float(layer)*.3f;
                for (size_t i=0;i<edgePoints.size();++i) {
                    const float angle=float(i)*3.f,a=angle*rad;
                    const float reach=66.f+swell*(8.f+3.6f*std::sin(a*7.f+float(seconds)*1.6f+layer)+2.4f*std::sin(a*12.f-float(seconds)*2.3f)+
                                      1.6f*std::sin(a*19.f+float(seconds)*3.1f));
                    edgePoints[i]=at(reach,angle);
                }
                SolidBrush plasma(color(layer==2 ? light : hot,layer==0 ? 60 : layer==1 ? 90 : 120));
                g.FillClosedCurve(&plasma,edgePoints.data(),int(edgePoints.size()),FillModeAlternate,.4f);
            }
        });
        arc(66.5f,RGB(255,250,230),190,1.4f,0,360);
        break;
    }
    case 3: {
        outsidePortrait([&] {
            for (int loop=0;loop<5;++loop) {
                const float angle=-150.f+float(loop)*72.f+std::sin(float(seconds)*.4f+float(loop))*5.f;
                const float wide=(9.f+3.f*float(loop%2))*scale,tall=(11.f+4.f*float(loop%3)+2.f*pulse(1.6,loop))*scale;
                const auto state=g.Save();
                const PointF foot=at(66.f,angle);
                g.TranslateTransform(foot.X,foot.Y);g.RotateTransform(angle+90.f);
                Pen outer(color(hot,90),std::max(1.f,4.5f*scale));outer.SetStartCap(LineCapRound);outer.SetEndCap(LineCapRound);
                g.DrawArc(&outer,-wide,-tall,wide*2,tall*2,180.f,180.f);
                Pen inner(color(light,230),std::max(.7f,1.4f*scale));inner.SetStartCap(LineCapRound);inner.SetEndCap(LineCapRound);
                g.DrawArc(&inner,-wide,-tall,wide*2,tall*2,180.f,180.f);
                g.Restore(state);
            }
        });
        arc(66.f,hot,140,3.f,0,360);
        break;
    }
    case 4: {
        arc(71.f,light,45,1.f,0,360);
        for (int star=0;star<2;++star) {
            const float angle=spin(1.4f)+float(star)*180.f;
            const COLORREF hue=star ? RGB(170,214,255) : hot;
            for (int step=1;step<10;++step) arc(71.f,hue,150-step*14,3.f-float(step)*.22f,angle-float(step)*5.f,5.5f);
            glowDot(at(71.f,angle),star ? 8.f : 10.f,hue,200);
            sparkle(at(71.f,angle),star ? 4.5f : 6.f,light,250);
        }
        break;
    }
    case 5: {
        const float head=spin(1.2f);
        for (int step=0;step<26;++step) {
            const float fade=1.f-float(step)/26.f;
            arc(73.f-float(step)*.12f,step<4 ? light : hot,int(200*fade*fade),.6f+4.f*fade,head-float(step)*4.4f-4.5f,5.f);
        }
        for (int step=0;step<18;++step) {
            const float fade=1.f-float(step)/18.f;
            arc(77.f+float(step)*.35f,RGB(200,240,255),int(110*fade*fade),.5f+1.2f*fade,head-float(step)*4.f-6.f,4.5f);
        }
        for (int dust=0;dust<6;++dust) {
            const float angle=head-18.f-float(dust)*15.f;
            sparkle(at(78.f+3.f*std::sin(float(dust)*2.3f),angle),1.6f,light,int(170*pulse(3.0,dust)));
        }
        glowDot(at(73.f,head),11.f,hot,210);
        glowDot(at(73.f,head),4.f,RGB(255,255,255),255);
        break;
    }
    case 6: {
        outsidePortrait([&] {
            for (int side=0;side<2;++side) {
                const float angle=turn+float(side)*180.f;
                for (int band=3;band>=0;--band) {
                    const float spread=float(band)*2.2f;
                    for (const float offset:{-spread,spread}) {
                        LinearGradientBrush beam(at(66.f,angle+offset*.6f),at(88.f,angle+offset*.2f),
                                                 color(band ? detail::mix(hot,light,120) : RGB(255,255,255),band ? 150-band*30 : 250),color(hot,0));beam.SetWrapMode(WrapModeTileFlipXY);
                        Pen pen(&beam,std::max(.6f,(band ? 3.6f : 1.8f)*scale));pen.SetEndCap(LineCapRound);
                        g.DrawLine(&pen,at(66.f,angle+offset*.6f),at(88.f,angle+offset*.2f));
                        if (!band) break;
                    }
                }
                glowDot(at(67.f,angle),6.f,hot,200);
            }
        });
        const float beat=float(std::pow(std::max(0.0,std::sin(seconds*2.7)),3.0));
        arc(66.f,hot,int(60+180*beat),2.5f+2.f*beat,0,360);
        arc(74.f,light,int(40+80*beat),1.f,0,360);
        break;
    }
    case 7: {
        for (int wave=0;wave<3;++wave) {
            const float phase=float(std::fmod(seconds*.45+wave/3.0,1.0));
            const float fade=(1.f-phase)*(1.f-phase),reach=67.f+phase*20.f;
            arc(reach,hot,int(90*fade),5.f-phase*3.f,0,360);
            arc(reach,phase<.5f ? RGB(255,255,255) : light,int(230*fade),1.6f-phase*.9f,0,360);
            for (int knot=0;knot<4;++knot) glowDot(at(reach,float(knot)*90.f+float(wave)*30.f+turn),3.f,light,int(200*fade));
        }
        break;
    }
    case 8: {
        std::array<PointF,9> stars{};
        for (size_t i=0;i<stars.size();++i) {
            const float angle=-150.f+float(i)*40.f+spin(.5f);
            stars[i]=at(74.f+5.f*std::sin(float(i)*2.4f),angle);
        }
        for (size_t i=1;i<stars.size();++i) {
            if (i%4==0) continue;
            LinearGradientBrush fade(stars[i-1],stars[i],color(light,85),color(light,20));fade.SetWrapMode(WrapModeTileFlipXY);
            Pen thread(&fade,std::max(.55f,.8f*scale));thread.SetStartCap(LineCapRound);thread.SetEndCap(LineCapRound);
            g.DrawLine(&thread,stars[i-1],stars[i]);
        }
        for (size_t i=0;i<stars.size();++i)
            sparkle(stars[i],i%3==0 ? 5.5f : 3.f,i%3==0 ? hot : light,int(150+100*pulse(2.0+i*.4,i)));
        break;
    }
    case 9: {
        outsidePortrait([&] {
            for (int streak=0;streak<10;++streak) {
                const float phase=float(std::fmod(seconds*.5+streak*.37,1.0));
                const float angle=-160.f+float(streak)*33.f;
                const PointF origin=at(74.f+float(streak%3)*4.f,angle);
                const float travel=(phase-.5f)*26.f*scale,length=(18.f+float(streak%3)*4.f)*scale;
                const PointF headPoint(origin.X-travel*.8f,origin.Y+travel*.6f);
                const PointF tail(headPoint.X+length*.8f,headPoint.Y-length*.6f);
                const int alpha=int(230*std::sin(phase*3.14159f));
                LinearGradientBrush trail(headPoint,tail,color(light,alpha),color(hot,0));trail.SetWrapMode(WrapModeTileFlipXY);
                Pen pen(&trail,std::max(.8f,2.f*scale));pen.SetStartCap(LineCapRound);
                g.DrawLine(&pen,headPoint,tail);
                glowDot(headPoint,3.6f,RGB(255,255,255),alpha);
            }
        });
        break;
    }
    case 10: {
        outsidePortrait([&] {
            for (int puff=0;puff<10;++puff) {
                const float angle=float(puff)*36.f+spin(puff%2 ? .7f : -.5f);
                const float size=10.f+5.f*pulse(.8+puff*.13,puff);
                glowDot(at(73.f+3.f*std::sin(float(puff)),angle),size,puff%3 ? edge : hot,110);
            }
        });
        for (int star=0;star<5;++star) sparkle(at(77.f,float(star)*72.f+spin(.8f)),2.4f,light,int(120+120*pulse(2.6,star)));
        break;
    }
    case 11: {
        outsidePortrait([&] {
            for (int stream=0;stream<10;++stream) {
                const float start=float(stream)*36.f+turn;
                const PointF from=at(66.f,start),c1=at(74.f,start+10.f),c2=at(80.f,start+22.f),to=at(86.f,start+38.f);
                LinearGradientBrush fade(from,to,color(light,190),color(hot,0));fade.SetWrapMode(WrapModeTileFlipXY);
                Pen pen(&fade,std::max(.7f,1.5f*scale));pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
                g.DrawBezier(&pen,from,c1,c2,to);
            }
        });
        arc(66.f,hot,130,3.f,0,360);
        break;
    }
    case 12: {
        {
            const float tilt=18.f,c=std::cos(tilt*rad),s=std::sin(tilt*rad);
            for (int grain=0;grain<64;++grain) {
                const float a=float(grain)*.0982f+float(seconds)*.25f;
                const float spread=float(grain%4)*2.6f;
                const float ex=(76.f+spread)*std::cos(a),ey=(23.f+spread*.4f)*std::sin(a);
                const float dx=ex*c-ey*s,dy=ex*s+ey*c,size=grain%7==0 ? 4.2f : 2.8f;
                if (dx*dx+dy*dy<(64.f+size)*(64.f+size)) continue;
                const bool front=std::sin(a)>0;
                glowDot(PointF(x+scale*dx,y+scale*dy),size,grain%5==0 ? hot : light,front ? 250 : 140);
            }
        }
        break;
    }
    case 13: {
        for (int star=0;star<9;++star) {
            const float angle=-90.f+float(star-4)*22.f;
            const bool top=star==4;
            const float size=top ? 9.f : (star%2 ? 3.4f : 5.f);
            const float radius=top ? 80.f : 74.f+(star%2 ? 0.f : 3.f);
            sparkle(at(radius,angle),size*(.85f+.25f*pulse(2.2,star)),top ? hot : light,230);
        }
        arc(72.f,light,120,1.f,-178.f,176.f);
        break;
    }
    case 14: {
        outsidePortrait([&] {
            for (int armIndex=0;armIndex<2;++armIndex) {
                std::array<PointF,22> points{};
                for (size_t i=0;i<points.size();++i) {
                    const float t=float(i)/float(points.size()-1);
                    points[i]=at(66.f+t*20.f,turn+float(armIndex)*180.f+t*150.f);
                }
                for (size_t i=1;i<points.size();++i) {
                    const float t=float(i)/float(points.size()-1);
                    Pen pen(color(i<6 ? light : edge,int(230*(1.f-t))),std::max(.6f,(4.5f-3.5f*t)*scale));
                    pen.SetStartCap(LineCapRound);pen.SetEndCap(LineCapRound);
                    g.DrawLine(&pen,points[i-1],points[i]);
                }
                for (int star=0;star<4;++star) sparkle(points[4+star*5],1.8f,light,int(150*pulse(2.4,star+armIndex)));
            }
        });
        break;
    }
    case 15: {
        for (int mote=0;mote<24;++mote) {
            const float radius=69.f+float(mote%5)*4.f;
            const float angle=float(mote)*15.f+spin((1.f+float(mote%3)*.35f)*(mote%2 ? 1.f : -.6f));
            sparkle(at(radius,angle),mote%4==0 ? 4.f : 2.2f,mote%4==0 ? hot : light,int(110+140*pulse(3.0+mote*.3,mote)));
        }
        break;
    }
    }
}


inline void seal_emblem_path(Gdiplus::GraphicsPath& path,SealEmblem emblem,float x,float y,float r) {
    using namespace Gdiplus;
    const auto P=[&](float u,float v){return PointF(x+u*r,y+v*r);};
    const auto polygon=[&](std::initializer_list<std::pair<float,float>> points) {
        std::vector<PointF> list;
        for (const auto& [u,v]:points) list.push_back(P(u,v));
        path.StartFigure();path.AddPolygon(list.data(),int(list.size()));
    };
    const auto starShape=[&](float cx,float cy,float outer,float inner,int points,float twist) {
        std::vector<PointF> list;
        for (int i=0;i<points*2;++i) {
            const float a=(float(i)*180.f/float(points)-90.f+twist)*3.14159265f/180.f;
            const float reach=i%2 ? inner : outer;
            list.push_back(P(cx+reach*std::cos(a),cy+reach*std::sin(a)));
        }
        path.StartFigure();path.AddPolygon(list.data(),int(list.size()));
    };
    switch (emblem) {
    case SealEmblem::none: break;
    case SealEmblem::trophy:
        polygon({{-.62f,-.72f},{.62f,-.72f},{.5f,-.12f},{.18f,.12f},{.12f,.42f},{.36f,.5f},{.4f,.72f},{-.4f,.72f},{-.36f,.5f},{-.12f,.42f},{-.18f,.12f},{-.5f,-.12f}});
        path.StartFigure();path.AddArc(x-r*.92f,y-r*.66f,r*.5f,r*.52f,90.f,180.f);
        path.StartFigure();path.AddArc(x+r*.42f,y-r*.66f,r*.5f,r*.52f,-90.f,180.f);
        break;
    case SealEmblem::crest:
        polygon({{0.f,-.82f},{.66f,-.5f},{.6f,.18f},{0.f,.84f},{-.6f,.18f},{-.66f,-.5f}});
        polygon({{0.f,-.42f},{.32f,-.08f},{.18f,-.08f},{.18f,.36f},{-.18f,.36f},{-.18f,-.08f},{-.32f,-.08f}});
        break;
    case SealEmblem::comet:
        path.StartFigure();path.AddEllipse(x+r*.12f,y-r*.62f,r*.56f,r*.56f);
        polygon({{.2f,-.24f},{.52f,-.08f},{-.7f,.74f}});
        polygon({{.08f,-.5f},{.32f,-.58f},{-.78f,.28f}});
        break;
    case SealEmblem::crown:
        polygon({{-.72f,.5f},{-.78f,-.42f},{-.36f,-.02f},{0.f,-.66f},{.36f,-.02f},{.78f,-.42f},{.72f,.5f}});
        path.StartFigure();path.AddRectangle(RectF(x-r*.72f,y+r*.56f,r*1.44f,r*.2f));
        break;
    case SealEmblem::halo:
        path.StartFigure();path.AddEllipse(x-r*.74f,y-r*.78f,r*1.48f,r*.56f);
        path.StartFigure();path.AddEllipse(x-r*.5f,y-r*.66f,r*1.f,r*.32f);
        starShape(0.f,.28f,.5f,.18f,4,0.f);
        break;
    case SealEmblem::moon:
        path.StartFigure();path.AddEllipse(x-r*.7f,y-r*.7f,r*1.4f,r*1.4f);
        path.StartFigure();path.AddEllipse(x-r*.32f,y-r*.82f,r*1.2f,r*1.2f);
        break;
    case SealEmblem::flame: {
        path.StartFigure();
        const PointF outer[]{P(0.f,-.86f),P(.3f,-.46f),P(.7f,-.1f),P(.6f,.4f),P(.5f,.84f),P(-.5f,.84f),P(-.6f,.4f),P(-.7f,-.02f),P(-.26f,-.3f)};
        path.AddClosedCurve(outer,9,.55f);
        path.StartFigure();
        const PointF inner[]{P(0.f,-.2f),P(.26f,.24f),P(.22f,.66f),P(-.22f,.66f),P(-.26f,.28f)};
        path.AddClosedCurve(inner,5,.6f);
        break;
    }
    case SealEmblem::star: starShape(0.f,.04f,.86f,.36f,5,0.f); break;
    case SealEmblem::bolt:
        polygon({{.18f,-.86f},{-.5f,.1f},{-.06f,.1f},{-.24f,.86f},{.52f,-.16f},{.06f,-.16f},{.3f,-.86f}});
        break;
    case SealEmblem::shield:
        polygon({{-.62f,-.68f},{.62f,-.68f},{.6f,.1f},{0.f,.86f},{-.6f,.1f}});
        polygon({{-.1f,-.5f},{.1f,-.5f},{.1f,-.12f},{.42f,-.12f},{.42f,.08f},{.1f,.08f},{.1f,.5f},{-.1f,.5f},{-.1f,.08f},{-.42f,.08f},{-.42f,-.12f},{-.1f,-.12f}});
        break;
    case SealEmblem::wings:
        polygon({{-.08f,.3f},{-.86f,-.56f},{-.56f,-.5f},{-.7f,-.22f},{-.42f,-.22f},{-.5f,.04f},{-.24f,.04f}});
        polygon({{.08f,.3f},{.86f,-.56f},{.56f,-.5f},{.7f,-.22f},{.42f,-.22f},{.5f,.04f},{.24f,.04f}});
        path.StartFigure();path.AddEllipse(x-r*.16f,y+r*.24f,r*.32f,r*.32f);
        break;
    case SealEmblem::gem:
        polygon({{-.6f,-.36f},{-.3f,-.72f},{.3f,-.72f},{.6f,-.36f},{0.f,.82f}});
        polygon({{-.6f,-.36f},{.6f,-.36f},{.6f,-.28f},{-.6f,-.28f}});
        polygon({{-.18f,-.72f},{.18f,-.72f},{0.f,-.36f}});
        break;
    case SealEmblem::gravity:
        for (const float reach:{.84f,.56f,.28f}) {
            path.StartFigure();path.AddEllipse(x-r*reach,y-r*reach,r*reach*2.f,r*reach*2.f);
        }
        break;
    case SealEmblem::belt:
        path.StartFigure();path.AddRectangle(RectF(x-r*.9f,y-r*.2f,r*1.8f,r*.4f));
        path.StartFigure();path.AddEllipse(x-r*.5f,y-r*.56f,r*1.f,r*1.12f);
        starShape(0.f,0.f,.3f,.12f,5,0.f);
        break;
    case SealEmblem::dragon_ball:
        path.StartFigure();path.AddEllipse(x-r*.82f,y-r*.82f,r*1.64f,r*1.64f);
        for (const auto& [u,v]:{std::pair{-.3f,-.26f},std::pair{.3f,-.26f},std::pair{-.3f,.3f},std::pair{.3f,.3f}}) starShape(u,v,.24f,.1f,5,0.f);
        break;
    }
}

inline void paint_seal(Gdiplus::Graphics& g,float x,float y,float radius,unsigned seal,double clock,int layers=3) {
    if (seal==0 || seal>=trophy_seal_count || radius<6.f) return;
    using namespace Gdiplus;
    const bool still=(layers&1)!=0,moving=(layers&2)!=0;
    const auto& choice=trophy_seals[seal];
    const COLORREF tone=RGB(choice.r,choice.g,choice.b);
    const auto color=[](COLORREF c,int a){return Color(BYTE(std::clamp(a,0,255)),GetRValue(c),GetGValue(c),GetBValue(c));};
    const COLORREF light=detail::mix(tone,RGB(255,255,255),110),pale=detail::mix(tone,RGB(255,255,255),190);
    const COLORREF deep=detail::mix(tone,RGB(22,12,6),130),shade=detail::mix(tone,RGB(10,6,4),190);
    constexpr float rad=3.14159265f/180.f;
    const double seconds=clock/1000.0;
    const float ring=radius*1.17f,leafLong=std::max(3.f,radius*.17f),leafWide=leafLong*.44f;
    const float shine=float(std::fmod(seconds*.32+double(seal)*.29,1.7))-.35f;
    for (const float side:{-1.f,1.f}) {
        const float from=90.f+side*18.f,sweep=side*66.f;
        if (still) {
            Pen stem(color(deep,220),std::max(1.f,radius/34.f));
            stem.SetStartCap(LineCapRound);stem.SetEndCap(LineCapRound);
            g.DrawArc(&stem,x-ring,y-ring,ring*2,ring*2,std::min(from,from+sweep),std::abs(sweep));
        }
        constexpr int leaves=7;
        for (int k=0;k<leaves;++k) {
            const float t=(float(k)+.4f)/float(leaves);
            const float degrees=from+sweep*t,angle=degrees*rad;
            const float px=x+std::cos(angle)*ring,py=y+std::sin(angle)*ring;
            const float size=1.f-float(k)*.075f;
            const float glow=std::exp(-(t-shine)*(t-shine)/.012f);
            if (!still && glow<.04f) continue;
            for (int lean=0;lean<2;++lean) {
                const float scale=size*(lean ? .74f : 1.f);
                const float turn=side<0 ? (lean ? degrees+212.f : degrees+148.f) : (lean ? degrees-32.f : degrees+32.f);
                const float length=leafLong*scale,width=leafWide*scale;
                const auto state=g.Save();
                g.TranslateTransform(px,py);g.RotateTransform(turn);
                GraphicsPath leaf;
                const PointF outline[]{PointF(0,0),PointF(width*.62f,-length*.42f),PointF(0,-length),PointF(-width*.62f,-length*.42f)};
                leaf.AddClosedCurve(outline,4,.7f);
                if (still) {
                    LinearGradientBrush fill(PointF(0,-length),PointF(0,0),color(light,250),color(deep,245));
                    g.FillPath(&fill,&leaf);
                    Pen rib(color(pale,80),std::max(.5f,length*.06f));
                    g.DrawLine(&rib,PointF(0,-length*.12f),PointF(0,-length*.82f));
                    Pen rim(color(shade,90),std::max(.4f,length*.04f));
                    g.DrawPath(&rim,&leaf);
                }
                if (moving && glow>=.04f) {
                    SolidBrush lit(color(pale,int(170*glow)));
                    g.FillPath(&lit,&leaf);
                    Pen rib(color(RGB(255,255,255),int(150*glow)),std::max(.5f,length*.06f));
                    g.DrawLine(&rib,PointF(0,-length*.12f),PointF(0,-length*.82f));
                }
                g.Restore(state);
            }
            if (still && k%2==1) {
                const float berry=std::max(1.f,radius*.03f);
                SolidBrush dot(color(pale,220));
                g.FillEllipse(&dot,px-berry,py-berry,berry*2,berry*2);
            }
        }
    }
    const float mr=std::max(5.f,radius*.27f),my=y+radius*1.f;
    const float inner=mr*.78f;
    if (still) {
        for (const float side:{-1.f,1.f}) {
            const PointF tail[]{PointF(x+side*mr*.3f,my+mr*.5f),PointF(x+side*mr*1.25f,my+mr*1.35f),PointF(x+side*mr*.95f,my+mr*1.25f),
                                PointF(x+side*mr*1.05f,my+mr*1.5f),PointF(x+side*mr*.05f,my+mr*.82f)};
            LinearGradientBrush ribbon(PointF(x,my+mr*.4f),PointF(x,my+mr*1.7f),color(tone,240),color(shade,240));
            g.FillPolygon(&ribbon,tail,5);
        }
        for (int k=3;k>=1;--k) {
            const float spread=mr*.2f*float(k);
            SolidBrush halo(color(tone,22));
            g.FillEllipse(&halo,x-mr-spread,my-mr-spread,(mr+spread)*2,(mr+spread)*2);
        }
        SolidBrush drop(Color(110,0,0,0));
        g.FillEllipse(&drop,x-mr,my-mr+mr*.14f,mr*2,mr*2);
        LinearGradientBrush rimFill(PointF(x,my-mr),PointF(x,my+mr),color(pale,255),color(shade,255));
        g.FillEllipse(&rimFill,x-mr,my-mr,mr*2,mr*2);
        LinearGradientBrush face(PointF(x,my-inner),PointF(x,my+inner),color(shade,255),color(deep,255));
        g.FillEllipse(&face,x-inner,my-inner,inner*2,inner*2);
        GraphicsPath shadow;shadow.SetFillMode(FillModeAlternate);
        seal_emblem_path(shadow,choice.emblem,x,my+std::max(.6f,mr*.07f),inner*.74f);
        SolidBrush dark(color(detail::mix(shade,RGB(0,0,0),140),200));
        g.FillPath(&dark,&shadow);
        GraphicsPath raised;raised.SetFillMode(FillModeAlternate);
        seal_emblem_path(raised,choice.emblem,x,my,inner*.74f);
        LinearGradientBrush lit(PointF(x,my-inner*.8f),PointF(x,my+inner*.8f),Color(255,255,255,255),color(pale,255));
        g.FillPath(&lit,&raised);
        Pen outline(color(shade,150),std::max(.4f,mr*.035f));
        g.DrawPath(&outline,&raised);
        Pen edge(color(pale,200),std::max(.6f,mr*.07f));
        g.DrawArc(&edge,x-mr+.5f,my-mr+.5f,mr*2-1.f,mr*2-1.f,200.f,140.f);
        Pen lip(color(shade,200),std::max(.5f,mr*.05f));
        g.DrawEllipse(&lip,x-inner,my-inner,inner*2,inner*2);
    }
    if (!moving) return;
    {
        const float breath=float(.5+.5*std::sin(seconds*2.2+double(seal)));
        Pen aura(color(light,int(30+60*breath)),std::max(.6f,mr*.09f));
        const float reach=mr*(1.08f+.1f*breath);
        g.DrawEllipse(&aura,x-reach,my-reach,reach*2,reach*2);
    }
    const float sweep=float(std::fmod(seconds*.45+double(seal)*.37,2.4))-.6f;
    if (sweep>-.1f && sweep<1.1f) {
        const auto state=g.Save();
        GraphicsPath disc;disc.AddEllipse(x-mr,my-mr,mr*2,mr*2);
        g.SetClip(&disc);
        const float bx=x+(sweep*2.f-1.f)*mr*1.4f;
        const PointF band[]{PointF(bx-mr*.18f,my-mr*1.2f),PointF(bx+mr*.12f,my-mr*1.2f),PointF(bx-mr*.28f,my+mr*1.2f),PointF(bx-mr*.58f,my+mr*1.2f)};
        SolidBrush gleam(Color(110,255,255,255));
        g.FillPolygon(&gleam,band,4);
        g.Restore(state);
    }
    const float twinkle=float(std::pow(std::max(0.0,std::sin(seconds*1.7+double(seal)*.9)),6.0));
    if (twinkle>.02f) {
        const PointF spark(x+mr*.62f,my-mr*.62f);
        const float size=mr*.45f*twinkle,w=std::max(.4f,size*.18f);
        SolidBrush star(Color(BYTE(230*twinkle),255,255,255));
        const PointF vertical[]{{spark.X,spark.Y-size},{spark.X+w,spark.Y},{spark.X,spark.Y+size},{spark.X-w,spark.Y}};
        const PointF across[]{{spark.X-size,spark.Y},{spark.X,spark.Y-w},{spark.X+size,spark.Y},{spark.X,spark.Y+w}};
        g.FillPolygon(&star,vertical,4);g.FillPolygon(&star,across,4);
    }
}

}
