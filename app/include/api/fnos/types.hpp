#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <nlohmann/json.hpp>

namespace fnos {

/// 将 NAS 返回的评分统一格式化为一位小数 (如 8.5294 -> 8.5), 无效值返回空串
inline std::string formatVoteAverage(const std::string& raw) {
    if (raw.empty()) return "";
    try {
        double value = std::stod(raw);
        if (value <= 0.0) return "";
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%.1f", value);
        return std::string(buffer);
    } catch (...) {
        return raw;
    }
}

/// 搜索结果类型的中文标签
inline std::string typeLabel(const std::string& type) {
    if (type == "Movie") return "电影";
    if (type == "Episode") return "剧集";
    if (type == "Season") return "季";
    if (type == "TV") return "节目";
    if (type == "Video") return "视频";
    if (type == "Directory" || type == "Folder" || type == "folder") return "目录";
    if (type == "LiveChannel") return "直播";
    if (type == "Person" || type == "person") return "演员";
    return "";
}

template <typename T>
struct ApiResponse {
    int code = 0;
    std::string msg;
    T data;
    bool isSuccess() const { return code == 0; }
};

template <typename T>
inline void from_json(const nlohmann::json& j, ApiResponse<T>& r) {
    if (j.contains("code")) j.at("code").get_to(r.code);
    if (j.contains("msg") && !j["msg"].is_null()) j.at("msg").get_to(r.msg);
    if (j.contains("data") && !j["data"].is_null()) {
        try {
            j.at("data").get_to(r.data);
        } catch (...) {}
    }
}

struct LoginRequest {
    std::string app_name = "trimemedia-web";
    std::string username;
    std::string password;
    std::string nonce;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LoginRequest, app_name, username, password, nonce);

struct LoginResponseData {
    std::string token;
};
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT(LoginResponseData, token);

struct LoginCodeResponse {
    std::string code;
};
inline void from_json(const nlohmann::json& j, LoginCodeResponse& r) {
    if (j.contains("code") && j["code"].is_string()) j.at("code").get_to(r.code);
}

struct MediaDbItem {
    std::string guid;
    std::string title;
    std::string poster;
    std::vector<std::string> posters;
    std::string category;          // "Movie", "TV", "Mix"
    int view_type = 0;
    int poster_type = 0;
    bool refresh_disabled = false;

    std::string getFirstPoster() const {
        if (!poster.empty()) return poster;
        if (!posters.empty()) return posters[0];
        return "";
    }
};

inline void from_json(const nlohmann::json& j, MediaDbItem& item) {
    if (j.contains("guid") && j["guid"].is_string()) j.at("guid").get_to(item.guid);
    if (j.contains("title") && j["title"].is_string()) j.at("title").get_to(item.title);
    if (j.contains("poster") && j["poster"].is_string()) j.at("poster").get_to(item.poster);
    if (j.contains("posters") && j["posters"].is_array()) j.at("posters").get_to(item.posters);
    if (j.contains("category") && j["category"].is_string()) j.at("category").get_to(item.category);
    if (j.contains("view_type") && j["view_type"].is_number()) j.at("view_type").get_to(item.view_type);
    if (j.contains("poster_type") && j["poster_type"].is_number()) j.at("poster_type").get_to(item.poster_type);
    if (j.contains("refresh_disabled") && j["refresh_disabled"].is_boolean()) j.at("refresh_disabled").get_to(item.refresh_disabled);
}

struct ActorItem {
    std::string item_guid;
    std::string person_guid;
    std::string name;
    std::string original_name;
    std::string role;
    std::string job;
    std::string department;
    std::string profile_path;
    std::string known_for_department;

