#pragma once

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include "api/fnos/types.hpp"

namespace fnos {

using OnError = std::function<void(const std::string& err)>;

class FnosClient {
public:
    static FnosClient& instance();

    void setBaseUrl(const std::string& url);
    const std::string& getBaseUrl() const { return baseUrl; }

    void setToken(const std::string& token);
    const std::string& getToken() const { return token; }

    void setAccessCode(const std::string& code);
    const std::string& getAccessCode() const { return accessCode; }

    bool isLoggedIn() const { return !token.empty(); }

    /// 生成封面海报 URL（默认拼接 ?w=300 缩放参数降低 Switch 内存占用）
    std::string getPosterUrl(const std::string& posterPath, int width = 300) const;

    /// 生成图片请求所需的鉴权头（仅对当前飞牛服务器 URL 生效）
    std::vector<std::string> getImageHeaders(const std::string& url) const;

    /// 账号密码登录
    void login(const std::string& username, const std::string& password,
               std::function<void(const LoginResponseData& data)> success,
               OnError error);

    /// 生成电视扫码登录二维码验证码
    void generateLoginCode(std::function<void(const LoginCodeResponse& resp)> success,
                           OnError error);

    /// 轮询或检查扫码登录状态
    void checkLoginCode(const std::string& code,
                        std::function<void(const LoginResponseData& data)> success,
                        OnError error);

    /// 获取当前登录用户信息
    void getUserInfo(std::function<void(const UserInfo& user)> success,
                     OnError error);

    /// 校验当前 Token / 登录状态 (/v/api/v1/user/status/check)
    void checkLoginStatus(std::function<void(bool valid)> success,
                          OnError error);

    /// 获取云端用户偏好设置
    void getUserData(const std::string& key,
                     std::function<void(const std::string& value)> success,
                     OnError error);

    /// 保存云端用户偏好设置
    void setUserData(const std::string& key, const std::string& value,
                     std::function<void()> success,
                     OnError error);

    /// 退出登录
    void logout(std::function<void()> success, OnError error);

    /// 获取媒体库列表（电影、剧集、动漫等分类）
    void getMediaDbList(std::function<void(const std::vector<MediaDbItem>& items)> success,
                        OnError error);

    /// 获取系统分类配置与默认封面 (/v/api/v1/sys/config)
    void getSysConfig(std::function<void(const SysClassifyConfig& config)> success,
                      OnError error);

    /// 获取媒体库各分类数量统计 (/v/api/v1/mediadb/sum)
    void getMediaDbSum(std::function<void(const MediaDbSum& sum)> success,
                       OnError error);

    /// 获取继续观看 / 历史播放记录列表
    void getContinueWatchList(std::function<void(const std::vector<PlayListItem>& items)> success,
                              OnError error);

    /// 获取媒体列表（海报墙）
    void getItemList(const std::string& ancestorGuid, int page, int pageSize,
                     std::function<void(const ItemListResponse& resp)> success,
                     OnError error);

    /// 获取单项详情
    void getItem(const std::string& guid,
                 std::function<void(const PlayListItem& item)> success,
                 OnError error);

    /// 获取剧集的单集列表
    void getEpisodeList(const std::string& seriesId,
                        std::function<void(const std::vector<EpisodeItem>& episodes)> success,
                        OnError error);

    /// 获取剧集的季列表
    void getSeasonList(const std::string& seriesId,
                       std::function<void(const std::vector<SeasonItem>& seasons)> success,
                       OnError error);

    /// 获取演职人员列表
    void getActorList(const std::string& guid,
                      std::function<void(const std::vector<ActorItem>& actors)> success,
                      OnError error);

    /// 获取演职员详情
    void getActorDetail(const std::string& personGuid,
                        std::function<void(const ActorDetail& detail)> success,
                        OnError error);

    /// 获取演职员参演作品列表
    void getActorMediaList(const std::string& personGuid, int page, int pageSize,
                           std::function<void(const ItemListResponse& resp)> success,
                           OnError error);

