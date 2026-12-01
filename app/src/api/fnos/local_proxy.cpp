#include "api/fnos/local_proxy.hpp"
#include "api/fnos/client.hpp"
#include <borealis/core/logger.hpp>
#include <curl/curl.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#define CLOSE_SOCKET closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#define CLOSE_SOCKET close
#endif

namespace fnos {

namespace {

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string trimAscii(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string urlEncode(const std::string& value) {
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 3);
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[(c >> 4) & 0xF]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

std::string urlDecode(const std::string& value) {
    std::string out;
    out.reserve(value.size());
    for (size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%' && i + 2 < value.size() &&
            std::isxdigit(static_cast<unsigned char>(value[i + 1])) &&
            std::isxdigit(static_cast<unsigned char>(value[i + 2]))) {
            int hi = std::isdigit(static_cast<unsigned char>(value[i + 1]))
                         ? value[i + 1] - '0'
                         : std::tolower(static_cast<unsigned char>(value[i + 1])) - 'a' + 10;
            int lo = std::isdigit(static_cast<unsigned char>(value[i + 2]))
                         ? value[i + 2] - '0'
                         : std::tolower(static_cast<unsigned char>(value[i + 2])) - 'a' + 10;
            out.push_back(static_cast<char>((hi << 4) | lo));
            i += 2;
        } else if (value[i] == '+') {
            out.push_back(' ');
        } else {
            out.push_back(value[i]);
        }
    }
    return out;
}

bool sendAll(int fd, const char* data, size_t len) {
    size_t sent = 0;
    while (sent < len) {
#ifdef _WIN32
        int n = send(fd, data + sent, static_cast<int>(len - sent), 0);
#else
        ssize_t n = send(fd, data + sent, len - sent, 0);
#endif
        if (n <= 0) {
            return false;
        }
        sent += static_cast<size_t>(n);
    }
    return true;
}

struct ProxyTransferCtx {
    int clientFd = -1;
    int statusCode = 200;
    std::string statusLine = "HTTP/1.1 200 OK";
    std::vector<std::string> responseHeaders;
    bool headersSent = false;
    bool aborted = false;

    bool flushHeaders() {
        if (headersSent) return !aborted;
        headersSent = true;
        std::ostringstream oss;
        oss << statusLine << "\r\n";
        for (const auto& h : responseHeaders) {
            oss << h << "\r\n";
        }
        oss << "Connection: close\r\n\r\n";
        std::string hdr = oss.str();
        if (!sendAll(clientFd, hdr.data(), hdr.size())) {
            aborted = true;
            return false;
        }
        return true;
    }
};

size_t proxyHeaderCb(char* buffer, size_t size, size_t nitems, void* userdata) {
    size_t total = size * nitems;
    auto* ctx = static_cast<ProxyTransferCtx*>(userdata);
    std::string line = trimAscii(std::string(buffer, total));
    if (line.empty()) {
        return total;
    }
    if (line.rfind("HTTP/", 0) == 0) {
        // 重定向时会收到新的 HTTP 状态行，重置之前收集的响应头
        ctx->responseHeaders.clear();
        size_t sp1 = line.find(' ');
        if (sp1 != std::string::npos) {
            int code = std::atoi(line.c_str() + sp1 + 1);
            if (code > 0) ctx->statusCode = code;
            std::string reason = trimAscii(line.substr(sp1 + 1));
            ctx->statusLine = "HTTP/1.1 " + reason;
        }
        return total;
    }
    size_t colon = line.find(':');
    if (colon != std::string::npos) {
        std::string keyLower = toLowerAscii(trimAscii(line.substr(0, colon)));
        // 由本地代理按原始字节流转发，移除 chunked / connection / content-encoding
        if (keyLower == "transfer-encoding" || keyLower == "connection" ||
            keyLower == "keep-alive" || keyLower == "proxy-connection") {
            return total;
        }
        ctx->responseHeaders.push_back(line);
    }
    return total;
}

size_t proxyWriteCb(char* ptr, size_t size, size_t nmemb, void* userdata) {
    size_t total = size * nmemb;
    auto* ctx = static_cast<ProxyTransferCtx*>(userdata);
    if (ctx->aborted) return 0;
    if (!ctx->headersSent) {
        if (!ctx->flushHeaders()) return 0;
    }
    if (total > 0 && !sendAll(ctx->clientFd, ptr, total)) {
        ctx->aborted = true;
        return 0;
    }
    return total;
}

} // namespace

LocalHttpProxy& LocalHttpProxy::instance() {
    static LocalHttpProxy sInstance;
    return sInstance;
}

LocalHttpProxy::~LocalHttpProxy() {
    this->stop();
}

uint16_t LocalHttpProxy::start() {
    std::lock_guard<std::mutex> lock(this->startMutex);
    if (this->running.load() && this->port > 0) {
        return this->port;
    }

    int fd = static_cast<int>(socket(AF_INET, SOCK_STREAM, 0));
    if (fd < 0) {
        brls::Logger::error("LocalHttpProxy: socket() failed");
        return 0;
    }

    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(0);

    if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        brls::Logger::error("LocalHttpProxy: bind() failed");
        CLOSE_SOCKET(fd);
        return 0;
    }

