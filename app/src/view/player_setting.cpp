#include <algorithm>
#include <cstdlib>
#include <memory>

#include "api/fnos/client.hpp"
#include "utils/config.hpp"
#include "view/button_close.hpp"
#include "view/mpv_core.hpp"
#include "view/player_setting.hpp"
#include "view/subtitle_renderer.hpp"

using namespace brls::literals;

PlayerSetting::PlayerSetting() {
    this->inflateFromXMLRes("xml/view/player_setting.xml");
    brls::Logger::debug("PlayerSetting: create");
    this->audioTrack->detail->setVisibility(brls::Visibility::GONE);
    this->subtitleTrack->detail->setVisibility(brls::Visibility::GONE);

    this->registerAction("hints/cancel"_i18n, brls::BUTTON_B, [](brls::View* view) {
        brls::Application::popActivity();
        return true;
    });

    this->cancel->registerClickAction([](...) {
        brls::Application::popActivity();
        return true;
    });
    this->cancel->addGestureRecognizer(new brls::TapGestureRecognizer(this->cancel));

    // 字幕选择与音轨选择：fnOS 模式下由底部 OSD 独立面板承担（对齐 fnTV 交互），此处不重复展示
    this->subtitleTrack->setVisibility(brls::Visibility::GONE);
    this->audioTrack->setVisibility(brls::Visibility::GONE);
    this->btnSubtitleSearch->setVisibility(brls::Visibility::GONE);

    auto& mpv = MPVCore::instance();
    auto& conf = AppConfig::instance();

/// Fullscreen
#if (defined(__APPLE__) || defined(__linux__) || defined(_WIN32)) && !defined(ANDROID)
    btnFullscreen->init(
        "main/setting/others/fullscreen"_i18n, conf.getItem(AppConfig::FULLSCREEN, false), [](bool value) {
            VideoContext::FULLSCREEN = value;
            AppConfig::instance().setItem(AppConfig::FULLSCREEN, value);
            brls::Application::getPlatform()->getVideoContext()->fullScreen(value);
        });

    btnAlwaysOnTop->init(
        "main/setting/others/always_on_top"_i18n, conf.getItem(AppConfig::ALWAYS_ON_TOP, false), [](bool value) {
            AppConfig::instance().setItem(AppConfig::ALWAYS_ON_TOP, value);
            brls::Application::getPlatform()->setWindowAlwaysOnTop(value);
        });
#else
    btnFullscreen->setVisibility(brls::Visibility::GONE);
    btnAlwaysOnTop->setVisibility(brls::Visibility::GONE);
#endif

    btnBottomBar->init(
        "main/setting/playback/bottom_bar"_i18n, conf.getItem(AppConfig::PLAYER_BOTTOM_BAR, true), [&conf](bool value) {
            MPVCore::BOTTOM_BAR = value;
            conf.setItem(AppConfig::PLAYER_BOTTOM_BAR, value);
        });

    btnOSDOnToggle->init(
        "main/setting/playback/osd_on_toggle"_i18n, conf.getItem(AppConfig::OSD_ON_TOGGLE, true), [&conf](bool value) {
            MPVCore::OSD_ON_TOGGLE = value;
            conf.setItem(AppConfig::OSD_ON_TOGGLE, value);
        });

    /// Player mirror
    btnVideoMirror->init("main/setting/filter/mirror"_i18n,
        {
            "hints/off"_i18n,
            "main/setting/filter/hflip"_i18n,
            "main/setting/filter/vflip"_i18n,
        },
        MPVCore::VIDEO_FILTER, [&mpv](int value) {
            MPVCore::VIDEO_FILTER = value;
            switch (value) {
            case 1:
                mpv.command("set", "vf", "hflip");
                break;
            case 2:
                mpv.command("set", "vf", "vflip");
                break;
            default:
                mpv.command("set", "vf", "");
            }
            // 如果正在使用硬解，那么将硬解更新为 auto-copy，避免直接硬解因为不经过 cpu 处理导致镜像翻转无效
            if (MPVCore::HARDWARE_DEC) {
                const char* hwdec = value > 0 ? "auto-copy" : MPVCore::PLAYER_HWDEC_METHOD.c_str();
                mpv.command("set", "hwdec", hwdec);
                brls::Logger::info("MPV hardware decode: {}", hwdec);
            }
        });

    btnVideoRotation->init("main/setting/filter/rotation"_i18n,
        {
            "hints/off"_i18n,
            "90",
            "180",
            "270",
        },
        MPVCore::VIDEO_ROTATION, [&mpv](int value) {
            MPVCore::VIDEO_ROTATION = value;
            switch (value) {
            case 1:
                mpv.command("set", "video-rotate", "90");
                return;
            case 2:
                mpv.command("set", "video-rotate", "180");
                return;
            case 3:
                mpv.command("set", "video-rotate", "270");
                return;
            default:
                mpv.command("set", "video-rotate", "0");
            }
        });

    /// Player aspect
    btnVideoAspect->init("main/setting/aspect/header"_i18n,
        {
            "main/setting/aspect/auto"_i18n,
            "4:3",
            "16:9",
            "21:9",
            "main/setting/aspect/stretch"_i18n,
            "main/setting/aspect/crop"_i18n,
        },
        conf.getOptionIndex(AppConfig::PLAYER_ASPECT), [&mpv, &conf](int value) {
            auto& opt = conf.getOptions(AppConfig::PLAYER_ASPECT);
            MPVCore::VIDEO_ASPECT = opt.options.at(value);
            mpv.setAspect(MPVCore::VIDEO_ASPECT);
            conf.setItem(AppConfig::PLAYER_ASPECT, MPVCore::VIDEO_ASPECT);
        });

    /// Subsync
    double subDelay = mpv.getDouble("sub-delay");
    btnSubsync->title->setMarginRight(0);
    btnSubsync->slider->setMarginRight(0);
    btnSubsync->slider->setPointerSize(20);
    btnSubsync->setDetailText(fmt::format("{:.1f}", subDelay));
    btnSubsync->init("main/setting/playback/subsync"_i18n, (subDelay + 10) * 0.05f, [this](float value) {
        float data = value * 20 - 10.f;
        MPVCore::instance().setDouble("sub-delay", data);
        SubtitleRenderer::instance().setDelay(data);
        btnSubsync->setDetailText(fmt::format("{:.1f}", data));
    });

    /// Subscale (0.5x ~ 2.0x)
    double subScale = mpv.getDouble("sub-scale");
    if (subScale <= 0.1) subScale = 1.0;
    btnSubscale->title->setMarginRight(0);
    btnSubscale->slider->setMarginRight(0);
    btnSubscale->slider->setPointerSize(20);
    btnSubscale->setDetailText(fmt::format("{:.1f}x", subScale));
    btnSubscale->init("字幕缩放", static_cast<float>((subScale - 0.5) / 1.5), [this](float value) {
        double data = 0.5 + value * 1.5;
        MPVCore::instance().setDouble("sub-scale", data);
        SubtitleRenderer::instance().setScale(data);
        btnSubscale->setDetailText(fmt::format("{:.1f}x", data));
    });

    /// Subpos (50 ~ 100)
    int64_t subPos = mpv.getInt("sub-pos", 100);
    btnSubpos->title->setMarginRight(0);
    btnSubpos->slider->setMarginRight(0);
    btnSubpos->slider->setPointerSize(20);
    btnSubpos->setDetailText(fmt::format("{}%", subPos));
    btnSubpos->init("字幕垂直位置", static_cast<float>((subPos - 50) / 50.0), [this](float value) {
        int64_t data = 50 + static_cast<int64_t>(value * 50.0f);
        MPVCore::instance().setInt("sub-pos", data);
        SubtitleRenderer::instance().setPos(data);
        btnSubpos->setDetailText(fmt::format("{}%", data));
    });

    btnEqualizerReset->registerClickAction([this](View* view) {
        btnEqualizerBrightness->slider->setProgress(0.5f);
        btnEqualizerContrast->slider->setProgress(0.5f);
        btnEqualizerSaturation->slider->setProgress(0.5f);
        btnEqualizerGamma->slider->setProgress(0.5f);
        btnEqualizerHue->slider->setProgress(0.5f);
        return true;
    });
    registerHideBackground(btnEqualizerReset);
    setupEqualizer(btnEqualizerBrightness, "main/setting/equalizer/brightness"_i18n, Equalizer::BRIGHTNESS,
        mpv.getDouble("brightness"));
    setupEqualizer(
        btnEqualizerContrast, "main/setting/equalizer/contrast"_i18n, Equalizer::CONTRAST, mpv.getDouble("contrast"));
    setupEqualizer(btnEqualizerSaturation, "main/setting/equalizer/saturation"_i18n, Equalizer::SATURATION,
        mpv.getDouble("saturation"));
    setupEqualizer(btnEqualizerGamma, "main/setting/equalizer/gamma"_i18n, Equalizer::GAMMA, mpv.getDouble("hue"));
    setupEqualizer(btnEqualizerHue, "main/setting/equalizer/hue"_i18n, Equalizer::HUE, mpv.getDouble("gamma"));
}

