#ifdef __SWITCH__
#include <switch.h>
#endif
#include "view/fnos_player_view.hpp"
#include "view/player_setting.hpp"
#include "view/subtitle_renderer.hpp"
#include "view/video_profile.hpp"
#include "api/fnos/client.hpp"
#include "api/fnos/md5.hpp"
#include "api/http.hpp"
#include "utils/config.hpp"
#include "utils/dialog.hpp"
#include "utils/misc.hpp"
#include <borealis/core/logger.hpp>
#include <algorithm>
#include <cctype>
#include <sstream>

namespace {
std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

std::string toUpperAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::toupper(c); });
    return s;
}

bool isHlsStreamUrl(const std::string& url) {
    std::string lower = toLowerAscii(url);
    return lower.find(".m3u8") != std::string::npos || lower.find(".m3u") != std::string::npos;
}

std::string buildPlayExtraOptions(const std::string& url, int64_t seekSeconds, bool allowForceSeek) {
    std::stringstream extra;
    extra << "network-timeout=30";
    if (allowForceSeek && isHlsStreamUrl(url)) {
        // VOD HLS(present.m3u) 在服务端边转码边写列表时可能暂缺 #EXT-X-ENDLIST，
        // 避免 FFmpeg 标记 AVFMTCTX_UNSEEKABLE 后被 mpv 禁止 seek
        extra << ",force-seekable=yes";
    }
    if (seekSeconds > 0) {
        extra << ",start=" << seekSeconds;
    }
    return extra.str();
}

// 清晰度排序权重 (对齐 fnTV Android: 分辨率越高越靠前)
int resolutionRank(const std::string& resolution) {
    std::string r = toUpperAscii(resolution);
    if (r == "8K" || r == "4320P") return 4320;
    if (r == "4K" || r == "2160P") return 2160;
    if (r == "2K" || r == "1440P") return 1440;
    int value = 0;
    bool hasDigit = false;
    for (char ch : r) {
        if (ch >= '0' && ch <= '9') {
            value = value * 10 + (ch - '0');
            hasDigit = true;
        } else if (hasDigit) {
            break;
        }
    }
    return hasDigit ? value : 0;
}

std::string resolvePreferredResolution() {
    std::string pref = AppConfig::instance().getItem(AppConfig::FN_DEFAULT_RESOLUTION, std::string("Origin"));
    if (pref == "Auto") {
#ifdef __SWITCH__
        return appletGetOperationMode() == AppletOperationMode_Console ? "1080P" : "720P";
#else
        return "1080P";
#endif
    }
    return pref.empty() ? "Origin" : pref;
}

bool matchesPreferredLang(const std::string& lang, const std::string& title, const std::string& pref) {
    if (pref.empty()) return false;
    std::string combined = toLowerAscii(lang + " " + title);
    std::string p = toLowerAscii(pref);
    if (p == "zh-cn" || p == "zh") {
        return combined.find("zh") != std::string::npos || combined.find("chi") != std::string::npos ||
               combined.find("zho") != std::string::npos || combined.find("chs") != std::string::npos ||
               combined.find("cht") != std::string::npos || combined.find("中文") != std::string::npos ||
               combined.find("简体") != std::string::npos || combined.find("繁体") != std::string::npos ||
               combined.find("国语") != std::string::npos || combined.find("普通话") != std::string::npos;
    }
    if (p == "en") {
        return combined.find("en") != std::string::npos || combined.find("english") != std::string::npos ||
               combined.find("英文") != std::string::npos || combined.find("英语") != std::string::npos;
    }
    if (p == "ja-jp" || p == "ja") {
        return combined.find("ja") != std::string::npos || combined.find("jpn") != std::string::npos ||
               combined.find("japanese") != std::string::npos || combined.find("日文") != std::string::npos ||
               combined.find("日语") != std::string::npos;
    }
    return combined.find(p) != std::string::npos;
}
} // namespace

