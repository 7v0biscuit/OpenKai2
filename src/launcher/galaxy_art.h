// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Card designs: sixteen space scenes rendered pixel by pixel, from a sun and its orbits to a supernova shell.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

namespace openkai2::launcher::ui {

enum class StarPattern { orbit, supernova, corona, prominence, remnant, nursery, binary, comet,
                         pulsar, milkyway, spiral, bloom, shockwave, starfall, wind, cluster };

// shadow is the empty sky, cloud the gas, bright the starlight and flare the hottest light.
// (x,y) is where the scene's light sits, as a fraction of the banner's width and height; the left side stays calm for the name.
struct GalaxyBanner {
    uint32_t shadow, cloud, bright, flare;
    StarPattern pattern;
    float angle, density, bend, x, y;
};

inline constexpr std::array<GalaxyBanner,16> galaxyBanners{{
    {0x060b22,0x2c4f9a,0xbfe6ff,0xffc46a,StarPattern::orbit,     -.16f,.95f,.30f,.74f,.56f},
    {0x0c061d,0x8a3f9c,0xfff0e2,0xff8a4a,StarPattern::supernova,  .20f,1.0f,.55f,.73f,.48f},
    {0x120a10,0xa3462a,0xfff1c4,0xffa23c,StarPattern::corona,    -.10f,1.0f,.40f,1.04f,.50f},
    {0x14060c,0xb0302c,0xffd6a0,0xff6a2a,StarPattern::prominence, .05f,1.0f,.60f,.80f,.50f},
    {0x041420,0x1f8a94,0xd6fff4,0xff9a5c,StarPattern::remnant,    .30f,1.0f,.45f,.70f,.50f},
    {0x0a0a20,0x6b3f8f,0xffe6c8,0x6ad8ff,StarPattern::nursery,   -.20f,1.0f,.50f,.70f,.42f},
    {0x050c24,0x3a64b8,0xe6f4ff,0xffb070,StarPattern::binary,     .24f,1.0f,.40f,.71f,.50f},
    {0x03121e,0x2b7d9e,0xe0fbff,0x9fe8ff,StarPattern::comet,     -.42f,.95f,.30f,.80f,.32f},
    {0x080822,0x4b4cc0,0xe8ecff,0xa6f0ff,StarPattern::pulsar,     .52f,1.0f,.50f,.73f,.50f},
    {0x0a0c1c,0x5a5c8e,0xfff2dc,0xffc890,StarPattern::milkyway,  -.28f,1.0f,.40f,.66f,.50f},
    {0x0e0826,0x7c48b8,0xf2e2ff,0xffb4e0,StarPattern::spiral,    -.38f,1.0f,.55f,.72f,.50f},
    {0x1a0718,0xb03c7c,0xffe2ee,0xffb05a,StarPattern::bloom,      .18f,1.0f,.50f,.70f,.50f},
    {0x060a1c,0x34509a,0xe2f0ff,0xff9466,StarPattern::shockwave,  .00f,1.0f,.40f,.76f,.50f},
    {0x071020,0x3c5c9c,0xeef6ff,0xffd49a,StarPattern::starfall,  -.55f,.95f,.35f,.70f,.40f},
    {0x0a0a1a,0x9a5c34,0xfff0d2,0xffd070,StarPattern::wind,       .08f,1.0f,.45f,1.06f,.46f},
    {0x0a0816,0x7a5c8c,0xfff4e4,0xffc27a,StarPattern::cluster,      -.22f,1.0f,.50f,.72f,.52f},
}};

inline uint32_t dustHash(uint32_t key) {
    key^=key>>16; key*=0x7feb352dU; key^=key>>15; key*=0x846ca68bU;
    return key^(key>>16);
}

inline float dustRandom(uint32_t key) { return float(dustHash(key)&0xffffU)/65535.f; }

inline std::vector<uint32_t> renderGalaxyBanner(unsigned design,int width,int height) {
    const auto& style=galaxyBanners[design%galaxyBanners.size()];
    const uint32_t seed=(design+1)*143429u;
    const float aspect=float(width)/float(height);
    const float sine=std::sin(style.angle),cosine=std::cos(style.angle);
    constexpr float pi=3.14159265f;
    const auto noise=[seed](float x,float y,uint32_t salt) {
        x+=256.f; y+=256.f;
        const float lx=std::floor(x),ly=std::floor(y);
        const uint32_t ix=uint32_t(int32_t(lx)),iy=uint32_t(int32_t(ly));
        const float dx=x-lx,dy=y-ly;
        const float fx=dx*dx*(3.f-2.f*dx),fy=dy*dy*(3.f-2.f*dy);
        const uint32_t lattice=seed+salt*92821u+ix*1987u+iy*7727u;
        const float a=dustRandom(lattice),b=dustRandom(lattice+1987u);
        const float c=dustRandom(lattice+7727u),d=dustRandom(lattice+9714u);
        return (a+(b-a)*fx)*(1.f-fy)+(c+(d-c)*fx)*fy;
    };
    const auto fbm=[&](float x,float y,uint32_t salt) {
        float sum=0,amplitude=.5f,total=0;
        for (int octave=0;octave<5;++octave) {
            sum+=noise(x,y,salt+uint32_t(octave)*7u)*amplitude; total+=amplitude;
            x=x*2.03f+.37f; y=y*2.03f-.21f; amplitude*=.52f;
        }
        return sum/total;
    };
    // Thin bright veins, for shock fronts and plasma filaments.
    const auto ridged=[&](float x,float y,uint32_t salt) {
        const float n=1.f-std::abs(fbm(x,y,salt)*2.f-1.f);
        return n*n*n*n;
    };
    const auto smooth=[](float edge0,float edge1,float value) {
        const float t=std::clamp((value-edge0)/(edge1-edge0),0.f,1.f);
        return t*t*(3.f-2.f*t);
    };
    const auto line=[](float distance,float width) { const float t=distance/width; return std::exp(-t*t); };
    const auto channel=[](uint32_t c,int shift) { return float((c>>shift)&255u)/255.f; };
    const float base[3]{channel(style.shadow,16),channel(style.shadow,8),channel(style.shadow,0)};
    const float gasColour[3]{channel(style.cloud,16),channel(style.cloud,8),channel(style.cloud,0)};
    const float starColour[3]{channel(style.bright,16),channel(style.bright,8),channel(style.bright,0)};
    const float hotColour[3]{channel(style.flare,16),channel(style.flare,8),channel(style.flare,0)};
    const float lightX=style.x*aspect,fy=style.y;

    // Stars sit in a grid of cells, at most one each, so every pixel only looks at its neighbours.
    const float pixel=float(height);
    const auto starlight=[&](float u,float v,float crowd,float cellSize,uint32_t salt,float strength,float sparse) {
        float light=0;
        const int cx=int(std::floor(u/cellSize)),cy=int(std::floor(v/cellSize));
        for (int oy=-1;oy<=1;++oy) for (int ox=-1;ox<=1;++ox) {
            const uint32_t key=seed*31u+salt*7919u+uint32_t(cx+ox+4096)*73856093u+uint32_t(cy+oy+4096)*19349663u;
            if (dustRandom(key)>sparse+.62f*crowd) continue;
            const float sx=(float(cx+ox)+dustRandom(key+1))*cellSize,sy=(float(cy+oy)+dustRandom(key+2))*cellSize;
            const float magnitude=std::pow(dustRandom(key+3),8.f);
            const float ddx=(u-sx)*pixel,dy=(v-sy)*pixel;
            const float spread=.55f+magnitude*1.4f;
            light+=(.10f+magnitude*1.7f)*strength*std::exp(-(ddx*ddx+dy*dy)/(spread*spread));
            // The brightest few carry soft four point glints, like the sparkles over the wave.
            if (magnitude>.55f) {
                const float reach=4.f+8.f*magnitude;
                const float glint=std::exp(-std::abs(dy)/.6f)*std::exp(-std::abs(ddx)/reach)+
                                  std::exp(-std::abs(ddx)/.6f)*std::exp(-std::abs(dy)/reach);
                light+=glint*magnitude*.4f*strength;
            }
        }
        return light;
    };

    std::vector<uint32_t> pixels(size_t(width)*size_t(height));
    // One sample of the scene at a point given in pixels; renderGalaxyBanner averages several per pixel.
    const auto sample=[&](float px,float py) {
        std::array<float,3> out{};
        const float u=px/pixel,v=py/pixel;
        const float dx=u-lightX,dy=v-fy;
        // Rotated about the light, for tilted orbits, beams and bands.
        const float ru=dx*cosine+dy*sine,rv=-dx*sine+dy*cosine;
        const float radius=std::hypot(dx,dy),theta=std::atan2(dy,dx);
        const float mist=fbm(u*1.6f,v*1.6f,1);
        float gas=0,glow=0,hot=0,crowd=0,dark=0;
        // Noise read around a circle has no seam where the angle wraps.
        const float around=std::cos(theta),across=std::sin(theta);
        switch (style.pattern) {
        case StarPattern::orbit: {
            hot=std::exp(-radius/.03f)*1.7f+std::exp(-radius/.14f)*.55f;
            glow=std::exp(-radius/.45f)*.35f;
            for (int ring=0;ring<4;++ring) {
                const float a=.28f+float(ring)*.30f+float(ring*ring)*.04f;
                const float e=std::hypot(ru/a,rv/(a*.34f));
                const float dust=.35f+fbm(around*1.8f+float(ring)*3.f,across*1.8f,7u+uint32_t(ring));
                const float facing=rv>0 ? 1.f : .5f;
                glow+=line((e-1.f)*a,.005f+.0018f*float(ring))*dust*facing*(1.1f-float(ring)*.18f);
                gas+=line((e-1.f)*a,.045f)*.2f*dust;
            }
            gas+=mist*mist*.35f*smooth(1.6f,.2f,radius);
            crowd=.12f;
            break;
        }
        case StarPattern::supernova: {
            const float shell=.25f*(1.f+.5f*(fbm(around*1.4f+3.f,across*1.4f+3.f,3)-.5f));
            const float threads=ridged(u*4.f,v*4.f,4);
            const float veil=ridged(u*2.3f+3.f,v*2.3f,40);
            hot=std::exp(-radius/.016f)*2.4f+std::exp(-radius/.08f)*.6f;
            hot+=line(radius-shell,.035f)*threads*1.5f;
            gas=smooth(shell*1.25f,shell*.15f,radius)*(.2f+threads*.9f+veil*.4f)+line(radius-shell*1.3f,.1f)*mist*.55f;
            const float rays=std::pow(std::max(0.f,fbm(around*5.f+9.f,across*5.f+9.f,5)*1.7f-.62f),2.f);
            glow=rays*std::exp(-radius/.45f)*1.4f+std::exp(-radius/.5f)*.3f+line(radius-shell,.06f)*veil*.5f;
            crowd=.08f;
            break;
        }
        case StarPattern::corona: {
            const float sun=.40f;
            const float limb=smooth(sun+.004f,sun-.004f,radius);
            const float outside=std::max(0.f,radius-sun);
            const float streamers=std::pow(fbm(around*3.f+1.f,across*3.f+outside*1.2f,6),2.f);
            const float granules=fbm(u*22.f,v*22.f,41);
            hot=limb*(2.1f+.35f*granules)+(1.f-limb)*(std::exp(-outside/.035f)*1.6f+std::exp(-outside/.12f)*.5f);
            glow=(1.f-limb)*(std::exp(-outside/.25f)*(.3f+streamers*1.9f)+
                 ridged(around*2.5f+outside*2.f,across*2.5f+outside*4.f,8)*std::exp(-outside/.2f)*.9f);
            gas=(1.f-limb)*mist*.45f*smooth(1.3f,.2f,outside);
            crowd=.08f*(1.f-limb);
            break;
        }
        case StarPattern::prominence: {
            // The bright edge of a sun along the bottom, with arches of plasma standing on it.
            const float bigRadius=1.15f,sx=lightX,sy=fy+1.3f;
            const float from=std::hypot(u-sx,v-sy);
            const float limb=smooth(bigRadius+.004f,bigRadius-.004f,from);
            const float above=std::max(0.f,from-bigRadius);
            hot=limb*(1.9f+.4f*fbm(u*18.f,v*18.f,9))+(1.f-limb)*(std::exp(-above/.02f)*1.3f+std::exp(-above/.08f)*.4f);
            hot+=(1.f-limb)*ridged(u*30.f,v*3.f,42)*std::exp(-above/.025f)*.8f;
            float loops=0;
            for (int k=0;k<3;++k) {
                const uint32_t key=seed+uint32_t(k)*31u;
                const float lx=lightX-.55f+float(k)*.5f+.08f*dustRandom(key);
                const float lr=.10f+.08f*dustRandom(key+9u);
                const float ly=sy-std::sqrt(std::max(0.f,bigRadius*bigRadius-(lx-sx)*(lx-sx)));
                const float ex=(u-lx)/lr,ey=(v-ly)/(lr*1.45f);
                const float d=(std::hypot(ex,ey)-1.f)*lr;
                const float thread=.008f+.012f*fbm(ex*3.f,ey*3.f,10u+uint32_t(k));
                loops+=line(d,thread)*(.4f+1.2f*fbm(u*16.f,v*16.f,11u+uint32_t(k)));
            }
            loops*=1.f-limb;
            glow=loops*1.2f+(1.f-limb)*std::exp(-above/.2f)*.45f;
            hot+=loops*.7f;
            gas=(1.f-limb)*mist*.4f;
            crowd=.06f*(1.f-limb);
            break;
        }
        case StarPattern::remnant: {
            const float edge=.36f*(1.f+.4f*(fbm(around*1.6f+5.f,across*1.6f+5.f,12)-.5f));
            const float inside=smooth(edge*1.05f,edge*.3f,radius);
            const float web=ridged(u*5.f,v*5.f,13),strands=ridged(u*9.f+2.f,v*9.f,43);
            gas=line(radius-edge,.07f)*(.3f+mist*.8f)+inside*mist*.35f;
            hot=line(radius-edge,.03f)*web*1.6f+inside*strands*web*1.2f+std::exp(-radius/.01f)*1.1f;
            glow=inside*(web*.5f+std::exp(-radius/.15f)*.3f);
            crowd=.1f;
            break;
        }
        case StarPattern::nursery: {
            const float cloudy=fbm(u*1.7f+mist*.6f,v*1.7f,15);
            gas=std::pow(cloudy,1.4f)*1.5f*smooth(1.7f,.1f,radius);
            // Dark dust banks with lit rims, lit by the young stars beside them.
            const float bank=fbm(u*2.4f+2.f,v*2.4f,44);
            const float lower=smooth(.2f,.85f,v);
            dark=smooth(.46f,.62f,bank)*lower*.8f;
            glow=smooth(.38f,.46f,bank)*smooth(.54f,.46f,bank)*lower*std::exp(-radius/.5f)*.45f+std::exp(-radius/.25f)*.5f;
            for (int k=0;k<5;++k) {
                const uint32_t key=seed+uint32_t(k)*53u;
                const float sx=lightX+(dustRandom(key)-.5f)*.5f,sy=fy+(dustRandom(key+1)-.5f)*.35f;
                hot+=std::exp(-std::hypot(u-sx,v-sy)/(.008f+.01f*dustRandom(key+2)))*1.6f;
            }
            hot+=std::exp(-radius/.12f)*.35f;
            crowd=.45f*smooth(.7f,0.f,radius);
            break;
        }
        case StarPattern::binary: {
            const float gap=.13f;
            const float ax=lightX-gap*cosine,ay=fy-gap*sine,bx=lightX+gap*cosine,by=fy+gap*sine;
            const float ra=std::hypot(u-ax,v-ay),rb=std::hypot(u-bx,v-by);
            hot=std::exp(-ra/.028f)*1.6f+std::exp(-rb/.02f)*1.3f;
            glow=std::exp(-ra/.2f)*.4f+std::exp(-rb/.16f)*.35f;
            for (int ring=0;ring<3;++ring) {
                const float a=.24f+float(ring)*.21f;
                const float e=std::hypot(ru/a,rv/(a*.4f));
                glow+=line((e-1.f)*a,.0045f)*(.5f+fbm(around*2.f+float(ring)*4.f,across*2.f,16))*(rv>0 ? 1.f : .5f);
            }
            // A thin stream of gas drawn from one star to the other.
            const float along=std::clamp(ru/gap,-1.f,1.f),bridge=rv-.035f*std::sin(along*pi);
            gas=line(bridge,.014f)*smooth(1.f,.7f,std::abs(ru/gap))*.7f+mist*.3f*smooth(1.2f,.1f,radius);
            crowd=.12f;
            break;
        }
        case StarPattern::comet: {
            // The tail streams away from the light, widening as it goes.
            const float t=-ru,w=rv,span=std::max(0.f,t),behind=smooth(-.01f,.02f,t);
            const float dust=std::exp(-w*w/(.0006f+.01f*span))*std::exp(-span/1.1f)*behind;
            const float ion=line(w+.025f*span,.005f+.008f*span)*std::exp(-span/1.6f)*behind;
            hot=std::exp(-radius/.014f)*2.f+std::exp(-radius/.05f)*.6f;
            glow=dust*(.55f+.6f*fbm(t*5.f,w*25.f,17))*1.2f+ion*1.1f;
            gas=dust*.5f+mist*mist*.3f;
            crowd=.15f;
            break;
        }
        case StarPattern::pulsar: {
            const float beam=line(rv,.005f+.035f*std::abs(ru))*std::exp(-std::abs(ru)/.8f);
            hot=std::exp(-radius/.01f)*2.2f+beam*.45f+std::exp(-radius/.05f)*.4f;
            glow=beam*1.3f;
            for (int ring=0;ring<2;++ring) {
                const float a=.07f+float(ring)*.07f;
                const float e=std::hypot(rv/a,ru/(a*.38f));
                glow+=line((e-1.f)*a,.006f)*(1.f-float(ring)*.3f);
            }
            const float wisps=ridged(u*6.f,v*6.f,45);
            gas=wisps*smooth(.3f,.05f,radius)*1.2f+mist*.35f*smooth(1.2f,.05f,radius);
            crowd=.12f;
            break;
        }
        case StarPattern::milkyway: {
            const float band=rv+.06f*std::sin(ru*3.f+style.bend*4.f);
            const float body=std::exp(-band*band/.03f);
            const float lane=ridged(ru*4.f,band*9.f,18)*std::exp(-band*band/.004f);
            gas=body*(.45f+mist*.9f);
            glow=body*fbm(ru*6.f,band*12.f,19)*.6f+std::exp(-radius/.25f)*.4f;
            dark=lane*.8f;
            crowd=body*.95f;
            break;
        }
        case StarPattern::spiral: {
            const float major=ru*.62f,minor=rv*1.45f;
            const float r=std::hypot(major,minor);
            const float twist=std::atan2(minor,major)*2.f-std::log(r+.02f)*(3.f+2.f*style.bend);
            const float arms=std::pow(.5f+.5f*std::cos(twist+(fbm(u*4.f,v*4.f,20)-.5f)*2.f),3.f)*smooth(.62f,.04f,r);
            gas=arms*1.1f+std::exp(-r/.25f)*.35f;
            glow=arms*fbm(u*9.f,v*9.f,21)*.8f+std::exp(-r/.07f)*.8f;
            hot=std::exp(-r/.025f)*1.5f;
            dark=arms*ridged(u*7.f,v*7.f,22)*.3f;
            crowd=arms*.8f+.1f;
            break;
        }
        case StarPattern::bloom: {
            const float warp=fbm(u*1.8f,v*1.8f,23);
            const float body=fbm(u*2.6f+warp*1.5f,v*2.6f-warp,24);
            const float reach=smooth(.62f,.05f,radius*(1.f+.6f*(warp-.5f)));
            gas=std::pow(body,1.3f)*reach*1.6f+mist*.2f;
            glow=ridged(u*3.5f+warp,v*3.5f,46)*reach*1.1f+std::exp(-radius/.12f)*.5f;
            hot=std::exp(-radius/.02f)*1.4f+std::pow(body,4.f)*reach*.9f;
            crowd=.18f;
            break;
        }
        case StarPattern::shockwave: {
            hot=std::exp(-radius/.018f)*1.5f;
            for (int ring=0;ring<4;++ring) {
                const float r0=.13f+float(ring)*.17f+float(ring*ring)*.02f;
                const uint32_t salt=25u+uint32_t(ring)*3u;
                const float wobble=.012f*(fbm(around*1.5f+float(ring),across*1.5f,salt)-.5f)*float(ring+1);
                const float broken=fbm(around*2.5f+float(ring)*2.f,across*2.5f,salt+1u);
                const float strength=(1.f-float(ring)*.2f)*smooth(.3f,.75f,broken)*1.2f;
                glow+=line(radius-r0-wobble,.004f+.002f*float(ring))*strength;
                gas+=line(radius-r0-wobble,.05f)*.25f*strength;
            }
            gas+=mist*.25f;
            crowd=.12f;
            break;
        }
        case StarPattern::starfall: {
            for (int k=0;k<12;++k) {
                const uint32_t key=seed+uint32_t(k)*977u;
                const float sx=lightX-1.f+dustRandom(key)*1.7f,sy=dustRandom(key+1)*.9f+.05f;
                const float length=.16f+dustRandom(key+2)*.3f;
                const float t=(u-sx)*cosine+(v-sy)*sine,w=-(u-sx)*sine+(v-sy)*cosine;
                if (t<-.03f || t>length+.03f) continue;
                const float fade=std::clamp(t/length,0.f,1.f);
                glow+=line(w,.0022f+.003f*fade)*fade*fade*(.7f+dustRandom(key+3));
                hot+=std::exp(-std::hypot(t-length,w)/.006f)*1.1f;
            }
            gas=std::pow(mist,1.5f)*.6f*smooth(1.8f,.3f,radius);
            crowd=.3f;
            break;
        }
        case StarPattern::wind: {
            const float sun=.3f;
            const float outside=std::max(0.f,radius-sun);
            const float limb=smooth(sun+.004f,sun-.004f,radius);
            hot=limb*(2.f+.3f*fbm(u*20.f,v*20.f,47))+(1.f-limb)*(std::exp(-outside/.04f)*1.4f+std::exp(-outside/.12f)*.4f);
            // Angles measured from the side facing the name, so the seam stays behind the sun.
            const float phi=std::atan2(dy,-dx)+outside*(.9f+style.bend);
            const float streams=std::pow(.5f+.5f*std::cos(phi*9.f+(fbm(u*1.5f,v*1.5f,26)-.5f)*7.f),24.f);
            glow=(1.f-limb)*(streams*std::exp(-outside/.7f)*.9f+std::exp(-outside/.22f)*.4f);
            gas=(1.f-limb)*(streams*.3f+mist*.35f)*smooth(1.8f,.1f,outside);
            crowd=.08f*(1.f-limb);
            break;
        }
        case StarPattern::cluster: {
            // A globular cluster: thousands of old stars packed into a ball of light.
            const float r=radius*(1.f+.08f*std::cos(theta*2.f+style.angle));
            crowd=std::exp(-(r*r)/(.05f));
            glow=std::exp(-r/.16f)*.65f+std::exp(-r/.05f)*.5f;
            hot=std::exp(-r/.03f)*.6f;
            gas=mist*.3f*smooth(1.6f,.1f,radius);
            break;
        }
        }
        gas*=style.density;
        float stars=starlight(u,v,std::clamp(crowd,0.f,1.f),.026f,1,1.f,.14f);
        if (style.pattern==StarPattern::cluster) stars+=starlight(u,v,std::clamp(crowd*1.3f-.08f,0.f,1.f),.008f,2,.55f,0.f);
        stars*=1.f-dark*.85f;
        // Light adds up and is folded back below white, so the hottest parts glow rather than clip.
        const float lift=.85f+.3f*px/float(width);
        for (int c=0;c<3;++c) {
            const float hotWhite=hotColour[c]+(1.f-hotColour[c])*std::clamp(hot-1.f,0.f,1.f);
            const float light=(gas*gasColour[c]*.9f+glow*starColour[c]*.8f)*(1.f-dark*.85f)+hot*hotWhite+stars*starColour[c];
            const float sky=std::min(1.f,base[c]*lift)*(1.f-dark*.6f);
            const float value=sky+(1.f-std::exp(-light*1.25f))*(1.f-sky);
            out[size_t(c)]=value;
        }
        return out;
    };
    // Four samples per pixel on a rotated grid smooth star points, glints, orbit lines and shock fronts.
    constexpr float offsets[4][2]{{.375f,.125f},{.875f,.375f},{.125f,.625f},{.625f,.875f}};
    const auto rows=[&](int first,int step) {
        for (int y=first;y<height;y+=step) for (int x=0;x<width;++x) {
            float sum[3]{};
            for (const auto& o:offsets) {
                const auto value=sample(float(x)+o[0],float(y)+o[1]);
                for (int c=0;c<3;++c) sum[c]+=value[size_t(c)];
            }
            uint32_t packed=0;
            for (int c=0;c<3;++c) packed|=uint32_t(std::clamp(sum[c]*.25f*255.f+.5f,0.f,255.f))<<(16-8*c);
            pixels[size_t(y)*size_t(width)+size_t(x)]=packed;
        }
    };
    const int workers=int(std::clamp(std::thread::hardware_concurrency(),1u,8u));
    std::vector<std::thread> threads;
    for (int worker=1;worker<workers;++worker) threads.emplace_back(rows,worker,workers);
    rows(0,workers);
    for (auto& thread:threads) thread.join();
    return pixels;
}

}