PlayerSetting::~PlayerSetting() {
    brls::Logger::debug("PlayerSetting: delete");
    if (fnos::FnosClient::instance().isLoggedIn()) {
        auto& mpv = MPVCore::instance();
        double curScale = mpv.getDouble("sub-scale");
        if (curScale <= 0.1) curScale = 1.0;
        nlohmann::json prefs = {
            {"sub_scale", curScale},
            {"sub_pos", mpv.getInt("sub-pos", 100)}
        };
        fnos::FnosClient::instance().setUserData("switch_sub_prefs", prefs.dump(), nullptr, nullptr);
    }
}

void PlayerSetting::setSubtitleSearchCallback(std::function<void()> cb) {
    if (!this->btnSubtitleSearch || !cb) return;
    this->btnSubtitleSearch->setText("在线搜索字幕");
    this->btnSubtitleSearch->setDetailText("搜索并挂载");
    this->btnSubtitleSearch->setVisibility(brls::Visibility::VISIBLE);
    this->btnSubtitleSearch->registerClickAction([cb](brls::View* view) {
        brls::Application::popActivity(brls::TransitionAnimation::NONE, [cb]() {
            cb();
        });
        return true;
    });
}

void PlayerSetting::setProfileCallback(std::function<void()> cb) {
    if (!this->btnProfile || !cb) return;
    this->btnProfile->setText("显示播放详细信息");
    this->btnProfile->setDetailText("编码 / 码率 / 缓存");
    this->btnProfile->setVisibility(brls::Visibility::VISIBLE);
    this->btnProfile->registerClickAction([cb](brls::View* view) {
        brls::Application::popActivity(brls::TransitionAnimation::NONE, [cb]() {
            cb();
        });
        return true;
    });
}

