#include "activity/main_activity.hpp"
#include "utils/config.hpp"
#include "api/http.hpp"
#include "api/fnos/client.hpp"
#include "view/auto_tab_frame.hpp"

MainActivity::MainActivity() {
    brls::Logger::info("MainActivity: create for FnSwitch");

    auto& conf = AppConfig::instance();
    auto& client = fnos::FnosClient::instance();
    client.setBaseUrl(conf.getUrl());
    client.setToken(conf.getToken());

    if (auto* tabFrame = dynamic_cast<AutoTabFrame*>(this->getView("main/tabFrame"))) {
        auto mode = client.getConnectionMode();
        std::string modeText;
        NVGcolor dotColor = nvgRGB(76, 217, 100);
        if (mode == fnos::FnosClient::ConnectionMode::LAN) {
            modeText = "局域网";
            dotColor = nvgRGB(76, 217, 100);
        } else if (mode == fnos::FnosClient::ConnectionMode::RELAY) {
            modeText = "中继";
            dotColor = nvgRGB(255, 184, 0);
        }
        tabFrame->setSidebarStatus(modeText, dotColor, conf.getUserName());
    }
}
