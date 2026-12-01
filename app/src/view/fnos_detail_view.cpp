#include "view/fnos_detail_view.hpp"
#include "view/fnos_person_view.hpp"
#include "view/fnos_player_view.hpp"
#include "view/fnos_source.hpp"
#include "view/recycling_grid.hpp"
#include "view/video_card.hpp"
#include "api/fnos/client.hpp"
#include "utils/dialog.hpp"
#include "utils/image.hpp"
#include "utils/misc.hpp"
#include <borealis/core/logger.hpp>
#include <fmt/format.h>

namespace {

class FnosEpisodeDataSource : public RecyclingGridDataSource {
public:
    using OnEpisodeClick = std::function<void(size_t index)>;

    FnosEpisodeDataSource(const std::vector<fnos::EpisodeItem>& episodes, OnEpisodeClick onClick)
        : episodes(episodes), onClick(onClick) {}

    size_t getItemCount() override { return episodes.size(); }

    RecyclingGridItem* cellForRow(RecyclingView* recycler, size_t index) override {
        VideoCardCell* cell = dynamic_cast<VideoCardCell*>(recycler->dequeueReusableCell("Cell"));
        if (!cell) cell = VideoCardCell::create();
        if (index >= episodes.size()) return cell;

        const auto& ep = episodes[index];
        cell->labelTitle->setText(fmt::format("第{}集 {}", ep.episode_number, ep.title.empty() ? "" : ep.title));
        if (ep.duration > 0) {
            cell->labelExt->setText(misc::sec2Time(ep.duration));
        } else {
            cell->labelExt->setText("");
        }
        cell->setWatched(ep.watched == 1);

        if (ep.duration > 0 && ep.watched_ts > 0) {
            float progress = static_cast<float>(ep.watched_ts) / static_cast<float>(ep.duration);
            if (progress > 0.0f && progress < 1.0f) {
                cell->rectProgress->setVisibility(brls::Visibility::VISIBLE);
                cell->rectProgress->setWidthPercentage(progress * 100.0f);
            } else {
                cell->rectProgress->setVisibility(brls::Visibility::GONE);
            }
        } else {
            cell->rectProgress->setVisibility(brls::Visibility::GONE);
        }

        std::string epImg = ep.still_path.empty() ? ep.poster : ep.still_path;
        std::string posterUrl = fnos::FnosClient::instance().getPosterUrl(epImg, 300);
        if (!posterUrl.empty()) {
            Image::with(cell->picture, posterUrl, fnos::FnosClient::instance().getImageHeaders(posterUrl));
        } else {
            cell->picture->setImageFromRes("img/video-card-bg.png");
        }

        cell->registerClickAction([this, index](brls::View* view) {
            if (this->onClick) this->onClick(index);
            return true;
        });

        return cell;
    }

    void onItemSelected(brls::Box* recycler, size_t index) override {
        if (onClick && index < episodes.size()) onClick(index);
    }

    void clearData() override { episodes.clear(); }

private:
    std::vector<fnos::EpisodeItem> episodes;
    OnEpisodeClick onClick;
};

class FnosActorDataSource : public RecyclingGridDataSource {
public:
    using OnActorClick = std::function<void(const fnos::ActorItem&)>;

    FnosActorDataSource(const std::vector<fnos::ActorItem>& actors, OnActorClick onClick = nullptr)
        : actors(actors), onClick(onClick) {}

    size_t getItemCount() override { return actors.size(); }

    RecyclingGridItem* cellForRow(RecyclingView* recycler, size_t index) override {
        MediaCardCell* cell = dynamic_cast<MediaCardCell*>(recycler->dequeueReusableCell("Cell"));
        if (!cell) cell = MediaCardCell::create();
        if (index >= actors.size()) return cell;

        const auto& actor = actors[index];
        cell->labelTitle->setText(actor.name);
        cell->labelExt->setText(actor.role.empty() ? (actor.job.empty() ? "演职员" : actor.job) : actor.role);

        std::string avatarUrl = fnos::FnosClient::instance().getPosterUrl(actor.profile_path, 200);
        if (!avatarUrl.empty()) {
            Image::with(cell->picture, avatarUrl, fnos::FnosClient::instance().getImageHeaders(avatarUrl));
        } else {
            cell->picture->setImageFromRes("img/video-card-bg.png");
        }

        cell->registerClickAction([this, index](brls::View* view) {
            if (this->onClick && index < this->actors.size()) {
                this->onClick(this->actors[index]);
            }
            return true;
        });

        return cell;
    }