namespace {

constexpr int kMaxSkipSec = 600;

std::string formatSkipTime(int sec) {
    if (sec <= 0) return "未设置";
    return fmt::format("{:02d}:{:02d}", sec / 60, sec % 60);
}

int parseCustomSkipSeconds(const std::string& input) {
    if (input.empty()) return -1;
    auto colon = input.find(':');
    if (colon != std::string::npos) {
        int m = std::atoi(input.substr(0, colon).c_str());
        int s = std::atoi(input.substr(colon + 1).c_str());
        if (m < 0 || s < 0 || s >= 60) return -1;
        return m * 60 + s;
    }
    for (char c : input) {
        if (c < '0' || c > '9') return -1;
    }
    return std::atoi(input.c_str());
}

void openSkipEditorDialog(bool isOpening,
                          const std::string& configGuid,
                          int currentOpening,
                          int currentEnding,
                          int64_t duration,
                          std::function<void(int, int)> onSaved) {
    auto theme = brls::Application::getTheme();

    auto pendingSec = std::make_shared<int>(isOpening ? currentOpening : currentEnding);

    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setPadding(24);
    root->setWidth(460);

    auto* titleLabel = new brls::Label();
    titleLabel->setText(isOpening ? "跳过片头" : "跳过片尾");
    titleLabel->setFontSize(24);
    titleLabel->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    titleLabel->setMarginBottom(6);
    root->addView(titleLabel);

    auto* subLabel = new brls::Label();
    subLabel->setText("对当前剧集/影片生效（最长 10 分钟）");
    subLabel->setFontSize(15);
    subLabel->setTextColor(theme.getColor("brls/list/listItem_value_color"));
    subLabel->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    subLabel->setMarginBottom(16);
    root->addView(subLabel);

    auto* timeLabel = new brls::Label();
    timeLabel->setFontSize(34);
    timeLabel->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    timeLabel->setMarginBottom(18);
    root->addView(timeLabel);

    auto refreshTime = [timeLabel, pendingSec]() {
        timeLabel->setText(fmt::format("{:02d}:{:02d}", *pendingSec / 60, *pendingSec % 60));
    };
    refreshTime();

    auto* btnUseCurrent = new brls::Button();
    btnUseCurrent->setText(isOpening ? "设为当前播放位置（片头）" : "设为当前剩余时长（片尾）");
    btnUseCurrent->setStyle(&brls::BUTTONSTYLE_BORDERED);
    btnUseCurrent->setHeight(42);
    btnUseCurrent->setMarginBottom(10);
    btnUseCurrent->registerClickAction([isOpening, duration, pendingSec, refreshTime](brls::View*) {
        auto& mpv = MPVCore::instance();
        int64_t cur = mpv.video_progress;
        int64_t dur = duration > 0 ? duration : mpv.duration;
        int target = 0;
        if (isOpening) {
            target = static_cast<int>(cur);
        } else {
            if (dur <= 0) {
                brls::Application::notify("暂未获取到视频总时长");
                return true;
            }
            target = static_cast<int>(dur - cur);
        }
        if (target < 0) target = 0;
        if (target > kMaxSkipSec) {
            target = kMaxSkipSec;
            brls::Application::notify("最多支持设置 10 分钟");
        }
        *pendingSec = target;
        refreshTime();
        return true;
    });
    root->addView(btnUseCurrent);

    auto* adjustRow = new brls::Box(brls::Axis::ROW);
    adjustRow->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
    adjustRow->setMarginBottom(18);

    auto* btnMinus = new brls::Button();
    btnMinus->setText("-15秒");
    btnMinus->setStyle(&brls::BUTTONSTYLE_BORDERED);
    btnMinus->setWidth(128);
    btnMinus->setHeight(40);
    btnMinus->registerClickAction([pendingSec, refreshTime](brls::View*) {
        *pendingSec = std::max(0, *pendingSec - 15);
        refreshTime();
        return true;
    });
    adjustRow->addView(btnMinus);

    auto* btnPlus = new brls::Button();
    btnPlus->setText("+15秒");
    btnPlus->setStyle(&brls::BUTTONSTYLE_BORDERED);
    btnPlus->setWidth(128);
    btnPlus->setHeight(40);
    btnPlus->registerClickAction([pendingSec, refreshTime](brls::View*) {
        *pendingSec = std::min(kMaxSkipSec, *pendingSec + 15);
        refreshTime();
        return true;
    });
    adjustRow->addView(btnPlus);

    auto* btnCustom = new brls::Button();
    btnCustom->setText("自定义");
    btnCustom->setStyle(&brls::BUTTONSTYLE_BORDERED);
    btnCustom->setWidth(128);
    btnCustom->setHeight(40);
    btnCustom->registerClickAction([pendingSec, refreshTime](brls::View*) {
        std::string initStr = std::to_string(*pendingSec);
        brls::Application::getPlatform()->getImeManager()->openForText(
            [pendingSec, refreshTime](std::string text) {
                int parsed = parseCustomSkipSeconds(text);
                if (parsed < 0) {
                    brls::Application::notify("请输入秒数或 分:秒 格式（如 90 或 01:30）");
                    return;
                }
                if (parsed > kMaxSkipSec) {
                    parsed = kMaxSkipSec;
                    brls::Application::notify("最多支持设置 10 分钟");
                }
                *pendingSec = parsed;
                refreshTime();
            },
            "自定义跳过时长", "输入秒数（如 90）或 分:秒（如 01:30）", 16, initStr);
        return true;
    });
    adjustRow->addView(btnCustom);
    root->addView(adjustRow);

    auto* dlg = new brls::Dialog(root);

    auto* actionRow = new brls::Box(brls::Axis::ROW);
    actionRow->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);

