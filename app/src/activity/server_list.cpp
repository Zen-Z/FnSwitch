/*
    Copyright 2023 dragonflylee
    Copyright 2026 FnosSwitch

    服务器列表页（FNTV 风格：选中服务器按 A 直接进入登录界面）
*/

#include "activity/server_list.hpp"
#include "activity/main_activity.hpp"
#include "view/auto_tab_frame.hpp"
#include "tab/server_add.hpp"
#include "tab/server_login.hpp"
#include "utils/dialog.hpp"
#include "api/fnos/client.hpp"

using namespace brls::literals;  // for _i18n

/// FNTV 风格服务器卡片：图标 + 名称 + 地址
class ServerCell : public brls::Box {
public:
    ServerCell(const AppServer& s) : server(s) {
        this->inflateFromXMLRes("xml/view/server_item.xml");

        this->setFocusSound(brls::SOUND_FOCUS_SIDEBAR);
        this->addGestureRecognizer(new brls::TapGestureRecognizer(this));

        this->labelName->setText(s.name.empty() ? "飞牛私有云 (fnOS)" : s.name);
        this->labelUrl->setText(s.urls.empty() ? "-" : s.urls.front());

        this->setCurrent(!s.urls.empty() && s.urls.front() == AppConfig::instance().getUrl());
    }

    AppServer server;

    /// 是否为当前使用的服务器
    void setCurrent(bool current) {
        this->badge->setVisibility(current ? brls::Visibility::VISIBLE : brls::Visibility::INVISIBLE);
    }

    /// 是否为当前聚焦选中的服务器
    void setSelected(bool selected) {
        auto theme = brls::Application::getTheme();
        this->setBorderColor(selected ? theme["color/app"] : theme["color/line"]);
        this->setBorderThickness(selected ? 3.0f : 2.0f);
    }

private:
    BRLS_BIND(brls::Label, labelName, "server/name");
    BRLS_BIND(brls::Label, labelUrl, "server/url");
    BRLS_BIND(brls::Label, badge, "server/badge");
};

/// FNTV 风格「添加服务器」卡片
class AddServerCell : public brls::Box {
public:
    AddServerCell() {
        this->inflateFromXMLRes("xml/view/server_add_card.xml");
        this->setFocusSound(brls::SOUND_FOCUS_SIDEBAR);
        this->addGestureRecognizer(new brls::TapGestureRecognizer(this));
    }
};

/// 已保存账号快捷登录卡片（直接放在同一滚动列表内，避免嵌套网格焦点问题）
class SavedUserCell : public brls::Box {
public:
    SavedUserCell(const AppUser& u) : user(u) {
        this->inflateFromXMLRes("xml/view/server_item.xml");
        this->setFocusSound(brls::SOUND_FOCUS_SIDEBAR);
        this->addGestureRecognizer(new brls::TapGestureRecognizer(this));

        this->labelName->setText(u.name.empty() ? u.id : u.name);
        this->labelUrl->setText("已保存账号 · 点击直接登录");
        this->badge->setText(u.id == AppConfig::instance().getUserId() ? "当前账号" : "快捷登录");
        this->badge->setVisibility(brls::Visibility::VISIBLE);
        this->icon->setImageFromRes("img/account.png");
    }

    AppUser user;

private:
    BRLS_BIND(brls::Label, labelName, "server/name");
    BRLS_BIND(brls::Label, labelUrl, "server/url");
    BRLS_BIND(brls::Label, badge, "server/badge");
    BRLS_BIND(brls::Image, icon, "server/icon");
};

ServerList::ServerList() { brls::Logger::debug("ServerList: create"); }

ServerList::~ServerList() { brls::Logger::debug("ServerList: delete"); }

void ServerList::onContentAvailable() {
    this->tabFrame->setTabChangedAction([this](size_t index) {
        if (!index) this->willAppear();
    });

    if (brls::Application::getActivitiesStack().size() > 1) {
        brls::View* tab = this->getView("tab/remote");
        if (tab) tab->setVisibility(brls::Visibility::GONE);
    }

    this->serverDetail->registerAction("main/setting/server/connect_new"_i18n, brls::BUTTON_Y, [](brls::View* view) {
        view->present(new ServerAdd());
        return true;
    });
}