    void onItemSelected(brls::Box* recycler, size_t index) override {
        if (this->onClick && index < this->actors.size()) {
            this->onClick(this->actors[index]);
        }
    }
    void clearData() override { actors.clear(); }

private:
    std::vector<fnos::ActorItem> actors;
    OnActorClick onClick;
};

class FnosPersonView : public brls::Box {
public:
    FnosPersonView(const fnos::ActorItem& actor) : actor(actor) {
        this->setAxis(brls::Axis::COLUMN);
        this->setPadding(30, 40, 30, 40);
        this->setGrow(1.0f);

        using namespace brls::literals;
        this->registerAction("hints/back"_i18n, brls::BUTTON_B, [](brls::View*) {
            return brls::Application::popActivity();
        });

        auto* topRow = new brls::Box();
        topRow->setAxis(brls::Axis::ROW);
        topRow->setAlignItems(brls::AlignItems::CENTER);
        topRow->setMarginBottom(20);

        this->avatar = new brls::Image();
        this->avatar->setDimensions(120, 150);
        this->avatar->setScalingType(brls::ImageScalingType::FILL);
        this->avatar->setCornerRadius(8);
        std::string avatarUrl = fnos::FnosClient::instance().getPosterUrl(actor.profile_path, 200);
        if (!avatarUrl.empty()) {
            Image::with(this->avatar, avatarUrl, fnos::FnosClient::instance().getImageHeaders(avatarUrl));
        } else {
            this->avatar->setImageFromRes("img/video-card-bg.png");
        }
        topRow->addView(this->avatar);

        auto* infoCol = new brls::Box();
        infoCol->setAxis(brls::Axis::COLUMN);
        infoCol->setGrow(1.0f);
        infoCol->setMarginLeft(24);

        this->labelName = new brls::Label();
        this->labelName->setFontSize(28);
        this->labelName->setText(actor.name);
        this->labelName->setMarginBottom(6);
        infoCol->addView(this->labelName);

        this->labelSub = new brls::Label();
        this->labelSub->setFontSize(15);
        this->labelSub->setTextColor(brls::Application::getTheme()["brls/text_disabled"]);
        this->labelSub->setText(actor.original_name.empty() ? (actor.role.empty() ? actor.job : actor.role) : actor.original_name);
        this->labelSub->setMarginBottom(8);
        infoCol->addView(this->labelSub);

        this->labelBio = new TextBox();
        this->labelBio->setFontSize(14);
        this->labelBio->setMaxHeight(96);
        this->labelBio->setText("正在加载简介...");
        infoCol->addView(this->labelBio);

        topRow->addView(infoCol);
        this->addView(topRow);

        auto* header = new brls::Header();
        header->setTitle("参演作品");
        header->setMarginBottom(8);
        this->addView(header);

        this->grid = new RecyclingGrid();
        this->grid->setGrow(1.0f);
        this->grid->spanCount = 5;
        this->grid->estimatedRowSpace = 18;
        this->grid->estimatedRowHeight = 260;
        this->grid->registerCell("Cell", VideoCardCell::create);
        this->addView(this->grid);

        this->loadPersonData();
    }

    ~FnosPersonView() override {
        *this->alive = false;
        Image::cancel(this->avatar);
    }

private:
    void loadPersonData() {
        std::string guid = this->actor.person_guid.empty() ? this->actor.item_guid : this->actor.person_guid;
        if (guid.empty()) {
            this->labelBio->setText("暂无个人简介");
            return;
        }
        std::weak_ptr<bool> weakAlive = this->alive;

        fnos::FnosClient::instance().getActorDetail(
            guid,
            [this, weakAlive](const fnos::ActorDetail& detail) {
                if (!weakAlive.lock()) return;
                if (!detail.name.empty()) this->labelName->setText(detail.name);
                if (!detail.original_name.empty()) this->labelSub->setText(detail.original_name);
                this->labelBio->setText(detail.biography.empty() ? "暂无个人简介" : detail.biography);
                if (!detail.profile.empty()) {
                    std::string url = fnos::FnosClient::instance().getPosterUrl(detail.profile, 200);
                    if (!url.empty()) {
                        Image::with(this->avatar, url, fnos::FnosClient::instance().getImageHeaders(url));
                    }
                }
            },
            [this, weakAlive](const std::string&) {
                if (!weakAlive.lock()) return;
                this->labelBio->setText("暂无个人简介");
            });

        fnos::FnosClient::instance().getActorMediaList(
            guid, 1, 30,
            [this, weakAlive](const fnos::ItemListResponse& resp) {
                if (!weakAlive.lock()) return;
                if (!resp.list.empty()) {
                    this->grid->setDataSource(new FnosDataSource(resp.list));
                }
            },
            [](const std::string& err) {
                brls::Logger::warning("FnosPersonView::getActorMediaList failed: {}", err);
            });
    }

