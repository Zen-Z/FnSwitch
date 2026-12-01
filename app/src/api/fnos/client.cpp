#include "api/fnos/client.hpp"
#include "api/fnos/md5.hpp"
#include "api/http.hpp"
#include "utils/config.hpp"
#include <borealis/core/logger.hpp>
#include <borealis/core/thread.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <curl/curl.h>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace fnos {

static const std::string API_KEY = "NDzZTVxnRKP8Z0jXg1VAMonaG8akvh";
static const std::string API_SECRET = "16CCEB3D-AB42-077D-36A1-F355324E4237";

FnosClient& FnosClient::instance() {
    static FnosClient sInstance;
    return sInstance;
}

void FnosClient::setBaseUrl(const std::string& url) {
    baseUrl = url;
    while (!baseUrl.empty() && baseUrl.back() == '/') {
        baseUrl.pop_back();
    }
    if (baseUrl.empty()) {
        connectionMode = ConnectionMode::UNKNOWN;
    } else if (!resolvedModeUrl.empty() && baseUrl == resolvedModeUrl) {
        connectionMode = resolvedMode;
    } else {
        connectionMode = isLanUrl(baseUrl) ? ConnectionMode::LAN : ConnectionMode::RELAY;
    }
}

void FnosClient::recordResolvedMode(const std::string& url, bool isLan) {
    resolvedModeUrl = url;
    while (!resolvedModeUrl.empty() && resolvedModeUrl.back() == '/') {
        resolvedModeUrl.pop_back();
    }
    resolvedMode = isLan ? ConnectionMode::LAN : ConnectionMode::RELAY;
    if (baseUrl == resolvedModeUrl) {
        connectionMode = resolvedMode;
    }
}

bool FnosClient::isLanUrl(const std::string& url) {
    if (url.empty()) return false;
    std::string host = url;
    auto schemePos = host.find("://");
    if (schemePos != std::string::npos) {
        host = host.substr(schemePos + 3);
    }
    auto slashPos = host.find('/');
    if (slashPos != std::string::npos) {
        host = host.substr(0, slashPos);
    }
    auto atPos = host.rfind('@');
    if (atPos != std::string::npos) {
        host = host.substr(atPos + 1);
    }
    if (!host.empty() && host.front() == '[') {
        auto endBracket = host.find(']');
        if (endBracket != std::string::npos) {
            host = host.substr(1, endBracket - 1);
        }
    } else {
        auto colonPos = host.find(':');
        if (colonPos != std::string::npos) {
            host = host.substr(0, colonPos);
        }
    }
    std::transform(host.begin(), host.end(), host.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (host == "localhost" || host == "::1") return true;
    if (host.size() >= 6 && host.compare(host.size() - 6, 6, ".local") == 0) return true;
    if (host.rfind("fe80:", 0) == 0 || host.rfind("fc", 0) == 0 || host.rfind("fd", 0) == 0) return true;

    unsigned int a = 0, b = 0, c = 0, d = 0;
    char extra = '\0';
    if (std::sscanf(host.c_str(), "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) == 4 &&
        a <= 255 && b <= 255 && c <= 255 && d <= 255) {
        if (a == 10 || a == 127) return true;
        if (a == 192 && b == 168) return true;
        if (a == 172 && b >= 16 && b <= 31) return true;
        return false;
    }
    return false;
}

void FnosClient::setToken(const std::string& tok) {
    token = tok;
}

void FnosClient::setAccessCode(const std::string& code) {
    accessCode = code;
}

std::string FnosClient::generateNonce() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_int_distribution<int> dis(100000, 999999);
    return std::to_string(dis(gen));
}

static std::string generateUuidV4() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<int> dist(0, 15);
    static const char* hex = "0123456789abcdef";
    std::string uuid(36, ' ');
    for (int i = 0; i < 36; ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            uuid[i] = '-';
        } else if (i == 14) {
            uuid[i] = '4';
        } else if (i == 19) {
            uuid[i] = hex[(dist(gen) & 0x3) | 0x8];
        } else {
            uuid[i] = hex[dist(gen)];
        }
    }
    return uuid;
}

static std::string normalizeQuery(const std::string& query) {
    if (query.empty()) return "";
    if (query.find('&') == std::string::npos) {
        return query;
    }
    std::vector<std::pair<std::string, std::string>> params;
    std::stringstream ss(query);
    std::string item;
    while (std::getline(ss, item, '&')) {
        if (item.empty()) continue;
        size_t eq = item.find('=');
        if (eq != std::string::npos) {
            params.emplace_back(item.substr(0, eq), item.substr(eq + 1));
        } else {
            params.emplace_back(item, "");
        }
    }
    std::sort(params.begin(), params.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });
    std::string result;
    for (size_t i = 0; i < params.size(); ++i) {
        if (i > 0) result += "&";
        result += params[i].first + "=" + params[i].second;
    }
    return result;
}

std::string FnosClient::genAuthx(const std::string& path, const std::string& body) {
    std::string nonce = generateNonce();
    auto now = std::chrono::system_clock::now();
    int64_t timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();

    std::string cleanPath = path;
    std::string paramContent = body;
    size_t qPos = path.find('?');
    if (qPos != std::string::npos) {
        cleanPath = path.substr(0, qPos);
        if (paramContent.empty()) {
            paramContent = normalizeQuery(path.substr(qPos + 1));
        }
    }

    std::string dataMd5 = MD5::hash(paramContent);
    std::string signRaw = API_KEY + "_" + cleanPath + "_" + nonce + "_" + std::to_string(timestamp) + "_" + dataMd5 + "_" + API_SECRET;
    std::string sign = MD5::hash(signRaw);

    return "nonce=" + nonce + "&timestamp=" + std::to_string(timestamp) + "&sign=" + sign;
}

bool FnosClient::isFnId(const std::string& input) {
    if (input.empty()) return false;
    if (input.rfind("http://", 0) == 0 || input.rfind("https://", 0) == 0) return false;
    if (input.find('.') != std::string::npos || input.find(':') != std::string::npos || input.find('/') != std::string::npos) return false;
    if (input.length() < 3 || input.length() > 32) return false;
    for (char c : input) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-') return false;
    }
    return true;
}

FnosClient::FnResolveResult FnosClient::resolveFnId(const std::string& fnId, int netPriority) {
    FnResolveResult res;
    if (fnId.empty()) {
        res.errorMsg = "FN ID 不能为空";
        return res;
    }

    try {
        // 1. 获取秒级时间戳与计算 clientSign
        auto now = std::chrono::system_clock::now();
        int64_t ts = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
        std::string rawClientSign = std::to_string(ts) + "3812f004-ae47-476b-9a8d-b9f4ab164d0c" + fnId + std::to_string(ts) + "trimcon-service";
        std::string clientSign = MD5::hash(rawClientSign);

        // 2. 构造请求体 JSON
        nlohmann::json bodyJson = {
            {"fnId", fnId},
            {"clientSign", clientSign},
            {"timestamp", ts}
        };
        std::string body = bodyJson.dump();

        // 3. 计算 Authx 签名 (fnos.net 中继密钥为 zIGtkc3dqZnJpd29qZXJqa2w7c)
        std::string nonce = generateNonce();
        int64_t msTs = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        std::string path = "/api/v1/fn/con";
        std::string relayApiKey = "zIGtkc3dqZnJpd29qZXJqa2w7c";
        std::string bodyMd5 = MD5::hash(body);
        std::string authxSignRaw = API_KEY + "_" + path + "_" + nonce + "_" + std::to_string(msTs) + "_" + bodyMd5 + "_" + relayApiKey;
        std::string authxSign = MD5::hash(authxSignRaw);
        std::string authxHeader = "nonce=" + nonce + "&timestamp=" + std::to_string(msTs) + "&sign=" + authxSign;

        // 4. 发起中继解析请求
        HTTP::Header headers = {
            "Content-Type: application/json",
            "User-Agent: okhttp/4.9.0",
            "authx: " + authxHeader,
            "Authx: " + authxHeader
        };
        brls::Logger::info("FnosClient::resolveFnId: resolving FN ID via fnos.net...");
        std::string resp = HTTP::post("https://fnos.net/api/v1/fn/con", body, headers, HTTP::Timeout{15000});
        if (resp.empty()) {
            res.errorMsg = "连接飞牛中继服务器无响应";
            return res;
        }

        nlohmann::json j = nlohmann::json::parse(resp);
        if (j.value("code", -1) != 0) {
            res.errorMsg = j.value("msg", "解析 FN ID 失败");
            brls::Logger::error("FnosClient::resolveFnId failed: {}", res.errorMsg);
            return res;
        }

        auto data = j["data"];
        int httpPort = 5666;
        int httpsPort = 5667;
        if (data.contains("port") && data["port"].is_object()) {
            httpPort = data["port"].value("httpPort", 5666);
            httpsPort = data["port"].value("httpsPort", 5667);
        }

        std::vector<std::string> directUrls;
        if (data.contains("ipv4") && data["ipv4"].is_array() && !data["ipv4"].empty()) {
            for (const auto& ipItem : data["ipv4"]) {
                if (ipItem.is_string()) {
                    std::string ip = ipItem.get<std::string>();
                    if (!ip.empty()) {
                        directUrls.push_back("http://" + ip + ":" + std::to_string(httpPort));
                    }
                }
            }
            if (!directUrls.empty()) {
                res.lanUrl = directUrls.front();
            }
        }

        if (data.contains("fn") && data["fn"].is_array() && !data["fn"].empty()) {
            std::string fnHost = data["fn"][0].get<std::string>();
            res.tunnelUrl = "https://" + fnHost;
        }

        int effectivePriority = (netPriority >= 0) ? netPriority : AppConfig::instance().getItem(AppConfig::FN_NET_PRIORITY, 0);
        brls::Logger::info("FnosClient::resolveFnId: LAN: '{}', Tunnel: '{}', priority: {}",
                           res.lanUrl, res.tunnelUrl, effectivePriority);

        auto probeDirectUrls = [&]() -> bool {
            for (const auto& candidate : directUrls) {
                try {
                    brls::Logger::info("FnosClient::resolveFnId: probing direct address '{}'...", candidate);
                    std::string pingResp = HTTP::get(candidate + "/v/api/v1/sys/version", HTTP::Timeout{3000});
                    if (!pingResp.empty() && pingResp.find("version") != std::string::npos) {
                        res.chosenUrl = candidate;
                        brls::Logger::info("FnosClient::resolveFnId: direct probe succeeded! Selected '{}'.", candidate);
                        return true;
                    }
                } catch (const std::exception& e) {
                    brls::Logger::warning("FnosClient::resolveFnId: direct '{}' unreachable ({}).", candidate, e.what());
                } catch (...) {
                    brls::Logger::warning("FnosClient::resolveFnId: direct '{}' unreachable.", candidate);
                }
            }
            return false;
        };

        // 5. 根据 FN 网络策略选择连接方式
        // 0 = 自动择优 (局域网/直连探测优先, 失败降级中继)
        // 1 = 直连优先 (优先尝试所有直连 IP, 失败再降级中继)
        // 2 = FN Connect 中继优先 (直接走中继隧道, 无中继地址时才探测直连)
        if (effectivePriority == 2) {
            if (!res.tunnelUrl.empty()) {
                res.chosenUrl = res.tunnelUrl;
                res.isLan = false;
                brls::Logger::info("FnosClient::resolveFnId: FN Connect relay priority selected: '{}'", res.chosenUrl);
            } else {
                res.isLan = probeDirectUrls();
            }
        } else {
            bool directReachable = probeDirectUrls();
            if (directReachable) {
                res.isLan = true;
            } else {
                if (!res.tunnelUrl.empty()) {
                    res.chosenUrl = res.tunnelUrl;
                    res.isLan = false;
                    brls::Logger::info("FnosClient::resolveFnId: relay tunnel fallback selected: '{}'", res.chosenUrl);
                } else if (effectivePriority == 1 && !res.lanUrl.empty()) {
                    res.chosenUrl = res.lanUrl;
                    res.isLan = isLanUrl(res.chosenUrl);
                    brls::Logger::info("FnosClient::resolveFnId: direct priority fallback to '{}'", res.chosenUrl);
                }
            }
        }

        if (res.chosenUrl.empty()) {
            res.errorMsg = "解析成功但未获得可连接的服务器地址";
            return res;
        }

        FnosClient::instance().recordResolvedMode(res.chosenUrl, res.isLan);
        res.success = true;
        return res;
    } catch (const std::exception& e) {
        brls::Logger::error("FnosClient::resolveFnId exception: {}", e.what());
        res.errorMsg = e.what();
        return res;
    }
}