FnosPlayerView::FnosPlayerView(const fnos::PlayListItem& item, int64_t seekSeconds,
                               const std::vector<fnos::EpisodeItem>& episodes, int currentEpisodeIndex,
                               bool fromStart)
    : currentItem(item), episodeList(episodes), currentIndex(currentEpisodeIndex) {
    
    float width = brls::Application::contentWidth;
    float height = brls::Application::contentHeight;

    this->setDimensions(width, height);
    this->view = new VideoView();
    this->view->setDimensions(width, height);
    this->view->setWidthPercentage(100);
    this->view->setHeightPercentage(100);
    this->view->setId("fnos_video_view");
    this->addView(this->view);

    if (!episodeList.empty() && currentIndex >= 0 && currentIndex < (int)episodeList.size()) {
        this->currentGuid = episodeList[currentIndex].guid;
        this->lastDuration = episodeList[currentIndex].duration;
        this->view->setTitie(fmt::format("{} - 第{}集 {}", item.title, episodeList[currentIndex].episode_number, episodeList[currentIndex].title));
        
        std::vector<std::string> epNames;
        for (const auto& ep : episodeList) {
            epNames.push_back(fmt::format("第{}集 {}", ep.episode_number, ep.title.empty() ? "" : ep.title));
        }
        this->view->setList(epNames, currentIndex);
    } else {
        this->currentGuid = item.guid;
        this->lastDuration = item.duration;
        this->view->setTitie(item.getDisplayTitle());
        // 从影视列表直接进入播放时没有剧集列表, 这里向 NAS 补拉, 保证播放器内可以选集
        this->loadEpisodeListForSeries();
    }

    // 绑定选集切换
    this->playSubId = this->view->getPlayEvent()->subscribe([this](int index) {
        this->playEpisode(index);
    });

    // 绑定清晰度/原画切换
    this->view->setQualityLabel("原画");
    this->view->registerVideoQuality([this](...) {
        return this->toggleQuality();
    });

    // 绑定音频切换
    this->view->registerVideoAudio([this](...) {
        return this->showAudioSelector();
    });

    // 绑定字幕选择与在线搜索
    this->view->registerVideoSubtitle([this](...) {
        return this->showSubtitleSelector();
    });

    // 绑定设置按钮
    this->settingSubId = this->view->getSettingEvent()->subscribe([this]() {
        PlayerSetting* setting = new PlayerSetting();
        setting->setProfileCallback([this]() {
            if (this->view) {
                this->view->toggleProfile();
            }
        });
        if (!this->configGuid.empty()) {
            std::weak_ptr<bool> weakAlive = this->alive;
            setting->setSkipConfig(
                this->configGuid,
                this->skipOpening,
                this->skipEnding,
                this->lastDuration,
                [this, weakAlive](int opening, int ending) {
                    if (!weakAlive.lock()) return;
                    this->skipOpening = opening;
                    this->skipEnding = ending;
                    this->endingSkipTriggered = false;
                });
        }
        if (this->hasCloudStorage && !this->nasProxyUrl.empty() && !this->directLinkUrl.empty()) {
            std::weak_ptr<bool> weakAlive = this->alive;
            setting->setPlayModeCallback(this->useNasProxy, [this, weakAlive](bool toNasProxy) {
                if (!weakAlive.lock()) return;
                this->switchCloudPlayMode(toNasProxy);
            });
        }
        brls::Application::pushActivity(new brls::Activity(setting));
    });

    // 当直连/原画打开失败时，优先自动回退到 play/play 返回的转码/兼容流
    this->view->setErrorInterceptor([this]() {
        return this->tryFallbackPlay();
    });

    // 监听 MPV 播放器核心事件
    auto& mpv = MPVCore::instance();
    this->eventSubId = mpv.getEvent()->subscribe([this](MpvEventEnum event) {
        auto& m = MPVCore::instance();
        switch (event) {
        case MpvEventEnum::MPV_LOADED:
            this->hasPlaybackStarted = true;
            if (this->view && this->view->getProfile()) {
                bool isLive = this->currentItem.isLiveChannel() || !this->liveChannels.empty();
                std::string method = isLive
                                         ? "IPTV 直播"
                                         : (this->isTranscoding || this->fallbackAttempted
                                                ? "NAS 转码"
                                                : (this->hasCloudStorage
                                                       ? (this->useNasProxy ? "NAS 代理" : "网盘直连")
                                                       : "原画直连"));
                this->view->getProfile()->init(method);
            }
            this->loadExternalSubtitles();
            {
                auto& conf = AppConfig::instance();
                std::string prefAudio = conf.getItem(AppConfig::FN_DEFAULT_AUDIO_LANG, std::string(""));
                std::string prefSub = conf.getItem(AppConfig::FN_DEFAULT_SUB_LANG, std::string(""));
                if (!prefAudio.empty() || (!prefSub.empty() && this->subtitleList.empty())) {
                    int64_t count = m.getInt("track-list/count");
                    bool audioMatched = false;
                    bool subMatched = false;
                    for (int64_t n = 0; n < count; n++) {
                        std::string type = m.getString(fmt::format("track-list/{}/type", n));
                        int64_t id = m.getInt(fmt::format("track-list/{}/id", n));
                        std::string lang = m.getString(fmt::format("track-list/{}/lang", n));
                        std::string title = m.getString(fmt::format("track-list/{}/title", n));
                        if (!audioMatched && !prefAudio.empty() && type == "audio" &&
                            matchesPreferredLang(lang, title, prefAudio)) {
                            m.setInt("aid", id);
                            audioMatched = true;
                        }
                        if (!subMatched && !prefSub.empty() && this->subtitleList.empty() && type == "sub" &&
                            matchesPreferredLang(lang, title, prefSub)) {
                            m.setInt("sid", id);
                            subMatched = true;
                        }
                    }
                }
            }
            if (!this->initialSeekDone && this->pendingSeekSeconds > 0) {
                this->initialSeekDone = true;
                double curPos = m.getDouble("time-pos");
                if (curPos < static_cast<double>(this->pendingSeekSeconds) - 3.0) {
                    brls::Logger::info("FnosPlayer: MPV_LOADED fallback seek to {}s (curPos={:.1f}s)",
                                       this->pendingSeekSeconds, curPos);
                    m.seek(static_cast<double>(this->pendingSeekSeconds), "absolute");
                }
            }
            if (this->openingSkipToastPending) {
                this->openingSkipToastPending = false;
                brls::Application::notify("已自动跳过片头");
            }
            break;
        case MpvEventEnum::UPDATE_PROGRESS:
            if (m.duration > 0) {
                this->lastDuration = m.duration;
            }
            if (m.video_progress > 0 &&
                (this->lastReportSec < 0 || m.video_progress - this->lastReportSec >= 10 || m.video_progress < this->lastReportSec)) {
                this->lastReportSec = m.video_progress;
                this->reportProgress(0);
            }
            if (!this->endingSkipTriggered && this->skipEnding >= 3 && m.duration > 0 &&
                m.video_progress > 0 && (this->skipOpening + this->skipEnding <= m.duration - 5)) {
                int64_t remaining = m.duration - m.video_progress;
                if (remaining >= 3 && remaining <= this->skipEnding) {
                    this->endingSkipTriggered = true;
                    bool autoPlayNext = AppConfig::instance().getItem(AppConfig::FN_AUTO_PLAY_NEXT, true);
                    bool hasNext = autoPlayNext && (this->currentIndex + 1 < static_cast<int>(this->episodeList.size()));
                    if (hasNext) {
                        auto cancelled = std::make_shared<bool>(false);
                        std::weak_ptr<bool> weakAlive = this->alive;
                        auto* dialog = new brls::Dialog("片尾即将结束，4 秒后自动播放下一集");
                        dialog->addButton("立即播放", [this, weakAlive, cancelled]() {
                            *cancelled = true;
                            if (!weakAlive.lock()) return;
                            this->reportProgress(1);
                            this->playEpisode(this->currentIndex + 1);
                        });
                        dialog->addButton("取消", [cancelled]() {
                            *cancelled = true;
                        });
                        dialog->open();
                        brls::delay(4000, [this, weakAlive, cancelled, dialog]() {
                            if (*cancelled || !weakAlive.lock()) return;
                            *cancelled = true;
                            dialog->close([this, weakAlive]() {
                                if (!weakAlive.lock()) return;
                                this->reportProgress(1);
                                this->playEpisode(this->currentIndex + 1);
                            });
                        });
                    } else {
                        brls::Application::notify("即将跳过片尾");
                        std::weak_ptr<bool> weakAlive = this->alive;
                        brls::delay(3000, [this, weakAlive]() {
                            if (!weakAlive.lock()) return;
                            this->reportProgress(1);
                            brls::Application::popActivity();
                        });
                    }
                }
            }
            break;
        case MpvEventEnum::MPV_STOP:
            if (this->suppressStopReport) {
                // 切集引起的停止，进度已在切集前上报
                this->suppressStopReport = false;
            } else {
                this->reportProgress(0);
            }
            break;
        case MpvEventEnum::END_OF_FILE:
            this->reportProgress(1);
            if (!this->endingSkipTriggered &&
                AppConfig::instance().getItem(AppConfig::FN_AUTO_PLAY_NEXT, true) &&
                this->currentIndex + 1 < static_cast<int>(this->episodeList.size())) {
                this->endingSkipTriggered = true;
                this->playEpisode(this->currentIndex + 1);
            }
            break;
        default:
            break;
        }
    });

    // 监听应用退出事件
    this->exitSubId = brls::Application::getExitEvent()->subscribe([this]() {
        if (!MPVCore::instance().isStopped()) {
            this->reportProgress(0);
        }
    });

    // 同步云端字幕样式偏好
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().getUserData(
        "switch_sub_prefs",
        [weakAlive](const std::string& val) {
            if (!weakAlive.lock() || val.empty()) return;
            try {
                nlohmann::json j = nlohmann::json::parse(val);
                auto& mpv = MPVCore::instance();
                if (j.contains("sub_scale") && j["sub_scale"].is_number()) {
                    double sc = j["sub_scale"].get<double>();
                    if (sc >= 0.3 && sc <= 3.0) {
                        mpv.setDouble("sub-scale", sc);
                        SubtitleRenderer::instance().setScale(sc);
                    }
                }
                if (j.contains("sub_pos") && j["sub_pos"].is_number()) {
                    int64_t pos = j["sub_pos"].get<int64_t>();
                    if (pos >= 10 && pos <= 100) {
                        mpv.setInt("sub-pos", pos);
                        SubtitleRenderer::instance().setPos(pos);
                    }
                }
            } catch (...) {}
        },
        nullptr);

    fnos::FnosClient::instance().getUserData(
        "switch_app_prefs",
        [weakAlive](const std::string& val) {
            if (!weakAlive.lock() || val.empty()) return;
            try {
                nlohmann::json j = nlohmann::json::parse(val);
                auto& c = AppConfig::instance();
                if (j.contains("fn_net_priority") && j["fn_net_priority"].is_number_integer())
                    c.setItem(AppConfig::FN_NET_PRIORITY, j["fn_net_priority"].get<int>());
                if (j.contains("auto_play_next") && j["auto_play_next"].is_boolean())
                    c.setItem(AppConfig::FN_AUTO_PLAY_NEXT, j["auto_play_next"].get<bool>());
                if (j.contains("default_audio_lang") && j["default_audio_lang"].is_string())
                    c.setItem(AppConfig::FN_DEFAULT_AUDIO_LANG, j["default_audio_lang"].get<std::string>());
                if (j.contains("default_sub_lang") && j["default_sub_lang"].is_string())
                    c.setItem(AppConfig::FN_DEFAULT_SUB_LANG, j["default_sub_lang"].get<std::string>());
                if (j.contains("default_skip_opening") && j["default_skip_opening"].is_number_integer())
                    c.setItem(AppConfig::FN_DEFAULT_SKIP_OPENING, j["default_skip_opening"].get<int>());
                if (j.contains("default_skip_ending") && j["default_skip_ending"].is_number_integer())
                    c.setItem(AppConfig::FN_DEFAULT_SKIP_ENDING, j["default_skip_ending"].get<int>());
            } catch (...) {}
        },
        nullptr);

    // 启动播放
    this->startPlay(seekSeconds, fromStart);
}

FnosPlayerView::~FnosPlayerView() {
    auto& mpv = MPVCore::instance();
    if (!mpv.isStopped() && mpv.video_progress > 0) {
        this->reportProgress(0);
    }
    this->stopTranscodeSession();
    mpv.getEvent()->unsubscribe(this->eventSubId);
    brls::Application::getExitEvent()->unsubscribe(this->exitSubId);
    if (this->view) {
        this->view->getPlayEvent()->unsubscribe(this->playSubId);
        this->view->getSettingEvent()->unsubscribe(this->settingSubId);
    }
}