    fnos::ActorItem actor;
    brls::Image* avatar = nullptr;
    brls::Label* labelName = nullptr;
    brls::Label* labelSub = nullptr;
    TextBox* labelBio = nullptr;
    RecyclingGrid* grid = nullptr;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};

} // namespace

namespace fnos {

void openPersonView(const fnos::ActorItem& actor) {
    auto* view = new FnosPersonView(actor);
    brls::Application::pushActivity(new brls::Activity(view));
}

}  // namespace fnos

FnosDetailView::FnosDetailView(const fnos::PlayListItem& item) : item(item) {
    brls::Logger::debug("FnosDetailView: create for guid={}", item.guid);
    this->inflateFromXMLRes("xml/view/fnos_detail.xml");

    using namespace brls::literals;
    this->registerAction("hints/back"_i18n, brls::BUTTON_B, [](brls::View* view) {
        return brls::Application::popActivity();
    });

    this->recyclerEpisodes->registerCell("Cell", VideoCardCell::create);
    this->recyclerActors->registerCell("Cell", MediaCardCell::create);

    // 设置基础信息
    this->labelTitle->setText(item.getDisplayTitle());
    if (item.release_date.size() >= 4) {
        this->pillYear->setVisibility(brls::Visibility::VISIBLE);
        this->labelYear->setText(item.release_date.substr(0, 4));
    }
    if (item.duration > 0) {
        this->pillDuration->setVisibility(brls::Visibility::VISIBLE);
        this->labelDuration->setText(misc::sec2Time(item.duration));
    }
    std::string itemRating = fnos::formatVoteAverage(item.vote_average);
    if (!itemRating.empty()) {
        this->pillRating->setVisibility(brls::Visibility::VISIBLE);
        this->labelRating->setText(itemRating);
    }
    if (!item.overview.empty()) {
        this->labelOverview->setText(item.overview);
    }

    // 加载海报与背景横幅 (缩放以保护 Switch 显存)
    std::string posterUrl = fnos::FnosClient::instance().getPosterUrl(item.poster, 300);
    if (!posterUrl.empty()) {
        Image::with(this->imagePoster, posterUrl, fnos::FnosClient::instance().getImageHeaders(posterUrl));
    } else {
        this->imagePoster->setImageFromRes("img/video-card-bg.png");
    }

    // 宽屏海报墙的横幅背景: 列表接口通常不带 backdrops, 详情接口才会返回
    std::string backdropPath = !item.backdrops.empty() ? item.backdrops : item.parent_backdrops;
    std::string backdropUrl = fnos::FnosClient::instance().getPosterUrl(backdropPath, 720);
    if (!backdropUrl.empty()) {
        Image::with(this->imageBackdrop, backdropUrl, fnos::FnosClient::instance().getImageHeaders(backdropUrl));
    }

    // 播放按钮文本及续播状态
    if (item.ts > 0 && item.duration > 0 && item.ts < item.duration - 10) {
        this->btnPlay->setText(fmt::format("继续播放 ({})", misc::sec2Time(item.ts)));
    } else {
        this->btnPlay->setText("立即播放");
    }

    this->btnPlay->registerClickAction([this](...) {
        this->playMedia(0);
        return true;
    });

    this->updateFavoriteButton(item.is_favorite == 1);
    this->btnFavorite->registerClickAction([this](...) {
        bool target = !this->isFavorite;
        fnos::FnosClient::instance().toggleFavorite(
            this->item.guid, target,
            [this, target]() {
                this->updateFavoriteButton(target);
                brls::Application::notify(target ? "已添加到收藏" : "已取消收藏");
            },
            [](const std::string& err) {
                Dialog::show("更新收藏失败: " + err);
            }
        );
        return true;
    });

    this->updateWatchedButton(item.watched == 1);
    this->btnWatched->registerClickAction([this](...) {
        bool target = !this->isWatched;
        fnos::FnosClient::instance().markWatched(
            this->item.guid, target,
            [this, target]() {
                this->updateWatchedButton(target);
                brls::Application::notify(target ? "已标记为已看" : "已标记为未看");
            },
            [](const std::string& err) {
                Dialog::show("更新观看状态失败: " + err);
            }
        );
        return true;
    });

    this->btnSeason->registerClickAction([this](...) {
        this->showSeasonSelector();
        return true;
    });

    // 初始路由导航
    if (item.isFolder()) {
        this->btnPlay->setCustomNavigationRoute(brls::FocusDirection::DOWN, "detail/recycler/episodes");
        this->btnFavorite->setCustomNavigationRoute(brls::FocusDirection::DOWN, "detail/recycler/episodes");
        this->btnWatched->setCustomNavigationRoute(brls::FocusDirection::DOWN, "detail/recycler/episodes");
        this->btnSeason->setCustomNavigationRoute(brls::FocusDirection::DOWN, "detail/recycler/episodes");
    } else {
        this->btnPlay->setCustomNavigationRoute(brls::FocusDirection::DOWN, "detail/recycler/actors");
        this->btnFavorite->setCustomNavigationRoute(brls::FocusDirection::DOWN, "detail/recycler/actors");
        this->btnWatched->setCustomNavigationRoute(brls::FocusDirection::DOWN, "detail/recycler/actors");
    }

    // 异步拉取详细数据、选集与演职员
    this->loadDetail();
    this->loadEpisodes();
    this->loadActors();
}

