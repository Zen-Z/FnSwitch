/*
    Copyright 2023 dragonflylee
    Copyright 2026 FnosSwitch
*/

#pragma once

#include <borealis.hpp>
#include "utils/config.hpp"

class AutoTabFrame;
class ServerCell;

class ServerList : public brls::Activity {
public:
    CONTENT_FROM_XML_RES("activity/server_list.xml");

    ServerList();
    ~ServerList();

    void onContentAvailable() override;
    std::string getUrl();
    void willAppear(bool resetState = false) override;

private:
    BRLS_BIND(brls::Box, sidebarServers, "server/sidebar");
    BRLS_BIND(brls::Box, serverDetail, "server/detail");
    BRLS_BIND(brls::Label, labelSubtitle, "server/subtitle");
    BRLS_BIND(AutoTabFrame, tabFrame, "server/tabFrame");

    std::string currentUrl;

    void onServer(const AppServer& s);
    void onServerSelect(AppServer s);
    void updateSubtitle();
    void setActive(brls::View* active);
};