void FnosPlayerView::stopTranscodeSession() {
    if (this->isTranscoding && !this->activeTranscodePlayLink.empty()) {
        fnos::FnosClient::instance().mediaQuit(this->activeTranscodePlayLink);
        this->activeTranscodePlayLink.clear();
        this->isTranscoding = false;
    }
}

void FnosPlayerView::play(const fnos::PlayListItem& item, int64_t seekSeconds,
                          const std::vector<fnos::EpisodeItem>& episodes, int currentEpisodeIndex,
                          bool fromStart) {
    FnosPlayerView* player = new FnosPlayerView(item, seekSeconds, episodes, currentEpisodeIndex, fromStart);
    brls::Application::pushActivity(new brls::Activity(player), brls::TransitionAnimation::NONE);
}

void FnosPlayerView::playEpisode(int index) {
    if (index < 0 || index >= (int)this->episodeList.size()) return;
    // 切换剧集前，先把当前这一集的进度保存下来(对齐 FNTV: 切集前先上报)
    if (!this->currentGuid.empty() && this->currentGuid != this->episodeList[index].guid) {
        this->reportProgress(0);
        // 换地址会让 mpv 抛出 STOP 事件，避免把上一集的进度记到新的一集上
        this->suppressStopReport = true;
    }
    this->currentIndex = index;
    const auto& ep = this->episodeList[index];
    this->currentGuid = ep.guid;
    this->lastDuration = ep.duration;
    this->view->setTitie(fmt::format("{} - 第{}集 {}", this->currentItem.title, ep.episode_number, ep.title));
    
    int64_t seek = (ep.watched_ts > 0 && ep.duration > 0 && ep.watched_ts < ep.duration - 10) ? ep.watched_ts : 0;
    this->startPlay(seek);
}

static std::string extractUrlPath(const std::string& url) {
    size_t schemePos = url.find("://");
    size_t pathStart = (schemePos != std::string::npos) ? url.find('/', schemePos + 3) : url.find('/');
    if (pathStart == std::string::npos) return "/";
    size_t queryPos = url.find('?', pathStart);
    return (queryPos != std::string::npos) ? url.substr(pathStart, queryPos - pathStart) : url.substr(pathStart);
}

static std::string toRelativeServerPath(const std::string& url) {
    if (url.empty()) return "";
    const std::string& base = fnos::FnosClient::instance().getBaseUrl();
    if (!base.empty() && url.rfind(base, 0) == 0) {
        std::string rel = url.substr(base.size());
        return rel.empty() ? "/" : rel;
    }
    return url;
}

std::vector<std::string> FnosPlayerView::buildDefaultPlayHeaders() {
    std::string token = fnos::FnosClient::instance().getToken();
    std::vector<std::string> headers = {
        "Cookie: mode=relay",
        "x-trim-client: web",
        "x-trim-client-version: 608",
        "User-Agent: Mozilla/5.0 (Linux; Android 14; Pixel 8 Pro) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.6478.122 Mobile Safari/537.36"
    };
    if (!token.empty()) {
        headers.push_back("Authorization: " + token);
        headers.push_back("accessToken: " + token);
    }
    return headers;
}

bool FnosPlayerView::tryFallbackPlay() {
    // 仅在起播阶段失败时自动回退；已正常起播后再遇快进超时，不悄悄换源从头播放
    if (this->hasPlaybackStarted) {
        return false;
    }
    // 直播频道失败时优先尝试切换到下一条 live_channels 线路
    if (!this->liveChannels.empty() && this->currentLiveChannelIndex + 1 < (int)this->liveChannels.size()) {
        this->currentLiveChannelIndex++;
        const auto& nextLine = this->liveChannels[this->currentLiveChannelIndex];
        if (!nextLine.path.empty()) {
            brls::Logger::warning("FnosPlayer: LiveChannel line {} failed, switching to line {}: {}",
                                  this->currentLiveChannelIndex, this->currentLiveChannelIndex + 1, nextLine.path);
            if (this->view) {
                this->view->setQualityLabel(fmt::format("线路 {}", this->currentLiveChannelIndex + 1));
            }
            this->playUrlAt(nextLine.path, 0, buildDefaultPlayHeaders());
            return true;
        }
    }

    if (this->fallbackAttempted || this->fallbackPlayUrl.empty()) {
        return false;
    }
    this->fallbackAttempted = true;
    this->subtitlesLoaded = false;
    this->isTranscoding = true;
    this->activeTranscodePlayLink = this->fallbackPlayUrl;

    auto& mpv = MPVCore::instance();
    auto headers = buildDefaultPlayHeaders();
    mpv.setHttpHeaders(headers);

    int64_t seek = mpv.video_progress > 0 ? mpv.video_progress : this->pendingSeekSeconds;
    this->pendingSeekSeconds = seek;
    this->initialSeekDone = (seek <= 0);
    std::string extraStr = buildPlayExtraOptions(this->fallbackPlayUrl, seek, true);

    brls::Logger::warning("FnosPlayer: primary play failed, falling back to {} (extra={})",
                          this->fallbackPlayUrl, extraStr);
    if (this->view) this->view->setQualityLabel("兼容/转码");
    mpv.setUrl(this->fallbackPlayUrl, extraStr);
    return true;
}