FnosDetailView::~FnosDetailView() {
    brls::Logger::debug("FnosDetailView: destroy");
    Image::cancel(this->imagePoster);
    Image::cancel(this->imageBackdrop);
}

void FnosDetailView::doRequest() {
    this->loadDetail();
    this->loadEpisodes();
}

void FnosDetailView::loadDetail() {
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().getItem(
        this->item.guid,
        [this, weakAlive](const fnos::PlayListItem& detail) {
            if (!weakAlive.lock()) return;
            int64_t prevTs = this->item.ts;
            this->item = detail;
            if (this->item.ts <= 0 && prevTs > 0) {
                this->item.ts = prevTs;
            }
            if (this->item.ts > 0 && this->item.duration > 0 && this->item.ts < this->item.duration - 10) {
                this->btnPlay->setText(fmt::format("继续播放 ({})", misc::sec2Time(this->item.ts)));
            } else {
                this->btnPlay->setText("立即播放");
            }
            this->labelTitle->setText(detail.getDisplayTitle());
            if (!detail.original_title.empty() && detail.original_title != detail.title) {
                this->labelOriginalTitle->setVisibility(brls::Visibility::VISIBLE);
                this->labelOriginalTitle->setText("原名: " + detail.original_title);
            }
            if (detail.release_date.size() >= 4) {
                this->pillYear->setVisibility(brls::Visibility::VISIBLE);
                this->labelYear->setText(detail.release_date.substr(0, 4));
            }
            if (detail.duration > 0) {
                this->pillDuration->setVisibility(brls::Visibility::VISIBLE);
                this->labelDuration->setText(misc::sec2Time(detail.duration));
            }
            std::string detailRating = fnos::formatVoteAverage(detail.vote_average);
            if (!detailRating.empty()) {
                this->pillRating->setVisibility(brls::Visibility::VISIBLE);
                this->labelRating->setText(detailRating);
            } else {
                this->pillRating->setVisibility(brls::Visibility::GONE);
            }
            if (!detail.overview.empty()) {
                this->labelOverview->setText(detail.overview);
            }
            if (!detail.genres.empty()) {
                this->labelGenres->setVisibility(brls::Visibility::VISIBLE);
                this->labelGenres->setText("类型: " + detail.genres);
            }
            this->updateFavoriteButton(detail.is_favorite == 1);
            this->updateWatchedButton(detail.watched == 1);

            // 详情接口才会返回完整的剧照/横幅背景, 这里刷新一次
            if (!detail.poster.empty()) {
                std::string detailPosterUrl = fnos::FnosClient::instance().getPosterUrl(detail.poster, 300);
                if (!detailPosterUrl.empty()) {
                    Image::with(this->imagePoster, detailPosterUrl,
                                fnos::FnosClient::instance().getImageHeaders(detailPosterUrl));
                }
            }
            std::string detailBackdrop = !detail.backdrops.empty() ? detail.backdrops : detail.parent_backdrops;
            if (!detailBackdrop.empty()) {
                std::string detailBackdropUrl = fnos::FnosClient::instance().getPosterUrl(detailBackdrop, 720);
                if (!detailBackdropUrl.empty()) {
                    Image::with(this->imageBackdrop, detailBackdropUrl,
                                fnos::FnosClient::instance().getImageHeaders(detailBackdropUrl));
                }
            }
        },
        [](const std::string& err) {
            brls::Logger::warning("FnosDetailView::loadDetail failed: {}", err);
        }
    );

    if (!this->item.isFolder()) {
        fnos::FnosClient::instance().getStreamInfo(
            this->item.guid,
            [this, weakAlive](const fnos::StreamInfoSummary& info) {
                if (!weakAlive.lock()) return;
                std::vector<std::string> parts;
                if (!info.video_codec.empty()) {
                    std::string v = info.video_codec;
                    if (info.width > 0 && info.height > 0) {
                        v += fmt::format(" {}x{}", info.width, info.height);
                    }
                    if (!info.color_range.empty() && info.color_range != "SDR") {
                        v += " " + info.color_range;
                    }
                    parts.push_back("视频: " + v);
                }
                if (!info.audio_codec.empty()) {
                    std::string a = info.audio_codec;
                    if (!info.audio_channels.empty()) {
                        a += " " + info.audio_channels;
                    }
                    parts.push_back("音频: " + a);
                }
                if (!info.container.empty()) {
                    parts.push_back("封装: " + info.container);
                }
                if (!parts.empty()) {
                    std::string text;
                    for (size_t i = 0; i < parts.size(); ++i) {
                        if (i > 0) text += "  |  ";
                        text += parts[i];
                    }
                    this->labelStreamInfo->setText(text);
                    this->labelStreamInfo->setVisibility(brls::Visibility::VISIBLE);
                }
            },
            [](const std::string&) {});
    }
}