    socklen_t addrLen = sizeof(addr);
    if (getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &addrLen) < 0) {
        brls::Logger::error("LocalHttpProxy: getsockname() failed");
        CLOSE_SOCKET(fd);
        return 0;
    }

    if (listen(fd, 16) < 0) {
        brls::Logger::error("LocalHttpProxy: listen() failed");
        CLOSE_SOCKET(fd);
        return 0;
    }

    this->listenFd = fd;
    this->port = ntohs(addr.sin_port);
    this->running.store(true);
    this->acceptThread = std::thread(&LocalHttpProxy::acceptLoop, this);
    brls::Logger::info("LocalHttpProxy: listening on 127.0.0.1:{}", this->port);
    return this->port;
}

void LocalHttpProxy::stop() {
    this->running.store(false);
    if (this->listenFd >= 0) {
        CLOSE_SOCKET(this->listenFd);
        this->listenFd = -1;
    }
    if (this->acceptThread.joinable()) {
        this->acceptThread.join();
    }
    this->port = 0;
}

void LocalHttpProxy::setUpstream(const std::string& baseUrl,
                                 const std::vector<std::string>& headers,
                                 bool autoAuthx) {
    std::lock_guard<std::mutex> lock(this->configMutex);
    this->upstreamBaseUrl = baseUrl;
    while (!this->upstreamBaseUrl.empty() && this->upstreamBaseUrl.back() == '/') {
        this->upstreamBaseUrl.pop_back();
    }
    this->defaultHeaders = headers;
    this->enableAutoAuthx = autoAuthx;
}

std::string LocalHttpProxy::proxyUrl(const std::string& url) {
    if (url.rfind("https://", 0) != 0) {
        return url;
    }
    uint16_t localPort = this->start();
    if (localPort == 0) {
        return url;
    }

    std::string base;
    {
        std::lock_guard<std::mutex> lock(this->configMutex);
        base = this->upstreamBaseUrl;
    }

    std::string prefix = "http://127.0.0.1:" + std::to_string(localPort);
    if (!base.empty() && url.rfind(base, 0) == 0) {
        std::string rest = url.substr(base.size());
        if (rest.empty() || rest.front() != '/') {
            rest = "/" + rest;
        }
        return prefix + rest;
    }

    return prefix + "/_proxy?u=" + urlEncode(url);
}

void LocalHttpProxy::acceptLoop() {
    while (this->running.load()) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        int clientFd = static_cast<int>(accept(this->listenFd, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen));
        if (clientFd < 0) {
            if (!this->running.load()) break;
            continue;
        }
        std::thread(&LocalHttpProxy::handleClient, this, clientFd).detach();
    }
}