    bool isDirector() const { return job == "Director" || department == "Directing"; }
    bool isActor() const { return department == "Acting" || !role.empty(); }
};

inline void from_json(const nlohmann::json& j, ActorItem& a) {
    if (j.contains("item_guid") && j["item_guid"].is_string()) j.at("item_guid").get_to(a.item_guid);
    if (j.contains("person_guid") && j["person_guid"].is_string()) j.at("person_guid").get_to(a.person_guid);
    if (j.contains("name") && j["name"].is_string()) j.at("name").get_to(a.name);
    if (j.contains("original_name") && j["original_name"].is_string()) j.at("original_name").get_to(a.original_name);
    if (j.contains("role") && j["role"].is_string()) j.at("role").get_to(a.role);
    if (j.contains("job") && j["job"].is_string()) j.at("job").get_to(a.job);
    if (j.contains("department") && j["department"].is_string()) j.at("department").get_to(a.department);
    if (j.contains("profile_path") && j["profile_path"].is_string()) j.at("profile_path").get_to(a.profile_path);
    if (j.contains("known_for_department") && j["known_for_department"].is_string()) j.at("known_for_department").get_to(a.known_for_department);
}

struct ActorListResponse {
    std::vector<ActorItem> list;
};
inline void from_json(const nlohmann::json& j, ActorListResponse& resp) {
    if (j.contains("list") && j["list"].is_array()) j.at("list").get_to(resp.list);
}

struct ActorDetail {
    std::string guid;
    std::string name;
    std::string original_name;
    std::string biography;
    std::string profile;
    int is_favorite = 0;
};
inline void from_json(const nlohmann::json& j, ActorDetail& a) {
    if (j.contains("guid") && j["guid"].is_string()) j.at("guid").get_to(a.guid);
    if (j.contains("name") && j["name"].is_string()) j.at("name").get_to(a.name);
    if (j.contains("original_name") && j["original_name"].is_string()) j.at("original_name").get_to(a.original_name);
    if (j.contains("biography") && j["biography"].is_string()) j.at("biography").get_to(a.biography);
    if (j.contains("profile") && j["profile"].is_string()) j.at("profile").get_to(a.profile);
    if (j.contains("is_favorite") && j["is_favorite"].is_number()) j.at("is_favorite").get_to(a.is_favorite);
}

struct StreamInfoSummary {
    std::string video_codec;
    int width = 0;
    int height = 0;
    std::string color_range;
    std::string audio_codec;
    std::string audio_channels;
    std::string container;
};

struct AuthDirItem {
    std::string path;
    std::string filename;
    bool is_dir = false;
};
inline void from_json(const nlohmann::json& j, AuthDirItem& d) {
    if (j.contains("path") && j["path"].is_string()) j.at("path").get_to(d.path);
    if (j.contains("filename") && j["filename"].is_string()) j.at("filename").get_to(d.filename);
    if (j.contains("is_dir") && j["is_dir"].is_boolean()) j.at("is_dir").get_to(d.is_dir);
    if (d.filename.empty() && !d.path.empty()) {
        size_t pos = d.path.find_last_of('/');
        d.filename = (pos != std::string::npos && pos + 1 < d.path.size()) ? d.path.substr(pos + 1) : d.path;
    }
}

struct SeasonItem {
    std::string guid;
    std::string title;
    int season_number = 0;
    int number_of_episodes = 0;
    int local_number_of_episodes = 0;
    std::string poster;
    std::string overview;
    std::string air_date;
};

inline void from_json(const nlohmann::json& j, SeasonItem& s) {
    if (j.contains("guid") && j["guid"].is_string()) j.at("guid").get_to(s.guid);
    if (j.contains("title") && j["title"].is_string()) j.at("title").get_to(s.title);
    if (j.contains("season_number") && j["season_number"].is_number()) j.at("season_number").get_to(s.season_number);
    if (j.contains("number_of_episodes") && j["number_of_episodes"].is_number()) j.at("number_of_episodes").get_to(s.number_of_episodes);
    if (j.contains("local_number_of_episodes") && j["local_number_of_episodes"].is_number()) j.at("local_number_of_episodes").get_to(s.local_number_of_episodes);
    if (j.contains("poster") && j["poster"].is_string()) j.at("poster").get_to(s.poster);
    if (j.contains("overview") && j["overview"].is_string()) j.at("overview").get_to(s.overview);
    if (j.contains("air_date") && j["air_date"].is_string()) j.at("air_date").get_to(s.air_date);
}

struct EpisodeItem {
    std::string guid;
    std::string title;
    int episode_number = 0;
    int season_number = 0;
    int runtime = 0;
    int64_t duration = 0;
    std::string still_path;
    std::string poster;
    int watched = 0;
    int64_t watched_ts = 0;
    std::string overview;
    std::string air_date;
};

inline void from_json(const nlohmann::json& j, EpisodeItem& ep) {
    if (j.contains("guid") && j["guid"].is_string()) j.at("guid").get_to(ep.guid);
    if (j.contains("title") && j["title"].is_string()) j.at("title").get_to(ep.title);
    if (j.contains("episode_number") && j["episode_number"].is_number()) j.at("episode_number").get_to(ep.episode_number);
    if (j.contains("season_number") && j["season_number"].is_number()) j.at("season_number").get_to(ep.season_number);
    if (j.contains("runtime") && j["runtime"].is_number()) j.at("runtime").get_to(ep.runtime);
    if (j.contains("duration") && j["duration"].is_number()) j.at("duration").get_to(ep.duration);
    if (j.contains("still_path") && j["still_path"].is_string()) j.at("still_path").get_to(ep.still_path);
    if (j.contains("poster") && j["poster"].is_string()) j.at("poster").get_to(ep.poster);
    if (j.contains("watched") && j["watched"].is_number()) j.at("watched").get_to(ep.watched);
    if (j.contains("watched_ts") && j["watched_ts"].is_number()) j.at("watched_ts").get_to(ep.watched_ts);
    // 部分接口返回 ts(播放进度秒数)
    if (ep.watched_ts == 0 && j.contains("ts") && j["ts"].is_number()) j.at("ts").get_to(ep.watched_ts);
    if (j.contains("overview") && j["overview"].is_string()) j.at("overview").get_to(ep.overview);
    if (j.contains("air_date") && j["air_date"].is_string()) j.at("air_date").get_to(ep.air_date);
}

struct PlayListItem {
    std::string guid;
    std::string title;
    std::string type;              // "Episode", "Movie", "Video", "Directory", "TV"
    std::string poster;
    int poster_width = 0;
    int poster_height = 0;
    std::string backdrops;
    std::string parent_backdrops;

