#pragma once

#include <borealis.hpp>
#include <vector>
#include <string>
#include <memory>
#include "api/fnos/types.hpp"
#include "view/video_view.hpp"
#include "view/mpv_core.hpp"

class FnosPlayerView : public brls::Box {
public:
    FnosPlayerView(const fnos::PlayListItem& item, int64_t seekSeconds = 0,
                   const std::vector<fnos::EpisodeItem>& episodes = {}, int currentEpisodeIndex = 0,
                   bool fromStart = false);
    ~FnosPlayerView() override;

    static void play(const fnos::PlayListItem& item, int64_t seekSeconds = 0,
                     const std::vector<fnos::EpisodeItem>& episodes = {}, int currentEpisodeIndex = 0,
                     bool fromStart = false);

private:
    void startPlay(int64_t seekSeconds, bool fromStart = false);
    void playEpisode(int index);
    void loadEpisodeListForSeries();
    void loadEpisodesForSeries(const std::string& seriesGuid);
    void applyEpisodeList(const std::vector<fnos::EpisodeItem>& episodes);
    bool toggleQuality();
    void showQualityDropdown();
    void applyQualityOption(const fnos::PlayQualityItem& option);
    void playUrlAt(const std::string& url, int64_t seekSeconds, const std::vector<std::string>& headers);
    std::vector<std::string> buildHeadersForUrl(const std::string& url);
    bool showAudioSelector();
    bool showSubtitleSelector();
    void loadExternalSubtitles();
    void loadSubtitleFromUrl(const std::string& url, const std::string& title,
                             const std::string& format, const char* flag,
                             const std::string& guidHint = "", bool notifyOnSuccess = false);
    void searchOnlineSubtitles();
    void browseNasSubtitles();
    void openNasDirectory(const std::string& path, const std::string& title);
    void reportProgress(int watched = 0);
    bool tryFallbackPlay();
    void stopTranscodeSession();
    void switchCloudPlayMode(bool toNasProxy);
    static std::vector<std::string> buildDefaultPlayHeaders();

    fnos::PlayListItem currentItem;
    std::vector<fnos::EpisodeItem> episodeList;
    std::vector<fnos::SubtitleStreamItem> subtitleList;
    std::vector<fnos::PlayQualityItem> directQualities;
    std::vector<fnos::PlayQualityItem> nasQualities;
    std::vector<fnos::LiveChannelLine> liveChannels;
    int currentLiveChannelIndex = 0;
    std::vector<std::string> currentPlayHeaders;
    int currentIndex = 0;
    std::string currentGuid;
    std::string currentMediaGuid;
    std::string currentVideoGuid;
    std::string currentAudioGuid;
    std::string currentSubtitleGuid;
    std::string primaryPlayUrl;
    std::string fallbackPlayUrl;
    std::string directLinkUrl;
    std::string nasProxyUrl;
    std::string activeTranscodePlayLink;
    bool isTranscoding = false;
    bool hasCloudStorage = false;
    bool useNasProxy = false;
    int64_t pendingSeekSeconds = 0;
    bool initialSeekDone = true;
    int64_t lastReportSec = -1;
    bool fallbackAttempted = false;
    bool hasPlaybackStarted = false;
    bool isDirectLink = false;
    bool subtitlesLoaded = false;
    int64_t lastDuration = 0;
    std::string configGuid;
    // 当前播放的清晰度/码率(上报播放进度时使用，对齐 FNTV)
    std::string currentResolution = "Origin";
    int64_t currentBitrate = 0;
    int skipOpening = 0;
    int skipEnding = 0;
    bool openingSkipToastPending = false;
    bool endingSkipTriggered = false;
    bool episodeListRequested = false;
    // 切集时抑制一次 STOP 上报，避免把上一集的进度记到新的一集
    bool suppressStopReport = false;
    bool episodeFallbackUsed = false;

    VideoView* view = nullptr;
    MPVEvent::Subscription eventSubId;
    brls::Event<int>::Subscription playSubId;
    brls::VoidEvent::Subscription settingSubId;
    brls::VoidEvent::Subscription exitSubId;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};