void LocalHttpProxy::handleClient(int clientFd) {
    std::string reqBuf;
    reqBuf.reserve(2048);
    char tmp[2048];
    while (reqBuf.find("\r\n\r\n") == std::string::npos && reqBuf.size() < 32768) {
#ifdef _WIN32
        int n = recv(clientFd, tmp, sizeof(tmp), 0);
#else
        ssize_t n = recv(clientFd, tmp, sizeof(tmp), 0);
#endif
        if (n <= 0) {
            CLOSE_SOCKET(clientFd);
            return;
        }
        reqBuf.append(tmp, static_cast<size_t>(n));
    }

    size_t hdrEnd = reqBuf.find("\r\n\r\n");
    if (hdrEnd == std::string::npos) {
        CLOSE_SOCKET(clientFd);
        return;
    }

    std::istringstream iss(reqBuf.substr(0, hdrEnd));
    std::string method, target, httpVer;
    iss >> method >> target >> httpVer;
    if (method.empty() || target.empty()) {
        CLOSE_SOCKET(clientFd);
        return;
    }

    std::vector<std::string> clientHeaders;
    std::string line;
    std::getline(iss, line); // consume trailing \r
    while (std::getline(iss, line)) {
        line = trimAscii(line);
        if (line.empty()) continue;
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string keyLower = toLowerAscii(trimAscii(line.substr(0, colon)));
        if (keyLower == "host" || keyLower == "connection" || keyLower == "accept-encoding" ||
            keyLower == "proxy-connection" || keyLower == "keep-alive") {
            continue;
        }
        clientHeaders.push_back(line);
    }

    std::string base;
    std::vector<std::string> defHeaders;
    bool autoAuthx = true;
    {
        std::lock_guard<std::mutex> lock(this->configMutex);
        base = this->upstreamBaseUrl;
        defHeaders = this->defaultHeaders;
        autoAuthx = this->enableAutoAuthx;
    }

    std::string targetUrl;
    bool isExternalProxy = false;
    if (target.rfind("/_proxy?u=", 0) == 0) {
        targetUrl = urlDecode(target.substr(10));
        isExternalProxy = true;
    } else {
        if (base.empty()) {
            const char* errResp = "HTTP/1.1 502 Bad Gateway\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
            sendAll(clientFd, errResp, std::strlen(errResp));
            CLOSE_SOCKET(clientFd);
            return;
        }
        if (target.front() != '/') target = "/" + target;
        targetUrl = base + target;
    }

    CURL* easy = curl_easy_init();
    if (!easy) {
        CLOSE_SOCKET(clientFd);
        return;
    }

    ProxyTransferCtx ctx;
    ctx.clientFd = clientFd;

    curl_easy_setopt(easy, CURLOPT_URL, targetUrl.c_str());
    curl_easy_setopt(easy, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(easy, CURLOPT_SSL_VERIFYHOST, 0L);
    curl_easy_setopt(easy, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(easy, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(easy, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(easy, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(easy, CURLOPT_HEADERFUNCTION, proxyHeaderCb);
    curl_easy_setopt(easy, CURLOPT_HEADERDATA, &ctx);
    curl_easy_setopt(easy, CURLOPT_WRITEFUNCTION, proxyWriteCb);
    curl_easy_setopt(easy, CURLOPT_WRITEDATA, &ctx);

    if (method == "HEAD") {
        curl_easy_setopt(easy, CURLOPT_NOBODY, 1L);
    }

    struct curl_slist* hdrList = nullptr;
    auto hasHeaderKey = [](const std::vector<std::string>& list, const std::string& lowerKey) {
        for (const auto& item : list) {
            size_t c = item.find(':');
            if (c != std::string::npos && toLowerAscii(trimAscii(item.substr(0, c))) == lowerKey) {
                return true;
            }
        }
        return false;
    };

    for (const auto& h : clientHeaders) {
        hdrList = curl_slist_append(hdrList, h.c_str());
    }

    if (!isExternalProxy) {
        for (const auto& h : defHeaders) {
            size_t c = h.find(':');
            if (c == std::string::npos) continue;
            std::string keyLower = toLowerAscii(trimAscii(h.substr(0, c)));
            if (autoAuthx && keyLower == "authx") {
                continue; // 下面按当前请求的实际路径重新生成 Authx
            }
            if (!hasHeaderKey(clientHeaders, keyLower)) {
                hdrList = curl_slist_append(hdrList, h.c_str());
            }
        }
        if (autoAuthx) {
            size_t qPos = target.find('?');
            std::string pathOnly = (qPos != std::string::npos) ? target.substr(0, qPos) : target;
            std::string authx = "Authx: " + FnosClient::genAuthx(pathOnly, "");
            hdrList = curl_slist_append(hdrList, authx.c_str());
        }
    } else {
        for (const auto& h : defHeaders) {
            size_t c = h.find(':');
            if (c == std::string::npos) continue;
            std::string keyLower = toLowerAscii(trimAscii(h.substr(0, c)));
            if (!hasHeaderKey(clientHeaders, keyLower)) {
                hdrList = curl_slist_append(hdrList, h.c_str());
            }
        }
    }

    if (hdrList) {
        curl_easy_setopt(easy, CURLOPT_HTTPHEADER, hdrList);
    }

    CURLcode rc = curl_easy_perform(easy);
    if (!ctx.headersSent && !ctx.aborted) {
        if (rc == CURLE_OK) {
            ctx.flushHeaders();
        } else {
            brls::Logger::error("LocalHttpProxy: curl error {} for {}", curl_easy_strerror(rc), targetUrl);
            const char* errResp = "HTTP/1.1 502 Bad Gateway\r\nConnection: close\r\nContent-Length: 0\r\n\r\n";
            sendAll(clientFd, errResp, std::strlen(errResp));
        }
    }

    if (hdrList) curl_slist_free_all(hdrList);
    curl_easy_cleanup(easy);
    CLOSE_SOCKET(clientFd);
}

} // namespace fnos
