// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace openkai2::launcher::ui {

enum class StarPattern { wave, clusters, spiral, dust, folds, fan, filaments, streams };

struct GalaxyBanner {
    uint32_t shadow, cloud, bright;
    StarPattern pattern;
    float angle, density, bend;
};

inline constexpr std::array<GalaxyBanner,16> galaxyBanners{{
    {0x050e23,0x3157a8,0xa2e6ff,StarPattern::wave, .11f,.63f,.18f},
    {0x080c2c,0x444aaf,0xc0ceff,StarPattern::clusters,-.31f,.78f,.28f},
    {0x0f082e,0x8a4ab3,0xedd3ff,StarPattern::spiral,-.42f,1.1f,.52f},
    {0x200918,0xb34478,0xffb6d6,StarPattern::dust,.44f,1.0f,.55f},
    {0x041d21,0x1d9c87,0xb8ffd5,StarPattern::folds,-.28f,1.0f,.29f},
    {0x21100e,0xb26832,0xffe5ac,StarPattern::spiral,.34f,.83f,.82f},
    {0x200c21,0xae3349,0xff9c8a,StarPattern::filaments,.48f,.98f,.70f},
    {0x052035,0x2c8dad,0xd2f5ff,StarPattern::fan,-.38f,.79f,.70f},
    {0x170c33,0x8144b9,0xabb4ff,StarPattern::wave,-.17f,1.05f,.88f},
    {0x0b1230,0x466191,0xe7dfca,StarPattern::dust,-.36f,1.09f,.23f},
    {0x22132d,0xbc744d,0xfff2c9,StarPattern::clusters,.36f,1.2f,.70f},
    {0x03182e,0x338d9a,0xffce97,StarPattern::streams,.25f,.69f,.48f},
    {0x280c29,0xbb4b8c,0xffddb8,StarPattern::fan,.55f,1.18f,.33f},
    {0x11152e,0x8268ac,0xffd8a8,StarPattern::folds,.38f,1.04f,.80f},
    {0x09182a,0x416ea3,0xa9f2ff,StarPattern::streams,-.53f,1.05f,.25f},
    {0x1b112d,0x9a6a53,0xffc595,StarPattern::filaments,-.21f,.95f,.32f}
}};

inline uint32_t dustHash(uint32_t key) {
    key^=key>>16; key*=0x7feb352dU; key^=key>>15; key*=0x846ca68bU;
    return key^(key>>16);
}

inline float dustRandom(uint32_t key) { return float(dustHash(key)&0xffffU)/65535.f; }

inline std::vector<uint32_t> renderGalaxyBanner(unsigned design,int width,int height) {
    const auto& style=galaxyBanners[design%galaxyBanners.size()];
    const uint32_t seed=(design+1)*143429u;
    const float sine=std::sin(style.angle),cosine=std::cos(style.angle);
    const auto noise=[seed](float x,float y,float scale) {
        x=x*scale+128.f; y=y*scale+128.f;
        const unsigned ix=unsigned(x),iy=unsigned(y);
        const float dx=x-ix,dy=y-iy;
        const float fx=dx*dx*(3.f-2.f*dx),fy=dy*dy*(3.f-2.f*dy);
        const uint32_t lattice=seed+ix*1987u+iy*7727u;
        const float a=dustRandom(lattice),b=dustRandom(lattice+1987u);
        const float c=dustRandom(lattice+7727u),d=dustRandom(lattice+9714u);
        return (a+(b-a)*fx)*(1.f-fy)+(c+(d-c)*fx)*fy;
    };
    const auto band=[](float distance,float width) {
        const auto t=std::max(0.f,1.f-std::abs(distance)/width);
        return t*t*(3.f-2.f*t);
    };
    const auto tone=[&](float mist,float glow,float gain) {
        uint32_t pixel=0;
        for (const auto shift:{16u,8u,0u}) {
            const float base=float((style.shadow>>shift)&255u);
            const float gas=float((style.cloud>>shift)&255u);
            const float star=float((style.bright>>shift)&255u);
            const float value=(base+(gas-base)*mist+(star-gas)*glow)*gain;
            pixel|=uint32_t(std::clamp(value,0.f,255.f))<<shift;
        }
        return pixel;
    };
    std::vector<uint32_t> pixels(size_t(width)*size_t(height));
    for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
        const float x0=(float(x)/width-.62f)*2.f,y0=(float(y)/height-.48f)*1.4f;
        const float u=x0*cosine-y0*sine,v=x0*sine+y0*cosine;
        const float broad=noise(u,v,3.1f),grain=noise(u+.12f,v-.09f,13.f);
        const float ridge=(broad-.5f)*.27f+(grain-.5f)*.11f;
        float cloud=0, core=0;
        switch (style.pattern) {
        case StarPattern::wave: {
            const auto bend=v-.24f*std::sin(4.4f*u+style.bend*3.f)+ridge;
            cloud=band(bend,.47f)+.33f*band(bend+.26f,.16f);
            core=band(bend,.12f);
            break;
        }
        case StarPattern::clusters: {
            const auto plume=band(u-.39f,.49f)*band(v-.27f,.66f);
            const auto flare=band(u+.24f,.42f)*band(v+.17f,.59f);
            cloud=plume+flare;
            core=std::max(plume,flare)*.70f;
            break;
        }
        case StarPattern::spiral: {
            const float major=u*.93f,minor=v*2.05f;
            const auto radius=std::hypot(major,minor);
            const auto twist=std::atan2(minor,major)*2.f+radius*(14.f*style.bend+7.f);
            const auto arm=band(std::sin(twist)+ridge,1.12f)*band(radius,.98f);
            cloud=arm*.95f+band(radius,.80f)*.44f;
            core=band(radius,.32f)+arm*.46f;
            break;
        }
        case StarPattern::dust:
            cloud=band(v+ridge,.62f);
            core=band(v+ridge-.12f,.22f)*.88f+band(v+ridge+.18f,.09f)*.43f;
            break;
        case StarPattern::folds: {
            const auto crest=v+.24f*std::sin(5.3f*u)+.20f*std::cos(7.5f*v+style.bend*u);
            cloud=band(crest+ridge,.70f);
            core=band(crest+ridge,.18f)+.65f*band(crest+.26f,.13f);
            break;
        }
        case StarPattern::fan:
            cloud=band(v+ridge,.59f)*band(u-.19f,.94f);
            core=cloud*band(std::sin(std::atan2(v,u+.65f)*14.f)+ridge,.71f);
            break;
        case StarPattern::filaments:
            cloud=band(v+ridge*.8f,.62f);
            core=std::max(band(v+.2f*std::sin(u*7.f)+ridge,.105f),
                          band(v-.23f*std::cos(u*4.f)+ridge,.135f));
            break;
        case StarPattern::streams:
            cloud=.85f*band(v+u*.23f+ridge,.53f);
            core=band(v-.17f*std::sin(u*4.5f)+ridge*.55f,.16f)+
                 .56f*band(v+.3f+ridge*.55f,.12f);
            break;
        }
        const auto speck=dustRandom(seed+uint32_t(x+y*width)*2713u);
        const float light=std::clamp((cloud*.67f+broad*.23f)*(.37f+broad*.60f+grain*.22f)*style.density,0.f,.98f);
        const float glow=std::clamp(core*(.22f+grain*.55f)*(broad+.42f)+std::max(0.f,speck-.994f)*95.f,0.f,.88f);
        pixels[size_t(y)*size_t(width)+size_t(x)]=tone(light,glow,.82f+.18f*std::clamp((x0+1.f)*.85f,0.f,1.f));
    }
    return pixels;
}

}