    /// 获取播放直链（Direct Play 串流及字幕信息）
    void getPlayLink(const std::string& guid,
                     std::function<void(const PlayLinkResponse& playLink)> success,
                     OnError error,
                     const std::string& preferredResolution = "Origin");

    /// 获取视频画质/清晰度列表（原画、1080P、720P等）
    void getPlayQualityList(const std::string& guid, const std::string& mediaGuid,
                            std::function<void(const std::vector<PlayQualityItem>& qualities)> success,
                            OnError error);
    void getPlayQualityList(const std::string& guid,
                            std::function<void(const std::vector<PlayQualityItem>& qualities)> success,
                            OnError error) {
        getPlayQualityList(guid, "", success, error);
    }
    /// 请求 NAS 按指定清晰度转码播放（对齐 fnTV Android /v/api/v1/play/play + resolution/bitrate）
    /// resolution 传 "720P" / "1080P" / "480P" 等，由飞牛 NAS 负责转码并返回新的播放地址
    void requestTranscode(const std::string& mediaGuid,
                          const std::string& videoGuid,
                          const std::string& audioGuid,
                          const std::string& subtitleGuid,
                          const std::string& resolution,
                          int64_t bitrate,
                          int64_t startTimestamp,
                          std::function<void(const PlayLinkResponse& playLink)> success,
                          OnError error);

    /// 退出转码会话 (/v/api/v1/media/p req="media.quit")
    void mediaQuit(const std::string& playLink,
                   std::function<void()> success = nullptr,
                   OnError error = nullptr);

    /// 转码模式下切换音轨 (/v/api/v1/media/p req="media.resetAudio")
    void mediaResetAudio(const std::string& playLink,
                         int audioIndex,
                         const std::string& audioEncoder,
                         int64_t startTimestamp,
                         std::function<void(const ResetMediaResult& res)> success,
                         OnError error);

    /// 转码模式下切换字幕 (/v/api/v1/media/p req="media.resetSubtitle")
    void mediaResetSubtitle(const std::string& playLink,
                            int subtitleIndex,
                            int64_t startTimestamp,
                            std::function<void(const ResetMediaResult& res)> success,
                            OnError error);

    /// 播放进度记录与同步
    void recordPlayStatus(const std::string& guid, int64_t ts, int64_t duration, int watched,
                          std::function<void()> success,
                          OnError error,
                          const std::string& mediaGuid = "",
                          const std::string& videoGuid = "",
                          const std::string& audioGuid = "",
                          const std::string& subtitleGuid = "",
                          const std::string& userGuid = "",
                          const std::string& playLink = "",
                          const std::string& resolution = "Origin",
                          int64_t bitrate = 0);

    /// 从继续观看中移除播放记录
    void removePlayRecord(const std::string& guid,
                          std::function<void()> success,
                          OnError error);

    /// 设置跳过片头/片尾配置（/v/api/v1/play/setConfigByItem）
    void setPlayConfig(const std::string& guid, int skipOpening, int skipEnding,
                       std::function<void()> success,
                       OnError error);

    /// 标记已看/未看
    void markWatched(const std::string& guid, bool watched,
                     std::function<void()> success,
                     OnError error);

    /// 收藏 / 取消收藏
    void toggleFavorite(const std::string& guid, bool isFavorite,
                        std::function<void()> success,
                        OnError error);

    /// 获取收藏列表
    void getFavoriteList(int page, int pageSize,
                         std::function<void(const std::vector<PlayListItem>& items)> success,
                         OnError error) {
        getFavoriteList(page, pageSize, "", success, error);
    }
    void getFavoriteList(int page, int pageSize, const std::string& type,
                         std::function<void(const std::vector<PlayListItem>& items)> success,
                         OnError error);

    /// 获取媒体流编码与封装摘要信息
    void getStreamInfo(const std::string& guid,
                       std::function<void(const StreamInfoSummary& summary)> success,
                       OnError error);

    /// 获取已授权的 NAS 目录列表
    void getAuthDirs(std::function<void(const std::vector<AuthDirItem>& dirs)> success,
                     OnError error);

    /// 浏览指定 NAS 目录内容
    void browseServerPath(const std::string& dirPath,
                          std::function<void(const std::vector<AuthDirItem>& items)> success,
                          OnError error);

