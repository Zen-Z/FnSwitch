#include "tab/server_add.hpp"
#include "tab/server_login.hpp"
#include "utils/config.hpp"
#include "utils/dialog.hpp"
#include "api/fnos/client.hpp"
#include "api/fnos/md5.hpp"
#include "api/http.hpp"

using namespace brls::literals;  // for _i18n

ServerAdd::ServerAdd() {
    this->inflateFromXMLRes("xml/tabs/server_add.xml");
    brls::Logger::debug("ServerAdd: create for fnOS");

    inputUrl->init("IP / 域名 / FN ID", "", [](std::string) {}, "例如 192.168.1.100 或 FN ID", "", 255);
    inputPort->init("端口", "5666", [](std::string) {}, "默认 5666 (HTTPS 5667)", "", 5);
    cellHttps->init("HTTPS 协议", false, [this](bool val) {
        if (val && this->inputPort->getValue() == "5666") {
            this->inputPort->setValue("5667");
        } else if (!val && this->inputPort->getValue() == "5667") {
            this->inputPort->setValue("5666");
        }
    });

    btnConnect->registerClickAction([this](...) { return this->onConnect(); });
}

ServerAdd::~ServerAdd() { brls::Logger::debug("ServerAdd Activity: delete"); }

brls::View* ServerAdd::getDefaultFocus() { return this->inputUrl; }

bool ServerAdd::onConnect() {
    std::string rawInput = this->inputUrl->getValue();
    // 去除前后空白字符
    while (!rawInput.empty() && (rawInput.front() == ' ' || rawInput.front() == '\t')) rawInput.erase(rawInput.begin());
    while (!rawInput.empty() && (rawInput.back() == ' ' || rawInput.back() == '\t' || rawInput.back() == '/')) rawInput.pop_back();

    if (rawInput.empty()) {
        Dialog::show("请输入飞牛私有云地址（局域网 IP、域名或 FN ID）");
        return false;
    }

    std::string portStr = this->inputPort->getValue();
    while (!portStr.empty() && (portStr.front() == ' ' || portStr.front() == '\t')) portStr.erase(portStr.begin());
    while (!portStr.empty() && (portStr.back() == ' ' || portStr.back() == '\t')) portStr.pop_back();
    if (portStr.empty()) {
        portStr = this->cellHttps->isOn() ? "5667" : "5666";
    }

    bool isHttps = this->cellHttps->isOn();

    brls::Application::blockInputs();
    this->btnConnect->setTextColor(brls::Application::getTheme().getColor("font/grey"));

    ASYNC_RETAIN
    brls::async([ASYNC_TOKEN, rawInput, portStr, isHttps]() {
        std::string chosenBaseUrl;
        std::string errorMsg;

        // 1. 判断是否是纯 FN ID
        if (fnos::FnosClient::isFnId(rawInput)) {
            brls::Logger::info("ServerAdd: detected FN ID, performing cloud resolution...");
            auto resolveRes = fnos::FnosClient::resolveFnId(rawInput);
            if (resolveRes.success) {
                chosenBaseUrl = resolveRes.chosenUrl;
            } else {
                errorMsg = "FN ID 解析失败: " + resolveRes.errorMsg;
            }
        } else {
            // 2. IP、完整 URL 或域名
            if (rawInput.rfind("http://", 0) == 0 || rawInput.rfind("https://", 0) == 0) {
                chosenBaseUrl = rawInput;
            } else {
                std::string scheme = isHttps ? "https://" : "http://";
                // 检查用户是否已经写了端口号 (例如 192.168.1.100:5666)
                if (rawInput.find(':') != std::string::npos) {
                    chosenBaseUrl = scheme + rawInput;
                } else {
                    chosenBaseUrl = scheme + rawInput + ":" + portStr;
                }
            }
        }

        brls::sync([ASYNC_TOKEN, rawInput, chosenBaseUrl, errorMsg]() {
            ASYNC_RELEASE
            brls::Application::unblockInputs();
            this->btnConnect->setTextColor(brls::Application::getTheme().getColor("color/white"));

            if (!errorMsg.empty()) {
                Dialog::show(errorMsg);
                return;
            }

            brls::Logger::info("ServerAdd: connecting to normalized URL: {}", chosenBaseUrl);
            std::string serverId = "fnos_" + fnos::MD5::hash(chosenBaseUrl).substr(0, 12);
            std::string serverName = "飞牛影视 (" + rawInput + ")";
            AppServer s = {
                .name = serverName,
                .id = serverId,
                .urls = {chosenBaseUrl},
            };
            AppConfig::instance().addServer(s);
            this->present(new ServerLogin(s.name, s.urls.front(), "", s.id));
        });
    });

    return true;
}