    std::string tv_title;
    std::string parent_title;
    std::string parent_guid;
    std::string person_guid;
    std::string ancestor_name;
    std::string ancestor_category;

    int watched = 0;               // 1 = watched, 0 = unwatched
    int64_t ts = 0;                // progress in seconds
    int64_t duration = 0;          // duration in seconds

    int episode_number = 0;
    int season_number = 0;
    int number_of_seasons = 0;
    int number_of_episodes = 0;
    std::string vote_average;
    std::string overview;
    std::string original_title;
    std::string genres;
    int runtime = 0;               // minutes
    int is_favorite = 0;
    int can_play = 1;

    std::string video_guid;
    std::string audio_guid;
    std::string subtitle_guid;
    std::string media_guid;
    std::string air_date;
    std::string release_date;

    bool isFolder() const {
        return type == "Directory" || type == "TV" || type == "Folder" || type == "folder";
    }

    bool isPlayable() const {
        return type == "Movie" || type == "Video" || type == "Episode";
    }

    bool isTV() const {
        return type == "TV" || type == "tv";
    }

    // 演员/人物条目(搜索演员时返回)
    bool isPerson() const {
        return type == "Person" || type == "person";
    }

    // 剧集季目录
    bool isSeason() const {
        return type == "Season" || type == "season";
    }

    // 目录(文件夹)
    bool isDirectory() const {
        return type == "Directory" || type == "Folder" || type == "folder";
    }

    // 直播频道
    bool isLiveChannel() const {
        return type == "LiveChannel" || type == "livechannel";
    }

    // 演员条目对应的 person guid
    std::string getPersonGuid() const {
        return !person_guid.empty() ? person_guid : guid;
    }