void FnosPlayerView::startPlay(int64_t seekSeconds, bool fromStart) {
    brls::Logger::info("FnosPlayerView::startPlay: guid={} seekSeconds={} fromStart={}",
                       this->currentGuid, seekSeconds, fromStart);
    this->stopTranscodeSession();
    this->subtitlesLoaded = false;
    this->subtitleList.clear();
    this->directQualities.clear();
    this->liveChannels.clear();
    this->currentLiveChannelIndex = 0;
    this->currentPlayHeaders.clear();
    this->currentVideoGuid.clear();
    this->currentAudioGuid.clear();
    this->primaryPlayUrl.clear();
    this->fallbackPlayUrl.clear();
    this->directLinkUrl.clear();
    this->nasProxyUrl.clear();
    this->activeTranscodePlayLink.clear();
    this->isTranscoding = false;
    this->hasCloudStorage = false;
    this->useNasProxy = false;
    this->pendingSeekSeconds = fromStart ? 0 : seekSeconds;
    this->initialSeekDone = true;
    this->lastReportSec = -1;
    this->fallbackAttempted = false;
    this->hasPlaybackStarted = false;
    this->isDirectLink = false;
    this->currentSubtitleGuid.clear();
    this->openingSkipToastPending = false;
    this->endingSkipTriggered = false;

    brls::Application::blockInputs();
    std::weak_ptr<bool> weakAlive = this->alive;
    std::string preferredRes = resolvePreferredResolution();
    fnos::FnosClient::instance().getPlayLink(
        this->currentGuid,
        [this, weakAlive, seekSeconds, fromStart](const fnos::PlayLinkResponse& linkResp) {
            brls::Application::unblockInputs();
            if (!weakAlive.lock()) return;
            if (linkResp.play_link.empty()) {
                Dialog::show("获取飞牛播放直链失败");
                return;
            }
            this->currentMediaGuid = linkResp.media_guid;
            this->currentVideoGuid = linkResp.video_guid;
            this->currentAudioGuid = linkResp.audio_guid;
            this->currentSubtitleGuid = linkResp.subtitle_guid;
            this->subtitleList = linkResp.subtitle_streams;
            this->isDirectLink = linkResp.is_direct_link;
            this->isTranscoding = linkResp.is_transcoding;
            this->hasCloudStorage = linkResp.has_cloud_storage;
            this->useNasProxy = false;
            this->directQualities = linkResp.qualities;
            this->liveChannels = linkResp.live_channels;
            this->currentPlayHeaders = linkResp.play_headers;
            this->primaryPlayUrl = !linkResp.direct_link_url.empty()
                                       ? linkResp.direct_link_url
                                       : linkResp.play_link;
            this->fallbackPlayUrl = linkResp.fallback_play_link;
            this->directLinkUrl = linkResp.direct_link_url;
            this->nasProxyUrl = linkResp.nas_proxy_link;
            this->activeTranscodePlayLink = linkResp.is_transcoding ? linkResp.play_link : "";
            if (linkResp.bitrate > 0) this->currentBitrate = linkResp.bitrate;
            this->currentResolution = !linkResp.active_resolution.empty() ? linkResp.active_resolution : "Origin";
            if (this->view) {
                if (this->hasCloudStorage && !this->isTranscoding) {
                    std::string label = (!linkResp.active_resolution.empty() && linkResp.active_resolution != "原画")
                                            ? fmt::format("网盘直连 · {}", linkResp.active_resolution)
                                            : "网盘直连";
                    this->view->setQualityLabel(label);
                } else if (!linkResp.active_resolution.empty()) {
                    this->view->setQualityLabel(linkResp.active_resolution);
                } else {
                    this->view->setQualityLabel("原画");
                }
            }
            for (size_t i = 0; i < this->liveChannels.size(); i++) {
                if (this->liveChannels[i].path == linkResp.play_link) {
                    this->currentLiveChannelIndex = (int)i;
                    break;
                }
            }
            this->configGuid = !linkResp.parent_guid.empty()
                                   ? linkResp.parent_guid
                                   : (!linkResp.item_guid.empty() ? linkResp.item_guid : this->currentGuid);
            this->skipOpening = linkResp.skip_opening > 0
                                    ? linkResp.skip_opening
                                    : AppConfig::instance().getItem(AppConfig::FN_DEFAULT_SKIP_OPENING, 0);
            this->skipEnding = linkResp.skip_ending > 0
                                   ? linkResp.skip_ending
                                   : AppConfig::instance().getItem(AppConfig::FN_DEFAULT_SKIP_ENDING, 0);
            if (linkResp.duration > 0) {
                this->lastDuration = linkResp.duration;
            }

            auto& mpv = MPVCore::instance();
            std::vector<std::string> effectiveHeaders = !this->currentPlayHeaders.empty()
                                                            ? this->currentPlayHeaders
                                                            : buildDefaultPlayHeaders();
            mpv.setHttpHeaders(effectiveHeaders);

            int64_t effectiveSeek = fromStart ? 0 : seekSeconds;
            // 续播：对齐 FNTV (PlayInfoModel.getStartTimestamp() / C0839bi.y(isFirstPlay))
            bool resumed = false;
            bool isLive = (linkResp.item_type == "LiveChannel") || this->currentItem.isLiveChannel();
            if (isLive) {
                effectiveSeek = 0;
                this->skipOpening = 0;
                this->skipEnding = 0;
                if (this->view) {
                    this->view->setQualityLabel(this->liveChannels.size() > 1
                                                    ? fmt::format("线路 {}", this->currentLiveChannelIndex + 1)
                                                    : "直播");
                }
            } else if (!fromStart) {
                int64_t serverTs = linkResp.watched_ts;
                int64_t total = linkResp.duration > 0 ? linkResp.duration : this->lastDuration;
                // 云同步进度优先于列表缓存，若已到结尾则归零
                if (serverTs > 0 && (total <= 0 || serverTs < total - 5)) {
                    effectiveSeek = serverTs;
                    resumed = true;
                } else if (effectiveSeek > 0 && (total <= 0 || effectiveSeek < total - 5)) {
                    resumed = true;
                } else {
                    effectiveSeek = 0;
                }
                // 对齐 FNTV C0839bi.y(true): 首次起播时取 max(watched_ts, skip_opening)
                if (this->skipOpening > 0 && (total <= 0 || this->skipOpening < total - 5)) {
                    if (effectiveSeek < this->skipOpening) {
                        effectiveSeek = this->skipOpening;
                        this->openingSkipToastPending = true;
                        resumed = false;
                    }
                }
                // 最终边界校验
                if (total > 0 && effectiveSeek >= total) {
                    effectiveSeek = 0;
                    resumed = false;
                }
            }

            this->pendingSeekSeconds = effectiveSeek;
            this->initialSeekDone = (effectiveSeek <= 0);

            std::string extraStr = buildPlayExtraOptions(linkResp.play_link, effectiveSeek, !isLive);

            brls::Logger::info("FnosPlayer: loading URL {} (direct_link={}) extra={}",
                               linkResp.play_link, this->isDirectLink, extraStr);
            mpv.setUrl(linkResp.play_link, extraStr);
            if (resumed) {
                brls::Application::notify(fmt::format("已从上次进度继续播放 ({})", misc::sec2Time(effectiveSeek)));
            }
        },
        [weakAlive](const std::string& err) {
            brls::Application::unblockInputs();
            if (!weakAlive.lock()) return;
            Dialog::show("解析飞牛播放地址错误: " + err);
        },
        preferredRes
    );
}

void FnosPlayerView::applyEpisodeList(const std::vector<fnos::EpisodeItem>& eps) {
    if (eps.empty()) return;

    int index = -1;
    for (size_t i = 0; i < eps.size(); i++) {
        if (eps[i].guid == this->currentGuid) {
            index = (int)i;
            break;
        }
    }
    if (index < 0) index = 0;

    this->episodeList = eps;
    this->currentIndex = index;

    std::vector<std::string> names;
    for (const auto& ep : eps) {
        names.push_back(fmt::format("第{}集 {}", ep.episode_number, ep.title.empty() ? "" : ep.title));
    }
    if (this->view) this->view->setList(names, index);
}

void FnosPlayerView::loadEpisodeListForSeries() {
    if (this->episodeListRequested) return;
    this->episodeListRequested = true;

    // 剧集条目的 parent_guid 指向剧集, 剧集/目录条目自身即剧集
    std::string seriesGuid;
    if (this->currentItem.isTV() || this->currentItem.isFolder()) {
        seriesGuid = this->currentItem.guid;
    } else if (!this->currentItem.parent_guid.empty()) {
        seriesGuid = this->currentItem.parent_guid;
    }
    if (seriesGuid.empty()) return;

    this->loadEpisodesForSeries(seriesGuid);
}

void FnosPlayerView::loadEpisodesForSeries(const std::string& seriesGuid) {
    std::weak_ptr<bool> weakAlive = this->alive;

    // 对齐详情页逻辑: 先取季度, 再取季度下的单集列表
    fnos::FnosClient::instance().getSeasonList(
        seriesGuid,
        [this, weakAlive, seriesGuid](const std::vector<fnos::SeasonItem>& seasons) {
            if (!weakAlive.lock()) return;
            std::string seasonGuid = seriesGuid;
            for (const auto& s : seasons) {
                if (!s.guid.empty()) {
                    seasonGuid = s.guid;
                    break;
                }
            }
            fnos::FnosClient::instance().getEpisodeList(
                seasonGuid,
                [this, weakAlive, seriesGuid, seasonGuid](const std::vector<fnos::EpisodeItem>& eps) {
                    if (!weakAlive.lock()) return;
                    if (eps.empty()) {
                        if (!this->episodeFallbackUsed && seasonGuid != seriesGuid) {
                            this->episodeFallbackUsed = true;
                            this->loadEpisodesForSeries(seriesGuid);
                        }
                        return;
                    }
                    this->applyEpisodeList(eps);
                },
                [this, weakAlive, seriesGuid, seasonGuid](const std::string& err) {
                    brls::Logger::debug("FnosPlayerView: episode list unavailable: {}", err);
                    if (!weakAlive.lock()) return;
                    if (!this->episodeFallbackUsed && seasonGuid != seriesGuid) {
                        this->episodeFallbackUsed = true;
                        this->loadEpisodesForSeries(seriesGuid);
                    }
                });
        },
        [this, weakAlive, seriesGuid](const std::string& err) {
            brls::Logger::debug("FnosPlayerView: season list unavailable: {}", err);
            if (!weakAlive.lock()) return;
            if (this->episodeFallbackUsed) return;
            this->episodeFallbackUsed = true;
            fnos::FnosClient::instance().getEpisodeList(
                seriesGuid,
                [this, weakAlive](const std::vector<fnos::EpisodeItem>& eps) {
                    if (!weakAlive.lock()) return;
                    this->applyEpisodeList(eps);
                },
                [](const std::string& err2) {
                    brls::Logger::debug("FnosPlayerView: episode list unavailable: {}", err2);
                });
        });
}