void ServerList::willAppear(bool resetState) {
    this->sidebarServers->clearViews();

    auto servers = AppConfig::instance().getServers();
    std::string currentUrl = AppConfig::instance().getUrl();
    bool hasCurrent = false;
    ServerCell* firstCell = nullptr;
    ServerCell* currentCell = nullptr;

    for (const auto& s : servers) {
        if (s.urls.empty()) continue;

        auto item = new ServerCell(s);
        if (!firstCell) firstCell = item;

        item->getFocusEvent()->subscribe([this, item](brls::View* view) {
            this->setActive(view);
            this->onServer(item->server);
        });

        auto deleteAction = [this, item](brls::View*) {
            Dialog::cancelable("main/setting/server/delete"_i18n, [this, item]() {
                if (AppConfig::instance().removeServer(item->server.id)) {
                    this->willAppear();
                } else {
                    this->sidebarServers->removeView(item);
                }
            });
            return true;
        };
        item->registerAction("hints/delete"_i18n, brls::BUTTON_X, deleteAction);
        item->registerAction(brls::BRLS_KBD_KEY_DELETE, deleteAction);

        item->registerClickAction([this, item](brls::View*) {
            this->onServerSelect(item->server);
            return true;
        });

        if (s.urls.front() == currentUrl) {
            hasCurrent = true;
            currentCell = item;
            this->currentUrl = currentUrl;
        }

        this->sidebarServers->addView(item);
    }

    // 「添加服务器」卡片
    auto addCard = new AddServerCell();
    addCard->registerClickAction([](brls::View* view) {
        view->present(new ServerAdd());
        return true;
    });
    this->sidebarServers->addView(addCard);

    std::string activeServerId;
    if (!hasCurrent) {
        for (const auto& s : servers) {
            if (s.urls.empty()) continue;
            this->onServer(s);
            activeServerId = s.id;
            break;
        }
    } else {
        for (const auto& s : servers) {
            if (!s.urls.empty() && s.urls.front() == currentUrl) {
                this->onServer(s);
                activeServerId = s.id;
                break;
            }
        }
    }

    // 若当前服务器已有保存的账号，放在同一个列表下方供快捷登录
    if (!activeServerId.empty()) {
        auto users = AppConfig::instance().getUsers(activeServerId);
        if (!users.empty()) {
            auto* header = new brls::Label();
            header->setText("已保存账号（快捷登录）");
            header->setFontSize(17);
            header->setMarginTop(12);
            header->setMarginBottom(10);
            header->setTextColor(brls::Application::getTheme().getColor("font/grey"));
            this->sidebarServers->addView(header);

            for (const auto& u : users) {
                auto* userCard = new SavedUserCell(u);
                userCard->registerClickAction([this, u](brls::View*) {
                    brls::Application::blockInputs();
                    std::string url = this->getUrl();
                    fnos::FnosClient::instance().setBaseUrl(url);
                    fnos::FnosClient::instance().setToken(u.access_token);
                    fnos::FnosClient::instance().getUserInfo(
                        [u, url](const fnos::UserInfo& info) {
                            AppUser user = u;
                            if (!info.username.empty() || !info.nickname.empty()) {
                                user.name = info.nickname.empty() ? info.username : info.nickname;
                            }
                            user.is_admin = false;
                            AppConfig::instance().addUser(user, url);
                            brls::Application::unblockInputs();
                            brls::Application::clear();
                            brls::Application::pushActivity(new MainActivity(), brls::TransitionAnimation::NONE);
                        },
                        [u, url](const std::string&) {
                            AppConfig::instance().addUser(u, url);
                            brls::Application::unblockInputs();
                            brls::Application::clear();
                            brls::Application::pushActivity(new MainActivity(), brls::TransitionAnimation::NONE);
                        });
                    return true;
                });

                auto delUser = [this, u](brls::View*) {
                    Dialog::cancelable("main/setting/server/delete"_i18n, [this, u]() {
                        AppConfig::instance().removeUser(u.id);
                        this->willAppear();
                    });
                    return true;
                };
                userCard->registerAction("hints/delete"_i18n, brls::BUTTON_X, delUser);
                userCard->registerAction(brls::BRLS_KBD_KEY_DELETE, delUser);
                this->sidebarServers->addView(userCard);
            }
        }
    }

    this->updateSubtitle();

    // 默认聚焦当前服务器卡片（或第一张服务器卡片 / 添加服务器卡片）
    brls::View* defaultTarget = currentCell ? static_cast<brls::View*>(currentCell)
                                          : (firstCell ? static_cast<brls::View*>(firstCell)
                                                       : static_cast<brls::View*>(addCard));
    brls::sync([defaultTarget]() { brls::Application::giveFocus(defaultTarget); });
}

void ServerList::onServerSelect(AppServer s) {
    // 多个地址时先选择要使用的地址，选完直接进入登录界面
    if (s.urls.size() > 1) {
        auto dropdown = new brls::Dropdown("main/setting/url"_i18n, s.urls, [this, s](int selected) {
            const std::string& url = s.urls[selected];
            auto enterLogin = [this, s](const std::string& chosenUrl) {
                AppServer server = s;
                server.urls.clear();
                server.urls.push_back(chosenUrl);
                AppConfig::instance().addServer(server);
                this->currentUrl = chosenUrl;
                this->tabFrame->present(new ServerLogin(s.name, chosenUrl, "", s.id));
            };
            if (selected > 0) {
                enterLogin(url);
            } else {
                brls::sync([url, enterLogin]() {
                    brls::Application::getImeManager()->openForText(
                        enterLogin, "main/setting/url"_i18n, "", 255, url);
                });
            }
        });
        brls::Application::pushActivity(new brls::Activity(dropdown));
        return;
    }

    // 设为当前服务器并直接进入登录界面（扫码 / 账号密码）
    AppConfig::instance().addServer(s);
    std::string url = s.urls.empty() ? this->getUrl() : s.urls.front();
    this->currentUrl = url;
    this->tabFrame->present(new ServerLogin(s.name, url, "", s.id));
}

void ServerList::onServer(const AppServer& s) {
    if (!s.urls.empty()) this->currentUrl = s.urls.front();
    this->updateSubtitle();
}

void ServerList::updateSubtitle() {
    if (this->currentUrl.empty()) {
        this->labelSubtitle->setText("尚未连接服务器");
        return;
    }

    std::string name;
    for (const auto& s : AppConfig::instance().getServers()) {
        if (!s.urls.empty() && s.urls.front() == this->currentUrl && !s.name.empty()) {
            name = s.name;
            break;
        }
    }
    if (name.empty()) name = "飞牛私有云 (fnOS)";
    this->labelSubtitle->setText(name + "  ·  " + this->currentUrl);
}

std::string ServerList::getUrl() {
    if (!this->currentUrl.empty()) return this->currentUrl;
    return AppConfig::instance().getUrl();
}

void ServerList::setActive(brls::View* active) {
    for (auto item : this->sidebarServers->getChildren()) {
        ServerCell* cell = dynamic_cast<ServerCell*>(item);
        if (cell) cell->setSelected(item == active);
    }
}
