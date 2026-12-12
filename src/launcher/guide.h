// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "online.h"
#include <array>
#include <memory>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace openkai2::launcher {

inline constexpr size_t message_history_limit = 256;
std::vector<online::DirectMessage> load_messages(const std::string &profile);
void save_messages(const std::string &profile, const std::vector<online::DirectMessage> &messages);

enum class GuideTab { notifications, friends, messages, achievements, players, count };
inline constexpr int guide_tab_count = int(GuideTab::count);
enum class GuideAction { select, send, primary, secondary, next, toggle_alerts, quick_screenshot, quick_launcher, quick_quit };

struct GuideView {
    std::wstring title, hint, detail, primary, secondary, next, alertControl;
    std::vector<std::pair<std::string, std::wstring>> friends;
    size_t unreadCount = 0;
    bool canSend = false, canAct = true, canOpenUnread = false;
};

class Guide {
public:
    using View = std::function<GuideView(GuideTab, const std::string &, const std::wstring &, unsigned)>;
    using Action = std::function<void(GuideAction, GuideTab, const std::string &, const std::wstring &)>;
    using Cadence = std::function<void(unsigned)>;
    using Portrait = std::function<bool(HDC,const RECT&,const std::string&)>;
    Guide();
    ~Guide();
    void show(HWND anchor, bool overlay, HFONT font, COLORREF accent, GuideTab tab, View view, Action action,
              Cadence cadence = {}, Portrait portrait = {});
    void animation_frame();
    void close();
    void back();
    void reset();
    void refresh();
    void open_tab(GuideTab tab) { if (hwnd_) switch_to(tab); }
    // Sky colours from the XMB home (top, middle, horizon) so the Guide shares its backdrop.
    void set_sky(COLORREF top, COLORREF middle, COLORREF horizon);
    void set_motion(bool enabled);
    // The launcher's clock style: 0 system, 1 12-hour, 2 24-hour, 3 hidden.
    void set_clock(int style) { clockStyle_=style; }
    // The in-game quick menu: Screenshot, Launcher and Quit game keys in the header while a game is open.
    void set_quick_menu(bool enabled) { quickMenu_=enabled; }
    void open_conversation(std::string peer);
    void cycle(int direction) { switch_to(GuideTab((int(tab_)+direction+guide_tab_count)%guide_tab_count)); SetFocus(item(100+int(tab_))); }
    void activate_row();
    void sent();
    bool contains(HWND handle) const;
    bool visible() const { return hwnd_ != nullptr; }
    HWND window() const { return hwnd_; }
    bool route(MSG &message);

private:
    static LRESULT CALLBACK procedure(HWND, UINT, WPARAM, LPARAM);
    void build();
    void update_composer();
    bool reading_history() const;
    void remember_transcript();
    void restore_transcript(LRESULT offset);
    void jump_to_latest();
    void layout();
    void show_roster(bool show);
    bool compact_people() const;
    void remember_window_bounds();
    void switch_to(GuideTab tab);
    void cycle_filter();
    void update_cadence(bool displayChanged = false);
    void set_cadence(unsigned rate);
    void update_fonts();
    void animate_tab(GuideTab tab);
    RECT tab_marker() const;
    COLORREF artwork_accent() const;
    void paint(HDC dc,const RECT& dirty);
    void paint_item(const DRAWITEMSTRUCT& item);
    void build_scene(HDC reference);
    void paint_stars(HDC dc,double seconds,RECT area);
    void paint_hints(HDC dc,RECT area);
    void apply_field();
    // The Guide draws its own title bar: the header drags the window, and these glass buttons size and close it.
    enum CaptionButton { caption_none, caption_size, caption_close };
    RECT caption_button(CaptionButton which) const;
    CaptionButton caption_at(POINT client) const;
    LRESULT hit_test(POINT screen) const;
    void paint_caption(HDC dc);
    void set_caption_hot(CaptionButton which);
    CaptionButton captionHot_=caption_none, captionDown_=caption_none;
    HFONT clockFont_{};
    // Pointer light on keys and tabs, and the roster's slim scroll rail.
    static LRESULT CALLBACK key_procedure(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK roster_procedure(HWND, UINT, WPARAM, LPARAM);
    struct Rail { bool usable=false; RECT track{}; int thumbTop=0, thumbLength=0, top=0, limit=0, visible=1; };
    Rail roster_rail() const;
    void paint_rail(HDC dc, const RECT &clip);
    void paint_empty_roster(HDC dc, const RECT &area);
    void roster_moved();
    int hotItem_=0, railGrab_=-1, wheelRemainder_=0;
    bool quickMenu_=false, quitArmed_=false;
    int quickLeft_=0;
    void arm_quit(bool armed);
    bool railHot_=false;
    LONG_PTR railKey_=-1;
    // The detail pane keeps its scroll bar hidden behind a window region and shows the same rail beside it.
    static LRESULT CALLBACK detail_procedure(HWND, UINT, WPARAM, LPARAM);
    Rail detail_rail() const;
    void paint_detail_rail(HDC dc, const RECT &dirty);
    void detail_moved();
    bool detail_mouse(UINT message, POINT at);
    RECT detailStrip_{};
    int detailGrab_=-1;
    bool detailHot_=false, richDetails_=false;
    LONG_PTR detailKey_=-1;
    ULONGLONG fadeStarted_=0;
    void fade_step();
    int clockStyle_=0;
    // Filling the screen is the Guide's own, so it behaves the same everywhere; the bounds to return to.
    bool filled_=false;
    RECT restoreBounds_{};
    void toggle_fill();
    RECT clock_area() const;
    HWND item(int id) const { return GetDlgItem(hwnd_, id); }
    HWND hwnd_{}, anchor_{};
    LOGFONTW textFont_{};
    HFONT font_{}, titleFont_{}, labelFont_{}, displayFont_{}, headingFont_{}, keyFont_{};
    COLORREF skyTop_=RGB(4,10,30), skyMiddle_=RGB(20,70,150), skyHorizon_=RGB(92,178,236);
    COLORREF field_=RGB(17,30,58);
    HBRUSH fieldBrush_{}, inputBrush_{};
    COLORREF input_=RGB(40,52,80);
    UINT fontDpi_=0;
    COLORREF accent_{};
    View view_;
    Action action_;
    Cadence cadence_;
    Portrait portrait_;
    unsigned requestedRate_=0, displayRate_=0;
    bool motion_=true;
    HMONITOR display_{};
    bool active_=false;
    ULONGLONG animationAt_=0, animationStarted_=0;
    double animationSeconds_=0;
    double markerSlot_=0, markerFrom_=0;
    COLORREF accentFrom_{};
    RECT hero_{}, navigation_{}, footer_{};
    int markerStep_=0,markerLength_=0;
    bool verticalNavigation_=false;
    struct Artwork;
    std::unique_ptr<Artwork> art_;
    GuideTab tab_ = GuideTab::notifications;
    std::string peer_;
    std::wstring query_;
    std::array<std::wstring,guide_tab_count> tabQueries_;
    std::array<unsigned,guide_tab_count> filters_{};
    std::array<std::string,guide_tab_count> tabSelections_;
    bool restoringTab_=false;
    bool showRoster_=true;
    RECT rosterPanel_{}, detailPanel_{};
    RECT desktopBounds_{};
    bool overlay_=false;
    int draftBytes_ = 0;
    GuideView shown_;
    std::map<std::string, std::wstring> drafts_;
    std::map<std::string, LRESULT> transcriptPositions_;
    std::wstring read_draft() const;
    void select_peer(std::string peer);
};
}
