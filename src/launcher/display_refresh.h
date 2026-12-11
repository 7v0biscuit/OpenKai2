// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <windows.h>
#include <algorithm>
#include "launcher/layout.h"

namespace openkai2::launcher::ui {

inline unsigned display_refresh(HMONITOR handle) {
    MONITORINFOEXW monitor{};
    monitor.cbSize=sizeof(monitor);
    DEVMODEW mode{};
    mode.dmSize=sizeof(mode);
    if (GetMonitorInfoW(handle,&monitor) &&
        EnumDisplaySettingsW(monitor.szDevice,ENUM_CURRENT_SETTINGS,&mode) && mode.dmDisplayFrequency>1)
        return std::min(animationFrameRate,unsigned(mode.dmDisplayFrequency));
    return 60;
}

}