std::vector<std::string> FnosClient::buildHeaders(const std::string& path, const std::string& body) const {
    std::vector<std::string> headers = {
        "Content-Type: application/json",
        "Authx: " + genAuthx(path, body),
        "Cookie: mode=relay",
        "x-trim-client: web",
        "x-trim-client-version: 608"
    };
    if (!token.empty()) {
        headers.push_back("Authorization: " + token);
    }
    if (!accessCode.empty()) {
        headers.push_back("x-access-code: " + accessCode);
    }
    return headers;
}

std::string FnosClient::getPosterUrl(const std::string& posterPath, int width) const {
    if (posterPath.empty()) return "";
    if (posterPath.rfind("http://", 0) == 0 || posterPath.rfind("https://", 0) == 0) {
        return posterPath;
    }
    std::string path = posterPath;
    if (path.front() != '/') {
        path = "/" + path;
    }
    std::string url;
    if (path.rfind("/v/api/v1/sys/img", 0) == 0) {
        url = baseUrl + path;
    } else {
        url = baseUrl + "/v/api/v1/sys/img" + path;
    }
    if (width > 0) {
        url += (url.find('?') != std::string::npos ? "&w=" : "?w=") + std::to_string(width);
    }
    return url;
}

std::vector<std::string> FnosClient::getImageHeaders(const std::string& url) const {
    if (url.empty() || baseUrl.empty() || url.rfind(baseUrl, 0) != 0) {
        return {};
    }
    std::string path = url.substr(baseUrl.size());
    std::vector<std::string> headers = {
        "Authx: " + genAuthx(path, ""),
        "Cookie: mode=relay",
        "x-trim-client: web",
        "x-trim-client-version: 608"
    };
    if (!token.empty()) {
        headers.push_back("Authorization: " + token);
    }
    if (!accessCode.empty()) {
        headers.push_back("x-access-code: " + accessCode);
    }
    return headers;
}

