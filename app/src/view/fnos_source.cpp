#include "view/fnos_source.hpp"
#include "view/video_card.hpp"
#include "view/fnos_detail_view.hpp"
#include "view/fnos_person_view.hpp"
#include "view/fnos_folder_view.hpp"
#include "view/fnos_player_view.hpp"
#include "api/fnos/client.hpp"
#include "utils/dialog.hpp"
#include "utils/image.hpp"
#include "utils/misc.hpp"
#include <borealis/core/logger.hpp>

FnosDataSource::FnosDataSource(const std::vector<fnos::PlayListItem>& items, bool isContinueWatch,
                               std::function<void()> onRefresh)
    : items(items), isContinueWatch(isContinueWatch), onRefresh(onRefresh) {}

void FnosDataSource::appendData(const std::vector<fnos::PlayListItem>& data) {
    items.insert(items.end(), data.begin(), data.end());
}

void FnosDataSource::playItem(const fnos::PlayListItem& item, bool fromStart) {
    brls::Logger::info("FnosDataSource::playItem: title={} guid={} fromStart={}", item.title, item.guid, fromStart);
    int64_t seek = 0;
    if (!fromStart) {
        seek = (item.ts > 0 && item.duration > 0 && item.ts < item.duration - 10) ? item.ts : 0;
    }
    FnosPlayerView::play(item, seek, {}, 0, fromStart);
}

