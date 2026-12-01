#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace fnos {

/**
 * 本地轻量 HTTP -> HTTPS 反向代理（基于 libcurl）。
 * 用于解决 Switch 端 libmpv/libavformat 编译时未启用 TLS/HTTPS 协议的问题。
 */
class LocalHttpProxy {
public:
    static LocalHttpProxy& instance();

    /// 启动本地监听线程（幂等，已启动则直接返回端口）
    uint16_t start();

    /// 停止本地代理
    void stop();

    /// 配置当前上游服务器基地址、默认请求头以及是否自动附加 Authx 签名
    void setUpstream(const std::string& baseUrl,
                     const std::vector<std::string>& headers,
                     bool autoAuthx = true);

    /// 若 url 为 https://，转换为本地 http://127.0.0.1:<port>/... 代理地址；否则原样返回
    std::string proxyUrl(const std::string& url);

private:
    LocalHttpProxy() = default;
    ~LocalHttpProxy();
    LocalHttpProxy(const LocalHttpProxy&) = delete;
    LocalHttpProxy& operator=(const LocalHttpProxy&) = delete;

    void acceptLoop();
    void handleClient(int clientFd);

    std::atomic<bool> running{false};
    int listenFd = -1;
    uint16_t port = 0;
    std::thread acceptThread;
    std::mutex startMutex;

    std::mutex configMutex;
    std::string upstreamBaseUrl;
    std::vector<std::string> defaultHeaders;
    bool enableAutoAuthx = true;
};

} // namespace fnos