std::vector<std::string> FnosPlayerView::buildHeadersForUrl(const std::string& url) {
    std::vector<std::string> headers;
    const std::string& base = fnos::FnosClient::instance().getBaseUrl();
    bool local = !base.empty() && url.rfind(base, 0) == 0;

    if (local) {
        headers = buildDefaultPlayHeaders();
        // 保留当前会话的 Play-Link 等鉴权信息
        for (const auto& h : this->currentPlayHeaders) {
            if (h.rfind("Play-Link:", 0) == 0) headers.push_back(h);
        }
    } else if (!this->currentPlayHeaders.empty()) {
        headers = this->currentPlayHeaders;
    } else {
        headers = buildDefaultPlayHeaders();
    }

    headers.erase(std::remove_if(headers.begin(), headers.end(),
                                 [](const std::string& h) {
                                     return h.rfind("Authx:", 0) == 0 || h.rfind("authx:", 0) == 0;
                                 }),
                  headers.end());
    // HLS(present.m3u/.m3u8) 的 http-header-fields 会被 mpv 复用到所有 .ts 分片请求上，
    // 携带绑定单一路径的 Authx 会与分片路径不匹配；对齐官方 FNTV 播放器，HLS 请求不附加 Authx
    if (local && !isHlsStreamUrl(url)) {
        headers.push_back("Authx: " + fnos::FnosClient::genAuthx(extractUrlPath(url), ""));
    }
    return headers;
}

void FnosPlayerView::playUrlAt(const std::string& url, int64_t seekSeconds,
                               const std::vector<std::string>& headers) {
    if (url.empty()) return;

    auto& mpv = MPVCore::instance();
    mpv.setHttpHeaders(headers);

    this->pendingSeekSeconds = seekSeconds;
    this->initialSeekDone = (seekSeconds <= 0);
    this->hasPlaybackStarted = false;

    bool isLive = this->currentItem.isLiveChannel() || !this->liveChannels.empty();
    std::string extraStr = buildPlayExtraOptions(url, seekSeconds, !isLive);
    brls::Logger::info("FnosPlayer: play {} (seek={}) extra={}", url, seekSeconds, extraStr);
    mpv.setUrl(url, extraStr);
}

bool FnosPlayerView::toggleQuality() {
    if (!this->liveChannels.empty()) {
        std::vector<std::string> names;
        for (size_t i = 0; i < this->liveChannels.size(); i++) {
            const auto& ch = this->liveChannels[i];
            std::string label = !ch.file_name.empty() ? ch.file_name : fmt::format("线路 {}", i + 1);
            names.push_back(label);
        }
        std::weak_ptr<bool> weakAlive = this->alive;
        auto* dropdown = new brls::Dropdown(
            "切换直播线路", names,
            [this, weakAlive](int selected) {
                if (!weakAlive.lock()) return;
                if (selected < 0 || selected >= (int)this->liveChannels.size()) return;
                this->currentLiveChannelIndex = selected;
                const auto& line = this->liveChannels[selected];
                if (this->view) {
                    this->view->setQualityLabel(fmt::format("线路 {}", selected + 1));
                }
                this->playUrlAt(line.path, 0, buildDefaultPlayHeaders());
            },
            this->currentLiveChannelIndex);
        brls::Application::pushActivity(new brls::Activity(dropdown));
        return true;
    }

    // 对齐 fnTV Android: 清晰度由 NAS 提供, 展示前先拉取列表
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().getPlayQualityList(
        this->currentGuid,
        this->currentMediaGuid,
        [this, weakAlive](const std::vector<fnos::PlayQualityItem>& qualities) {
            if (!weakAlive.lock()) return;
            this->nasQualities = qualities;
            this->showQualityDropdown();
        },
        [this, weakAlive](const std::string& err) {
            if (!weakAlive.lock()) return;
            brls::Logger::warning("FnosPlayerView: getPlayQualityList failed: {}", err);
            this->showQualityDropdown();
        });
    return true;
}

void FnosPlayerView::showQualityDropdown() {
    // 原画 (直连) 始终作为第一项
    fnos::PlayQualityItem origin;
    origin.resolution = "原画";
    origin.is_original_quality = true;
    origin.url = this->primaryPlayUrl;
    bool hasOrigin = !this->primaryPlayUrl.empty();

    // 同一分辨率只保留一条 (优先可直接播放的地址), 消除重复的 720P/480P
    std::vector<fnos::PlayQualityItem> others;
    auto collect = [&](const fnos::PlayQualityItem& q) {
        if (q.is_original_quality) {
            if (origin.url.empty() && !q.url.empty()) origin.url = q.url;
            if (q.bitrate > origin.bitrate) origin.bitrate = q.bitrate;
            return;
        }
        std::string resolution = q.resolution;
        if (resolution.empty() || resolution == "Origin") return;
        for (auto& opt : others) {
            if (toUpperAscii(opt.resolution) != toUpperAscii(resolution)) continue;
            if (opt.url.empty() && !q.url.empty()) {
                opt.url = q.url;
                opt.bitrate = q.bitrate;
            } else if (!opt.url.empty() && !q.url.empty() && q.bitrate > opt.bitrate) {
                opt.bitrate = q.bitrate;
            }
            return;
        }
        fnos::PlayQualityItem opt = q;
        opt.resolution = resolution;
        others.push_back(opt);
    };

    for (const auto& q : this->directQualities) collect(q);
    for (const auto& q : this->nasQualities) collect(q);

    std::stable_sort(others.begin(), others.end(),
                     [](const fnos::PlayQualityItem& a, const fnos::PlayQualityItem& b) {
                         return resolutionRank(a.resolution) > resolutionRank(b.resolution);
                     });

    std::vector<std::string> names;
    std::vector<fnos::PlayQualityItem> effective;
    if (hasOrigin) {
        names.push_back(origin.resolution);
        effective.push_back(origin);
    }
    for (const auto& opt : others) {
        names.push_back(opt.resolution);
        effective.push_back(opt);
    }

    bool canSwitchCloudMode = this->hasCloudStorage && !this->nasProxyUrl.empty() && !this->directLinkUrl.empty();
    int cloudModeOptionIndex = -1;
    if (canSwitchCloudMode) {
        cloudModeOptionIndex = (int)names.size();
        names.push_back(this->useNasProxy ? "切换播放模式：网盘直连 (当前: NAS 代理)"
                                          : "切换播放模式：NAS 代理 (当前: 网盘直连)");
    }

    if (effective.empty() && !canSwitchCloudMode) {
        Dialog::show("当前视频无其他清晰度可选");
        return;
    }

    std::weak_ptr<bool> weakAlive = this->alive;
    brls::Dropdown* dropdown = new brls::Dropdown(
        "切换清晰度 / 播放模式", names,
        [this, weakAlive, effective, cloudModeOptionIndex](int selected) {
            if (!weakAlive.lock()) return;
            if (cloudModeOptionIndex >= 0 && selected == cloudModeOptionIndex) {
                this->switchCloudPlayMode(!this->useNasProxy);
                return;
            }
            if (selected < 0 || selected >= (int)effective.size()) return;
            this->applyQualityOption(effective[selected]);
        });
    brls::Application::pushActivity(new brls::Activity(dropdown));
}

void FnosPlayerView::switchCloudPlayMode(bool toNasProxy) {
    if (toNasProxy == this->useNasProxy) return;
    auto& mpv = MPVCore::instance();
    int64_t currentSec = mpv.video_progress;
    this->stopTranscodeSession();

    this->useNasProxy = toNasProxy;
    this->isDirectLink = !toNasProxy;
    this->isTranscoding = false;
    this->fallbackAttempted = false;
    this->subtitlesLoaded = false;

    if (toNasProxy) {
        if (this->nasProxyUrl.empty()) {
            Dialog::show("缺少 NAS 代理地址");
            return;
        }
        if (this->view) this->view->setQualityLabel("NAS 代理");
        brls::Application::notify("已切换为 NAS 代理模式");
        this->playUrlAt(this->nasProxyUrl, currentSec, this->buildHeadersForUrl(this->nasProxyUrl));
    } else {
        if (this->directLinkUrl.empty()) {
            Dialog::show("缺少网盘直连地址");
            return;
        }
        std::vector<std::string> headers = !this->currentPlayHeaders.empty()
                                               ? this->currentPlayHeaders
                                               : buildDefaultPlayHeaders();
        if (this->view) this->view->setQualityLabel("网盘直连");
        brls::Application::notify("已切换为 网盘直连模式");
        this->playUrlAt(this->directLinkUrl, currentSec, headers);
    }
}

