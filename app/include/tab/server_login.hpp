/*
    Copyright 2026 FnosSwitch
    飞牛影视 (FNTV) 风格登录页
*/

#pragma once

#include <borealis.hpp>

#include "view/fnos_input_field.hpp"
#include "view/qr_image.hpp"

class ServerLogin : public brls::Box {
public:
    ServerLogin(const std::string& name, const std::string& url, const std::string& user = "",
                const std::string& serverId = "");
    ~ServerLogin();

    bool onSignin();

private:
    BRLS_BIND(brls::Label, labelTitle, "login/title");
    BRLS_BIND(brls::Label, labelServer, "login/server");
    BRLS_BIND(brls::Button, btnSwitchServer, "login/switch_server");
    BRLS_BIND(brls::Button, btnTabQr, "login/tab_qr");
    BRLS_BIND(brls::Button, btnTabAccount, "login/tab_account");
    BRLS_BIND(brls::Box, panelQr, "login/panel_qr");
    BRLS_BIND(brls::Box, panelAccount, "login/panel_account");
    BRLS_BIND(QRImage, qrImage, "login/qr");
    BRLS_BIND(brls::Label, labelQrCode, "login/code");
    BRLS_BIND(brls::Label, labelQrState, "login/qr_state");
    BRLS_BIND(brls::Button, btnQrRefresh, "login/qr_refresh");
    BRLS_BIND(FnosInputField, inputUser, "login/user");
    BRLS_BIND(FnosInputField, inputPass, "login/pass");
    BRLS_BIND(brls::Button, btnSignin, "login/signin");

    std::string url;
    std::string serverId;
    std::string serverName;

    std::string qrCode;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
    brls::RepeatingTimer qrTimer;

    void showQrTab();
    void showAccountTab();
    void fetchQrCode();
    void startQrPolling();
    void onAuthSuccess(const std::string& token);
};