    /// 挂载 NAS 本地字幕文件到当前媒体
    void markSubtitle(const std::string& mediaGuid, const std::string& filepath,
                      std::function<void(const SubtitleStreamItem& stream)> success,
                      OnError error);

    /// 带正确 Authx 鉴权下载字幕到本地缓存文件
    void fetchSubtitleToLocal(const std::string& subUrl, const std::string& savePath,
                              std::function<void(const std::string& localPath)> success,
                              OnError error);

    /// 搜索媒体
    void search(const std::string& query,
                std::function<void(const std::vector<PlayListItem>& results)> success,
                OnError error);

    /// 在线搜索字幕
    void searchSubtitles(const std::string& mediaGuid, const std::string& lan,
                         std::function<void(const std::vector<SearchSubtitleItem>& subtitles)> success,
                         OnError error);

    /// 下载在线字幕到服务端并获取字幕流信息（含下载 URL）
    void downloadSubtitle(const std::string& mediaGuid, const std::string& trimId, int syncDownload,
                          std::function<void(const SubtitleStreamItem& stream)> success,
                          OnError error);

    /// 删除已挂载的外挂字幕 (/v/api/v1/subtitle/del)
    void deleteSubtitle(const std::string& subtitleGuid, const std::string& label,
                        std::function<void()> success,
                        OnError error);

    /// 获取媒体库筛选标签列表
    void getFilterTags(const std::string& ancestorGuid,
                       std::function<void(const FilterTagList& tags)> success,
                       OnError error);

    /// 获取类型字典（/v/api/v1/tag/genres）
    void getGenres(const std::string& lan,
                   std::function<void(const std::vector<MediaGenreItem>& genres)> success,
                   OnError error);

    /// 获取国家/地区字典（/v/api/v1/tag/iso3166）
    void getCountries(const std::string& lan,
                      std::function<void(const std::vector<MediaCountryItem>& countries)> success,
                      OnError error);

    /// 按多维筛选条件获取媒体列表
    void getItemListWithFilter(const std::string& ancestorGuid, int page, int pageSize,
                               const ItemFilterOptions& filter,
                               std::function<void(const ItemListResponse& resp)> success,
                               OnError error);

    struct FnResolveResult {
        bool success = false;
        bool isLan = false;
        std::string lanUrl;
        std::string tunnelUrl;
        std::string chosenUrl;
        std::string errorMsg;
    };

    enum class ConnectionMode {
        UNKNOWN,
        LAN,
        RELAY,
    };

    /// 判断 URL 是否属于局域网/本地直连地址
    static bool isLanUrl(const std::string& url);

    /// 记录 FN ID 解析所得的直连/中继状态
    void recordResolvedMode(const std::string& url, bool isLan);

    /// 获取当前连接的网络模式（局域网 / 中继）
    ConnectionMode getConnectionMode() const { return connectionMode; }
    bool isLanConnection() const { return connectionMode == ConnectionMode::LAN; }

    /// 通过飞牛中继解析 FN ID 为局域网直连或远程隧道地址
    /// netPriority: -1=读取配置, 0=自动择优, 1=直连优先, 2=FN Connect 中继优先
    static FnResolveResult resolveFnId(const std::string& fnId, int netPriority = -1);

    /// 校验输入是否是纯 FN ID (3-32位字母数字/连字符，不含点和冒号)
    static bool isFnId(const std::string& input);

    /// 构建飞牛影视 API 鉴权 Authx 签名
    static std::string genAuthx(const std::string& path, const std::string& body);

    /// 随机 6 位数字 Nonce
    static std::string generateNonce();

private:
    FnosClient() = default;

    std::string baseUrl;
    std::string token;
    std::string accessCode;
    ConnectionMode connectionMode = ConnectionMode::UNKNOWN;
    std::string resolvedModeUrl;
    ConnectionMode resolvedMode = ConnectionMode::UNKNOWN;

    std::vector<std::string> buildHeaders(const std::string& path, const std::string& body) const;
};

} // namespace fnos