RecyclingGridItem* FnosDataSource::cellForRow(RecyclingView* recycler, size_t index) {
    VideoCardCell* cell = dynamic_cast<VideoCardCell*>(recycler->dequeueReusableCell("Cell"));
    if (!cell) {
        cell = VideoCardCell::create();
    }

    if (index >= items.size()) return cell;
    const auto& item = items[index];

    cell->labelTitle->setText(item.getDisplayTitle());
    cell->labelExt->setText("");
    cell->labelRating->setText(fnos::formatVoteAverage(item.vote_average));
    cell->setWatched(item.watched == 1);

    if (item.duration > 0 && item.ts > 0) {
        float progress = static_cast<float>(item.ts) / static_cast<float>(item.duration);
        if (progress > 0.0f && progress < 1.0f) {
            cell->rectProgress->setVisibility(brls::Visibility::VISIBLE);
            cell->rectProgress->setWidthPercentage(progress * 100.0f);
        } else {
            cell->rectProgress->setVisibility(brls::Visibility::GONE);
        }
    } else {
        cell->rectProgress->setVisibility(brls::Visibility::GONE);
    }

    // Load scaled cover image (w=300 to minimize Switch RAM consumption)
    std::string posterUrl = fnos::FnosClient::instance().getPosterUrl(item.poster, 300);
    if (!posterUrl.empty()) {
        Image::with(cell->picture, posterUrl, fnos::FnosClient::instance().getImageHeaders(posterUrl));
    } else {
        cell->picture->setImageFromRes("img/video-card-bg.png");
    }

    // Click handler -> Open FnosDetailView
    cell->registerClickAction([item](brls::View* view) {
        FnosDataSource::handleItemClick(item);
        return true;
    });

    if (!item.isPerson()) {
        auto refreshCb = this->onRefresh;
        bool isContinue = this->isContinueWatch;
        cell->registerAction("操作", brls::BUTTON_X, [item, cell, refreshCb, isContinue](brls::View*) mutable {
            if (isContinue) {
                // 继续观看行：支持从头播放 / 移出继续观看 / 标记为已看 / 查看详情
                bool canRestart = item.hasResumeProgress();
                std::vector<std::string> options;
                if (canRestart) options.push_back("从头播放");
                options.push_back("移出继续观看");
                options.push_back("标记为已看");
                options.push_back("查看详情");
                brls::Dropdown* dropdown = new brls::Dropdown(
                    item.getDisplayTitle(), options,
                    [item, refreshCb, canRestart](int selected) {
                        int index = selected;
                        if (canRestart) {
                            if (selected == 0) {
                                FnosDataSource::playItem(item, true);
                                return;
                            }
                            index = selected - 1;
                        }
                        if (index == 0) {
                            fnos::FnosClient::instance().removePlayRecord(
                                item.guid,
                                [refreshCb]() {
                                    brls::Application::notify("已移出继续观看");
                                    if (refreshCb) refreshCb();
                                },
                                [](const std::string& err) {
                                    Dialog::show("移出失败: " + err);
                                });
                        } else if (index == 1) {
                            fnos::FnosClient::instance().markWatched(
                                item.guid, true,
                                [refreshCb]() {
                                    brls::Application::notify("已标记为已看");
                                    if (refreshCb) refreshCb();
                                },
                                [](const std::string& err) {
                                    Dialog::show("标记失败: " + err);
                                });
                        } else if (index == 2) {
                            FnosDataSource::handleItemClick(item);
                        }
                    },
                    0);
                brls::Application::pushActivity(new brls::Activity(dropdown));
                return true;
            }

            // 通用卡片快捷菜单：收藏 / 取消收藏、标记已看 / 未看、进入详情
            bool isFav = (item.is_favorite == 1);
            bool isWatched = (item.watched == 1);
            std::vector<std::string> options = {
                isFav ? "取消收藏" : "收藏",
                isWatched ? "标记为未看" : "标记为已看",
                "查看详情"
            };
            brls::Dropdown* dropdown = new brls::Dropdown(
                item.getDisplayTitle(), options,
                [item, cell, refreshCb, isFav, isWatched](int selected) mutable {
                    if (selected == 0) {
                        bool nextFav = !isFav;
                        fnos::FnosClient::instance().toggleFavorite(
                            item.guid, nextFav,
                            [cell, refreshCb, nextFav]() {
                                if (cell) cell->setFavorite(nextFav);
                                brls::Application::notify(nextFav ? "已添加到收藏" : "已取消收藏");
                                if (refreshCb) refreshCb();
                            },
                            [](const std::string& err) {
                                Dialog::show("收藏操作失败: " + err);
                            });
                    } else if (selected == 1) {
                        bool nextWatched = !isWatched;
                        fnos::FnosClient::instance().markWatched(
                            item.guid, nextWatched,
                            [cell, refreshCb, nextWatched]() {
                                if (cell) cell->setWatched(nextWatched);
                                brls::Application::notify(nextWatched ? "已标记为已看" : "已标记为未看");
                                if (refreshCb) refreshCb();
                            },
                            [](const std::string& err) {
                                Dialog::show("状态更新失败: " + err);
                            });
                    } else if (selected == 2) {
                        FnosDataSource::handleItemClick(item);
                    }
                },
                0);
            brls::Application::pushActivity(new brls::Activity(dropdown));
            return true;
        });
    }

    return cell;
}

void FnosDataSource::onItemSelected(brls::Box* recycler, size_t index) {
    if (index < items.size()) {
        FnosDataSource::handleItemClick(items[index]);
    }
}

void FnosDataSource::handleItemClick(const fnos::PlayListItem& item) {
    // Person (actor) entries have no media detail, open the person page instead
    if (item.isPerson()) {
        fnos::ActorItem actor;
        actor.item_guid = item.guid;
        actor.person_guid = item.getPersonGuid();
        actor.name = item.title;
        actor.profile_path = item.poster;
        fnos::openPersonView(actor);
        return;
    }
    // Directory entries are browsed in the folder view
    if (item.isDirectory()) {
        fnos::openFolderView(item.guid, item.title);
        return;
    }
    // LiveChannel opens the player directly
    if (item.isLiveChannel()) {
        FnosPlayerView::play(item, 0);
        return;
    }
    // Movie / Episode / Season / TV / Video open the media detail
    FnosDetailView* detailView = new FnosDetailView(item);
    brls::Application::pushActivity(new brls::Activity(detailView));
}
