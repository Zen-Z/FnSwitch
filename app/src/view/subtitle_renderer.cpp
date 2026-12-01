#include "view/subtitle_renderer.hpp"
#include "view/mpv_core.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace {

std::string trimString(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        start++;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        end--;
    }
    return s.substr(start, end - start);
}

std::string toLowerString(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string stripSubtitleTags(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    bool inAngle = false;
    bool inBrace = false;
    for (size_t i = 0; i < raw.size(); i++) {
        char c = raw[i];
        if (!inBrace && c == '<') {
            inAngle = true;
            continue;
        }
        if (inAngle && c == '>') {
            inAngle = false;
            continue;
        }
        if (!inAngle && c == '{') {
            inBrace = true;
            continue;
        }
        if (inBrace && c == '}') {
            inBrace = false;
            continue;
        }
        if (!inAngle && !inBrace) {
            out.push_back(c);
        }
    }
    return trimString(out);
}

bool parseTimestamp(const std::string& raw, double& outSec) {
    std::string s = trimString(raw);
    if (s.empty()) return false;
    // Strip trailing cue settings (e.g. VTT align:start position:0%)
    size_t sp = s.find_first_of(" \t");
    if (sp != std::string::npos) {
        s = s.substr(0, sp);
    }
    for (char& c : s) {
        if (c == ',') c = '.';
    }
    int h = 0, m = 0;
    double sec = 0.0;
    int parts = 0;
    size_t c1 = s.find(':');
    if (c1 == std::string::npos) return false;
    size_t c2 = s.find(':', c1 + 1);
    try {
        if (c2 != std::string::npos) {
            h = std::stoi(s.substr(0, c1));
            m = std::stoi(s.substr(c1 + 1, c2 - c1 - 1));
            sec = std::stod(s.substr(c2 + 1));
            parts = 3;
        } else {
            m = std::stoi(s.substr(0, c1));
            sec = std::stod(s.substr(c1 + 1));
            parts = 2;
        }
    } catch (...) {
        return false;
    }
    if (parts < 2) return false;
    outSec = h * 3600.0 + m * 60.0 + sec;
    return true;
}

bool parseTimeRange(const std::string& line, double& startSec, double& endSec) {
    size_t arrow = line.find("-->");
    if (arrow == std::string::npos) return false;
    std::string left = line.substr(0, arrow);
    std::string right = line.substr(arrow + 3);
    return parseTimestamp(left, startSec) && parseTimestamp(right, endSec);
}

}  // namespace

SubtitleRenderer::SubtitleRenderer() {
    eventSubId = MPVCore::instance().getEvent()->subscribe([this](MpvEventEnum e) {
        if (e == MpvEventEnum::RESET) {
            this->reset();
        }
    });
}

SubtitleRenderer::~SubtitleRenderer() {
    MPVCore::instance().getEvent()->unsubscribe(eventSubId);
}

bool SubtitleRenderer::isSupportedTextFormat(const std::string& extOrPath) {
    std::string lower = toLowerString(extOrPath);
    size_t dot = lower.find_last_of('.');
    if (dot != std::string::npos) {
        lower = lower.substr(dot + 1);
    }
    return lower == "srt" || lower == "vtt";
}

void SubtitleRenderer::reset() {
    this->tracks.clear();
    this->activeTrackId.clear();
    this->mpvSubText.clear();
    this->hintIndex = 0;
}

void SubtitleRenderer::setMpvSubText(const std::string& text) {
    this->mpvSubText = trimString(text);
}

void SubtitleRenderer::clearMpvSubText() {
    this->mpvSubText.clear();
}

void SubtitleRenderer::addTrack(const std::string& id, const std::string& title, const std::string& filePath, bool select) {
    if (id.empty() || filePath.empty()) return;
    for (auto& t : this->tracks) {
        if (t.id == id) {
            t.title = title;
            t.path = filePath;
            t.parsed = false;
            t.cues.clear();
            if (select) {
                this->selectTrack(id);
            }
            return;
        }
    }
    TextSubtitleTrack track;
    track.id = id;
    track.title = title;
    track.path = filePath;
    this->tracks.push_back(std::move(track));
    if (select) {
        this->selectTrack(id);
    }
}

bool SubtitleRenderer::selectTrack(const std::string& id) {
    for (auto& t : this->tracks) {
        if (t.id == id) {
            if (!this->ensureParsed(t)) {
                return false;
            }
            this->activeTrackId = id;
            this->hintIndex = 0;
            brls::Logger::info("SubtitleRenderer: activated '{}' ({} cues)", t.title, t.cues.size());
            return true;
        }
    }
    return false;
}

void SubtitleRenderer::clearActive() {
    this->activeTrackId.clear();
    this->hintIndex = 0;
}

bool SubtitleRenderer::hasActiveTrack() const {
    return !this->activeTrackId.empty();
}

std::string SubtitleRenderer::getActiveTrackId() const {
    return this->activeTrackId;
}

const std::vector<TextSubtitleTrack>& SubtitleRenderer::getTracks() const {
    return this->tracks;
}

void SubtitleRenderer::setDelay(double seconds) { this->subDelay = seconds; }
double SubtitleRenderer::getDelay() const { return this->subDelay; }
void SubtitleRenderer::setScale(double scale) { this->subScale = std::clamp(scale, 0.4, 3.0); }
double SubtitleRenderer::getScale() const { return this->subScale; }
void SubtitleRenderer::setPos(int64_t pos) { this->subPos = std::clamp<int64_t>(pos, 10, 100); }
int64_t SubtitleRenderer::getPos() const { return this->subPos; }

bool SubtitleRenderer::ensureParsed(TextSubtitleTrack& track) {
    if (track.parsed) return true;
    track.parsed = true;
    return parseFile(track.path, track.cues);
}