void FnosPlayerView::applyQualityOption(const fnos::PlayQualityItem& option) {
    auto& mpv = MPVCore::instance();
    int64_t currentSec = mpv.video_progress;
    this->stopTranscodeSession();

    // 原画: 沿用当前播放地址与鉴权头
    if (option.is_original_quality) {
        if (option.url.empty()) return;
        std::vector<std::string> headers = !this->currentPlayHeaders.empty()
                                               ? this->currentPlayHeaders
                                               : buildDefaultPlayHeaders();
        this->subtitlesLoaded = false;
        this->isTranscoding = false;
        this->primaryPlayUrl = option.url;
        if (this->view) this->view->setQualityLabel(option.resolution);
        this->currentResolution = option.resolution.empty() ? "Origin" : option.resolution;
        this->currentBitrate = option.bitrate;
        this->playUrlAt(option.url, currentSec, headers);
        return;
    }

    // NAS 已准备好的其它清晰度直链
    if (!option.url.empty()) {
        this->subtitlesLoaded = false;
        this->isTranscoding = false;
        this->primaryPlayUrl = option.url;
        if (this->view) this->view->setQualityLabel(option.resolution);
        this->currentResolution = option.resolution.empty() ? "Origin" : option.resolution;
        this->currentBitrate = option.bitrate;
        this->playUrlAt(option.url, currentSec, this->buildHeadersForUrl(option.url));
        return;
    }

    // 让飞牛 NAS 现场转码 (对齐 fnTV Android: 切换清晰度时由 NAS 转码)
    if (this->currentMediaGuid.empty()) {
        Dialog::show("缺少媒体信息, 无法切换清晰度");
        return;
    }

    brls::Application::notify("正在请求 NAS 转码...");
    std::weak_ptr<bool> weakAlive = this->alive;
    std::string resolution = option.resolution;
    int64_t bitrate = option.bitrate;
    fnos::FnosClient::instance().requestTranscode(
        this->currentMediaGuid,
        this->currentVideoGuid,
        this->currentAudioGuid,
        this->currentSubtitleGuid,
        resolution,
        bitrate,
        0,
        [this, weakAlive, resolution, bitrate, currentSec](const fnos::PlayLinkResponse& resp) {
            if (!weakAlive.lock()) return;
            if (resp.play_link.empty()) {
                Dialog::show("NAS 转码失败: 未返回播放地址");
                return;
            }
            this->subtitlesLoaded = false;
            this->isTranscoding = true;
            this->primaryPlayUrl = resp.play_link;
            this->activeTranscodePlayLink = resp.play_link;
            this->currentResolution = resolution;
            this->currentBitrate = bitrate;
            if (this->view) this->view->setQualityLabel(resolution);
            this->playUrlAt(resp.play_link, currentSec, this->buildHeadersForUrl(resp.play_link));
        },
        [this, weakAlive, currentSec](const std::string& err) {
            if (!weakAlive.lock()) return;
            brls::Logger::warning("FnosPlayerView: requestTranscode failed: {}", err);
            // 回退到 play/play 预置的兼容/转码流
            if (!this->fallbackPlayUrl.empty()) {
                this->subtitlesLoaded = false;
                this->isTranscoding = true;
                this->primaryPlayUrl = this->fallbackPlayUrl;
                this->activeTranscodePlayLink = this->fallbackPlayUrl;
                if (this->view) this->view->setQualityLabel("兼容/转码");
                this->playUrlAt(this->fallbackPlayUrl, currentSec,
                                this->buildHeadersForUrl(this->fallbackPlayUrl));
                return;
            }
            Dialog::show("切换清晰度失败: " + err);
        });
}
bool FnosPlayerView::showAudioSelector() {
    auto& mpv = MPVCore::instance();
    std::vector<std::string> labels;
    std::vector<int64_t> ids;

    int64_t count = mpv.getInt("track-list/count");
    int64_t currentAid = mpv.getInt("aid", 1);
    int selectedIdx = 0;

    for (int64_t n = 0; n < count; n++) {
        std::string type = mpv.getString(fmt::format("track-list/{}/type", n));
        if (type != "audio") continue;
        int64_t id = mpv.getInt(fmt::format("track-list/{}/id", n));
        std::string title = mpv.getString(fmt::format("track-list/{}/title", n));
        std::string lang = mpv.getString(fmt::format("track-list/{}/lang", n));
        std::string codec = mpv.getString(fmt::format("track-list/{}/codec", n));

        std::string label;
        if (!title.empty() && !lang.empty()) {
            label = fmt::format("{} - {}", title, lang);
        } else if (!title.empty()) {
            label = title;
        } else if (!lang.empty()) {
            label = lang;
        } else {
            label = fmt::format("音轨 {}", id);
        }
        if (!codec.empty()) {
            label += fmt::format(" ({})", codec);
        }
        if (id == currentAid) {
            selectedIdx = (int)ids.size();
        }
        labels.push_back(label);
        ids.push_back(id);
    }

    if (labels.empty()) {
        Dialog::show("当前视频暂无可切换的音频轨道");
        return true;
    }

    std::weak_ptr<bool> weakAlive = this->alive;
    brls::Dropdown* dropdown = new brls::Dropdown(
        "选择音频轨道", labels,
        [this, weakAlive, ids](int selected) {
            if (selected < 0 || selected >= (int)ids.size()) return;
            if (this->isTranscoding && !this->activeTranscodePlayLink.empty()) {
                int64_t pos = MPVCore::instance().video_progress;
                int audioIdx = static_cast<int>(ids[selected]) - 1;
                if (audioIdx < 0) audioIdx = 0;
                brls::Application::notify("正在切换转码音轨...");
                fnos::FnosClient::instance().mediaResetAudio(
                    this->activeTranscodePlayLink, audioIdx, "aac", pos,
                    [this, weakAlive, pos](const fnos::ResetMediaResult&) {
                        if (!weakAlive.lock()) return;
                        this->playUrlAt(this->activeTranscodePlayLink, pos,
                                        this->buildHeadersForUrl(this->activeTranscodePlayLink));
                    },
                    [weakAlive](const std::string& err) {
                        if (!weakAlive.lock()) return;
                        Dialog::show("切换音轨失败: " + err);
                    });
                return;
            }
            MPVCore::instance().setInt("aid", ids[selected]);
        },
        selectedIdx
    );
    brls::Application::pushActivity(new brls::Activity(dropdown));
    return true;
}