void FnosDetailView::loadSeasonEpisodes(const std::string& seasonGuid) {
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().getEpisodeList(
        seasonGuid,
        [this, weakAlive](const std::vector<fnos::EpisodeItem>& eps) {
            if (!weakAlive.lock()) return;
            if (eps.empty()) {
                this->headerEpisodes->setVisibility(brls::Visibility::GONE);
                this->recyclerEpisodes->setVisibility(brls::Visibility::GONE);
                return;
            }

            this->episodeList = eps;
            this->headerEpisodes->setVisibility(brls::Visibility::VISIBLE);
            this->recyclerEpisodes->setVisibility(brls::Visibility::VISIBLE);

            this->recyclerEpisodes->setDataSource(new FnosEpisodeDataSource(eps, [this](size_t index) {
                this->playMedia((int)index);
            }));
        },
        [this](const std::string& err) {
            brls::Logger::warning("FnosDetailView::loadSeasonEpisodes failed: {}", err);
        }
    );
}

void FnosDetailView::showSeasonSelector() {
    if (this->seasonList.empty()) return;

    std::vector<std::string> names;
    for (const auto& s : this->seasonList) {
        std::string label = s.title.empty() ? fmt::format("第 {} 季", s.season_number) : s.title;
        if (s.number_of_episodes > 0) {
            label += fmt::format(" ({}集)", s.number_of_episodes);
        }
        names.push_back(label);
    }

    brls::Dropdown* dropdown = new brls::Dropdown(
        "选择季度", names,
        [this](int selected) {
            if (selected >= 0 && selected < (int)this->seasonList.size()) {
                this->currentSeasonIndex = selected;
                const auto& s = this->seasonList[selected];
                std::string label = s.title.empty() ? fmt::format("第 {} 季", s.season_number) : s.title;
                this->btnSeason->setText(label);
                this->loadSeasonEpisodes(s.guid);
            }
        },
        this->currentSeasonIndex
    );
    brls::Application::pushActivity(new brls::Activity(dropdown));
}