bool SubtitleRenderer::parseFile(const std::string& path, std::vector<SubtitleCue>& outCues) {
    outCues.clear();
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) {
        brls::Logger::warning("SubtitleRenderer: failed to open {}", path);
        return false;
    }

    std::string line;
    bool firstLine = true;
    bool expectingText = false;
    SubtitleCue current;
    std::string textBuf;

    auto flushCue = [&]() {
        if (expectingText) {
            std::string cleaned = stripSubtitleTags(textBuf);
            if (!cleaned.empty() && current.end > current.start) {
                current.text = std::move(cleaned);
                outCues.push_back(std::move(current));
            }
            expectingText = false;
            textBuf.clear();
            current = SubtitleCue{};
        }
    };

    while (std::getline(ifs, line)) {
        if (firstLine) {
            firstLine = false;
            if (line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF) {
                line = line.substr(3);
            }
        }
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        std::string trimmed = trimString(line);

        if (trimmed.empty()) {
            flushCue();
            continue;
        }

        double s = 0.0, e = 0.0;
        if (parseTimeRange(trimmed, s, e)) {
            flushCue();
            current.start = s;
            current.end = e;
            expectingText = true;
            continue;
        }

        if (expectingText) {
            if (!textBuf.empty()) textBuf.push_back('\n');
            textBuf += trimmed;
        }
    }
    flushCue();

    std::sort(outCues.begin(), outCues.end(), [](const SubtitleCue& a, const SubtitleCue& b) {
        return a.start < b.start;
    });
    return true;
}

void SubtitleRenderer::draw(NVGcontext* vg, float x, float y, float width, float height, float alpha) {
    if (alpha <= 0.01f) return;

    std::vector<std::string> lines;
    if (!this->activeTrackId.empty()) {
        const TextSubtitleTrack* active = nullptr;
        for (const auto& t : this->tracks) {
            if (t.id == this->activeTrackId) {
                active = &t;
                break;
            }
        }
        if (!active || active->cues.empty()) return;

        double playbackTime = MPVCore::instance().playback_time - this->subDelay;
        const auto& cues = active->cues;

        if (this->hintIndex >= cues.size() || cues[this->hintIndex].start > playbackTime) {
            auto it = std::upper_bound(cues.begin(), cues.end(), playbackTime,
                                       [](double val, const SubtitleCue& c) { return val < c.start; });
            size_t idx = static_cast<size_t>(std::distance(cues.begin(), it));
            this->hintIndex = (idx > 0) ? idx - 1 : 0;
            while (this->hintIndex > 0 && cues[this->hintIndex - 1].end >= playbackTime) {
                this->hintIndex--;
            }
        }

        while (this->hintIndex < cues.size() && cues[this->hintIndex].end < playbackTime) {
            this->hintIndex++;
        }

        for (size_t i = this->hintIndex; i < cues.size(); i++) {
            const auto& c = cues[i];
            if (c.start > playbackTime) break;
            if (c.end < playbackTime) continue;

            std::istringstream iss(c.text);
            std::string subLine;
            while (std::getline(iss, subLine)) {
                if (!subLine.empty()) lines.push_back(subLine);
            }
        }
    } else if (!this->mpvSubText.empty()) {
        std::istringstream iss(this->mpvSubText);
        std::string subLine;
        while (std::getline(iss, subLine)) {
            std::string cleaned = stripSubtitleTags(subLine);
            if (!cleaned.empty()) lines.push_back(std::move(cleaned));
        }
    }

    if (lines.empty()) return;

    float fontSize = static_cast<float>(28.0 * this->subScale);
    float padH = 14.0f * static_cast<float>(this->subScale);
    float padV = 6.0f * static_cast<float>(this->subScale);
    float lineHeight = fontSize * 1.25f;
    float bottomOffset = height * (1.0f - static_cast<float>(this->subPos) / 100.0f) + 28.0f;

    nvgSave(vg);
    nvgFontSize(vg, fontSize);
    nvgTextAlign(vg, NVG_ALIGN_TOP | NVG_ALIGN_LEFT);
    nvgFontFaceId(vg, brls::Application::getDefaultFont());
    nvgTextLineHeight(vg, 1.0f);

    float totalHeight = lines.size() * lineHeight + padV * 2.0f;
    float maxLineWidth = 0.0f;
    std::vector<float> lineWidths(lines.size(), 0.0f);
    for (size_t i = 0; i < lines.size(); i++) {
        float bounds[4] = {0};
        nvgTextBounds(vg, 0, 0, lines[i].c_str(), nullptr, bounds);
        lineWidths[i] = bounds[2] - bounds[0];
        if (lineWidths[i] > maxLineWidth) maxLineWidth = lineWidths[i];
    }

    float boxW = maxLineWidth + padH * 2.0f;
    float boxX = x + (width - boxW) * 0.5f;
    float boxY = y + height - bottomOffset - totalHeight;
    if (boxY < y + 10.0f) boxY = y + 10.0f;

    nvgBeginPath(vg);
    nvgFillColor(vg, nvgRGBA(0, 0, 0, static_cast<unsigned char>(135.0f * alpha)));
    nvgRoundedRect(vg, boxX, boxY, boxW, totalHeight, 4.0f);
    nvgFill(vg);

    nvgFillColor(vg, nvgRGBA(255, 255, 255, static_cast<unsigned char>(255.0f * alpha)));
    for (size_t i = 0; i < lines.size(); i++) {
        float lx = x + (width - lineWidths[i]) * 0.5f;
        float ly = boxY + padV + i * lineHeight + (lineHeight - fontSize) * 0.5f;
        nvgText(vg, lx, ly, lines[i].c_str(), nullptr);
    }

    nvgRestore(vg);
}
