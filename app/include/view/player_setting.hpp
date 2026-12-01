//
// Created by fang on 2023/3/4.
//

#pragma once

#include <borealis.hpp>
#include <functional>

class ButtonClose;

class PlayerSetting : public brls::Box {
public:
    PlayerSetting();
    ~PlayerSetting() override;

    bool isTranslucent() override { return true; }

    View* getDefaultFocus() override { return this->settings->getDefaultFocus(); }

    void setSubtitleSearchCallback(std::function<void()> cb);
    void setProfileCallback(std::function<void()> cb);
    void setPlayModeCallback(bool isNasProxy, std::function<void(bool toNasProxy)> cb);

    void setSkipConfig(const std::string& configGuid, int skipOpening, int skipEnding, int64_t duration,
                       std::function<void(int opening, int ending)> onUpdated);

    inline static int selectedSubtitle = -1;
    inline static int selectedAudio = -1;

    enum class Equalizer {
        BRIGHTNESS,
        CONTRAST,
        SATURATION,
        HUE,
        GAMMA,
    };

private:
    BRLS_BIND(brls::ScrollingFrame, settings, "player/settings");
    BRLS_BIND(brls::Box, cancel, "player/cancel");

    BRLS_BIND(brls::Header, skipHeader, "setting/skip/header");
    BRLS_BIND(brls::Box, skipBox, "setting/skip/box");
    BRLS_BIND(brls::DetailCell, btnSkipOpening, "setting/skip/opening");
    BRLS_BIND(brls::DetailCell, btnSkipEnding, "setting/skip/ending");

    BRLS_BIND(brls::SelectorCell, subtitleTrack, "setting/track/subtitle");
    BRLS_BIND(brls::DetailCell, btnSubtitleSearch, "setting/subtitle/search");
    BRLS_BIND(brls::SelectorCell, btnPlayMode, "setting/fn/play_mode");
    BRLS_BIND(brls::SelectorCell, audioTrack, "setting/track/audio");
    BRLS_BIND(brls::BooleanCell, btnBottomBar, "setting/player/bottom_bar");
    BRLS_BIND(brls::BooleanCell, btnOSDOnToggle, "setting/player/osd_on_toggle");
    BRLS_BIND(brls::DetailCell, btnProfile, "setting/player/profile");
    BRLS_BIND(brls::BooleanCell, btnFullscreen, "setting/fullscreen");
    BRLS_BIND(brls::BooleanCell, btnAlwaysOnTop, "setting/always_on_top");
    BRLS_BIND(brls::SelectorCell, btnVideoMirror, "setting/video/mirror");
    BRLS_BIND(brls::SelectorCell, btnVideoRotation, "setting/video/rotation");
    BRLS_BIND(brls::SelectorCell, btnVideoAspect, "setting/video/aspect");
    BRLS_BIND(brls::SliderCell, btnSubsync, "setting/video/subsync");
    BRLS_BIND(brls::SliderCell, btnSubscale, "setting/video/subscale");
    BRLS_BIND(brls::SliderCell, btnSubpos, "setting/video/subpos");
    // equalizer setting
    BRLS_BIND(brls::RadioCell, btnEqualizerReset, "setting/equalizer/reset");
    BRLS_BIND(brls::SliderCell, btnEqualizerBrightness, "setting/equalizer/brightness");
    BRLS_BIND(brls::SliderCell, btnEqualizerContrast, "setting/equalizer/contrast");
    BRLS_BIND(brls::SliderCell, btnEqualizerSaturation, "setting/equalizer/saturation");
    BRLS_BIND(brls::SliderCell, btnEqualizerGamma, "setting/equalizer/gamma");
    BRLS_BIND(brls::SliderCell, btnEqualizerHue, "setting/equalizer/hue");

    void setupEqualizer(brls::SliderCell* cell, const std::string& title, Equalizer item, double initValue);

    void registerHideBackground(brls::View* view);
};