void FnosDetailView::loadEpisodes() {
    // 季(Season)：直接列出该季的剧集
    if (this->item.isSeason()) {
        loadSeasonEpisodes(this->item.guid);
        return;
    }
    if (!this->item.isFolder()) {
        return;
    }

    if (this->item.isTV()) {
        std::weak_ptr<bool> weakAlive = this->alive;
        fnos::FnosClient::instance().getSeasonList(
            this->item.guid,
            [this, weakAlive](const std::vector<fnos::SeasonItem>& seasons) {
                if (!weakAlive.lock()) return;
                if (!seasons.empty() && !seasons.front().guid.empty()) {
                    this->seasonList = seasons;
                    this->currentSeasonIndex = 0;
                    if (seasons.size() > 1) {
                        this->btnSeason->setVisibility(brls::Visibility::VISIBLE);
                        std::string label = seasons.front().title.empty()
                                                ? fmt::format("第 {} 季", seasons.front().season_number)
                                                : seasons.front().title;
                        this->btnSeason->setText(label);
                    } else {
                        this->btnSeason->setVisibility(brls::Visibility::GONE);
                    }
                    this->loadSeasonEpisodes(seasons.front().guid);
                } else {
                    this->btnSeason->setVisibility(brls::Visibility::GONE);
                    this->loadSeasonEpisodes(this->item.guid);
                }
            },
            [this](const std::string& err) {
                brls::Logger::debug("FnosDetailView::loadEpisodes season/list fallback: {}", err);
                this->btnSeason->setVisibility(brls::Visibility::GONE);
                this->loadSeasonEpisodes(this->item.guid);
            }
        );
    } else {
        this->btnSeason->setVisibility(brls::Visibility::GONE);
        this->loadSeasonEpisodes(this->item.guid);
    }
}

void FnosDetailView::loadActors() {
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().getActorList(
        this->item.guid,
        [this, weakAlive](const std::vector<fnos::ActorItem>& actors) {
            if (!weakAlive.lock()) return;
            if (actors.empty()) {
                this->headerActors->setVisibility(brls::Visibility::GONE);
                this->recyclerActors->setVisibility(brls::Visibility::GONE);
                return;
            }

            this->actorList = actors;
            this->headerActors->setVisibility(brls::Visibility::VISIBLE);
            this->recyclerActors->setVisibility(brls::Visibility::VISIBLE);

            this->recyclerActors->setDataSource(new FnosActorDataSource(actors, [this](const fnos::ActorItem& actor) {
                this->openActorDetail(actor);
            }));
        },
        [this](const std::string& err) {
            brls::Logger::warning("FnosDetailView::loadActors failed: {}", err);
        }
    );
}

void FnosDetailView::updateFavoriteButton(bool fav) {
    this->isFavorite = fav;
    if (fav) {
        this->btnFavorite->setIcon("icon/ico-heart.svg");
        this->btnFavorite->setText("已收藏");
    } else {
        this->btnFavorite->setIcon("icon/ico-heart-gray.svg");
        this->btnFavorite->setText("添加收藏");
    }
}

void FnosDetailView::updateWatchedButton(bool watched) {
    this->isWatched = watched;
    if (watched) {
        this->btnWatched->setIcon("icon/ico-checkmark.svg");
        this->btnWatched->setText("已看");
    } else {
        this->btnWatched->setIcon("icon/ico-circle.svg");
        this->btnWatched->setText("标为已看");
    }
}

void FnosDetailView::openActorDetail(const fnos::ActorItem& actor) {
    auto* view = new FnosPersonView(actor);
    brls::Application::pushActivity(new brls::Activity(view));
}

void FnosDetailView::playMedia(int episodeIndex) {
    if (!this->episodeList.empty()) {
        // 如果有剧集列表
        int targetIndex = (episodeIndex >= 0 && episodeIndex < (int)this->episodeList.size()) ? episodeIndex : 0;
        
        // 寻找最适合继续观看的剧集：优先找有续播进度的未看完剧集，否则找第一个未看完剧集
        if (episodeIndex == 0) {
            bool foundResume = false;
            for (size_t i = 0; i < this->episodeList.size(); ++i) {
                const auto& ep = this->episodeList[i];
                if (ep.watched == 0 && ep.watched_ts > 0 && (ep.duration <= 0 || ep.watched_ts < ep.duration - 10)) {
                    targetIndex = (int)i;
                    foundResume = true;
                    break;
                }
            }
            if (!foundResume) {
                for (size_t i = 0; i < this->episodeList.size(); ++i) {
                    if (this->episodeList[i].watched == 0) {
                        targetIndex = (int)i;
                        break;
                    }
                }
            }
        }
        
        const auto& ep = this->episodeList[targetIndex];
        int64_t seek = (ep.watched_ts > 0 && ep.duration > 0 && ep.watched_ts < ep.duration - 10) ? ep.watched_ts : 0;
        FnosPlayerView::play(this->item, seek, this->episodeList, targetIndex);
    } else {
        // 电影/单视频
        int64_t seek = (this->item.ts > 0 && this->item.duration > 0 && this->item.ts < this->item.duration - 10) ? this->item.ts : 0;
        FnosPlayerView::play(this->item, seek);
    }
}