bool FnosPlayerView::showSubtitleSelector() {
    auto& mpv = MPVCore::instance();
    auto& subRenderer = SubtitleRenderer::instance();
    std::vector<std::string> labels = {"关闭字幕"};
    // id > 0: mpv native track id; id == 0: disable all; id < 0: index in textTracks (-1 - index)
    std::vector<int64_t> ids = {0};

    int64_t count = mpv.getInt("track-list/count");
    int64_t currentSid = mpv.getInt("sid", 0);
    std::string activeTextId = subRenderer.getActiveTrackId();
    int selectedIdx = 0;

    const auto& textTracks = subRenderer.getTracks();
    for (size_t i = 0; i < textTracks.size(); i++) {
        if (!activeTextId.empty() && textTracks[i].id == activeTextId) {
            selectedIdx = (int)ids.size();
        }
        labels.push_back(textTracks[i].title);
        ids.push_back(-1 - static_cast<int64_t>(i));
    }

    for (int64_t n = 0; n < count; n++) {
        std::string type = mpv.getString(fmt::format("track-list/{}/type", n));
        if (type != "sub") continue;
        int64_t id = mpv.getInt(fmt::format("track-list/{}/id", n));
        std::string title = mpv.getString(fmt::format("track-list/{}/title", n));
        std::string lang = mpv.getString(fmt::format("track-list/{}/lang", n));

        std::string label;
        if (!title.empty() && !lang.empty()) {
            label = fmt::format("{} - {}", title, lang);
        } else if (!title.empty()) {
            label = title;
        } else if (!lang.empty()) {
            label = lang;
        } else {
            label = fmt::format("字幕 {}", id);
        }
        if (activeTextId.empty() && id == currentSid) {
            selectedIdx = (int)ids.size();
        }
        labels.push_back(label);
        ids.push_back(id);
    }

    int searchOptionIndex = (int)labels.size();
    labels.push_back("在线搜索并加载字幕...");
    int nasOptionIndex = (int)labels.size();
    labels.push_back("浏览 NAS 字幕文件...");
    int styleOptionIndex = (int)labels.size();
    labels.push_back("字幕样式与同步调整...");

    std::vector<fnos::SubtitleStreamItem> deletableSubs;
    for (const auto& s : this->subtitleList) {
        if (!s.guid.empty() && (s.is_external == 1 || s.extra_file == 1)) {
            deletableSubs.push_back(s);
        }
    }
    int deleteOptionIndex = -1;
    if (!deletableSubs.empty()) {
        deleteOptionIndex = (int)labels.size();
        labels.push_back("删除已挂载字幕...");
    }

    std::weak_ptr<bool> weakAlive = this->alive;
    brls::Dropdown* dropdown = new brls::Dropdown(
        "字幕", labels,
        [this, weakAlive, labels, ids, searchOptionIndex, nasOptionIndex, styleOptionIndex, deleteOptionIndex, deletableSubs](int selected) {
            if (selected == searchOptionIndex) {
                if (weakAlive.lock()) this->searchOnlineSubtitles();
                return;
            }
            if (selected == nasOptionIndex) {
                if (weakAlive.lock()) this->browseNasSubtitles();
                return;
            }
            if (selected == styleOptionIndex) {
                if (weakAlive.lock()) {
                    PlayerSetting* setting = new PlayerSetting();
                    brls::Application::pushActivity(new brls::Activity(setting));
                }
                return;
            }
            if (deleteOptionIndex >= 0 && selected == deleteOptionIndex) {
                if (!weakAlive.lock()) return;
                std::vector<std::string> delNames;
                for (const auto& ds : deletableSubs) {
                    delNames.push_back(ds.getDisplayTitle());
                }
                auto* delDropdown = new brls::Dropdown(
                    "选择要删除的外挂字幕", delNames,
                    [this, weakAlive, deletableSubs](int delSel) {
                        if (!weakAlive.lock()) return;
                        if (delSel < 0 || delSel >= (int)deletableSubs.size()) return;
                        const auto& target = deletableSubs[delSel];
                        std::string subGuid = target.guid;
                        std::string subLabel = target.getDisplayTitle();
                        brls::Application::blockInputs();
                        fnos::FnosClient::instance().deleteSubtitle(
                            subGuid, subLabel,
                            [this, weakAlive, subGuid]() {
                                brls::Application::unblockInputs();
                                if (!weakAlive.lock()) return;
                                this->subtitleList.erase(
                                    std::remove_if(this->subtitleList.begin(), this->subtitleList.end(),
                                                   [&subGuid](const fnos::SubtitleStreamItem& s) {
                                                       return s.guid == subGuid;
                                                   }),
                                    this->subtitleList.end());
                                if (this->currentSubtitleGuid == subGuid) {
                                    this->currentSubtitleGuid.clear();
                                    SubtitleRenderer::instance().clearActive();
                                    MPVCore::instance().command("set", "sid", "no");
                                    MPVCore::instance().command("set", "sub-visibility", "no");
                                }
                                brls::Application::notify("已删除外挂字幕");
                            },
                            [weakAlive](const std::string& err) {
                                brls::Application::unblockInputs();
                                if (!weakAlive.lock()) return;
                                Dialog::show("删除字幕失败: " + err);
                            });
                    });
                brls::Application::pushActivity(new brls::Activity(delDropdown));
                return;
            }
            if (selected >= 0 && selected < (int)ids.size()) {
                auto& m = MPVCore::instance();
                auto& sr = SubtitleRenderer::instance();
                if (ids[selected] == 0) {
                    sr.clearActive();
                    m.command("set", "sid", "no");
                    m.command("set", "sub-visibility", "no");
                    brls::Application::notify("已关闭字幕");
                } else if (ids[selected] < 0) {
                    size_t idx = static_cast<size_t>(-1 - ids[selected]);
                    const auto& tracks = sr.getTracks();
                    if (idx < tracks.size() && sr.selectTrack(tracks[idx].id)) {
                        m.command("set", "sid", "no");
                        m.command("set", "sub-visibility", "no");
                        brls::Application::notify("已切换字幕: " + labels[selected]);
                    }
                } else {
                    sr.clearActive();
                    std::string sidStr = std::to_string(ids[selected]);
                    m.command("set", "sid", sidStr.c_str());
                    brls::Application::notify("已切换字幕: " + labels[selected]);
                }
            }
        },
        selectedIdx
    );
    brls::Application::pushActivity(new brls::Activity(dropdown));
    return true;
}

void FnosPlayerView::loadSubtitleFromUrl(const std::string& url, const std::string& title,
                                         const std::string& format, const char* flag,
                                         const std::string& guidHint, bool notifyOnSuccess) {
    if (url.empty()) return;

    std::string ext = format;
    if (ext.empty()) {
        size_t dot = url.find_last_of('.');
        size_t slash = url.find_last_of('/');
        if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
            ext = url.substr(dot + 1);
            size_t q = ext.find('?');
            if (q != std::string::npos) ext = ext.substr(0, q);
        }
    }
    if (ext.empty() || ext.size() > 6) ext = "srt";

    std::string key = !guidHint.empty() ? guidHint : fnos::MD5::hash(url);
    std::string savePath = AppConfig::instance().configDir() + "/subtitles/" + key + "." + ext;
    std::string flagStr = flag ? flag : "auto";
    bool isTextSub = SubtitleRenderer::isSupportedTextFormat(ext);

    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().fetchSubtitleToLocal(
        url, savePath,
        [weakAlive, title, flagStr, key, isTextSub, notifyOnSuccess](const std::string& localPath) {
            if (!weakAlive.lock()) return;
            auto& mpv = MPVCore::instance();
            if (isTextSub) {
                bool shouldSelect = (flagStr == "select");
                SubtitleRenderer::instance().addTrack(key, title, localPath, shouldSelect);
                if (shouldSelect) {
                    mpv.command("set", "sid", "no");
                    mpv.command("set", "sub-visibility", "no");
                }
                brls::Logger::info("FnosPlayer: registered NanoVG text subtitle '{}' ({})", title, localPath);
            } else {
                brls::Logger::info("FnosPlayer: adding local cached subtitle '{}' ({})", title, localPath);
                mpv.command("sub-add", localPath.c_str(), flagStr.c_str(), title.c_str());
            }
            if (notifyOnSuccess) {
                brls::Application::notify("已加载字幕: " + title);
            }
        },
        [notifyOnSuccess, title](const std::string& err) {
            brls::Logger::warning("FnosPlayer: failed to fetch subtitle '{}': {}", title, err);
            if (notifyOnSuccess) {
                Dialog::show("加载字幕失败: " + err);
            }
        });
}

void FnosPlayerView::loadExternalSubtitles() {
    if (this->subtitlesLoaded || this->subtitleList.empty()) {
        return;
    }
    this->subtitlesLoaded = true;

    bool hasExplicitDefault = false;
    for (const auto& sub : this->subtitleList) {
        if (sub.url.empty()) continue;
        if ((!this->currentSubtitleGuid.empty() && sub.guid == this->currentSubtitleGuid) || (sub.is_default == 1)) {
            hasExplicitDefault = true;
            break;
        }
    }

    std::string prefSubLang = AppConfig::instance().getItem(AppConfig::FN_DEFAULT_SUB_LANG, std::string(""));
    bool hasPreferredMatch = false;
    if (!hasExplicitDefault && !prefSubLang.empty()) {
        for (const auto& sub : this->subtitleList) {
            if (sub.url.empty()) continue;
            if (matchesPreferredLang(sub.language, sub.getDisplayTitle(), prefSubLang)) {
                hasPreferredMatch = true;
                break;
            }
        }
    }

    bool selectedOne = false;
    for (const auto& sub : this->subtitleList) {
        if (sub.url.empty()) continue;
        bool isDefault = (!this->currentSubtitleGuid.empty() && sub.guid == this->currentSubtitleGuid) || (sub.is_default == 1);
        if (!hasExplicitDefault && !selectedOne) {
            if (hasPreferredMatch) {
                if (matchesPreferredLang(sub.language, sub.getDisplayTitle(), prefSubLang)) {
                    isDefault = true;
                    selectedOne = true;
                }
            } else {
                isDefault = true;
                selectedOne = true;
            }
        }
        const char* flag = isDefault ? "select" : "auto";
        std::string title = sub.getDisplayTitle();
        this->loadSubtitleFromUrl(sub.url, title, sub.format, flag, sub.guid, false);
    }
}

