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

// Space frames: orbits, solar flares, supernova light and stardust around the portrait.
// The larger portraits have room for the moving detail; small ones keep the ring and its travelling glint.
// Everything stays inside 88 units of the centre (the portrait is about 58), so nothing spills past its box.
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
    // edge is the ring's own metal, light its highlight and hot the colour of the moving light.
    struct FrameFinish { COLORREF edge,light,hot; float speed; };
    static constexpr std::array<FrameFinish,frame_count> finishes{{
        {RGB(190,150,82),RGB(255,236,190),RGB(255,196,96),16},   // Solar Orbit
        {RGB(150,84,168),RGB(255,226,246),RGB(255,150,90),22},   // Supernova
        {RGB(196,112,48),RGB(255,232,170),RGB(255,170,64),-12},  // Corona
        {RGB(178,64,48),RGB(255,206,160),RGB(255,112,58),14},    // Prominence
        {RGB(92,132,206),RGB(228,240,255),RGB(255,200,140),30},  // Binary Stars
        {RGB(70,150,186),RGB(214,250,255),RGB(170,236,255),34},  // Comet Trail
        {RGB(96,96,214),RGB(226,232,255),RGB(170,240,255),90},   // Pulsar
        {RGB(78,112,190),RGB(220,236,255),RGB(255,160,110),18},  // Shockwave
        {RGB(112,128,176),RGB(236,242,255),RGB(255,236,190),-10},// Star Atlas
        {RGB(80,104,160),RGB(234,244,255),RGB(255,222,170),24},  // Starfall
        {RGB(150,78,150),RGB(255,214,240),RGB(214,170,255),-8},  // Nebula Halo
        {RGB(176,128,68),RGB(255,240,206),RGB(255,210,120),20},  // Solar Wind
        {RGB(138,112,150),RGB(250,238,226),RGB(255,206,150),-14},// Stardust Disk
        {RGB(196,150,74),RGB(255,244,214),RGB(255,224,140),12},  // Nova Crown
        {RGB(116,82,186),RGB(236,222,255),RGB(255,190,230),-9},  // Galactic Arms
        {RGB(138,170,206),RGB(246,252,255),RGB(214,240,255),26}, // Diamond Dust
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
    // Glows are stacked translucent discs, which every GDI+ draws the same way.
    const auto glowDot=[&](PointF centre,float radius,COLORREF hue,int alpha) {
        if (alpha<=0) return;
        const float r=std::max(.8f,radius*scale);
        for (const auto& [share,part]:{std::pair{1.f,.16f},std::pair{.62f,.3f},std::pair{.34f,.55f},std::pair{.16f,1.f}}) {
            SolidBrush disc(color(hue,int(float(alpha)*part)));
            g.FillEllipse(&disc,centre.X-r*share,centre.Y-r*share,r*share*2,r*share*2);
        }
    };
    // A soft halo of light just outside the ring.
    const auto halo=[&](COLORREF hue,int alpha,float reach) {
        for (int step=0;step<6;++step) {
            const float t=float(step)/6.f;
            arc(67.5f+t*reach,hue,int(float(alpha)*(1.f-t)*(1.f-t)),reach/5.f,0,360);
        }
    };
    // A small four point sparkle, the XMB star.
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
    // Detail drawn around the portrait never crosses it.
    const auto outsidePortrait=[&](auto&& draw) {
        const auto state=g.Save();
        GraphicsPath face;const float r=64.f*scale;face.AddEllipse(x-r,y-r,r*2,r*2);
        g.SetClip(&face,CombineModeExclude);
        draw();
        g.Restore(state);
    };
    const auto edge=detail::mix(tone,finish.edge,196),light=finish.light,hot=finish.hot;

    // The ring: a dark seat, a lit glass edge brighter at the top, a fine inner line and a travelling glint.
    arc(66.f,RGB(3,6,16),190,7.f,0,360);
    {
        const float r=65.8f*scale;
        LinearGradientBrush metal(PointF(x-r*.35f,y-r-1.f),PointF(x+r*.35f,y+r+1.f),Color(),Color());
        const Color stops[]{color(detail::mix(edge,light,150),245),color(edge,240),color(detail::mix(edge,light,70),235),
                            color(detail::mix(edge,RGB(10,14,34),90),235)};
        const REAL at[]{0.f,.38f,.62f,1.f};
        metal.SetInterpolationColors(stops,at,4);
        Pen ring(&metal,std::max(1.f,4.4f*scale));
        g.DrawEllipse(&ring,x-r,y-r,r*2,r*2);
    }
    arc(63.3f,light,120,1.f,0,360);
    arc(63.3f,hot,60,1.f,30,120);
    arc(68.5f,light,60,.9f,0,360);
    // A fixed highlight on the upper left, like light on XMB glass, and the glint that travels round.
    arc(65.8f,RGB(255,255,255),120,1.5f,-158.f,62.f);
    arc(65.8f,RGB(255,255,255),200,1.f,-142.f,26.f);
    arc(65.9f,hot,80,4.4f,turn,46);
    arc(65.9f,light,215,1.6f,turn+12,20);
    // Cool reflected light on the inside edge adds depth against bright portraits.
    arc(63.6f,detail::mix(edge,light,110),105,.8f,51,70);
    if (!detailed) {
        halo(hot,40,5.f);
        glowDot(at(65.9f,turn+22),5.f,hot,170);
        return;
    }

    const auto pulse=[&](double rate,double offset) { return float(.5+.5*std::sin(seconds*rate+offset)); };
    if (frame>=public_frame_count) {
        const unsigned variant=(frame-public_frame_count)%exclusive_frames_per_role;
        const auto role=*frame_role(frame);
        const int marks=role==identity::Tag::developer ? 8 : role==identity::Tag::twitch ? 6 :
            role==identity::Tag::youtube ? 3 : role==identity::Tag::tob ? 4 : 5;
        halo(hot,44,9.f);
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
    case 0: { // Solar Orbit: a tilted orbit around the portrait with a bright mote running along it.
        halo(hot,55,10.f);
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
    case 1: { // Supernova: thin rays flare out of the ring and a broken shock front circles it.
        halo(hot,70,14.f);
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
    case 2: { // Corona: layers of plasma whose outer edge ripples.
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
    case 3: { // Prominence: arches of plasma standing on the ring.
        halo(hot,60,10.f);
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
    case 4: { // Binary Stars: two stars chase each other round the ring, each with its trail.
        halo(light,40,8.f);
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
    case 5: { // Comet Trail: a comet circles with a long tapering tail.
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
    case 6: { // Pulsar: two beams sweep round as the ring beats.
        halo(hot,45,8.f);
        outsidePortrait([&] {
            // Each beam is a cone of light built from soft strokes, brightest along its axis.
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
    case 7: { // Shockwave: rings of light keep leaving the portrait and fade.
        halo(hot,40,8.f);
        for (int wave=0;wave<3;++wave) {
            const float phase=float(std::fmod(seconds*.45+wave/3.0,1.0));
            const float fade=(1.f-phase)*(1.f-phase),reach=67.f+phase*20.f;
            arc(reach,hot,int(90*fade),5.f-phase*3.f,0,360);
            arc(reach,phase<.5f ? RGB(255,255,255) : light,int(230*fade),1.6f-phase*.9f,0,360);
            for (int knot=0;knot<4;++knot) glowDot(at(reach,float(knot)*90.f+float(wave)*30.f+turn),3.f,light,int(200*fade));
        }
        break;
    }
    case 8: { // Star Atlas: a constellation drawn round the ring, its stars twinkling.
        std::array<PointF,9> stars{};
        for (size_t i=0;i<stars.size();++i) {
            const float angle=-150.f+float(i)*40.f+spin(.5f);
            stars[i]=at(74.f+5.f*std::sin(float(i)*2.4f),angle);
        }
        halo(light,35,8.f);
        // Threads join neighbours only, leaving gaps so it reads as a star map, not a shape.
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
    case 9: { // Starfall: short streaks fall past the ring.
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
    case 10: { // Nebula Halo: soft clouds drift round the ring.
        halo(edge,60,12.f);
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
    case 11: { // Solar Wind: streams curl away from the ring as if blown off a sun.
        halo(hot,60,10.f);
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
    case 12: { // Stardust Disk: a tilted ring of dust grains turns round the portrait.
        halo(light,35,8.f);
        outsidePortrait([&] {
            const float tilt=18.f,c=std::cos(tilt*rad),s=std::sin(tilt*rad);
            for (int grain=0;grain<64;++grain) {
                const float a=float(grain)*.0982f+float(seconds)*.25f;
                const float spread=float(grain%4)*2.6f;
                const float ex=(76.f+spread)*std::cos(a),ey=(23.f+spread*.4f)*std::sin(a);
                const PointF p(x+scale*(ex*c-ey*s),y+scale*(ex*s+ey*c));
                const bool front=std::sin(a)>0;
                glowDot(p,grain%7==0 ? 4.2f : 2.8f,grain%5==0 ? hot : light,front ? 250 : 140);
            }
        });
        break;
    }
    case 13: { // Nova Crown: a crown of new stars, the top one brightest.
        halo(hot,45,8.f);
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
    case 14: { // Galactic Arms: two spiral arms wind out of the ring and slowly turn.
        halo(edge,55,12.f);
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
    case 15: { // Diamond Dust: tiny sparkles orbit at their own speeds.
        halo(light,30,8.f);
        for (int mote=0;mote<24;++mote) {
            const float radius=69.f+float(mote%5)*4.f;
            const float angle=float(mote)*15.f+spin((1.f+float(mote%3)*.35f)*(mote%2 ? 1.f : -.6f));
            sparkle(at(radius,angle),mote%4==0 ? 4.f : 2.2f,mote%4==0 ? hot : light,int(110+140*pulse(3.0+mote*.3,mote)));
        }
        break;
    }
    }
}

}