    auto* btnReset = new brls::Button();
    btnReset->setText("重置");
    btnReset->setStyle(&brls::BUTTONSTYLE_BORDERED);
    btnReset->setWidth(196);
    btnReset->setHeight(44);
    btnReset->registerClickAction([pendingSec, refreshTime](brls::View*) {
        *pendingSec = 0;
        refreshTime();
        return true;
    });
    actionRow->addView(btnReset);

    auto* btnConfirm = new brls::Button();
    btnConfirm->setText("确认");
    btnConfirm->setStyle(&brls::BUTTONSTYLE_PRIMARY);
    btnConfirm->setWidth(196);
    btnConfirm->setHeight(44);
    btnConfirm->registerClickAction([dlg, isOpening, configGuid, currentOpening, currentEnding, duration, pendingSec, onSaved](brls::View*) {
        int newOpening = isOpening ? *pendingSec : currentOpening;
        int newEnding = isOpening ? currentEnding : *pendingSec;
        int64_t dur = duration > 0 ? duration : MPVCore::instance().duration;
        if (dur > 0 && (newOpening + newEnding > dur - 5)) {
            brls::Application::notify("片头片尾总时长不能超过视频总时长");
            return true;
        }
        brls::Application::blockInputs();
        fnos::FnosClient::instance().setPlayConfig(
            configGuid, newOpening, newEnding,
            [dlg, newOpening, newEnding, onSaved]() {
                brls::Application::unblockInputs();
                brls::Application::notify("跳过设置已保存");
                if (onSaved) onSaved(newOpening, newEnding);
                dlg->close();
            },
            [](const std::string& err) {
                brls::Application::unblockInputs();
                brls::Application::notify("保存失败: " + err);
            });
        return true;
    });
    actionRow->addView(btnConfirm);
    root->addView(actionRow);

