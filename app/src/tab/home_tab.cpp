#include "tab/home_tab.hpp"
#include "view/recyling_video.hpp"
#include "view/fnos_source.hpp"
#include "view/h_recycling.hpp"
#include "view/video_card.hpp"
#include "api/fnos/client.hpp"
#include "utils/keybind.hpp"
#include "utils/dialog.hpp"

using namespace brls::literals;  // for _i18n

HomeTab::HomeTab() {
    brls::Logger::debug("Tab HomeTab: create for FnSwitch");
    this->inflateFromXMLRes("xml/tabs/home.xml");

    if (this->showNextup) this->showNextup->setVisibility(brls::Visibility::GONE);
    if (this->userResume) {
        this->userResume->setTitle("继续观看");
        this->userResume->setVisibility(brls::Visibility::GONE);
    }
}

HomeTab::~HomeTab() {
    brls::Logger::debug("View HomeTab: delete");
    this->latest.clear();
}

brls::View* HomeTab::create() {
    return new HomeTab();
}

void HomeTab::doRequest() {
    this->onCreate();
}

void HomeTab::onCreate() {
    auto actionRefresh = [this](brls::View* view) {
        this->onCreate();
        return true;
    };

    this->registerAction("hints/refresh"_i18n, brls::BUTTON_BACK, actionRefresh);
    this->registerAction(KeyBind::getRefresh(), actionRefresh);

    // 清理之前动态添加的媒体库视图
    for (auto* r : this->latest) {
        this->boxHome->removeView(r);
    }
    this->latest.clear();

    std::weak_ptr<bool> weakAlive = this->alive;

    // 1. 获取继续观看列表 (对应 FNTV Android 首页顶部的继续播放卡片流)
    fnos::FnosClient::instance().getContinueWatchList(
        [this, weakAlive](const std::vector<fnos::PlayListItem>& items) {
            if (!weakAlive.lock()) return;
            if (!items.empty()) {
                this->userResume->setVisibility(brls::Visibility::VISIBLE);
                auto recyclerFrame = this->userResume->getView("recycler/videos");
                auto hFrame = dynamic_cast<HRecyclerFrame*>(recyclerFrame);
                if (hFrame) {
                    hFrame->setDataSource(new FnosDataSource(items, true, [this, weakAlive]() {
                        if (weakAlive.lock()) this->onCreate();
                    }));
                }
            } else {
                this->userResume->setVisibility(brls::Visibility::GONE);
            }
        },
        [this, weakAlive](const std::string& err) {
            if (!weakAlive.lock()) return;
            brls::Logger::warning("Failed to load continue watch list: {}", err);
            this->userResume->setVisibility(brls::Visibility::GONE);
        }
    );

    // 2. 加载我的收藏列表（若非空则展示在继续观看下方）
    RecylingVideo* favRow = new RecylingVideo();
    favRow->setTitle("我的收藏");
    favRow->setFrameHeight(310);
    favRow->setItemWidth(180);
    favRow->setPageSize(20);
    favRow->setVisibility(brls::Visibility::GONE);
    this->boxHome->addView(favRow);
    this->latest.push_back(favRow);

    fnos::FnosClient::instance().getFavoriteList(
        1, 20,
        [weakAlive, favRow](const std::vector<fnos::PlayListItem>& items) {
            if (!weakAlive.lock()) return;
            if (!items.empty()) {
                favRow->setVisibility(brls::Visibility::VISIBLE);
                auto recyclerFrame = favRow->getView("recycler/videos");
                auto hFrame = dynamic_cast<HRecyclerFrame*>(recyclerFrame);
                if (hFrame) {
                    hFrame->setDataSource(new FnosDataSource(items));
                }
            }
        },
        [](const std::string& err) {
            brls::Logger::debug("Failed to load favorite list: {}", err);
        }
    );

    // 3. 加载 IPTV 直播频道（若 NAS 配置了 IPTV 频道则展示在首页）
    RecylingVideo* iptvRow = new RecylingVideo();
    iptvRow->setTitle("IPTV 直播");
    iptvRow->setFrameHeight(240);
    iptvRow->setItemWidth(220);
    iptvRow->setPageSize(20);
    iptvRow->setVisibility(brls::Visibility::GONE);
    this->boxHome->addView(iptvRow);
    this->latest.push_back(iptvRow);

    {
        fnos::ItemFilterOptions iptvFilter;
        iptvFilter.type = "LiveChannel";
        fnos::FnosClient::instance().getItemListWithFilter(
            "", 1, 30, iptvFilter,
            [weakAlive, iptvRow](const fnos::ItemListResponse& resp) {
                if (!weakAlive.lock()) return;
                if (!resp.list.empty()) {
                    iptvRow->setVisibility(brls::Visibility::VISIBLE);
                    auto recyclerFrame = iptvRow->getView("recycler/videos");
                    auto hFrame = dynamic_cast<HRecyclerFrame*>(recyclerFrame);
                    if (hFrame) {
                        hFrame->setDataSource(new FnosDataSource(resp.list));
                    }
                }
            },
            [](const std::string& err) {
                brls::Logger::debug("Failed to load IPTV live channels: {}", err);
            }
        );
    }

    // 4. 加载飞牛媒体库列表 (对应 FNTV Android 各媒体分类流)
    fnos::FnosClient::instance().getMediaDbList(
        [this, weakAlive](const std::vector<fnos::MediaDbItem>& mediaDbs) {
            if (!weakAlive.lock()) return;
            if (mediaDbs.empty()) {
                return;
            }

            for (const auto& db : mediaDbs) {
                std::string guid = db.guid;
                std::string title = db.title;

                RecylingVideo* recyler = new RecylingVideo();
                recyler->setTitle(title);
                recyler->setFrameHeight(310);
                recyler->setItemWidth(180);
                recyler->setPageSize(24);

                this->boxHome->addView(recyler);
                this->latest.push_back(recyler);

                // Fetch items for this library
                fnos::FnosClient::instance().getItemList(
                    guid, 1, 30,
                    [weakAlive, recyler](const fnos::ItemListResponse& resp) {
                        if (!weakAlive.lock()) return;
                        if (!resp.list.empty()) {
                            auto recyclerFrame = recyler->getView("recycler/videos");
                            auto hFrame = dynamic_cast<HRecyclerFrame*>(recyclerFrame);
                            if (hFrame) {
                                hFrame->setDataSource(new FnosDataSource(resp.list));
                            }
                        } else {
                            recyler->setVisibility(brls::Visibility::GONE);
                        }
                    },
                    [weakAlive, recyler](const std::string& err) {
                        if (!weakAlive.lock()) return;
                        brls::Logger::warning("Failed to load library items: {}", err);
                        recyler->setVisibility(brls::Visibility::GONE);
                    }
                );
            }
        },
        [this, weakAlive](const std::string& err) {
            if (!weakAlive.lock()) return;
            auto dialog = new brls::Dialog("加载飞牛媒体库失败: " + err);
            dialog->addButton("重试", [this, weakAlive]() {
                if (weakAlive.lock()) this->onCreate();
            });
            dialog->addButton("取消", []() {});
            dialog->open();
        }
    );
}
