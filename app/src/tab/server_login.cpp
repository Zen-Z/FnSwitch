/*
    Copyright 2023 dragonflylee
    Copyright 2026 FnosSwitch

    飞牛影视 (FNTV) 风格登录页：
    - 顶部展示品牌与当前服务器信息，可一键切换服务器
    - 提供「扫码登录 / 账号登录」两种方式（与飞牛影视 TV 端一致）
    - 移除 JellyFin 原有的标题栏、分割线与免责声明等界面元素
*/

#include "tab/server_login.hpp"
#include "activity/main_activity.hpp"
#include "api/fnos/client.hpp"
#include "api/fnos/md5.hpp"
#include "utils/config.hpp"
#include "utils/dialog.hpp"
#include <borealis/core/timer.hpp>

using namespace brls::literals;  // for _i18n

static std::string base64_encode(const std::string& in) {
    static const char* b64_chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (unsigned char c : in) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(b64_chars[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(b64_chars[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}

ServerLogin::ServerLogin(const std::string& name, const std::string& url, const std::string& user,
                         const std::string& serverId)
    : url(url), serverId(serverId), serverName(name) {
    this->inflateFromXMLRes("xml/tabs/server_login.xml");
    brls::Logger::debug("ServerLogin: create {}", url);

    if (this->serverId.empty()) {
        for (const auto& s : AppConfig::instance().getServers()) {
            for (const auto& u : s.urls) {
                if (u == url) {
                    this->serverId = s.id;
                    break;
                }
            }
            if (!this->serverId.empty()) break;
        }
        if (this->serverId.empty()) {
            this->serverId = "fnos_" + fnos::MD5::hash(url).substr(0, 12);
        }
    }

    // 顶部：品牌 + 服务器信息
    this->labelTitle->setText("飞牛影视");
    std::string serverText = this->serverName.empty() ? "飞牛私有云 (fnOS)" : this->serverName;
    if (!this->url.empty()) serverText += "  ·  " + this->url;
    this->labelServer->setText(serverText);

    this->btnSwitchServer->registerClickAction([this](brls::View*) {
        this->qrTimer.stop();
        this->dismiss();
        return true;
    });

    // 登录方式切换
    this->btnTabQr->registerClickAction([this](brls::View*) {
        this->showQrTab();
        return true;
    });
    this->btnTabAccount->registerClickAction([this](brls::View*) {
        this->showAccountTab();
        return true;
    });
    this->btnQrRefresh->registerClickAction([this](brls::View*) {
        this->fetchQrCode();
        return true;
    });

    // 账号登录
    this->inputUser->init("请输入用户名", false, user);
    this->inputPass->init("请输入密码", true, "", 256);
    this->btnSignin->registerClickAction([this](brls::View*) { return this->onSignin(); });

    // 访问码（远程中继访问时需要）
    this->registerAction("访问码", brls::BUTTON_X, [](brls::View*) {
        brls::Application::getImeManager()->openForText(
            [](std::string text) {
                fnos::FnosClient::instance().setAccessCode(text);
                brls::Application::notify(text.empty() ? "已清除访问码" : "已设置访问码");
            },
            "输入服务器访问码 (Access Code)", "", 64, fnos::FnosClient::instance().getAccessCode());
        return true;
    });

    this->showQrTab();
}

ServerLogin::~ServerLogin() {
    *this->alive = false;
    this->qrTimer.stop();
    brls::Logger::debug("ServerLogin Activity: delete");
}

void ServerLogin::showQrTab() {
    this->panelQr->setVisibility(brls::Visibility::VISIBLE);
    this->panelAccount->setVisibility(brls::Visibility::GONE);
    this->btnTabQr->setStyle(&brls::BUTTONSTYLE_PRIMARY);
    this->btnTabAccount->setStyle(&brls::BUTTONSTYLE_DEFAULT);

    if (this->qrCode.empty()) {
        this->fetchQrCode();
    } else {
        this->startQrPolling();
    }
}

void ServerLogin::showAccountTab() {
    this->panelQr->setVisibility(brls::Visibility::GONE);
    this->panelAccount->setVisibility(brls::Visibility::VISIBLE);
    this->btnTabQr->setStyle(&brls::BUTTONSTYLE_DEFAULT);
    this->btnTabAccount->setStyle(&brls::BUTTONSTYLE_PRIMARY);
    this->qrTimer.stop();
}

void ServerLogin::fetchQrCode() {
    this->qrTimer.stop();
    this->qrCode.clear();
    this->labelQrCode->setText("");
    this->labelQrState->setText("正在获取登录二维码...");
    this->qrImage->setImageFromQRContent("");

    fnos::FnosClient::instance().setBaseUrl(this->url);
    fnos::FnosClient::instance().generateLoginCode(
        [this, alive = this->alive](const fnos::LoginCodeResponse& resp) {
            if (!*alive) return;
            this->qrCode = resp.code;

            std::string rawUri =
                "fn://com.trim.tv/trim.media-center?platform=Switch&osver=1&clientName=FnSwitch&code=" +
                resp.code + "&event=scanLogin&deviceName=NintendoSwitch";
            std::string b64Uri = base64_encode(rawUri);

            this->qrImage->setImageFromQRContent(b64Uri);
            this->labelQrState->setText("请使用飞牛私有云 App 扫描二维码");
            this->labelQrCode->setText("授权码 " + resp.code);
            this->startQrPolling();
        },
        [this, alive = this->alive](const std::string& err) {
            if (!*alive) return;
            this->labelQrState->setText("获取二维码失败，点击右侧按钮重试");
            this->labelQrCode->setText(err);
        });
}

void ServerLogin::startQrPolling() {
    this->qrTimer.setPeriod(1500);
    this->qrTimer.setCallback([this, alive = this->alive]() {
        if (!*alive || this->qrCode.empty()) return;
        fnos::FnosClient::instance().checkLoginCode(
            this->qrCode,
            [this, alive](const fnos::LoginResponseData& data) {
                if (!*alive) return;
                if (!data.token.empty()) {
                    *alive = false;
                    this->qrTimer.stop();
                    this->labelQrState->setText("登录成功，正在进入...");
                    this->onAuthSuccess(data.token);
                }
            },
            [this, alive](const std::string& err) {
                if (!*alive) return;
                if (err.find("expired") != std::string::npos || err.find("invalid") != std::string::npos) {
                    this->qrTimer.stop();
                    this->labelQrState->setText("二维码已过期，正在刷新...");
                    this->fetchQrCode();
                }
            });
    });
    this->qrTimer.start();
}

void ServerLogin::onAuthSuccess(const std::string& token) {
    fnos::FnosClient::instance().setBaseUrl(this->url);
    fnos::FnosClient::instance().setToken(token);

    // 确保服务器信息已持久化，避免 checkLogin() 因 servers 为空而失败
    std::string sid = this->serverId.empty() ? ("fnos_" + fnos::MD5::hash(this->url).substr(0, 12)) : this->serverId;
    AppServer s = {
        .name = this->serverName.empty() ? "飞牛影视 (fnOS)" : this->serverName,
        .id = sid,
        .urls = {this->url},
    };
    AppConfig::instance().addServer(s);

    fnos::FnosClient::instance().getUserInfo(
        [this, token, sid](const fnos::UserInfo& user) {
            std::string name = user.nickname.empty() ? (user.username.empty() ? "飞牛用户" : user.username) : user.nickname;
            std::string userId = user.id.empty() ? ("fnos_user_" + sid) : user.id;
            AppUser u = {
                .id = userId,
                .name = name,
                .access_token = token,
                .server_id = sid,
                .is_admin = false,
            };
            AppConfig::instance().addUser(u, this->url);
            brls::Application::clear();
            brls::Application::pushActivity(new MainActivity(), brls::TransitionAnimation::NONE);
        },
        [this, token, sid](const std::string& err) {
            AppUser u = {
                .id = "fnos_user_" + sid,
                .name = "飞牛用户",
                .access_token = token,
                .server_id = sid,
                .is_admin = false,
            };
            AppConfig::instance().addUser(u, this->url);
            brls::Application::clear();
            brls::Application::pushActivity(new MainActivity(), brls::TransitionAnimation::NONE);
        });
}

bool ServerLogin::onSignin() {
    std::string username = this->inputUser->getValue();
    std::string password = this->inputPass->getValue();
    if (username.empty()) {
        Dialog::show("用户名不能为空");
        return false;
    }

    brls::Application::blockInputs();
    this->btnSignin->setState(brls::ButtonState::DISABLED);

    fnos::FnosClient::instance().setBaseUrl(this->url);
    fnos::FnosClient::instance().login(
        username, password,
        [this](const fnos::LoginResponseData& data) {
            this->btnSignin->setState(brls::ButtonState::ENABLED);
            brls::Application::unblockInputs();
            this->onAuthSuccess(data.token);
        },
        [this](const std::string& err) {
            this->btnSignin->setState(brls::ButtonState::ENABLED);
            brls::Application::unblockInputs();
            Dialog::show("飞牛登录失败: " + err);
        });
    return true;
}
