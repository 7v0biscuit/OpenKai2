// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "launcher/theme.h"
#include "profile_choices.h"
#include <optional>
#include <sstream>

namespace openkai2::launcher {

struct AppearanceLook {
    unsigned frame=0,frameColor=0,backdrop=0,accent=0;
    uint32_t nameColor=0;
    unsigned nameEffect=0;
    bool valid() const {
        return frame<frame_count && frameColor<frame_color_count && backdrop<backdrop_count &&
            accent<accent_count && (!nameColor || (nameColor>>24)==1u);
    }
};

inline std::string profile_look_code(const AppearanceLook& look) {
    std::ostringstream out;
    out<<"OK2-P1 "<<visible_frame(look.frame,std::nullopt)<<' '<<look.frameColor<<' '<<look.backdrop<<' '<<look.accent<<' '<<look.nameColor;
    return out.str();
}

inline std::optional<AppearanceLook> parse_profile_look_code(const std::string& code) {
    if (code.size()>96) return std::nullopt;
    std::istringstream in(code);
    std::string version, extra;
    AppearanceLook look;
    if (!(in>>version>>look.frame>>look.frameColor>>look.backdrop>>look.accent>>look.nameColor) ||
        version!="OK2-P1" || (in>>extra) || !look.valid() || look.frame>=public_frame_count) return std::nullopt;
    return look;
}
}
