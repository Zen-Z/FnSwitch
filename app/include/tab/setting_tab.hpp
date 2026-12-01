/*
    Copyright 2020-2021 natinusala

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

#pragma once

#include <memory>
#include <view/auto_tab_frame.hpp>

class SelectorCell;

class SettingTab : public AttachedView {
public:
    SettingTab();
    ~SettingTab() override;

    void onCreate() override;
    brls::View* getDefaultFocus() override;

    static brls::View* create();

private:
    void setupCategoryNav();
    void selectCategory(int index);
    void refreshNavStyles();
    void syncFnPrefsToCloud();

    int currentCategory = 0;
    bool statusHidden = false;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);

    BRLS_BIND(brls::ScrollingFrame, scrollContent, "setting/scroll");
    BRLS_BIND(brls::Box, navAccount, "setting/nav/account");
    BRLS_BIND(brls::Box, navPlayback, "setting/nav/playback");
    BRLS_BIND(brls::Box, navAppearance, "setting/nav/appearance");
    BRLS_BIND(brls::Box, navNetwork, "setting/nav/network");
    BRLS_BIND(brls::Box, navSystem, "setting/nav/system");

    BRLS_BIND(brls::Label, navAccountLabel, "setting/nav/account/label");
    BRLS_BIND(brls::Label, navPlaybackLabel, "setting/nav/playback/label");
    BRLS_BIND(brls::Label, navAppearanceLabel, "setting/nav/appearance/label");
    BRLS_BIND(brls::Label, navNetworkLabel, "setting/nav/network/label");
    BRLS_BIND(brls::Label, navSystemLabel, "setting/nav/system/label");

    BRLS_BIND(brls::Box, panelAccount, "setting/panel/account");
    BRLS_BIND(brls::Box, panelPlayback, "setting/panel/playback");
    BRLS_BIND(brls::Box, panelAppearance, "setting/panel/appearance");
    BRLS_BIND(brls::Box, panelNetwork, "setting/panel/network");
    BRLS_BIND(brls::Box, panelSystem, "setting/panel/system");

    BRLS_BIND(brls::Box, boxStatus, "setting/status");
    BRLS_BIND(brls::RadioCell, btnTutorialOpenApp, "tools/tutorial_open");
    BRLS_BIND(brls::RadioCell, btnTutorialError, "tools/tutorial_error");
    BRLS_BIND(brls::RadioCell, btnTutorialFont, "tools/tutorial_font");
    BRLS_BIND(brls::DetailCell, btnUser, "setting/user");
    BRLS_BIND(brls::DetailCell, btnServer, "setting/server");
    BRLS_BIND(brls::BooleanCell, btnHWDEC, "setting/video/hwdec");
    BRLS_BIND(brls::BooleanCell, btnQuality, "setting/video/low_quality");
    BRLS_BIND(brls::BooleanCell, btnSubFallback, "setting/video/subs_fallback");
    BRLS_BIND(brls::BooleanCell, btnAutoPlayNext, "setting/fn/auto_play_next");
    BRLS_BIND(brls::SelectorCell, selectorDefaultResolution, "setting/fn/default_resolution");
    BRLS_BIND(brls::SelectorCell, selectorDefaultAudioLang, "setting/fn/default_audio_lang");
    BRLS_BIND(brls::SelectorCell, selectorDefaultSubLang, "setting/fn/default_sub_lang");
    BRLS_BIND(brls::SelectorCell, selectorDefaultSkipOpening, "setting/fn/default_skip_opening");
    BRLS_BIND(brls::SelectorCell, selectorDefaultSkipEnding, "setting/fn/default_skip_ending");
    BRLS_BIND(brls::SelectorCell, selectorVO, "setting/mpv/vo");
    BRLS_BIND(brls::SelectorCell, selectorAudioChannels, "setting/playback/audio_channels");
    BRLS_BIND(brls::SelectorCell, selectorInmemory, "setting/video/inmemory");
    BRLS_BIND(brls::SelectorCell, selectorScale, "setting/ui/scale");
    BRLS_BIND(brls::SelectorCell, selectorVSync, "setting/ui/vsync");
    BRLS_BIND(brls::BooleanCell, btnBottomBar, "setting/ui/bottom_bar");
    BRLS_BIND(brls::BooleanCell, btnShowFPS, "setting/ui/show_fps");
    BRLS_BIND(brls::BooleanCell, btnOSDOnToggle, "setting/player/osd_on_toggle");
    BRLS_BIND(brls::BooleanCell, btnTouchGesture, "setting/player/touch_gesture");
    BRLS_BIND(brls::BooleanCell, btnTvOsdMode, "setting/player/tv_model");
    BRLS_BIND(brls::BooleanCell, btnClipPoint, "setting/player/clip_point");
    BRLS_BIND(brls::BooleanCell, btnFullscreen, "setting/fullscreen");
    BRLS_BIND(brls::BooleanCell, btnAlwaysOnTop, "setting/always_on_top");
    BRLS_BIND(brls::BooleanCell, btnSingle, "setting/single");
    BRLS_BIND(brls::BooleanCell, btnOverClock, "setting/overclock");
    BRLS_BIND(brls::BooleanCell, btnDebug, "setting/debug");
    BRLS_BIND(brls::BooleanCell, btnSync, "setting/sync");
    BRLS_BIND(brls::SelectorCell, selectorFnNetPriority, "setting/network/fn_priority");
    BRLS_BIND(brls::SelectorCell, inputThreads, "setting/network/threads");
    BRLS_BIND(brls::SelectorCell, selectorTimeout, "setting/network/timeout");
    BRLS_BIND(brls::BooleanCell, btnTls, "setting/network/tls");
    BRLS_BIND(brls::BooleanCell, btnProxy, "setting/network/proxy_status");
    BRLS_BIND(brls::InputCell, inputProxy, "setting/network/proxy");

    BRLS_BIND(SelectorCell, selectorKeymap, "setting/keymap");
    BRLS_BIND(SelectorCell, selectorLang, "setting/language");
    BRLS_BIND(SelectorCell, selectorTheme, "setting/ui/theme");
    BRLS_BIND(brls::RadioCell, btnOpenConfig, "tools/config_dir");
    BRLS_BIND(brls::RadioCell, btnReleaseChecker, "setting/release_checker");
    BRLS_BIND(brls::DetailCell, btnAbout, "setting/about");
};
