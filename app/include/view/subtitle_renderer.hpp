#pragma once

#include <nanovg.h>
#include <borealis/core/singleton.hpp>
#include <borealis/core/application.hpp>
#include <string>
#include <vector>
#include "utils/event.hpp"

struct SubtitleCue {
    double start = 0.0;
    double end = 0.0;
    std::string text;
};

struct TextSubtitleTrack {
    std::string id;
    std::string title;
    std::string path;
    bool parsed = false;
    std::vector<SubtitleCue> cues;
};

/**
 * @brief Lightweight NanoVG-based text subtitle renderer for SRT/VTT subtitles.
 * Bypasses libmpv/libass CPU rasterization on resource-constrained devices like Switch.
 */
class SubtitleRenderer : public brls::Singleton<SubtitleRenderer> {
public:
    SubtitleRenderer();
    ~SubtitleRenderer();

    void reset();
    void addTrack(const std::string& id, const std::string& title, const std::string& filePath, bool select = false);
    bool selectTrack(const std::string& id);
    void clearActive();

    bool hasActiveTrack() const;
    std::string getActiveTrackId() const;
    const std::vector<TextSubtitleTrack>& getTracks() const;

    void setDelay(double seconds);
    double getDelay() const;
    void setScale(double scale);
    double getScale() const;
    void setPos(int64_t pos);
    int64_t getPos() const;

    void setMpvSubText(const std::string& text);
    void clearMpvSubText();

    void draw(NVGcontext* vg, float x, float y, float width, float height, float alpha);

    static bool isSupportedTextFormat(const std::string& extOrPath);

private:
    bool ensureParsed(TextSubtitleTrack& track);
    static bool parseFile(const std::string& path, std::vector<SubtitleCue>& outCues);

    std::vector<TextSubtitleTrack> tracks;
    std::string activeTrackId;
    std::string mpvSubText;
    double subDelay = 0.0;
    double subScale = 1.0;
    int64_t subPos = 100;
    size_t hintIndex = 0;
    MPVEvent::Subscription eventSubId;
};