    // 是否存在可续播的进度(对齐 FNTV: 进度在 1% ~ 99% 之间才算“继续播放”)
    bool hasResumeProgress() const {
        if (ts <= 0 || duration <= 0) return false;
        double percent = static_cast<double>(ts) / static_cast<double>(duration) * 100.0;
        return percent > 1.0 && percent < 99.0;
    }

    bool isWideArtwork() const {
        return poster_height > 0 && poster_width > poster_height;
    }

    std::string getDisplayTitle() const {
        if (!tv_title.empty()) {
            if (isSeason() && season_number > 0) {
                return tv_title + " 第" + std::to_string(season_number) + "季";
            }
            if (episode_number > 0) {
                return tv_title + " 第" + std::to_string(episode_number) + "集";
            }
            return tv_title;
        }
        if (!title.empty()) return title;
        return !original_title.empty() ? original_title : "";
    }
};

inline void from_json(const nlohmann::json& j, PlayListItem& item) {
    if (j.contains("guid") && j["guid"].is_string()) j.at("guid").get_to(item.guid);
    if (j.contains("title") && j["title"].is_string()) j.at("title").get_to(item.title);
    if (j.contains("type") && j["type"].is_string()) j.at("type").get_to(item.type);
    if (j.contains("poster") && j["poster"].is_string()) j.at("poster").get_to(item.poster);
    if (j.contains("poster_width") && j["poster_width"].is_number()) j.at("poster_width").get_to(item.poster_width);
    if (j.contains("poster_height") && j["poster_height"].is_number()) j.at("poster_height").get_to(item.poster_height);
    if (j.contains("backdrops") && j["backdrops"].is_string()) j.at("backdrops").get_to(item.backdrops);
    if (j.contains("parent_backdrops") && j["parent_backdrops"].is_string()) j.at("parent_backdrops").get_to(item.parent_backdrops);
    if (j.contains("tv_title") && j["tv_title"].is_string()) j.at("tv_title").get_to(item.tv_title);
    if (j.contains("parent_title") && j["parent_title"].is_string()) j.at("parent_title").get_to(item.parent_title);
    if (j.contains("parent_guid") && j["parent_guid"].is_string()) j.at("parent_guid").get_to(item.parent_guid);
    if (j.contains("person_guid") && j["person_guid"].is_string()) j.at("person_guid").get_to(item.person_guid);
    if (j.contains("ancestor_name") && j["ancestor_name"].is_string()) j.at("ancestor_name").get_to(item.ancestor_name);
    if (j.contains("ancestor_category") && j["ancestor_category"].is_string()) j.at("ancestor_category").get_to(item.ancestor_category);
    if (j.contains("watched") && j["watched"].is_number()) j.at("watched").get_to(item.watched);
    if (j.contains("ts") && j["ts"].is_number()) j.at("ts").get_to(item.ts);
    // 媒体库/详情接口用 watched_ts 表示播放进度(秒)
    if (item.ts == 0 && j.contains("watched_ts") && j["watched_ts"].is_number()) j.at("watched_ts").get_to(item.ts);
    if (j.contains("duration") && j["duration"].is_number()) j.at("duration").get_to(item.duration);
    if (j.contains("episode_number") && j["episode_number"].is_number()) j.at("episode_number").get_to(item.episode_number);
    if (j.contains("season_number") && j["season_number"].is_number()) j.at("season_number").get_to(item.season_number);
    if (j.contains("number_of_seasons") && j["number_of_seasons"].is_number()) j.at("number_of_seasons").get_to(item.number_of_seasons);
    if (j.contains("number_of_episodes") && j["number_of_episodes"].is_number()) j.at("number_of_episodes").get_to(item.number_of_episodes);
    if (j.contains("vote_average")) {
        if (j["vote_average"].is_string()) {
            j.at("vote_average").get_to(item.vote_average);
        } else if (j["vote_average"].is_number()) {
            // NAS 有时直接返回数字评分, 统一转成字符串再按一位小数展示
            item.vote_average = std::to_string(j["vote_average"].get<double>());
        }
    }
    if (j.contains("overview") && j["overview"].is_string()) j.at("overview").get_to(item.overview);
    if (j.contains("original_title") && j["original_title"].is_string()) j.at("original_title").get_to(item.original_title);
    if (j.contains("genres") && j["genres"].is_string()) j.at("genres").get_to(item.genres);
    if (j.contains("runtime") && j["runtime"].is_number()) j.at("runtime").get_to(item.runtime);
    if (j.contains("is_favorite") && j["is_favorite"].is_number()) j.at("is_favorite").get_to(item.is_favorite);
    if (j.contains("can_play") && j["can_play"].is_number()) j.at("can_play").get_to(item.can_play);
    if (j.contains("video_guid") && j["video_guid"].is_string()) j.at("video_guid").get_to(item.video_guid);
    if (j.contains("audio_guid") && j["audio_guid"].is_string()) j.at("audio_guid").get_to(item.audio_guid);
    if (j.contains("subtitle_guid") && j["subtitle_guid"].is_string()) j.at("subtitle_guid").get_to(item.subtitle_guid);
    if (j.contains("media_guid") && j["media_guid"].is_string()) j.at("media_guid").get_to(item.media_guid);
    if (j.contains("air_date") && j["air_date"].is_string()) j.at("air_date").get_to(item.air_date);
    if (j.contains("release_date") && j["release_date"].is_string()) j.at("release_date").get_to(item.release_date);
}

struct ItemListResponse {
    std::string mdb_name;
    std::string mdb_category;
    std::string top_dir;
    std::string dir;
    int total = 0;
    std::vector<PlayListItem> list;
};

inline void from_json(const nlohmann::json& j, ItemListResponse& resp) {
    if (j.contains("mdb_name") && j["mdb_name"].is_string()) j.at("mdb_name").get_to(resp.mdb_name);
    if (j.contains("mdb_category") && j["mdb_category"].is_string()) j.at("mdb_category").get_to(resp.mdb_category);
    if (j.contains("top_dir") && j["top_dir"].is_string()) j.at("top_dir").get_to(resp.top_dir);
    if (j.contains("dir") && j["dir"].is_string()) j.at("dir").get_to(resp.dir);
    if (j.contains("total") && j["total"].is_number()) j.at("total").get_to(resp.total);
    if (j.contains("list") && j["list"].is_array()) j.at("list").get_to(resp.list);
}

struct PlayQualityItem {
    int64_t bitrate = 0;
    std::string resolution;        // "4K", "1080P", "720P", "480P" 或 原画
    std::string url;
    bool is_original_quality = false;
    bool is_auto = false;
    bool is_m3u8 = false;
};

inline void from_json(const nlohmann::json& j, PlayQualityItem& q) {
    if (j.contains("bitrate") && j["bitrate"].is_number()) j.at("bitrate").get_to(q.bitrate);
    if (j.contains("resolution") && j["resolution"].is_string()) j.at("resolution").get_to(q.resolution);
    if (j.contains("url") && j["url"].is_string()) j.at("url").get_to(q.url);
    if (j.contains("is_original_quality") && j["is_original_quality"].is_boolean()) j.at("is_original_quality").get_to(q.is_original_quality);
    if (j.contains("is_auto") && j["is_auto"].is_boolean()) j.at("is_auto").get_to(q.is_auto);
    if (j.contains("is_m3u8") && j["is_m3u8"].is_boolean()) j.at("is_m3u8").get_to(q.is_m3u8);
}

struct SubtitleStreamItem {
    std::string guid;
    std::string title;
    std::string language;
    std::string format;
    std::string url;
    int is_external = 0;
    int extra_file = 0;
    int is_default = 0;

