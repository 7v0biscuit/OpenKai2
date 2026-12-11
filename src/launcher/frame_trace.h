// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>

namespace openkai2::launcher::ui {

struct FrameTrace {
    using Clock=std::chrono::steady_clock;
    static constexpr size_t capacity=1440;
    struct Sample { double paintMs=0, gapMs=0; };
    struct Summary { size_t paints=0; double paintP95=0, gapP95=0; };

    void clear() {
        count=next=0;
        previous={};
    }

    void breakSequence() { previous={}; }

    void add(Clock::time_point began,Clock::time_point completed) {
        const auto milliseconds=[](auto duration) {
            return std::chrono::duration<double,std::milli>(duration).count();
        };
        const double gap=previous.time_since_epoch().count() ? milliseconds(began-previous) : 0.0;
        previous=began;
        samples[next]={std::max(0.0,milliseconds(completed-began)),gap};
        next=(next+1)%samples.size();
        count=std::min(count+1,samples.size());
    }

    template<class Visitor>
    void visit(Visitor&& visitor) const {
        const size_t first=(next+capacity-count)%capacity;
        for (size_t i=0;i<count;++i) visitor(i,samples[(first+i)%capacity]);
    }

    Summary summarize() const {
        std::array<double,capacity> paint{},gaps{};
        size_t gapsCount=0;
        for (size_t i=0;i<count;++i) {
            paint[i]=samples[i].paintMs;
            if (samples[i].gapMs>0) gaps[gapsCount++]=samples[i].gapMs;
        }
        const auto percentile=[](auto& values,size_t total) {
            if (!total) return 0.0;
            auto chosen=values.begin()+(total*95+99)/100-1;
            std::nth_element(values.begin(),chosen,values.begin()+total);
            return *chosen;
        };
        return {count,percentile(paint,count),percentile(gaps,gapsCount)};
    }

private:
    std::array<Sample,capacity> samples{};
    size_t count=0,next=0;
    Clock::time_point previous{};
};

}