void FnosPlayerView::searchOnlineSubtitles() {
    if (this->currentMediaGuid.empty()) {
        Dialog::show("当前视频暂不支持在线字幕搜索");
        return;
    }

    brls::Application::blockInputs();
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().searchSubtitles(
        this->currentMediaGuid, "zh",
        [this, weakAlive](const std::vector<fnos::SearchSubtitleItem>& subs) {
            brls::Application::unblockInputs();
            if (!weakAlive.lock()) return;
            if (subs.empty()) {
                Dialog::show("未找到可用的在线字幕");
                return;
            }

            std::vector<std::string> names;
            for (const auto& s : subs) {
                std::string label = s.filename.empty() ? "未知字幕" : s.filename;
                if (!s.format.empty() || !s.source.empty()) {
                    label += " [";
                    if (!s.format.empty()) label += s.format;
                    if (!s.format.empty() && !s.source.empty()) label += " · ";
                    if (!s.source.empty()) label += s.source;
                    label += "]";
                }
                names.push_back(label);
            }

            brls::Dropdown* dropdown = new brls::Dropdown(
                "选择在线字幕下载并加载", names,
                [this, weakAlive, subs](int selected) {
                    if (!weakAlive.lock()) return;
                    if (selected < 0 || selected >= (int)subs.size()) return;
                    const auto& target = subs[selected];
                    if (target.trim_id.empty()) {
                        Dialog::show("字幕 trim_id 为空，无法下载");
                        return;
                    }

                    brls::Application::blockInputs();
                    fnos::FnosClient::instance().downloadSubtitle(
                        this->currentMediaGuid, target.trim_id, 1,
                        [this, weakAlive, target](const fnos::SubtitleStreamItem& stream) {
                            brls::Application::unblockInputs();
                            if (!weakAlive.lock()) return;
                            if (stream.url.empty()) {
                                Dialog::show("字幕下载成功但未返回可用链接");
                                return;
                            }
                            std::string title = stream.title.empty()
                                                    ? (target.filename.empty() ? "在线字幕" : target.filename)
                                                    : stream.getDisplayTitle();
                            std::string fmt = stream.format.empty() ? target.format : stream.format;
                            fnos::SubtitleStreamItem added = stream;
                            if (added.title.empty()) added.title = title;
                            if (added.format.empty()) added.format = fmt;
                            added.is_external = 1;
                            if (!added.guid.empty()) {
                                this->subtitleList.push_back(added);
                            }
                            this->loadSubtitleFromUrl(stream.url, title, fmt, "select", stream.guid, true);
                        },
                        [weakAlive](const std::string& err) {
                            brls::Application::unblockInputs();
                            if (!weakAlive.lock()) return;
                            Dialog::show("下载字幕失败: " + err);
                        }
                    );
                }
            );
            brls::Application::pushActivity(new brls::Activity(dropdown));
        },
        [weakAlive](const std::string& err) {
            brls::Application::unblockInputs();
            if (!weakAlive.lock()) return;
            Dialog::show("搜索字幕失败: " + err);
        }
    );
}

static bool isSubtitleFile(const std::string& name) {
    size_t dot = name.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = name.substr(dot + 1);
    for (auto& c : ext) c = (char)std::tolower((unsigned char)c);
    return ext == "srt" || ext == "ass" || ext == "ssa" || ext == "vtt" || ext == "sub" || ext == "sup";
}

void FnosPlayerView::browseNasSubtitles() {
    if (this->currentMediaGuid.empty()) {
        Dialog::show("当前视频暂不支持挂载 NAS 字幕");
        return;
    }
    brls::Application::blockInputs();
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().getAuthDirs(
        [this, weakAlive](const std::vector<fnos::AuthDirItem>& dirs) {
            brls::Application::unblockInputs();
            if (!weakAlive.lock()) return;
            if (dirs.empty()) {
                Dialog::show("未获取到已授权的 NAS 目录");
                return;
            }
            std::vector<std::string> names;
            for (const auto& d : dirs) {
                names.push_back("[目录] " + (d.filename.empty() ? d.path : d.filename));
            }
            auto* dropdown = new brls::Dropdown(
                "选择 NAS 授权目录", names,
                [this, weakAlive, dirs](int selected) {
                    if (!weakAlive.lock()) return;
                    if (selected >= 0 && selected < (int)dirs.size()) {
                        this->openNasDirectory(dirs[selected].path, dirs[selected].filename);
                    }
                });
            brls::Application::pushActivity(new brls::Activity(dropdown));
        },
        [weakAlive](const std::string& err) {
            brls::Application::unblockInputs();
            if (!weakAlive.lock()) return;
            Dialog::show("获取 NAS 目录失败: " + err);
        });
}

void FnosPlayerView::openNasDirectory(const std::string& path, const std::string& title) {
    brls::Application::blockInputs();
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().browseServerPath(
        path,
        [this, weakAlive, path, title](const std::vector<fnos::AuthDirItem>& items) {
            brls::Application::unblockInputs();
            if (!weakAlive.lock()) return;

            std::vector<fnos::AuthDirItem> filtered;
            std::vector<std::string> labels;
            for (const auto& item : items) {
                if (item.is_dir) {
                    filtered.push_back(item);
                    labels.push_back("[目录] " + item.filename);
                } else if (isSubtitleFile(item.filename)) {
                    filtered.push_back(item);
                    labels.push_back("[字幕] " + item.filename);
                }
            }
            if (filtered.empty()) {
                Dialog::show("该目录下没有子目录或字幕文件");
                return;
            }

            auto* dropdown = new brls::Dropdown(
                title.empty() ? path : title, labels,
                [this, weakAlive, filtered](int selected) {
                    if (!weakAlive.lock()) return;
                    if (selected < 0 || selected >= (int)filtered.size()) return;
                    const auto& target = filtered[selected];
                    if (target.is_dir) {
                        this->openNasDirectory(target.path, target.filename);
                        return;
                    }
                    brls::Application::blockInputs();
                    fnos::FnosClient::instance().markSubtitle(
                        this->currentMediaGuid, target.path,
                        [this, weakAlive, target](const fnos::SubtitleStreamItem& stream) {
                            brls::Application::unblockInputs();
                            if (!weakAlive.lock()) return;
                            if (stream.url.empty()) {
                                Dialog::show("挂载 NAS 字幕失败：未返回可用链接");
                                return;
                            }
                            std::string subTitle = stream.title.empty() ? target.filename : stream.getDisplayTitle();
                            fnos::SubtitleStreamItem added = stream;
                            if (added.title.empty()) added.title = subTitle;
                            added.is_external = 1;
                            if (!added.guid.empty()) {
                                this->subtitleList.push_back(added);
                            }
                            this->loadSubtitleFromUrl(stream.url, subTitle, stream.format, "select", stream.guid, true);
                        },
                        [weakAlive](const std::string& err) {
                            brls::Application::unblockInputs();
                            if (!weakAlive.lock()) return;
                            Dialog::show("挂载 NAS 字幕失败: " + err);
                        });
                });
            brls::Application::pushActivity(new brls::Activity(dropdown));
        },
        [weakAlive](const std::string& err) {
            brls::Application::unblockInputs();
            if (!weakAlive.lock()) return;
            Dialog::show("浏览 NAS 目录失败: " + err);
        });
}

void FnosPlayerView::reportProgress(int watched) {
    if (this->currentItem.isLiveChannel()) return;
    auto& mpv = MPVCore::instance();
    int64_t curr = mpv.video_progress;
    int64_t dur = (this->lastDuration > 0) ? this->lastDuration : mpv.playback_time;
    if (dur <= 0) return;
    // 进度为 0 时不上报，避免把服务端已保存的进度覆盖掉(对齐 FNTV)
    if (curr <= 0) return;

    if (curr >= dur * 0.9) {
        watched = 1;
    }

    std::string guid = this->currentGuid;
    std::string userGuid = AppConfig::instance().getUserId();
    std::string reportPlayLink = toRelativeServerPath(
        (this->isTranscoding && !this->activeTranscodePlayLink.empty())
            ? this->activeTranscodePlayLink
            : this->primaryPlayUrl);
    fnos::FnosClient::instance().recordPlayStatus(
        guid, curr, dur, watched, nullptr, nullptr,
        this->currentMediaGuid, this->currentVideoGuid, this->currentAudioGuid,
        this->currentSubtitleGuid, userGuid, reportPlayLink, this->currentResolution,
        this->currentBitrate);
    if (watched == 1) {
        fnos::FnosClient::instance().markWatched(guid, true, nullptr, nullptr);
    }
}