    std::string getDisplayTitle() const {
        if (!title.empty() && !language.empty() && title != language) {
            return title + " (" + language + ")";
        }
        if (!title.empty()) return title;
        if (!language.empty()) return language;
        if (!format.empty()) return "字幕 (" + format + ")";
        return "外挂字幕";
    }
};

inline void from_json(const nlohmann::json& j, SubtitleStreamItem& s) {
    if (j.contains("guid") && j["guid"].is_string()) j.at("guid").get_to(s.guid);
    if (j.contains("title") && j["title"].is_string()) j.at("title").get_to(s.title);
    if (j.contains("language") && j["language"].is_string()) j.at("language").get_to(s.language);
    if (j.contains("lang") && j["lang"].is_string() && s.language.empty()) j.at("lang").get_to(s.language);
    if (j.contains("format") && j["format"].is_string()) j.at("format").get_to(s.format);
    if (j.contains("url") && j["url"].is_string()) j.at("url").get_to(s.url);
    if (j.contains("is_external") && j["is_external"].is_number()) j.at("is_external").get_to(s.is_external);
    if (j.contains("is_external") && j["is_external"].is_boolean()) s.is_external = j["is_external"].get<bool>() ? 1 : 0;
    if (j.contains("extra_file") && j["extra_file"].is_number()) j.at("extra_file").get_to(s.extra_file);
    if (j.contains("extra_file") && j["extra_file"].is_boolean()) s.extra_file = j["extra_file"].get<bool>() ? 1 : 0;
    if (j.contains("is_default") && j["is_default"].is_number()) j.at("is_default").get_to(s.is_default);
    if (j.contains("is_default") && j["is_default"].is_boolean()) s.is_default = j["is_default"].get<bool>() ? 1 : 0;
}

struct LiveChannelLine {
    std::string guid;
    std::string path;
    std::string file_name;
    int can_play = 1;
};

inline void from_json(const nlohmann::json& j, LiveChannelLine& c) {
    if (j.contains("guid") && j["guid"].is_string()) j.at("guid").get_to(c.guid);
    if (j.contains("path") && j["path"].is_string()) j.at("path").get_to(c.path);
    if (j.contains("file_name") && j["file_name"].is_string()) j.at("file_name").get_to(c.file_name);
    if (j.contains("can_play") && j["can_play"].is_number()) j.at("can_play").get_to(c.can_play);
}

struct ResetMediaResult {
    std::string result;
    int err_no = 0;
    std::string errmsg;
    int64_t hls_time = 0;
    bool update_m3u8 = false;
};

inline void from_json(const nlohmann::json& j, ResetMediaResult& r) {
    if (j.contains("result") && j["result"].is_string()) j.at("result").get_to(r.result);
    if (j.contains("errno") && j["errno"].is_number()) j.at("errno").get_to(r.err_no);
    if (j.contains("errmsg") && j["errmsg"].is_string()) j.at("errmsg").get_to(r.errmsg);
    if (j.contains("hlsTime") && j["hlsTime"].is_number()) j.at("hlsTime").get_to(r.hls_time);
    if (j.contains("hls_time") && j["hls_time"].is_number() && r.hls_time == 0) j.at("hls_time").get_to(r.hls_time);
    if (j.contains("update_m3u8") && j["update_m3u8"].is_boolean()) j.at("update_m3u8").get_to(r.update_m3u8);
}

struct PlayLinkResponse {
    std::string play_link;
    std::string fallback_play_link;
    std::string item_guid;
    std::string parent_guid;
    // 服务端保存的播放进度(play/info 返回的 item.watched_ts)，用于续播
    int64_t watched_ts = 0;
    int is_watched = 0;
    std::string item_type;
    std::string media_guid;
    std::string video_guid;
    std::string audio_guid;
    std::string subtitle_guid;
    std::string subtitle_link;
    int video_index = 0;
    int audio_index = 0;
    int subtitle_index = 0;
    int hls_time = 0;
    int skip_opening = 0;
    int skip_ending = 0;
    int64_t duration = 0;
    bool is_direct_link = false;
    bool is_transcoding = false;
    bool has_cloud_storage = false;
    int cloud_storage_type = 0;
    std::string active_resolution;
    int64_t bitrate = 0;
    std::string direct_link_url;
    std::string nas_proxy_link;
    std::vector<std::string> play_headers;
    std::vector<PlayQualityItem> qualities;
    std::vector<SubtitleStreamItem> subtitle_streams;
    std::vector<LiveChannelLine> live_channels;
};

inline void from_json(const nlohmann::json& j, PlayLinkResponse& r) {
    if (j.contains("play_link") && j["play_link"].is_string()) j.at("play_link").get_to(r.play_link);
    if (j.contains("media_guid") && j["media_guid"].is_string()) j.at("media_guid").get_to(r.media_guid);
    if (j.contains("video_guid") && j["video_guid"].is_string()) j.at("video_guid").get_to(r.video_guid);
    if (j.contains("audio_guid") && j["audio_guid"].is_string()) j.at("audio_guid").get_to(r.audio_guid);
    if (j.contains("subtitle_guid") && j["subtitle_guid"].is_string()) j.at("subtitle_guid").get_to(r.subtitle_guid);
    if (j.contains("subtitle_link") && j["subtitle_link"].is_string()) j.at("subtitle_link").get_to(r.subtitle_link);
    if (j.contains("video_index") && j["video_index"].is_number()) j.at("video_index").get_to(r.video_index);
    if (j.contains("audio_index") && j["audio_index"].is_number()) j.at("audio_index").get_to(r.audio_index);
    if (j.contains("subtitle_index") && j["subtitle_index"].is_number()) j.at("subtitle_index").get_to(r.subtitle_index);
    if (j.contains("hls_time") && j["hls_time"].is_number()) j.at("hls_time").get_to(r.hls_time);
}

struct UserInfo {
    std::string id;
    std::string username;
    std::string nickname;
    std::string avatar;
};
inline void from_json(const nlohmann::json& j, UserInfo& u) {
    if (j.contains("id") && j["id"].is_string()) j.at("id").get_to(u.id);
    if (j.contains("username") && j["username"].is_string()) j.at("username").get_to(u.username);
    if (j.contains("nickname") && j["nickname"].is_string()) j.at("nickname").get_to(u.nickname);
    if (j.contains("avatar") && j["avatar"].is_string()) j.at("avatar").get_to(u.avatar);
}

struct FilterTagItem {
    int id = 0;
    std::string name;
};
inline void from_json(const nlohmann::json& j, FilterTagItem& t) {
    if (j.contains("id") && j["id"].is_number()) j.at("id").get_to(t.id);
    if (j.contains("name") && j["name"].is_string()) j.at("name").get_to(t.name);
}

struct SearchSubtitleItem {
    std::string filename;
    int64_t download = 0;
    std::string source_id;
    std::string source;
    std::string trim_id;
    std::string format;
    std::string type;
};
inline void from_json(const nlohmann::json& j, SearchSubtitleItem& s) {
    if (j.contains("filename") && j["filename"].is_string()) j.at("filename").get_to(s.filename);
    if (j.contains("download") && j["download"].is_number()) j.at("download").get_to(s.download);
    if (j.contains("source_id") && j["source_id"].is_string()) j.at("source_id").get_to(s.source_id);
    if (j.contains("source") && j["source"].is_string()) j.at("source").get_to(s.source);
    if (j.contains("trim_id") && j["trim_id"].is_string()) j.at("trim_id").get_to(s.trim_id);
    if (j.contains("format") && j["format"].is_string()) j.at("format").get_to(s.format);
    if (j.contains("type") && j["type"].is_string()) j.at("type").get_to(s.type);
}

struct FilterTagList {
    std::vector<std::string> decades;
    std::vector<int> genres;
    std::vector<std::string> locate;
    std::vector<std::string> resolutions;
    std::vector<std::string> audio_type;
    std::vector<std::string> color_range;
};
inline void from_json(const nlohmann::json& j, FilterTagList& f) {
    auto readStrArr = [&](const char* key, std::vector<std::string>& out) {
        if (j.contains(key) && j[key].is_array()) {
            for (const auto& el : j[key]) {
                if (el.is_string()) out.push_back(el.get<std::string>());
                else if (el.is_number_integer()) out.push_back(std::to_string(el.get<int64_t>()));
            }
        }
    };
    readStrArr("decades", f.decades);
    if (j.contains("genres") && j["genres"].is_array()) {
        for (const auto& el : j["genres"]) {
            if (el.is_number_integer()) f.genres.push_back(el.get<int>());
            else if (el.is_string()) {
                try { f.genres.push_back(std::stoi(el.get<std::string>())); } catch (...) {}
            }
        }
    }
    readStrArr("locate", f.locate);
    readStrArr("resolutions", f.resolutions);
    readStrArr("audio_type", f.audio_type);
    readStrArr("color_range", f.color_range);
}

struct MediaGenreItem {
    int id = 0;
    std::string value;
};
inline void from_json(const nlohmann::json& j, MediaGenreItem& g) {
    if (j.contains("id")) {
        if (j["id"].is_number_integer()) g.id = j["id"].get<int>();
        else if (j["id"].is_string()) {
            try { g.id = std::stoi(j["id"].get<std::string>()); } catch (...) {}
        }
    }
    if (j.contains("value") && j["value"].is_string()) g.value = j["value"].get<std::string>();
    else if (j.contains("name") && j["name"].is_string()) g.value = j["name"].get<std::string>();
}

struct MediaCountryItem {
    std::string key;
    std::string value;
};
inline void from_json(const nlohmann::json& j, MediaCountryItem& c) {
    if (j.contains("key") && j["key"].is_string()) c.key = j["key"].get<std::string>();
    else if (j.contains("code") && j["code"].is_string()) c.key = j["code"].get<std::string>();
    if (j.contains("value") && j["value"].is_string()) c.value = j["value"].get<std::string>();
    else if (j.contains("name") && j["name"].is_string()) c.value = j["name"].get<std::string>();
}

struct ItemFilterOptions {
    std::string sort_column = "create_time";  // create_time, air_date, vote_average, title
    std::string sort_type = "DESC";           // DESC, ASC
    int genres = 0;                           // 0 = all
    std::string locate;                       // "" = all
    std::string decade;                       // "" = all
    std::string resolution;                   // "" = all
    std::string watched;                      // "", "0", "1"
    std::string type;                         // "", "Movie", "TV", "LiveChannel", "Video"
};

struct SysClassifyConfig {
    std::string server_name;
    std::string server_guid;
    std::string bg_all;
    std::string bg_movie;
    std::string bg_tv;
    std::string bg_others;
};

inline void from_json(const nlohmann::json& j, SysClassifyConfig& c) {
    if (j.contains("server_name") && j["server_name"].is_string()) j.at("server_name").get_to(c.server_name);
    if (j.contains("server_guid") && j["server_guid"].is_string()) j.at("server_guid").get_to(c.server_guid);
    if (j.contains("DefaultImg") && j["DefaultImg"].is_object()) {
        const auto& img = j["DefaultImg"];
        if (img.contains("bg_all") && img["bg_all"].is_string()) img.at("bg_all").get_to(c.bg_all);
        if (img.contains("bg_movie") && img["bg_movie"].is_string()) img.at("bg_movie").get_to(c.bg_movie);
        if (img.contains("bg_tv") && img["bg_tv"].is_string()) img.at("bg_tv").get_to(c.bg_tv);
        if (img.contains("bg_others") && img["bg_others"].is_string()) img.at("bg_others").get_to(c.bg_others);
    }
}

struct MediaDbSum {
    int64_t all = 0;
    int64_t movie = 0;
    int64_t tv = 0;
    int64_t video = 0;
};

inline void from_json(const nlohmann::json& j, MediaDbSum& s) {
    if (!j.is_object()) return;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!it.value().is_number()) continue;
        int64_t val = it.value().get<int64_t>();
        std::string k = it.key();
        for (char& ch : k) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (k == "all" || k == "total") s.all = val;
        else if (k == "movie" || k == "movies") s.movie = val;
        else if (k == "tv" || k == "series") s.tv = val;
        else if (k == "video" || k == "others" || k == "other") s.video = val;
    }
    if (s.all == 0 && (s.movie > 0 || s.tv > 0 || s.video > 0)) {
        s.all = s.movie + s.tv + s.video;
    }
}

} // namespace fnos