    dlg->open();
}

}  // namespace

void PlayerSetting::setSkipConfig(const std::string& configGuid,
                                  int skipOpening,
                                  int skipEnding,
                                  int64_t duration,
                                  std::function<void(int opening, int ending)> onUpdated) {
    if (configGuid.empty() || !this->skipHeader || !this->skipBox ||
        !this->btnSkipOpening || !this->btnSkipEnding) {
        return;
    }

    auto stateOpening = std::make_shared<int>(skipOpening);
    auto stateEnding = std::make_shared<int>(skipEnding);

    this->skipHeader->setVisibility(brls::Visibility::VISIBLE);
    this->skipBox->setVisibility(brls::Visibility::VISIBLE);

    this->btnSkipOpening->setText("跳过片头");
    this->btnSkipOpening->setDetailText(formatSkipTime(*stateOpening));
    this->btnSkipEnding->setText("跳过片尾");
    this->btnSkipEnding->setDetailText(formatSkipTime(*stateEnding));

    auto updateLabels = [this, stateOpening, stateEnding, onUpdated](int newOpening, int newEnding) {
        *stateOpening = newOpening;
        *stateEnding = newEnding;
        this->btnSkipOpening->setDetailText(formatSkipTime(newOpening));
        this->btnSkipEnding->setDetailText(formatSkipTime(newEnding));
        if (onUpdated) onUpdated(newOpening, newEnding);
    };

    this->btnSkipOpening->registerClickAction(
        [configGuid, stateOpening, stateEnding, duration, updateLabels](brls::View*) {
            openSkipEditorDialog(true, configGuid, *stateOpening, *stateEnding, duration, updateLabels);
            return true;
        });

    this->btnSkipEnding->registerClickAction(
        [configGuid, stateOpening, stateEnding, duration, updateLabels](brls::View*) {
            openSkipEditorDialog(false, configGuid, *stateOpening, *stateEnding, duration, updateLabels);
            return true;
        });
}

void PlayerSetting::setPlayModeCallback(bool isNasProxy, std::function<void(bool toNasProxy)> cb) {
    if (!this->btnPlayMode) return;
    this->btnPlayMode->setVisibility(brls::Visibility::VISIBLE);
    this->btnPlayMode->init(
        "网盘播放模式", {"网盘直连", "NAS 代理"}, isNasProxy ? 1 : 0,
        [isNasProxy, cb](int selected) {
            bool toNas = (selected == 1);
            if (toNas == isNasProxy) return;
            if (cb) {
                brls::Application::popActivity(brls::TransitionAnimation::NONE, [cb, toNas]() {
                    brls::sync([cb, toNas]() { cb(toNas); });
                });
            }
        });
}

void PlayerSetting::setupEqualizer(brls::SliderCell* cell, const std::string& title, Equalizer item, double initValue) {
    if (initValue < -100)
        initValue = -100;
    else if (initValue > 100)
        initValue = 100;

    cell->detail->setWidth(50);
    cell->title->setWidth(116);
    cell->title->setMarginRight(0);
    cell->slider->setStep(0.05f);
    cell->slider->setMarginRight(0);
    cell->slider->setPointerSize(20);
    cell->setDetailText(fmt::format("{:.0f}", initValue));
    cell->init(title, (initValue + 100) * 0.005f, [cell, item](float value) {
        auto& mpv = MPVCore::instance();
        int data = (int)(value * 200 - 100);
        cell->setDetailText(std::to_string(data));
        switch (item) {
        case Equalizer::BRIGHTNESS:
            mpv.setInt("brightness", data);
            break;
        case Equalizer::CONTRAST:
            mpv.setInt("contrast", data);
            break;
        case Equalizer::SATURATION:
            mpv.setInt("saturation", data);
            break;
        case Equalizer::GAMMA:
            mpv.setInt("gamma", data);
            break;
        case Equalizer::HUE:
            mpv.setInt("hue", data);
            break;
        default:;
        }
    });
    registerHideBackground(cell->getDefaultFocus());
}

void PlayerSetting::registerHideBackground(brls::View* view) {
    view->getFocusEvent()->subscribe([this](...) { this->setBackgroundColor(nvgRGBAf(0.0f, 0.0f, 0.0f, 0.0f)); });
    view->getFocusLostEvent()->subscribe(
        [this](...) { this->setBackgroundColor(brls::Application::getTheme().getColor("brls/backdrop")); });
}