void FnosClient::login(const std::string& username, const std::string& password,
                       std::function<void(const LoginResponseData& data)> success,
                       OnError error) {
    // 优先使用 v2 登录接口 (/v/api/v2/user/loginByPassword)，失败时自动兼容回退 v1 (/v/api/v1/login)
    std::string pathV2 = "/v/api/v2/user/loginByPassword";
    nlohmann::json bodyV2 = {
        {"username", username},
        {"password", password}
    };
    std::string bodyV2Str = bodyV2.dump();
    std::string urlV2 = baseUrl + pathV2;
    auto headersV2 = buildHeaders(pathV2, bodyV2Str);

    std::string pathV1 = "/v/api/v1/login";
    nlohmann::json bodyV1 = {
        {"app_name", "trimemedia-web"},
        {"username", username},
        {"password", password},
        {"nonce", generateNonce()}
    };
    std::string bodyV1Str = bodyV1.dump();
    std::string urlV1 = baseUrl + pathV1;
    auto headersV1 = buildHeaders(pathV1, bodyV1Str);

    brls::async([this, urlV2, bodyV2Str, headersV2, urlV1, bodyV1Str, headersV1, success, error]() {
        try {
            auto tryParse = [this](const std::string& resp, LoginResponseData& outData, std::string& outMsg) -> bool {
                if (resp.empty()) return false;
                nlohmann::json j = nlohmann::json::parse(resp);
                ApiResponse<LoginResponseData> apiResp = j.get<ApiResponse<LoginResponseData>>();
                if (apiResp.isSuccess() && !apiResp.data.token.empty()) {
                    outData = apiResp.data;
                    return true;
                }
                outMsg = apiResp.msg.empty() ? ("Login error code " + std::to_string(apiResp.code)) : apiResp.msg;
                return false;
            };

            LoginResponseData loginData;
            std::string errMsg;
            std::string respV2 = HTTP::post(urlV2, bodyV2Str, headersV2, HTTP::Timeout{15});
            if (tryParse(respV2, loginData, errMsg)) {
                this->setToken(loginData.token);
                if (success) brls::sync(std::bind(success, loginData));
                return;
            }

            brls::Logger::info("FnosClient::login v2 fallback to v1: {}", errMsg);
            std::string respV1 = HTTP::post(urlV1, bodyV1Str, headersV1, HTTP::Timeout{15});
            if (tryParse(respV1, loginData, errMsg)) {
                this->setToken(loginData.token);
                if (success) brls::sync(std::bind(success, loginData));
                return;
            }

            if (errMsg.empty()) errMsg = "Server returned empty response";
            if (error) brls::sync(std::bind(error, errMsg));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::login failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::generateLoginCode(std::function<void(const LoginCodeResponse& resp)> success,
                                   OnError error) {
    std::string path = "/v/api/v1/logincode/generate";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::put(url, "", headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from logincode/generate"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<LoginCodeResponse> apiResp = j.get<ApiResponse<LoginCodeResponse>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::generateLoginCode failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::checkLoginCode(const std::string& code,
                                std::function<void(const LoginResponseData& data)> success,
                                OnError error) {
    std::string path = "/v/api/v1/logincode/" + code;
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([this, url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from logincode check"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<LoginResponseData> apiResp = j.get<ApiResponse<LoginResponseData>>();
            if (apiResp.isSuccess() && !apiResp.data.token.empty()) {
                this->setToken(apiResp.data.token);
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::checkLoginCode failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getUserInfo(std::function<void(const UserInfo& user)> success,
                             OnError error) {
    std::string path = "/v/api/v1/user/info";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from user/info"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<UserInfo> apiResp = j.get<ApiResponse<UserInfo>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getUserInfo failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::checkLoginStatus(std::function<void(bool valid)> success,
                                  OnError error) {
    std::string path = "/v/api/v1/user/status/check";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, "", headers, HTTP::Timeout{10});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from user/status/check"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            bool valid = (j.value("code", -1) == 0);
            if (success) brls::sync(std::bind(success, valid));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::checkLoginStatus failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getMediaDbList(std::function<void(const std::vector<MediaDbItem>& items)> success,
                                OnError error) {
    std::string path = "/v/api/v1/mediadb/list";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from mediadb list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<MediaDbItem>> apiResp = j.get<ApiResponse<std::vector<MediaDbItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getMediaDbList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getSysConfig(std::function<void(const SysClassifyConfig& config)> success,
                              OnError error) {
    std::string path = "/v/api/v1/sys/config";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from sys/config"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<SysClassifyConfig> apiResp = j.get<ApiResponse<SysClassifyConfig>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getSysConfig failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getMediaDbSum(std::function<void(const MediaDbSum& sum)> success,
                               OnError error) {
    std::string path = "/v/api/v1/mediadb/sum";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from mediadb/sum"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<MediaDbSum> apiResp = j.get<ApiResponse<MediaDbSum>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getMediaDbSum failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getContinueWatchList(std::function<void(const std::vector<PlayListItem>& items)> success,
                                      OnError error) {
    std::string path = "/v/api/v1/play/list";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from play/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<PlayListItem>> apiResp = j.get<ApiResponse<std::vector<PlayListItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getContinueWatchList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getItemList(const std::string& ancestorGuid, int page, int pageSize,
                             std::function<void(const ItemListResponse& resp)> success,
                             OnError error) {
    std::string path = "/v/api/v1/item/list";
    std::string url = baseUrl + path;

    nlohmann::json reqBody = {
        {"ancestor_guid", ancestorGuid},
        {"tags", {{"type", {"Movie", "TV", "Directory", "Video"}}}},
        {"exclude_grouped_video", 1},
        {"sort_type", "DESC"},
        {"sort_field", "create_time"},
        {"page", page},
        {"page_size", pageSize}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from item/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<ItemListResponse> apiResp = j.get<ApiResponse<ItemListResponse>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getItemList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getItem(const std::string& guid,
                         std::function<void(const PlayListItem& item)> success,
                         OnError error) {
    std::string path = "/v/api/v1/item/" + guid;
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from item detail"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<PlayListItem> apiResp = j.get<ApiResponse<PlayListItem>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getItem failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getSeasonList(const std::string& seriesId,
                              std::function<void(const std::vector<SeasonItem>& seasons)> success,
                              OnError error) {
    std::string path = "/v/api/v1/season/list/" + seriesId;
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from season/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<SeasonItem>> apiResp = j.get<ApiResponse<std::vector<SeasonItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getSeasonList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getEpisodeList(const std::string& seriesId,
                               std::function<void(const std::vector<EpisodeItem>& episodes)> success,
                               OnError error) {
    std::string path = "/v/api/v1/episode/list/" + seriesId;
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from episode/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<EpisodeItem>> apiResp = j.get<ApiResponse<std::vector<EpisodeItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getEpisodeList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getActorList(const std::string& guid,
                             std::function<void(const std::vector<ActorItem>& actors)> success,
                             OnError error) {
    std::string path = "/v/api/v1/person/list/" + guid;
    std::string url = baseUrl + path;
    nlohmann::json reqBody = nlohmann::json::object();
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from person/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<ActorListResponse> apiResp = j.get<ApiResponse<ActorListResponse>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data.list));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getActorList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getActorDetail(const std::string& personGuid,
                                std::function<void(const ActorDetail& detail)> success,
                                OnError error) {
    std::string path = "/v/api/v1/person/" + personGuid;
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from person detail"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<ActorDetail> apiResp = j.get<ApiResponse<ActorDetail>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getActorDetail failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getActorMediaList(const std::string& personGuid, int page, int pageSize,
                                   std::function<void(const ItemListResponse& resp)> success,
                                   OnError error) {
    std::string path = "/v/api/v1/person/item/list";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {
        {"person_guid", personGuid},
        {"page", page},
        {"page_size", pageSize}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from person/item/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<ItemListResponse> apiResp = j.get<ApiResponse<ItemListResponse>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getActorMediaList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getPlayLink(const std::string& guid,
                             std::function<void(const PlayLinkResponse& playLink)> success,
                             OnError error,
                             const std::string& preferredResolution) {
    std::string infoPath = "/v/api/v1/play/info";
    std::string infoUrl = baseUrl + infoPath;
    nlohmann::json infoBody = {
        {"item_guid", guid}
    };
    std::string infoBodyStr = infoBody.dump();
    auto infoHeaders = buildHeaders(infoPath, infoBodyStr);

    std::string currentBaseUrl = this->baseUrl;
    std::string currentToken = this->token;
    std::string targetRes = preferredResolution.empty() ? "Origin" : preferredResolution;

    brls::async([currentBaseUrl, currentToken, guid, infoUrl, infoBodyStr, infoHeaders, targetRes, success, error]() {
        try {
            // Step 1: 先调用 /v/api/v1/play/info 获取真实的 media_guid, video_guid, audio_guid, subtitle_guid
            brls::Logger::info("FnosClient::getPlayLink: requesting play/info for item_guid={}", guid);
            std::string infoResp = HTTP::post(infoUrl, infoBodyStr, infoHeaders, HTTP::Timeout{15000});
            if (infoResp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from play/info"));
                return;
            }

            nlohmann::json infoJson = nlohmann::json::parse(infoResp);
            if (infoJson.value("code", -1) != 0 || !infoJson.contains("data") || !infoJson["data"].is_object()) {
                std::string msg = infoJson.value("msg", "Failed to get play/info");
                brls::Logger::error("FnosClient::getPlayLink play/info error: {}", msg);
                if (error) brls::sync(std::bind(error, msg));
                return;
            }

            const auto& infoData = infoJson["data"];
            std::string mediaGuid = infoData.value("media_guid", "");
            std::string videoGuid = infoData.value("video_guid", "");
            std::string audioGuid = infoData.value("audio_guid", "");
            std::string subtitleGuid = infoData.value("subtitle_guid", "");
            std::string infoItemGuid = infoData.value("guid", guid);
            std::string parentGuid = infoData.value("parent_guid", "");
            int64_t itemDuration = 0;
            // 服务端保存的播放进度(对齐 FNTV PlayInfoModel.item.watched_ts)
            int64_t itemWatchedTs = 0;
            int itemIsWatched = 0;
            std::string itemType;
            if (infoData.contains("item") && infoData["item"].is_object()) {
                const auto& itemObj = infoData["item"];
                if (parentGuid.empty()) parentGuid = itemObj.value("parent_guid", "");
                itemDuration = itemObj.value("duration", int64_t(0));
                itemWatchedTs = itemObj.value("watched_ts", int64_t(0));
                itemIsWatched = itemObj.value("is_watched", 0);
                itemType = itemObj.value("type", std::string(""));
            }
            if (parentGuid.empty()) parentGuid = infoItemGuid.empty() ? guid : infoItemGuid;
            int skipOpening = 0;
            int skipEnding = 0;
            if (infoData.contains("play_config") && infoData["play_config"].is_object()) {
                const auto& pc = infoData["play_config"];
                if (pc.contains("skip_opening") && pc["skip_opening"].is_number()) {
                    skipOpening = pc["skip_opening"].get<int>();
                }
                if (pc.contains("skip_ending") && pc["skip_ending"].is_number()) {
                    skipEnding = pc["skip_ending"].get<int>();
                }
            }
            int64_t ts = infoData.value("ts", int64_t(0));
            // play/info 未返回顶层 ts 时，回退到 item.watched_ts
            if (ts <= 0) ts = itemWatchedTs;
            // 对齐 FNTV PlayInfoModel.getStartTimestamp(): 已到结尾则归零
            if (itemDuration > 0 && ts >= itemDuration) {
                ts = 0;
            }

            // IPTV 直播频道分支：play/info 直接返回 live_channels 线路列表
            std::vector<LiveChannelLine> liveChannels;
            if (infoData.contains("live_channels") && infoData["live_channels"].is_array()) {
                for (const auto& ch : infoData["live_channels"]) {
                    if (!ch.is_object()) continue;
                    LiveChannelLine line = ch.get<LiveChannelLine>();
                    if (!line.path.empty()) {
                        liveChannels.push_back(std::move(line));
                    }
                }
            }
            if ((itemType == "LiveChannel" || itemType == "livechannel") && !liveChannels.empty()) {
                PlayLinkResponse liveResult;
                liveResult.item_guid = infoItemGuid;
                liveResult.parent_guid = parentGuid;
                liveResult.media_guid = mediaGuid;
                liveResult.item_type = itemType.empty() ? "LiveChannel" : itemType;
                liveResult.is_direct_link = true;
                liveResult.live_channels = liveChannels;
                for (const auto& ch : liveChannels) {
                    if (!mediaGuid.empty() && ch.guid == mediaGuid) {
                        liveResult.play_link = ch.path;
                        break;
                    }
                }
                if (liveResult.play_link.empty()) {
                    liveResult.play_link = liveChannels.front().path;
                }
                for (const auto& ch : liveChannels) {
                    if (ch.path != liveResult.play_link) {
                        liveResult.fallback_play_link = ch.path;
                        break;
                    }
                }
                brls::Logger::info("FnosClient::getPlayLink: LiveChannel selected {} ({} lines)",
                                   liveResult.play_link, liveChannels.size());
                if (success) brls::sync(std::bind(success, liveResult));
                return;
            }

            if (mediaGuid.empty()) {
                if (error) brls::sync(std::bind(error, "play/info returned empty media_guid"));
                return;
            }

            brls::Logger::info("FnosClient::getPlayLink: got media_guid={} video_guid={} audio_guid={}",
                               mediaGuid, videoGuid, audioGuid);

            // Step 2: 准备 /v/api/v1/play/play 参数（在获取 stream 信息后按分辨率偏好决定是否请求转码）
            auto resRank = [](const std::string& resolution) -> int {
                std::string r = resolution;
                for (auto& c : r) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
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
            };
            auto extractVideoHeight = [](const nlohmann::json& obj) -> int {
                if (!obj.contains("video_streams") || !obj["video_streams"].is_array() || obj["video_streams"].empty()) {
                    return 0;
                }
                const auto& v = obj["video_streams"][0];
                if (!v.is_object()) return 0;
                int h = v.value("height", 0);
                if (h <= 0) h = v.value("coded_height", 0);
                int w = v.value("width", 0);
                if (w <= 0) w = v.value("coded_width", 0);
                if (w >= 3800 || h >= 2100) return 2160;
                if (w >= 2500 || h >= 1400) return 1440;
                if (w >= 1800 || h >= 1000) return 1080;
                if (w >= 1200 || h >= 700) return 720;
                return h;
            };
            int sourceHeight = extractVideoHeight(infoData);
            std::string playPath = "/v/api/v1/play/play";
            std::string playUrl = currentBaseUrl + playPath;

            PlayLinkResponse result;
            result.item_guid = infoItemGuid;
            result.parent_guid = parentGuid;
            result.media_guid = mediaGuid;
            result.video_guid = videoGuid;
            result.audio_guid = audioGuid;
            result.subtitle_guid = subtitleGuid;
            result.skip_opening = skipOpening;
            result.skip_ending = skipEnding;
            result.duration = itemDuration;
            result.watched_ts = itemWatchedTs > 0 ? itemWatchedTs : ts;
            result.is_watched = itemIsWatched;
            result.item_type = itemType;

            auto parseSubtitles = [&](const nlohmann::json& obj) {
                const char* keys[] = {"subtitle_streams", "subtitles"};
                for (const char* k : keys) {
                    if (obj.contains(k) && obj[k].is_array()) {
                        for (const auto& item : obj[k]) {
                            if (!item.is_object()) continue;
                            SubtitleStreamItem sub = item.get<SubtitleStreamItem>();
                            if (!sub.url.empty()) {
                                if (sub.url.rfind("http://", 0) != 0 && sub.url.rfind("https://", 0) != 0) {
                                    if (sub.url.front() != '/') sub.url = "/" + sub.url;
                                    sub.url = currentBaseUrl + sub.url;
                                }
                            } else if ((sub.is_external == 1 || sub.extra_file == 1) && !sub.guid.empty()) {
                                sub.url = currentBaseUrl + "/v/api/v1/subtitle/dl/" + sub.guid;
                            }
                            bool exists = false;
                            for (const auto& existing : result.subtitle_streams) {
                                if (!sub.guid.empty() && existing.guid == sub.guid) {
                                    exists = true;
                                    break;
                                }
                            }
                            if (!exists) {
                                result.subtitle_streams.push_back(std::move(sub));
                            }
                        }
                    }
                }
            };
            parseSubtitles(infoData);

            // Step 1.5: 对照 fnTV Android VB.java:293 / StreamInfoParams.java 调用 POST /v/api/v1/stream 获取网盘直链、Header与字幕流
            std::vector<PlayQualityItem> directQualities;
            std::vector<std::string> streamCustomHeaders;
            bool hasCloudStorage = false;
            int cloudStorageType = 0;
            try {
                std::string streamPostPath = "/v/api/v1/stream";
                std::string streamPostUrl = currentBaseUrl + streamPostPath;
                nlohmann::json streamPostBody = {
                    {"media_guid", mediaGuid},
                    {"ip", ""},
                    {"header", {{"User-Agent", "trim_player"}}},
                    {"level", 1}
                };
                std::string streamPostBodyStr = streamPostBody.dump();
                std::vector<std::string> streamPostHeaders = {
                    "Content-Type: application/json",
                    "Authx: " + genAuthx(streamPostPath, streamPostBodyStr),
                    "Cookie: mode=relay",
                    "x-trim-client: web",
                    "x-trim-client-version: 608"
                };
                if (!currentToken.empty()) {
                    streamPostHeaders.push_back("Authorization: " + currentToken);
                }
                std::string streamPostResp = HTTP::post(streamPostUrl, streamPostBodyStr, streamPostHeaders, HTTP::Timeout{15000});
                if (!streamPostResp.empty()) {
                    nlohmann::json sJson = nlohmann::json::parse(streamPostResp);
                    if (sJson.value("code", -1) == 0 && sJson.contains("data") && sJson["data"].is_object()) {
                        const auto& sData = sJson["data"];
                        if (sData.contains("cloud_storage_info") && sData["cloud_storage_info"].is_object()) {
                            hasCloudStorage = true;
                            const auto& cs = sData["cloud_storage_info"];
                            if (cs.contains("cloud_storage_type") && cs["cloud_storage_type"].is_number()) {
                                cloudStorageType = cs["cloud_storage_type"].get<int>();
                            }
                        }
                        if (sourceHeight == 0) {
                            sourceHeight = extractVideoHeight(sData);
                        }
                        if (result.subtitle_streams.empty()) {
                            parseSubtitles(sData);
                        }
                        if (sData.contains("direct_link_qualities") && sData["direct_link_qualities"].is_array()) {
                            directQualities = sData["direct_link_qualities"].get<std::vector<PlayQualityItem>>();
                            for (auto& dq : directQualities) {
                                if (!dq.url.empty() && dq.url.rfind("http://", 0) != 0 && dq.url.rfind("https://", 0) != 0) {
                                    if (dq.url.front() != '/') dq.url = "/" + dq.url;
                                    dq.url = currentBaseUrl + dq.url;
                                }
                            }
                        }
                        if (sData.contains("header") && sData["header"].is_object()) {
                            for (auto it = sData["header"].begin(); it != sData["header"].end(); ++it) {
                                if (it.value().is_array() && !it.value().empty()) {
                                    std::string joined;
                                    for (size_t i = 0; i < it.value().size(); ++i) {
                                        if (it.value()[i].is_string()) {
                                            if (!joined.empty()) joined += "; ";
                                            joined += it.value()[i].get<std::string>();
                                        }
                                    }
                                    if (!joined.empty()) {
                                        streamCustomHeaders.push_back(it.key() + ": " + joined);
                                    }
                                } else if (it.value().is_string()) {
                                    std::string val = it.value().get<std::string>();
                                    if (!val.empty()) {
                                        streamCustomHeaders.push_back(it.key() + ": " + val);
                                    }
                                }
                            }
                        }
                    }
                }
            } catch (const std::exception& e) {
                brls::Logger::debug("FnosClient::getPlayLink /v/api/v1/stream ignored: {}", e.what());
            }

            // 对照 fnTV Android VB.java:317: @GET("/v/api/v1/stream/list/{guid}")
            bool hasExternalSub = false;
            for (const auto& s : result.subtitle_streams) {
                if (!s.url.empty()) {
                    hasExternalSub = true;
                    break;
                }
            }
            if (result.subtitle_streams.empty() || !hasExternalSub) {
                try {
                    std::string targetStreamGuid = !guid.empty() ? guid : mediaGuid;
                    std::string streamPath = "/v/api/v1/stream/list/" + targetStreamGuid;
                    std::string streamUrl = currentBaseUrl + streamPath;
                    std::vector<std::string> streamHeaders = {
                        "Content-Type: application/json",
                        "Authx: " + genAuthx(streamPath, ""),
                        "Cookie: mode=relay",
                        "x-trim-client: web",
                        "x-trim-client-version: 608"
                    };
                    if (!currentToken.empty()) {
                        streamHeaders.push_back("Authorization: " + currentToken);
                    }
                    std::string streamResp = HTTP::get(streamUrl, streamHeaders, HTTP::Timeout{10000});
                    if (!streamResp.empty()) {
                        nlohmann::json streamJson = nlohmann::json::parse(streamResp);
                        if (streamJson.value("code", -1) == 0 && streamJson.contains("data") && streamJson["data"].is_object()) {
                            parseSubtitles(streamJson["data"]);
                        }
                    }
                } catch (const std::exception& e) {
                    brls::Logger::debug("FnosClient::getPlayLink stream/list ignored: {}", e.what());
                }
            }

            int targetRank = (targetRes != "Origin") ? resRank(targetRes) : 0;
            const PlayQualityItem* matchedCloudQuality = nullptr;
            if (targetRank > 0 && !directQualities.empty()) {
                int bestRank = -1;
                for (const auto& dq : directQualities) {
                    if (dq.url.empty()) continue;
                    int r = resRank(dq.resolution);
                    if (r > 0 && r <= targetRank && r > bestRank) {
                        bestRank = r;
                        matchedCloudQuality = &dq;
                    }
                }
            }
            bool wantNasTranscode = false;
            if (targetRank > 0 && matchedCloudQuality == nullptr) {
                // 仅当片源高于目标分辨率（或未知片源分辨率）时请求 NAS 转码
                if (sourceHeight == 0 || sourceHeight > targetRank) {
                    wantNasTranscode = true;
                }
            }
            std::string playReqResolution = "Origin";
            int64_t playReqBitrate = 0;
            std::string matchedNasPresetUrl;
            std::string matchedNasPresetRes;
            if (wantNasTranscode) {
                // 先向 /v/api/v1/play/quality 查询 NAS 支持的真实 resolution 字符串与 bitrate（与播放器手动切换一致）
                playReqResolution = targetRes;
                for (char& ch : playReqResolution) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                try {
                    std::string qPath = "/v/api/v1/play/quality";
                    std::string qUrl = currentBaseUrl + qPath;
                    std::string qBodyStr = nlohmann::json({{"media_guid", mediaGuid}}).dump();
                    std::vector<std::string> qHeaders = {
                        "Content-Type: application/json",
                        "Authx: " + genAuthx(qPath, qBodyStr),
                        "Cookie: mode=relay",
                        "x-trim-client: web",
                        "x-trim-client-version: 608"
                    };
                    if (!currentToken.empty()) {
                        qHeaders.push_back("Authorization: " + currentToken);
                    }
                    std::string qResp = HTTP::post(qUrl, qBodyStr, qHeaders, HTTP::Timeout{10000});
                    if (!qResp.empty()) {
                        nlohmann::json qJson = nlohmann::json::parse(qResp);
                        if (qJson.value("code", -1) == 0 && qJson.contains("data")) {
                            const auto& qData = qJson["data"];
                            std::vector<PlayQualityItem> qList;
                            const nlohmann::json* qArr = nullptr;
                            if (qData.is_array()) {
                                qArr = &qData;
                            } else if (qData.is_object()) {
                                for (const char* k : {"qualities", "quality_list", "list", "items"}) {
                                    if (qData.contains(k) && qData[k].is_array()) {
                                        qArr = &qData[k];
                                        break;
                                    }
                                }
                            }
                            if (qArr != nullptr) {
                                for (const auto& qi : *qArr) {
                                    if (qi.is_object()) qList.push_back(qi.get<PlayQualityItem>());
                                }
                            }
                            int bestRank = -1;
                            int64_t bestBitrate = -1;
                            const PlayQualityItem* bestItem = nullptr;
                            for (const auto& qi : qList) {
                                if (qi.is_original_quality || qi.resolution.empty() || qi.resolution == "Origin") continue;
                                int r = resRank(qi.resolution);
                                if (r > 0 && r <= targetRank) {
                                    if (r > bestRank || (r == bestRank && qi.bitrate > bestBitrate)) {
                                        bestRank = r;
                                        bestBitrate = qi.bitrate;
                                        bestItem = &qi;
                                    }
                                }
                            }
                            if (bestItem != nullptr) {
                                playReqResolution = bestItem->resolution;
                                playReqBitrate = bestItem->bitrate;
                                matchedNasPresetRes = bestItem->resolution;
                                if (!bestItem->url.empty()) {
                                    matchedNasPresetUrl = bestItem->url;
                                    if (matchedNasPresetUrl.rfind("http://", 0) != 0 && matchedNasPresetUrl.rfind("https://", 0) != 0) {
                                        if (matchedNasPresetUrl.front() != '/') matchedNasPresetUrl = "/" + matchedNasPresetUrl;
                                        matchedNasPresetUrl = currentBaseUrl + matchedNasPresetUrl;
                                    }
                                }
                                brls::Logger::info("FnosClient::getPlayLink: matched play/quality res={} bitrate={} presetUrl={}",
                                                   playReqResolution, playReqBitrate, matchedNasPresetUrl);
                            }
                        }
                    }
                } catch (const std::exception& e) {
                    brls::Logger::debug("FnosClient::getPlayLink play/quality lookup ignored: {}", e.what());
                }
            }
            nlohmann::json playBody = {
                {"media_guid", mediaGuid},
                {"resolution", playReqResolution},
                {"bitrate", playReqBitrate},
                {"startTimestamp", ts},
                {"video_guid", videoGuid},
                {"audio_guid", audioGuid},
                {"subtitle_guid", subtitleGuid},
                {"forced_sdr", 0},
                {"without_stream", false}
            };
            std::string playBodyStr = playBody.dump();
            std::vector<std::string> playHeaders = {
                "Content-Type: application/json",
                "Authx: " + genAuthx(playPath, playBodyStr),
                "Cookie: mode=relay",
                "x-trim-client: web",
                "x-trim-client-version: 608"
            };
            if (!currentToken.empty()) {
                playHeaders.push_back("Authorization: " + currentToken);
            }

            try {
                std::string playResp = HTTP::post(playUrl, playBodyStr, playHeaders, HTTP::Timeout{15000});
                if (!playResp.empty()) {
                    nlohmann::json playJson = nlohmann::json::parse(playResp);
                    ApiResponse<PlayLinkResponse> apiResp = playJson.get<ApiResponse<PlayLinkResponse>>();
                    if (apiResp.isSuccess()) {
                        auto savedSubs = std::move(result.subtitle_streams);
                        int64_t savedWatchedTs = result.watched_ts;
                        int savedIsWatched = result.is_watched;
                        std::string savedItemType = result.item_type;
                        result = apiResp.data;
                        result.item_guid = infoItemGuid;
                        result.parent_guid = parentGuid;
                        result.skip_opening = skipOpening;
                        result.skip_ending = skipEnding;
                        result.duration = itemDuration;
                        if (result.watched_ts <= 0) result.watched_ts = savedWatchedTs;
                        if (result.is_watched == 0) result.is_watched = savedIsWatched;
                        if (result.item_type.empty()) result.item_type = savedItemType;
                        if (result.media_guid.empty()) result.media_guid = mediaGuid;
                        if (result.subtitle_guid.empty()) result.subtitle_guid = subtitleGuid;
                        if (result.subtitle_streams.empty()) {
                            result.subtitle_streams = std::move(savedSubs);
                        }
                    } else {
                        brls::Logger::warning("FnosClient::getPlayLink play/play returned {}: {}",
                                              apiResp.code, apiResp.msg);
                    }
                }
                if (playResp.empty() || result.play_link.empty()) {
                    // 若 Origin 未返回 play_link，尝试以 1080P 请求兼容转码流作为 fallback
                    nlohmann::json fallbackBody = playBody;
                    fallbackBody["resolution"] = "1080P";
                    std::string fallbackBodyStr = fallbackBody.dump();
                    std::vector<std::string> fallbackHeaders = {
                        "Content-Type: application/json",
                        "Authx: " + genAuthx(playPath, fallbackBodyStr),
                        "Cookie: mode=relay",
                        "x-trim-client: web",
                        "x-trim-client-version: 608"
                    };
                    if (!currentToken.empty()) {
                        fallbackHeaders.push_back("Authorization: " + currentToken);
                    }
                    std::string fbResp = HTTP::post(playUrl, fallbackBodyStr, fallbackHeaders, HTTP::Timeout{15000});
                    if (!fbResp.empty()) {
                        nlohmann::json fbJson = nlohmann::json::parse(fbResp);
                        ApiResponse<PlayLinkResponse> fbApiResp = fbJson.get<ApiResponse<PlayLinkResponse>>();
                        if (fbApiResp.isSuccess() && !fbApiResp.data.play_link.empty()) {
                            result.play_link = fbApiResp.data.play_link;
                        }
                    }
                }
            } catch (const std::exception& e) {
                brls::Logger::warning("FnosClient::getPlayLink play/play exception: {}", e.what());
            }

            if (!result.subtitle_link.empty()) {
                if (result.subtitle_link.rfind("http://", 0) != 0 && result.subtitle_link.rfind("https://", 0) != 0) {
                    if (result.subtitle_link.front() != '/') {
                        result.subtitle_link = "/" + result.subtitle_link;
                    }
                    result.subtitle_link = currentBaseUrl + result.subtitle_link;
                }
                bool exists = false;
                for (const auto& s : result.subtitle_streams) {
                    if (s.url == result.subtitle_link || (!result.subtitle_guid.empty() && s.guid == result.subtitle_guid)) {
                        exists = true;
                        break;
                    }
                }
                if (!exists) {
                    SubtitleStreamItem ext;
                    ext.guid = result.subtitle_guid;
                    ext.url = result.subtitle_link;
                    ext.is_external = 1;
                    ext.is_default = 1;
                    ext.title = "默认外挂字幕";
                    result.subtitle_streams.push_back(std::move(ext));
                }
            }

            auto extractPathFromUrl = [](const std::string& u) -> std::string {
                size_t schemePos = u.find("://");
                size_t start = (schemePos != std::string::npos) ? schemePos + 3 : 0;
                size_t pathPos = u.find('/', start);
                if (pathPos == std::string::npos) return "/";
                size_t queryPos = u.find('?', pathPos);
                return (queryPos != std::string::npos) ? u.substr(pathPos, queryPos - pathPos) : u.substr(pathPos);
            };

            if (!directQualities.empty()) {
                // 网盘直链播放模式 (对齐 fnTV Android TrimPlayerView.getDirectLinkPlayUrl)
                // 同时保留 NAS 代理直链与兼容转码流，允许用户在画质/设置中手动切换「网盘直连 / NAS 代理」
                if (!result.play_link.empty()) {
                    if (result.play_link.rfind("http://", 0) != 0 && result.play_link.rfind("https://", 0) != 0) {
                        if (result.play_link.front() != '/') result.play_link = "/" + result.play_link;
                        result.play_link = currentBaseUrl + result.play_link;
                    }
                    result.fallback_play_link = result.play_link;
                }
                if (!result.media_guid.empty()) {
                    result.nas_proxy_link = currentBaseUrl + "/v/api/v1/media/range/" + result.media_guid;
                }
                result.has_cloud_storage = true;
                result.cloud_storage_type = cloudStorageType;
                result.qualities = directQualities;
                std::string chosenOriginalUrl;
                for (const auto& dq : directQualities) {
                    if (dq.is_original_quality && !dq.url.empty()) {
                        chosenOriginalUrl = dq.url;
                        break;
                    }
                }
                if (chosenOriginalUrl.empty()) {
                    for (const auto& dq : directQualities) {
                        if (!dq.url.empty()) {
                            chosenOriginalUrl = dq.url;
                            break;
                        }
                    }
                }
                result.direct_link_url = chosenOriginalUrl;

                if (matchedCloudQuality != nullptr) {
                    result.is_direct_link = true;
                    result.is_transcoding = false;
                    result.play_headers = streamCustomHeaders;
                    result.play_link = matchedCloudQuality->url;
                    result.active_resolution = matchedCloudQuality->resolution;
                } else if (wantNasTranscode && !result.play_link.empty()) {
                    result.is_direct_link = false;
                    result.is_transcoding = true;
                    result.active_resolution = targetRes;
                    if (!chosenOriginalUrl.empty()) {
                        result.fallback_play_link = chosenOriginalUrl;
                    }
                    result.play_headers = {
                        "Cookie: mode=relay",
                        "x-trim-client: web",
                        "x-trim-client-version: 608",
                        "User-Agent: Mozilla/5.0 (Linux; Android 14; Pixel 8 Pro) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.6478.122 Mobile Safari/537.36"
                    };
                    if (!currentToken.empty()) {
                        result.play_headers.push_back("Authorization: " + currentToken);
                        result.play_headers.push_back("accessToken: " + currentToken);
                    }
                } else {
                    result.is_direct_link = true;
                    result.is_transcoding = false;
                    result.play_headers = streamCustomHeaders;
                    result.active_resolution = "原画";
                    if (!chosenOriginalUrl.empty()) {
                        result.play_link = chosenOriginalUrl;
                    }
                }
                brls::Logger::info("FnosClient::getPlayLink: cloud selected url={} transcode={} res={}",
                                   result.play_link, result.is_transcoding, result.active_resolution);
            } else {
                result.has_cloud_storage = hasCloudStorage;
                result.cloud_storage_type = cloudStorageType;
                // 本地 NAS 原画直连 + 转码/HLS 备选回退
                std::string rangePath = "/v/api/v1/media/range/" + result.media_guid;
                std::string directRangeUrl = currentBaseUrl + rangePath;
                if (!result.play_link.empty()) {
                    if (result.play_link.rfind("http://", 0) != 0 && result.play_link.rfind("https://", 0) != 0) {
                        if (result.play_link.front() != '/') {
                            result.play_link = "/" + result.play_link;
                        }
                        result.play_link = currentBaseUrl + result.play_link;
                    }
                    result.fallback_play_link = result.play_link;
                }
                if (wantNasTranscode && !matchedNasPresetUrl.empty()) {
                    result.is_transcoding = false;
                    result.active_resolution = !matchedNasPresetRes.empty() ? matchedNasPresetRes : targetRes;
                    result.bitrate = playReqBitrate;
                    result.play_link = matchedNasPresetUrl;
                    result.fallback_play_link = directRangeUrl;
                    result.play_headers = {
                        "Cookie: mode=relay",
                        "x-trim-client: web",
                        "x-trim-client-version: 608",
                        "User-Agent: Mozilla/5.0 (Linux; Android 14; Pixel 8 Pro) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.6478.122 Mobile Safari/537.36"
                    };
                    if (!currentToken.empty()) {
                        result.play_headers.push_back("Authorization: " + currentToken);
                        result.play_headers.push_back("accessToken: " + currentToken);
                    }
                    brls::Logger::info("FnosClient::getPlayLink: local NAS preset quality={} url={}",
                                       result.active_resolution, result.play_link);
                } else if (wantNasTranscode && !result.play_link.empty()) {
                    result.is_transcoding = true;
                    result.active_resolution = !matchedNasPresetRes.empty() ? matchedNasPresetRes : targetRes;
                    result.bitrate = playReqBitrate;
                    result.fallback_play_link = directRangeUrl;
                    result.play_headers = {
                        "Cookie: mode=relay",
                        "x-trim-client: web",
                        "x-trim-client-version: 608",
                        "User-Agent: Mozilla/5.0 (Linux; Android 14; Pixel 8 Pro) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.6478.122 Mobile Safari/537.36"
                    };
                    if (!currentToken.empty()) {
                        result.play_headers.push_back("Authorization: " + currentToken);
                        result.play_headers.push_back("accessToken: " + currentToken);
                    }
                    brls::Logger::info("FnosClient::getPlayLink: local NAS transcode={} sourceHeight={} url={}",
                                       targetRes, sourceHeight, result.play_link);
                } else {
                    result.is_transcoding = false;
                    result.active_resolution = "原画";
                    result.play_link = directRangeUrl;
                    // 结合 fnos_tv_danmu AuthInterceptor 与 fnTV Android C2380tb0.b:
                    // 同时携带 Authx 签名与 Authorization / accessToken / Play-Link / cookie: mode=relay
                    result.play_headers = {
                        "Authx: " + genAuthx(rangePath, ""),
                        "cookie: mode=relay",
                        "Play-Link: " + generateUuidV4(),
                        "x-trim-client: web",
                        "x-trim-client-version: 608"
                    };
                    if (!currentToken.empty()) {
                        result.play_headers.push_back("Authorization: " + currentToken);
                        result.play_headers.push_back("accessToken: " + currentToken);
                    }
                    bool hasCustomUa = false;
                    for (const auto& h : streamCustomHeaders) {
                        if (h.rfind("User-Agent:", 0) == 0 || h.rfind("user-agent:", 0) == 0) {
                            hasCustomUa = true;
                        }
                        result.play_headers.push_back(h);
                    }
                    if (!hasCustomUa) {
                        result.play_headers.push_back("User-Agent: Mozilla/5.0 (Linux; Android 14; Pixel 8 Pro) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.6478.122 Mobile Safari/537.36");
                    }
                }
            }

            if (success) brls::sync(std::bind(success, result));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getPlayLink failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getPlayQualityList(const std::string& guid, const std::string& mediaGuid,
                                   std::function<void(const std::vector<PlayQualityItem>& qualities)> success,
                                   OnError error) {
    std::string path = "/v/api/v1/play/quality";
    std::string url = baseUrl + path;
    std::string targetMediaGuid = mediaGuid.empty() ? guid : mediaGuid;

    nlohmann::json reqBody = {
        {"media_guid", targetMediaGuid}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);
    std::string currentBaseUrl = this->baseUrl;

    brls::async([url, bodyStr, headers, currentBaseUrl, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from play/quality"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) != 0 || !j.contains("data")) {
                std::string msg = j.value("msg", "Failed to get play/quality");
                if (error) brls::sync(std::bind(error, msg));
                return;
            }

            // NAS 不同版本返回结构不一致: data 可能是数组、单个对象, 或对象中再嵌套数组
            const auto& data = j["data"];
            std::vector<PlayQualityItem> qualities;
            const nlohmann::json* array = nullptr;
            if (data.is_array()) {
                array = &data;
            } else if (data.is_object()) {
                for (const char* key : {"qualities", "quality_list", "list", "items"}) {
                    if (data.contains(key) && data[key].is_array()) {
                        array = &data[key];
                        break;
                    }
                }
                if (array == nullptr &&
                    (data.contains("resolution") || data.contains("bitrate") || data.contains("url"))) {
                    qualities.push_back(data.get<PlayQualityItem>());
                }
            }
            if (array != nullptr) {
                for (const auto& item : *array) {
                    if (item.is_object()) {
                        qualities.push_back(item.get<PlayQualityItem>());
                    }
                }
            }

            for (auto& item : qualities) {
                if (!item.url.empty() && item.url.rfind("http://", 0) != 0 && item.url.rfind("https://", 0) != 0) {
                    if (item.url.front() != '/') item.url = "/" + item.url;
                    item.url = currentBaseUrl + item.url;
                }
            }
            if (success) brls::sync(std::bind(success, qualities));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getPlayQualityList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::requestTranscode(const std::string& mediaGuid,
                                   const std::string& videoGuid,
                                   const std::string& audioGuid,
                                   const std::string& subtitleGuid,
                                   const std::string& resolution,
                                   int64_t bitrate,
                                   int64_t startTimestamp,
                                   std::function<void(const PlayLinkResponse& playLink)> success,
                                   OnError error) {
    // 对齐 fnTV Android PlayPlayReqParams: 由 NAS 端按 resolution/bitrate 转码
    std::string path = "/v/api/v1/play/play";
    std::string url = baseUrl + path;
    nlohmann::json body = {
        {"media_guid", mediaGuid},
        {"resolution", resolution},
        {"bitrate", bitrate},
        {"startTimestamp", startTimestamp},
        {"video_guid", videoGuid},
        {"audio_guid", audioGuid},
        {"subtitle_guid", subtitleGuid},
        {"forced_sdr", 0},
        {"without_stream", false}
    };
    std::string bodyStr = body.dump();
    auto headers = buildHeaders(path, bodyStr);
    std::string currentBaseUrl = this->baseUrl;

    brls::async([url, bodyStr, headers, currentBaseUrl, resolution, bitrate, success, error]() {
        try {
            brls::Logger::info("FnosClient::requestTranscode: resolution={} bitrate={}", resolution, bitrate);
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{20000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from play/play"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<PlayLinkResponse> apiResp = j.get<ApiResponse<PlayLinkResponse>>();
            if (!apiResp.isSuccess()) {
                if (error) brls::sync(std::bind(error, apiResp.msg));
                return;
            }
            PlayLinkResponse result = apiResp.data;
            result.bitrate = bitrate;
            if (!result.play_link.empty() && result.play_link.rfind("http://", 0) != 0 &&
                result.play_link.rfind("https://", 0) != 0) {
                if (result.play_link.front() != '/') result.play_link = "/" + result.play_link;
                result.play_link = currentBaseUrl + result.play_link;
            }
            if (success) brls::sync(std::bind(success, result));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::requestTranscode failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::mediaQuit(const std::string& playLink,
                           std::function<void()> success,
                           OnError error) {
    if (playLink.empty() || baseUrl.empty()) return;
    std::string reqPlayLink = playLink;
    if (!baseUrl.empty() && reqPlayLink.rfind(baseUrl, 0) == 0) {
        reqPlayLink = reqPlayLink.substr(baseUrl.size());
    }
    std::string path = "/v/api/v1/media/p";
    std::string url = baseUrl + path;
    nlohmann::json body = {
        {"playLink", reqPlayLink},
        {"req", "media.quit"}
    };
    std::string bodyStr = body.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, playLink, success, error]() {
        try {
            brls::Logger::info("FnosClient::mediaQuit: playLink={}", playLink);
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{8000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from media.quit"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            int code = j.value("code", -1);
            if (code == 0) {
                if (success) brls::sync(success);
            } else {
                std::string msg = j.value("msg", "media.quit failed");
                if (error) brls::sync(std::bind(error, msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::debug("FnosClient::mediaQuit ignored: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::mediaResetAudio(const std::string& playLink,
                                 int audioIndex,
                                 const std::string& audioEncoder,
                                 int64_t startTimestamp,
                                 std::function<void(const ResetMediaResult& res)> success,
                                 OnError error) {
    std::string path = "/v/api/v1/media/p";
    std::string url = baseUrl + path;
    nlohmann::json body = {
        {"audioEncoder", audioEncoder.empty() ? "aac" : audioEncoder},
        {"audioIndex", audioIndex},
        {"startTimestamp", startTimestamp},
        {"playLink", playLink},
        {"req", "media.resetAudio"}
    };
    std::string bodyStr = body.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from media.resetAudio"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<ResetMediaResult> apiResp = j.get<ApiResponse<ResetMediaResult>>();
            if (!apiResp.isSuccess()) {
                if (error) brls::sync(std::bind(error, apiResp.msg));
                return;
            }
            if (apiResp.data.err_no == 68157457) {
                if (error) brls::sync(std::bind(error, std::string("GPU 不支持当前转码格式/分辨率")));
                return;
            }
            if (success) brls::sync(std::bind(success, apiResp.data));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::mediaResetAudio failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::mediaResetSubtitle(const std::string& playLink,
                                    int subtitleIndex,
                                    int64_t startTimestamp,
                                    std::function<void(const ResetMediaResult& res)> success,
                                    OnError error) {
    std::string path = "/v/api/v1/media/p";
    std::string url = baseUrl + path;
    nlohmann::json body = {
        {"subtitleIndex", subtitleIndex},
        {"startTimestamp", startTimestamp},
        {"playLink", playLink},
        {"req", "media.resetSubtitle"}
    };
    std::string bodyStr = body.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from media.resetSubtitle"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<ResetMediaResult> apiResp = j.get<ApiResponse<ResetMediaResult>>();
            if (!apiResp.isSuccess()) {
                if (error) brls::sync(std::bind(error, apiResp.msg));
                return;
            }
            if (apiResp.data.err_no == 68157457) {
                if (error) brls::sync(std::bind(error, std::string("GPU 不支持当前转码格式/分辨率")));
                return;
            }
            if (success) brls::sync(std::bind(success, apiResp.data));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::mediaResetSubtitle failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::recordPlayStatus(const std::string& guid, int64_t ts, int64_t duration, int watched,
                                  std::function<void()> success,
                                  OnError error,
                                  const std::string& mediaGuid,
                                  const std::string& videoGuid,
                                  const std::string& audioGuid,
                                  const std::string& subtitleGuid,
                                  const std::string& userGuid,
                                  const std::string& playLink,
                                  const std::string& resolution,
                                  int64_t bitrate) {
    std::string path = "/v/api/v1/play/record";
    std::string url = baseUrl + path;

    nlohmann::json reqBody = {
        {"item_guid", guid},
        {"ts", ts},
        {"duration", duration},
        {"bitrate", bitrate},
        {"resolution", resolution.empty() ? "Origin" : resolution}
    };
    // 只在看完时上报 watched，避免把已看完的状态清掉(对齐 FNTV，FNTV 此处不下发 watched)
    if (watched == 1) reqBody["watched"] = 1;
    if (!mediaGuid.empty()) reqBody["media_guid"] = mediaGuid;
    if (!videoGuid.empty()) reqBody["video_guid"] = videoGuid;
    if (!audioGuid.empty()) reqBody["audio_guid"] = audioGuid;
    if (!subtitleGuid.empty()) reqBody["subtitle_guid"] = subtitleGuid;
    if (!userGuid.empty()) reqBody["user_guid"] = userGuid;
    if (!playLink.empty()) reqBody["play_link"] = playLink;

    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{10000});
            if (!resp.empty()) {
                nlohmann::json j = nlohmann::json::parse(resp);
                if (j.value("code", 0) != 0) {
                    brls::Logger::warning("FnosClient::recordPlayStatus server error: {}", resp);
                }
            }
            if (success) brls::sync(success);
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::recordPlayStatus failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::removePlayRecord(const std::string& guid,
                                  std::function<void()> success,
                                  OnError error) {
    std::string path = "/v/api/v1/play/record";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {{"item_guid", guid}};
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::del(url, bodyStr, headers, HTTP::Timeout{10});
            if (!resp.empty()) {
                nlohmann::json j = nlohmann::json::parse(resp);
                if (j.value("code", 0) != 0) {
                    std::string msg = j.value("msg", "Failed to remove play record");
                    if (error) brls::sync(std::bind(error, msg));
                    return;
                }
            }
            if (success) brls::sync(success);
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::removePlayRecord failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::setPlayConfig(const std::string& guid, int skipOpening, int skipEnding,
                               std::function<void()> success,
                               OnError error) {
    std::string path = "/v/api/v1/play/setConfigByItem";
    std::string url = baseUrl + path;

    nlohmann::json reqBody = {
        {"guid", guid},
        {"skip_opening", skipOpening},
        {"skip_ending", skipEnding}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from play/setConfigByItem"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) == 0) {
                if (success) brls::sync(success);
            } else {
                std::string msg = j.value("msg", "Failed to save play config");
                if (error) brls::sync(std::bind(error, msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::setPlayConfig failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::markWatched(const std::string& guid, bool watched,
                             std::function<void()> success,
                             OnError error) {
    std::string path = "/v/api/v1/item/watched";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {{"guid", guid}};
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, watched, success, error]() {
        try {
            if (watched) {
                HTTP::post(url, bodyStr, headers, HTTP::Timeout{10});
            } else {
                // DELETE
                HTTP::del(url, bodyStr, headers, HTTP::Timeout{10});
            }
            if (success) brls::sync(success);
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::markWatched failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::toggleFavorite(const std::string& guid, bool isFavorite,
                               std::function<void()> success,
                               OnError error) {
    std::string path = "/v/api/v1/item/favorite";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {{"guid", guid}};
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, isFavorite, success, error]() {
        try {
            if (isFavorite) {
                HTTP::put(url, bodyStr, headers, HTTP::Timeout{10});
            } else {
                HTTP::del(url, bodyStr, headers, HTTP::Timeout{10});
            }
            if (success) brls::sync(success);
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::toggleFavorite failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getFavoriteList(int page, int pageSize, const std::string& type,
                                 std::function<void(const std::vector<PlayListItem>& items)> success,
                                 OnError error) {
    std::string path = "/v/api/v1/favorite/list";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {
        {"page", page},
        {"page_size", pageSize}
    };
    if (!type.empty()) {
        reqBody["type"] = type;
    }
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from favorite/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<PlayListItem>> apiResp = j.get<ApiResponse<std::vector<PlayListItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getFavoriteList failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getStreamInfo(const std::string& guid,
                               std::function<void(const StreamInfoSummary& summary)> success,
                               OnError error) {
    std::string path = "/v/api/v1/stream/list/" + guid;
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{10000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from stream/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) != 0 || !j.contains("data") || !j["data"].is_object()) {
                if (error) brls::sync(std::bind(error, j.value("msg", "Failed to get stream/list")));
                return;
            }
            const auto& d = j["data"];
            StreamInfoSummary summary;
            if (d.contains("video_streams") && d["video_streams"].is_array() && !d["video_streams"].empty()) {
                const auto& v = d["video_streams"][0];
                if (v.is_object()) {
                    summary.video_codec = v.value("codec_name", "");
                    summary.width = v.value("coded_width", 0);
                    summary.height = v.value("coded_height", 0);
                    summary.color_range = v.value("color_range_type", "");
                }
            }
            if (d.contains("audio_streams") && d["audio_streams"].is_array() && !d["audio_streams"].empty()) {
                const auto& a = d["audio_streams"][0];
                if (a.is_object()) {
                    summary.audio_codec = a.value("codec_name", "");
                    summary.audio_channels = a.value("channel_layout", "");
                }
            }
            if (d.contains("files") && d["files"].is_array() && !d["files"].empty()) {
                const auto& f = d["files"][0];
                if (f.is_object()) {
                    std::string fpath = f.value("path", "");
                    size_t dot = fpath.find_last_of('.');
                    if (dot != std::string::npos && dot + 1 < fpath.size()) {
                        summary.container = fpath.substr(dot + 1);
                    }
                }
            }
            if (success) brls::sync(std::bind(success, summary));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getStreamInfo failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getAuthDirs(std::function<void(const std::vector<AuthDirItem>& dirs)> success,
                             OnError error) {
    std::string path = "/v/api/v1/server/getAppAuthorizedDir";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{10000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from getAppAuthorizedDir"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) != 0 || !j.contains("data") || !j["data"].is_object()) {
                if (error) brls::sync(std::bind(error, j.value("msg", "Failed to get authorized dirs")));
                return;
            }
            std::vector<AuthDirItem> dirs;
            const auto& d = j["data"];
            if (d.contains("authDirList") && d["authDirList"].is_array()) {
                dirs = d["authDirList"].get<std::vector<AuthDirItem>>();
            }
            if (success) brls::sync(std::bind(success, dirs));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getAuthDirs failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::browseServerPath(const std::string& dirPath,
                                  std::function<void(const std::vector<AuthDirItem>& items)> success,
                                  OnError error) {
    std::string path = "/v/api/v1/server/path";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {{"path", dirPath}};
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from server/path"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<AuthDirItem>> apiResp = j.get<ApiResponse<std::vector<AuthDirItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::browseServerPath failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::markSubtitle(const std::string& mediaGuid, const std::string& filepath,
                              std::function<void(const SubtitleStreamItem& stream)> success,
                              OnError error) {
    std::string path = "/v/api/v1/subtitle/mark";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {
        {"media_guid", mediaGuid},
        {"filepaths", {filepath}}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);
    std::string currentBaseUrl = this->baseUrl;

    brls::async([url, bodyStr, headers, currentBaseUrl, success, error]() {
        try {
            std::string resp = HTTP::put(url, bodyStr, headers, HTTP::Timeout{15000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from subtitle/mark"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<SubtitleStreamItem> apiResp = j.get<ApiResponse<SubtitleStreamItem>>();
            if (apiResp.isSuccess()) {
                if (!apiResp.data.url.empty()) {
                    if (apiResp.data.url.rfind("http://", 0) != 0 && apiResp.data.url.rfind("https://", 0) != 0) {
                        if (apiResp.data.url.front() != '/') apiResp.data.url = "/" + apiResp.data.url;
                        apiResp.data.url = currentBaseUrl + apiResp.data.url;
                    }
                } else if (!apiResp.data.guid.empty()) {
                    apiResp.data.url = currentBaseUrl + "/v/api/v1/subtitle/dl/" + apiResp.data.guid;
                }
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::markSubtitle failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::fetchSubtitleToLocal(const std::string& subUrl, const std::string& savePath,
                                      std::function<void(const std::string& localPath)> success,
                                      OnError error) {
    if (subUrl.empty() || savePath.empty()) {
        if (error) error("Invalid subtitle url or path");
        return;
    }

    std::vector<std::string> headers;
    if (!baseUrl.empty() && subUrl.rfind(baseUrl, 0) == 0) {
        std::string subPath = subUrl.substr(baseUrl.size());
        size_t qPos = subPath.find('?');
        if (qPos != std::string::npos) {
            subPath = subPath.substr(0, qPos);
        }
        if (subPath.empty()) subPath = "/";
        headers = buildHeaders(subPath, "");
    }

    brls::async([subUrl, savePath, headers, success, error]() {
        try {
            HTTP http;
            std::ostringstream body;
            HTTP::set_option(http, headers, HTTP::Timeout{15000});
            http._get(subUrl, &body);
            int code = http.responseCode();
            std::string data = body.str();
            if (code < 200 || code >= 300) {
                brls::Logger::error("FnosClient::fetchSubtitleToLocal HTTP {} for {}", code, subUrl);
                if (error) brls::sync(std::bind(error, "HTTP " + std::to_string(code)));
                return;
            }
            if (data.empty()) {
                if (error) brls::sync(std::bind(error, "Downloaded subtitle is empty"));
                return;
            }
            if (data.front() == '{' && data.find("\"code\"") != std::string::npos) {
                brls::Logger::error("FnosClient::fetchSubtitleToLocal received JSON error: {}", data.substr(0, 200));
                if (error) brls::sync(std::bind(error, "Server returned JSON error instead of subtitle"));
                return;
            }
            std::filesystem::path p(savePath);
            if (p.has_parent_path()) {
                std::filesystem::create_directories(p.parent_path());
            }
            std::ofstream ofs(savePath, std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) {
                if (error) brls::sync(std::bind(error, "Failed to open local subtitle file for writing"));
                return;
            }
            ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
            ofs.close();
            if (success) brls::sync(std::bind(success, savePath));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::fetchSubtitleToLocal failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getUserData(const std::string& key,
                             std::function<void(const std::string& value)> success,
                             OnError error) {
    std::string path = "/v/api/v1/user/getData";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {{"key", key}};
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{10000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from user/getData"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) == 0 && j.contains("data") && j["data"].is_object()) {
                std::string val = j["data"].value("value", "");
                if (success) brls::sync(std::bind(success, val));
            } else {
                if (error) brls::sync(std::bind(error, j.value("msg", "Failed to get user data")));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getUserData failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::setUserData(const std::string& key, const std::string& value,
                             std::function<void()> success,
                             OnError error) {
    std::string path = "/v/api/v1/user/setData";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {
        {"key", key},
        {"value", value}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{10000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from user/setData"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) == 0) {
                if (success) brls::sync(success);
            } else {
                if (error) brls::sync(std::bind(error, j.value("msg", "Failed to set user data")));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::setUserData failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::search(const std::string& query,
                        std::function<void(const std::vector<PlayListItem>& results)> success,
                        OnError error) {
    std::string cleanPath = "/v/api/v1/search/list";
    std::string rawQuery = "q=" + query;

    char* escaped = curl_escape(query.c_str(), static_cast<int>(query.size()));
    std::string escapedQuery = escaped ? std::string(escaped) : query;
    if (escaped) curl_free(escaped);

    std::string url = baseUrl + cleanPath + "?q=" + escapedQuery;
    // Pass rawQuery as paramContent so '&' inside search keywords is not split by normalizeQuery
    auto headers = buildHeaders(cleanPath, rawQuery);

    brls::Logger::info("FnosClient::search: query='{}', url='{}'", query, url);

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{15});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty search response"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<PlayListItem>> apiResp = j.get<ApiResponse<std::vector<PlayListItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::search failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::logout(std::function<void()> success, OnError error) {
    std::string path = "/v/api/v1/user/logout";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            HTTP::post(url, "", headers, HTTP::Timeout{10000});
            if (success) brls::sync(success);
        } catch (const std::exception& e) {
            brls::Logger::warning("FnosClient::logout failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::searchSubtitles(const std::string& mediaGuid, const std::string& lan,
                                 std::function<void(const std::vector<SearchSubtitleItem>& subtitles)> success,
                                 OnError error) {
    std::string path = "/v/api/v1/subtitle/search";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {
        {"lan", lan.empty() ? "zh" : lan},
        {"media_guid", mediaGuid}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from subtitle/search"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            if (j.value("code", -1) != 0 || !j.contains("data") || !j["data"].is_object()) {
                if (error) brls::sync(std::bind(error, j.value("msg", "Subtitle search failed")));
                return;
            }
            std::vector<SearchSubtitleItem> list;
            const auto& data = j["data"];
            if (data.contains("subtitles") && data["subtitles"].is_array()) {
                list = data["subtitles"].get<std::vector<SearchSubtitleItem>>();
            }
            if (success) brls::sync(std::bind(success, list));
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::searchSubtitles failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::downloadSubtitle(const std::string& mediaGuid, const std::string& trimId, int syncDownload,
                                  std::function<void(const SubtitleStreamItem& stream)> success,
                                  OnError error) {
    std::string path = "/v/api/v1/subtitle/download";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {
        {"media_guid", mediaGuid},
        {"trim_id", trimId},
        {"sync_download", syncDownload}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);
    std::string currentBaseUrl = this->baseUrl;

    brls::async([url, bodyStr, headers, currentBaseUrl, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{20000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from subtitle/download"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<SubtitleStreamItem> apiResp = j.get<ApiResponse<SubtitleStreamItem>>();
            if (apiResp.isSuccess()) {
                SubtitleStreamItem item = apiResp.data;
                if (!item.url.empty()) {
                    if (item.url.rfind("http://", 0) != 0 && item.url.rfind("https://", 0) != 0) {
                        if (item.url.front() != '/') item.url = "/" + item.url;
                        item.url = currentBaseUrl + item.url;
                    }
                } else if (!item.guid.empty()) {
                    item.url = currentBaseUrl + "/v/api/v1/subtitle/dl/" + item.guid;
                }
                if (success) brls::sync(std::bind(success, item));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg.empty() ? "Subtitle download failed" : apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::downloadSubtitle failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::deleteSubtitle(const std::string& subtitleGuid, const std::string& label,
                                std::function<void()> success,
                                OnError error) {
    if (subtitleGuid.empty()) {
        if (error) error("subtitle_guid is empty");
        return;
    }
    std::string path = "/v/api/v1/subtitle/del";
    std::string url = baseUrl + path;
    nlohmann::json reqBody = {
        {"subtitle_guid", subtitleGuid},
        {"label", label}
    };
    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::del(url, bodyStr, headers, HTTP::Timeout{15});
            if (!resp.empty()) {
                nlohmann::json j = nlohmann::json::parse(resp);
                if (j.value("code", 0) != 0) {
                    std::string msg = j.value("msg", "Failed to delete subtitle");
                    if (error) brls::sync(std::bind(error, msg));
                    return;
                }
            }
            if (success) brls::sync(success);
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::deleteSubtitle failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getFilterTags(const std::string& ancestorGuid,
                               std::function<void(const FilterTagList& tags)> success,
                               OnError error) {
    std::string path = "/v/api/v1/tag/list?ancestor_guid=" + ancestorGuid + "&is_favorite=0";
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{10000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from tag/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<FilterTagList> apiResp = j.get<ApiResponse<FilterTagList>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getFilterTags failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getGenres(const std::string& lan,
                           std::function<void(const std::vector<MediaGenreItem>& genres)> success,
                           OnError error) {
    std::string path = "/v/api/v1/tag/genres?lan=" + (lan.empty() ? std::string("zh-CN") : lan);
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{10000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from tag/genres"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<MediaGenreItem>> apiResp = j.get<ApiResponse<std::vector<MediaGenreItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getGenres failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getCountries(const std::string& lan,
                              std::function<void(const std::vector<MediaCountryItem>& countries)> success,
                              OnError error) {
    std::string path = "/v/api/v1/tag/iso3166?lan=" + (lan.empty() ? std::string("zh-CN") : lan);
    std::string url = baseUrl + path;
    auto headers = buildHeaders(path, "");

    brls::async([url, headers, success, error]() {
        try {
            std::string resp = HTTP::get(url, headers, HTTP::Timeout{10000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from tag/iso3166"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<std::vector<MediaCountryItem>> apiResp = j.get<ApiResponse<std::vector<MediaCountryItem>>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getCountries failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

void FnosClient::getItemListWithFilter(const std::string& ancestorGuid, int page, int pageSize,
                                       const ItemFilterOptions& filter,
                                       std::function<void(const ItemListResponse& resp)> success,
                                       OnError error) {
    std::string path = "/v/api/v1/item/list";
    std::string url = baseUrl + path;

    nlohmann::json tagsJson = nlohmann::json::object();
    if (filter.genres > 0) tagsJson["genres"] = filter.genres;
    if (!filter.locate.empty()) tagsJson["locate"] = filter.locate;
    if (!filter.decade.empty()) tagsJson["decade"] = filter.decade;
    if (!filter.resolution.empty()) tagsJson["resolution"] = filter.resolution;
    if (!filter.watched.empty()) tagsJson["watched"] = filter.watched;
    if (!filter.type.empty()) {
        if (filter.type == "Video") {
            tagsJson["type"] = nlohmann::json::array({"Directory", "Video"});
        } else {
            tagsJson["type"] = nlohmann::json::array({filter.type});
        }
    } else {
        // 默认排除单集 (Episode)，只列出电影/剧集主体/目录/其他视频（对齐 getItemList 与 FNTV）
        tagsJson["type"] = nlohmann::json::array({"Movie", "TV", "Directory", "Video"});
    }

    nlohmann::json reqBody = {
        {"ancestor_guid", ancestorGuid},
        {"page", page},
        {"page_size", pageSize},
        {"sort_column", filter.sort_column.empty() ? "create_time" : filter.sort_column},
        {"sort_type", filter.sort_type.empty() ? "DESC" : filter.sort_type},
        {"exclude_grouped_video", 1}
    };
    if (!tagsJson.empty()) {
        reqBody["tags"] = tagsJson;
    }

    std::string bodyStr = reqBody.dump();
    auto headers = buildHeaders(path, bodyStr);

    brls::async([url, bodyStr, headers, success, error]() {
        try {
            std::string resp = HTTP::post(url, bodyStr, headers, HTTP::Timeout{15000});
            if (resp.empty()) {
                if (error) brls::sync(std::bind(error, "Empty response from item/list"));
                return;
            }
            nlohmann::json j = nlohmann::json::parse(resp);
            ApiResponse<ItemListResponse> apiResp = j.get<ApiResponse<ItemListResponse>>();
            if (apiResp.isSuccess()) {
                if (success) brls::sync(std::bind(success, apiResp.data));
            } else {
                if (error) brls::sync(std::bind(error, apiResp.msg));
            }
        } catch (const std::exception& e) {
            brls::Logger::error("FnosClient::getItemListWithFilter failed: {}", e.what());
            if (error) brls::sync(std::bind(error, std::string(e.what())));
        }
    });
}

} // namespace fnos
