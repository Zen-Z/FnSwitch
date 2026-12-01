/*
    Copyright 2023 dragonflylee
*/

#include "tab/media_folder.hpp"
#include "view/fnos_folder_view.hpp"
#include "view/recycling_grid.hpp"
#include "view/video_card.hpp"
#include "view/button_close.hpp"
#include "view/fnos_source.hpp"
#include "api/fnos/client.hpp"
#include "utils/image.hpp"
#include "utils/keybind.hpp"
#include "utils/dialog.hpp"
#include <fmt/format.h>
#include <unordered_map>

using namespace brls::literals;  // for _i18n

class FnosFilterMenu : public brls::Box {
public:
    FnosFilterMenu(const fnos::FilterTagList& tags,
                   const std::vector<fnos::MediaGenreItem>& genreDict,
                   const std::vector<fnos::MediaCountryItem>& countryDict,
                   fnos::ItemFilterOptions current,
                   std::function<void(const fnos::ItemFilterOptions&)> onApply)
        : options(std::move(current)), onApply(std::move(onApply)) {
        this->setDimensions(brls::Application::contentWidth, brls::Application::contentHeight);
        this->setJustifyContent(brls::JustifyContent::FLEX_END);
        this->setBackgroundColor(brls::Application::getTheme().getColor("brls/backdrop"));

        auto* cancelBox = new brls::Box();
        cancelBox->setGrow(1.0f);
        cancelBox->setHeightPercentage(100);
        cancelBox->registerClickAction([this](...) {
            this->applyAndClose();
            return true;
        });
        this->addView(cancelBox);

        auto* panel = new brls::Box();
        panel->setWidth(460);
        panel->setHeightPercentage(100);
        panel->setAxis(brls::Axis::COLUMN);
        panel->setBackgroundColor(brls::Application::getTheme().getColor("brls/background"));
        this->addView(panel);

        auto* scroll = new brls::ScrollingFrame();
        scroll->setWidthPercentage(100);
        scroll->setGrow(1.0f);
        panel->addView(scroll);

        auto* content = new brls::Box();
        content->setAxis(brls::Axis::COLUMN);
        content->setWidthPercentage(100);
        content->setAlignItems(brls::AlignItems::STRETCH);
        content->setPadding(30, 25, 30, 25);
        scroll->setContentView(content);

        auto* header = new brls::Header();
        header->setTitle("筛选与排序");
        content->addView(header);

        // 1. 排序
        auto* sortCell = new brls::SelectorCell();
        std::vector<std::string> sortLabels = {"最新入库", "上映时间 (新→旧)", "上映时间 (旧→新)", "评分最高", "片名 (A→Z)"};
        std::vector<std::pair<std::string, std::string>> sortVals = {
            {"create_time", "DESC"}, {"air_date", "DESC"}, {"air_date", "ASC"}, {"vote_average", "DESC"}, {"title", "ASC"}
        };
        int sortIdx = 0;
        for (size_t i = 0; i < sortVals.size(); i++) {
            if (sortVals[i].first == options.sort_column && sortVals[i].second == options.sort_type) {
                sortIdx = (int)i;
                break;
            }
        }
        sortCell->init("排序方式", sortLabels, sortIdx, [this, sortVals](int sel) {
            if (sel >= 0 && sel < (int)sortVals.size()) {
                this->options.sort_column = sortVals[sel].first;
                this->options.sort_type = sortVals[sel].second;
            }
        });
        content->addView(sortCell);

        // 2. 类型
        std::unordered_map<int, std::string> genreMap;
        for (const auto& g : genreDict) genreMap[g.id] = g.value;
        std::vector<std::string> genreLabels = {"全部"};
        std::vector<int> genreIds = {0};
        if (!tags.genres.empty()) {
            for (int id : tags.genres) {
                genreIds.push_back(id);
                auto it = genreMap.find(id);
                genreLabels.push_back(it != genreMap.end() ? it->second : ("类型 " + std::to_string(id)));
            }
        } else {
            for (const auto& g : genreDict) {
                genreIds.push_back(g.id);
                genreLabels.push_back(g.value);
            }
        }
        int genreIdx = 0;
        for (size_t i = 0; i < genreIds.size(); i++) {
            if (genreIds[i] == options.genres) { genreIdx = (int)i; break; }
        }
        auto* genreCell = new brls::SelectorCell();
        genreCell->init("类型", genreLabels, genreIdx, [this, genreIds](int sel) {
            if (sel >= 0 && sel < (int)genreIds.size()) this->options.genres = genreIds[sel];
        });
        content->addView(genreCell);

        // 3. 地区
        std::unordered_map<std::string, std::string> countryMap;
        for (const auto& c : countryDict) countryMap[c.key] = c.value;
        std::vector<std::string> locateLabels = {"全部"};
        std::vector<std::string> locateKeys = {""};
        if (!tags.locate.empty()) {
            for (const auto& k : tags.locate) {
                locateKeys.push_back(k);
                auto it = countryMap.find(k);
                locateLabels.push_back(it != countryMap.end() ? it->second : k);
            }
        } else {
            for (const auto& c : countryDict) {
                locateKeys.push_back(c.key);
                locateLabels.push_back(c.value);
            }
        }
        int locateIdx = 0;
        for (size_t i = 0; i < locateKeys.size(); i++) {
            if (locateKeys[i] == options.locate) { locateIdx = (int)i; break; }
        }
        auto* locateCell = new brls::SelectorCell();
        locateCell->init("地区", locateLabels, locateIdx, [this, locateKeys](int sel) {
            if (sel >= 0 && sel < (int)locateKeys.size()) this->options.locate = locateKeys[sel];
        });
        content->addView(locateCell);

        // 4. 年代
        if (!tags.decades.empty()) {
            std::vector<std::string> decadeLabels = {"全部"};
            std::vector<std::string> decadeVals = {""};
            for (const auto& d : tags.decades) {
                decadeLabels.push_back(d);
                decadeVals.push_back(d);
            }
            int decadeIdx = 0;
            for (size_t i = 0; i < decadeVals.size(); i++) {
                if (decadeVals[i] == options.decade) { decadeIdx = (int)i; break; }
            }
            auto* decadeCell = new brls::SelectorCell();
            decadeCell->init("年代", decadeLabels, decadeIdx, [this, decadeVals](int sel) {
                if (sel >= 0 && sel < (int)decadeVals.size()) this->options.decade = decadeVals[sel];
            });
            content->addView(decadeCell);
        }

        // 5. 分辨率
        if (!tags.resolutions.empty()) {
            std::vector<std::string> resLabels = {"全部"};
            std::vector<std::string> resVals = {""};
            for (const auto& r : tags.resolutions) {
                resLabels.push_back(r);
                resVals.push_back(r);
            }
            int resIdx = 0;
            for (size_t i = 0; i < resVals.size(); i++) {
                if (resVals[i] == options.resolution) { resIdx = (int)i; break; }
            }
            auto* resCell = new brls::SelectorCell();
            resCell->init("分辨率", resLabels, resIdx, [this, resVals](int sel) {
                if (sel >= 0 && sel < (int)resVals.size()) this->options.resolution = resVals[sel];
            });
            content->addView(resCell);
        }

        // 6. 观看状态
        std::vector<std::string> watchLabels = {"全部", "未观看", "已观看"};
        std::vector<std::string> watchVals = {"", "0", "1"};
        int watchIdx = 0;
        for (size_t i = 0; i < watchVals.size(); i++) {
            if (watchVals[i] == options.watched) { watchIdx = (int)i; break; }
        }
        auto* watchCell = new brls::SelectorCell();
        watchCell->init("观看状态", watchLabels, watchIdx, [this, watchVals](int sel) {
            if (sel >= 0 && sel < (int)watchVals.size()) this->options.watched = watchVals[sel];
        });
        content->addView(watchCell);

        // 7. 重置筛选
        auto* resetCell = new brls::DetailCell();
        resetCell->setText("重置所有筛选条件");
        resetCell->setDetailText("恢复默认");
        resetCell->setMarginTop(20);
        resetCell->registerClickAction([this](...) {
            this->options = fnos::ItemFilterOptions{};
            this->applyAndClose();
            return true;
        });
        content->addView(resetCell);

        this->registerAction("应用筛选", brls::BUTTON_B, [this](...) {
            this->applyAndClose();
            return true;
        });
        this->defaultFocusView = sortCell;
    }

    bool isTranslucent() override { return true; }
    brls::View* getDefaultFocus() override { return this->defaultFocusView; }

private:
    void applyAndClose() {
        if (this->closing) return;
        this->closing = true;
        auto cb = this->onApply;
        auto opts = this->options;
        brls::Application::popActivity(brls::TransitionAnimation::NONE, [cb, opts]() {
            if (cb) {
                brls::sync([cb, opts]() { cb(opts); });
            }
        });
    }

    bool closing = false;
    fnos::ItemFilterOptions options;
    std::function<void(const fnos::ItemFilterOptions&)> onApply;
    brls::View* defaultFocusView = nullptr;
};

class FnosFolderView : public brls::Box {
public:
    FnosFolderView(const std::string& guid, const std::string& title, const std::string& filterType = "")
        : guid(guid), title(title), page(1), pageSize(30) {
        this->filterOptions.type = filterType;
        this->inflateFromXMLRes("xml/tabs/fnos_folder.xml");
        brls::Logger::debug("FnosFolderView: created for guid={} title={} type={}", guid, title, filterType);

        this->labelTitle->setText(this->title);
        this->btnFilter->registerClickAction([this](brls::View*) {
            this->openFilterMenu();
            return true;
        });

        this->recycler->registerCell("Cell", VideoCardCell::create);
        this->recycler->showSkeleton();

        auto doRefresh = [this](...) {
            this->page = 1;
            this->recycler->showSkeleton();
            this->doRequest();
            return true;
        };
        this->registerAction("hints/refresh"_i18n, brls::BUTTON_BACK, doRefresh);
        this->registerAction(KeyBind::getRefresh(), doRefresh);

        // Y button opens filter/sort menu
        this->registerAction("筛选/排序", brls::BUTTON_Y, [this](...) {
            this->openFilterMenu();
            return true;
        });

        // B button closes view
        this->registerAction("hints/back"_i18n, brls::BUTTON_B, [this](...) {
            this->dismiss();
            return true;
        });

        this->recycler->onNextPage([this]() {
            if (this->hasMore) {
                this->page++;
                this->doRequest();
            }
        });

        this->updateFilterHeader();
        this->loadFilterMetadata();
        this->doRequest();
    }

    ~FnosFolderView() override { *this->alive = false; }

    brls::View* getDefaultFocus() override { return this->recycler; }

    void loadFilterMetadata() {
        static std::vector<fnos::MediaGenreItem> cachedGenres;
        static std::vector<fnos::MediaCountryItem> cachedCountries;
        if (!cachedGenres.empty()) this->genreDict = cachedGenres;
        if (!cachedCountries.empty()) this->countryDict = cachedCountries;

        std::weak_ptr<bool> weakAlive = this->alive;
        fnos::FnosClient::instance().getFilterTags(
            guid,
            [this, weakAlive](const fnos::FilterTagList& t) {
                if (weakAlive.lock()) {
                    this->tags = t;
                    this->updateFilterHeader();
                }
            },
            [](const std::string& err) { brls::Logger::debug("getFilterTags failed: {}", err); }
        );
        if (cachedGenres.empty()) {
            fnos::FnosClient::instance().getGenres(
                "zh-CN",
                [this, weakAlive](const std::vector<fnos::MediaGenreItem>& g) {
                    if (!g.empty()) cachedGenres = g;
                    if (weakAlive.lock()) {
                        this->genreDict = g;
                        this->updateFilterHeader();
                    }
                },
                [](const std::string& err) { brls::Logger::debug("getGenres failed: {}", err); }
            );
        }
        if (cachedCountries.empty()) {
            fnos::FnosClient::instance().getCountries(
                "zh-CN",
                [this, weakAlive](const std::vector<fnos::MediaCountryItem>& c) {
                    if (!c.empty()) cachedCountries = c;
                    if (weakAlive.lock()) {
                        this->countryDict = c;
                        this->updateFilterHeader();
                    }
                },
                [](const std::string& err) { brls::Logger::debug("getCountries failed: {}", err); }
            );
        }
    }

    void updateFilterHeader() {
        std::string sortLabel = "最新入库";
        if (filterOptions.sort_column == "air_date" && filterOptions.sort_type == "DESC") sortLabel = "上映时间 (新→旧)";
        else if (filterOptions.sort_column == "air_date" && filterOptions.sort_type == "ASC") sortLabel = "上映时间 (旧→新)";
        else if (filterOptions.sort_column == "vote_average") sortLabel = "评分最高";
        else if (filterOptions.sort_column == "title") sortLabel = "片名 (A→Z)";
        this->labelSubtitle->setText(sortLabel);

        std::vector<std::string> activeFilters;
        if (filterOptions.genres > 0) {
            std::string gName = "类型 " + std::to_string(filterOptions.genres);
            for (const auto& g : genreDict) {
                if (g.id == filterOptions.genres) {
                    gName = g.value;
                    break;
                }
            }
            activeFilters.push_back(gName);
        }
        if (!filterOptions.locate.empty()) {
            std::string cName = filterOptions.locate;
            for (const auto& c : countryDict) {
                if (c.key == filterOptions.locate) {
                    cName = c.value;
                    break;
                }
            }
            activeFilters.push_back(cName);
        }
        if (!filterOptions.decade.empty()) {
            activeFilters.push_back(filterOptions.decade);
        }
        if (!filterOptions.resolution.empty()) {
            activeFilters.push_back(filterOptions.resolution);
        }
        if (filterOptions.watched == "0") {
            activeFilters.push_back("未观看");
        } else if (filterOptions.watched == "1") {
            activeFilters.push_back("已观看");
        }

        if (activeFilters.empty()) {
            this->filterBar->setVisibility(brls::Visibility::GONE);
            this->btnFilter->setText("筛选 / 排序 (Y)");
        } else {
            std::string summary;
            for (size_t i = 0; i < activeFilters.size(); ++i) {
                if (i > 0) summary += " · ";
                summary += activeFilters[i];
            }
            this->labelFilterText->setText(summary);
            this->filterBar->setVisibility(brls::Visibility::VISIBLE);
            this->btnFilter->setText(fmt::format("已筛选 ({}) (Y)", activeFilters.size()));
        }
    }

    void openFilterMenu() {
        std::weak_ptr<bool> weakAlive = this->alive;
        auto* menu = new FnosFilterMenu(
            this->tags, this->genreDict, this->countryDict, this->filterOptions,
            [this, weakAlive](const fnos::ItemFilterOptions& newOpts) {
                if (!weakAlive.lock()) return;
                this->filterOptions = newOpts;
                this->updateFilterHeader();
                this->page = 1;
                this->hasMore = true;
                brls::Application::giveFocus(this->btnFilter);
                this->recycler->showSkeleton();
                this->doRequest();
            }
        );
        brls::Application::pushActivity(new brls::Activity(menu));
    }

    void doRequest() {
        std::weak_ptr<bool> weakAlive = this->alive;
        fnos::FnosClient::instance().getItemListWithFilter(
            guid, page, pageSize, filterOptions,
            [this, weakAlive](const fnos::ItemListResponse& resp) {
                if (!weakAlive.lock()) return;
                this->hasMore = (resp.list.size() >= pageSize);
                if (resp.total > 0) {
                    this->labelCount->setText(fmt::format("共 {} 部", resp.total));
                } else if (this->page == 1) {
                    this->labelCount->setText(resp.list.empty() ? "共 0 部" : fmt::format("共 {} 部", resp.list.size()));
                }
                if (this->page == 1) {
                    if (resp.list.empty()) {
                        this->recycler->setEmpty("暂无符合条件的影视内容", "icon/ico-media.svg");
                    } else {
                        this->recycler->setDataSource(new FnosDataSource(resp.list));
                    }
                } else if (!resp.list.empty()) {
                    auto dataSrc = dynamic_cast<FnosDataSource*>(this->recycler->getDataSource());
                    if (dataSrc) {
                        dataSrc->appendData(resp.list);
                        this->recycler->notifyDataChanged();
                    }
                }
            },
            [this, weakAlive](const std::string& err) {
                if (!weakAlive.lock()) return;
                if (this->page == 1) {
                    this->recycler->setError(err);
                }
            }
        );
    }

private:
    BRLS_BIND(RecyclingGrid, recycler, "media/series");
    BRLS_BIND(brls::Label, labelTitle, "folder/title");
    BRLS_BIND(brls::Label, labelSubtitle, "folder/subtitle");
    BRLS_BIND(brls::Label, labelCount, "folder/count");
    BRLS_BIND(brls::Button, btnFilter, "folder/btn_filter");
    BRLS_BIND(brls::Box, filterBar, "folder/filter_bar");
    BRLS_BIND(brls::Label, labelFilterText, "folder/filter_text");
    std::string guid;
    std::string title;
    int page = 1;
    size_t pageSize = 30;
    bool hasMore = true;

    fnos::ItemFilterOptions filterOptions;
    fnos::FilterTagList tags;
    std::vector<fnos::MediaGenreItem> genreDict;
    std::vector<fnos::MediaCountryItem> countryDict;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};

class FnosFavoriteView : public brls::Box {
public:
    FnosFavoriteView() {
        this->setAxis(brls::Axis::COLUMN);
        this->setPadding(24, 36, 24, 36);
        this->setGrow(1.0f);

        this->registerAction("hints/back"_i18n, brls::BUTTON_B, [](brls::View*) {
            return brls::Application::popActivity();
        });

        auto* topBar = new brls::Box();
        topBar->setAxis(brls::Axis::ROW);
        topBar->setAlignItems(brls::AlignItems::CENTER);
        topBar->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
        topBar->setMarginBottom(16);

        auto* header = new brls::Header();
        header->setTitle("我的收藏");
        topBar->addView(header);

        this->btnType = new brls::Button();
        this->btnType->setText("分类: 全部 (Y)");
        this->btnType->registerClickAction([this](brls::View*) {
            this->openTypeFilter();
            return true;
        });
        topBar->addView(this->btnType);
        this->addView(topBar);

        this->registerAction("分类筛选", brls::BUTTON_Y, [this](brls::View*) {
            this->openTypeFilter();
            return true;
        });

        this->grid = new RecyclingGrid();
        this->grid->setGrow(1.0f);
        this->grid->spanCount = 5;
        this->grid->estimatedRowSpace = 18;
        this->grid->estimatedRowHeight = 260;
        this->grid->registerCell("Cell", VideoCardCell::create);
        this->grid->onNextPage([this]() {
            if (!this->isLoading && this->hasMore) {
                this->loadPage(this->currentPage + 1, false);
            }
        });
        this->addView(this->grid);

        this->loadPage(1, true);
    }

    ~FnosFavoriteView() override { *this->alive = false; }

private:
    void openTypeFilter() {
        std::vector<std::string> labels = {"全部", "电影", "剧集", "单集", "直播"};
        std::vector<std::string> types = {"", "Movie", "TV", "Episode", "LiveChannel"};
        int currentIdx = 0;
        for (size_t i = 0; i < types.size(); ++i) {
            if (types[i] == this->currentType) {
                currentIdx = (int)i;
                break;
            }
        }
        std::weak_ptr<bool> weakAlive = this->alive;
        auto* dropdown = new brls::Dropdown(
            "选择收藏分类", labels,
            [this, weakAlive, labels, types](int selected) {
                if (!weakAlive.lock()) return;
                if (selected >= 0 && selected < (int)types.size()) {
                    this->currentType = types[selected];
                    this->btnType->setText("分类: " + labels[selected] + " (Y)");
                    this->loadPage(1, true);
                }
            },
            currentIdx);
        brls::Application::pushActivity(new brls::Activity(dropdown));
    }

    void loadPage(int page, bool reset) {
        this->isLoading = true;
        if (reset) {
            this->grid->showSkeleton();
            this->hasMore = true;
        }
        std::weak_ptr<bool> weakAlive = this->alive;
        fnos::FnosClient::instance().getFavoriteList(
            page, 30, this->currentType,
            [this, weakAlive, page, reset](const std::vector<fnos::PlayListItem>& items) {
                if (!weakAlive.lock()) return;
                this->isLoading = false;
                this->currentPage = page;
                this->hasMore = (items.size() >= 30);
                if (reset) {
                    if (items.empty()) {
                        this->grid->setEmpty("暂无收藏内容", "icon/ico-heart-gray.svg");
                    } else {
                        this->grid->setDataSource(new FnosDataSource(items));
                    }
                } else if (!items.empty()) {
                    auto* ds = dynamic_cast<FnosDataSource*>(this->grid->getDataSource());
                    if (ds) {
                        ds->appendData(items);
                        this->grid->notifyDataChanged();
                    }
                }
            },
            [this, weakAlive](const std::string& err) {
                if (!weakAlive.lock()) return;
                this->isLoading = false;
                this->grid->setError(err);
            });
    }

    brls::Button* btnType = nullptr;
    RecyclingGrid* grid = nullptr;
    std::string currentType;
    int currentPage = 1;
    bool isLoading = false;
    bool hasMore = true;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};

namespace fnos {

void openFolderView(const std::string& guid, const std::string& title) {
    auto* view = new FnosFolderView(guid, title);
    brls::Application::pushActivity(new brls::Activity(view));
}

}  // namespace fnos

class MediaFolderCell : public RecyclingGridItem {
public:
    MediaFolderCell() {
        this->setAxis(brls::Axis::COLUMN);
        this->setCornerRadius(12.0f);
        this->setHighlightCornerRadius(12.0f);
        this->setBackgroundColor(nvgRGB(35, 36, 43));

        this->picture->setGrow(1.0f);
        this->picture->setWidthPercentage(100);
        this->picture->setScalingType(brls::ImageScalingType::FILL);
        this->picture->setImageFromRes("img/video-card-bg.png");
        this->addView(this->picture);

        this->footerBox->setHeight(46);
        this->footerBox->setWidthPercentage(100);
        this->footerBox->setAlignItems(brls::AlignItems::CENTER);
        this->footerBox->setJustifyContent(brls::JustifyContent::CENTER);
        this->footerBox->setPadding(0, 12, 0, 12);

        this->labelTitle->setFontSize(18);
        this->labelTitle->setSingleLine(true);
        this->footerBox->addView(this->labelTitle);
        this->addView(this->footerBox);

        this->applyFocusStyle(false);
    }

    ~MediaFolderCell() override { Image::cancel(this->picture); }

    static RecyclingGridItem* create() { return new MediaFolderCell(); }

    void prepareForReuse() override {
        this->picture->setImageFromRes("img/video-card-bg.png");
        this->applyFocusStyle(false);
    }

    void cacheForReuse() override { Image::cancel(this->picture); }

    void onFocusGained() override {
        RecyclingGridItem::onFocusGained();
        this->applyFocusStyle(true);
    }

    void onFocusLost() override {
        RecyclingGridItem::onFocusLost();
        this->applyFocusStyle(false);
    }

    brls::Image* picture = new brls::Image();
    brls::Box* footerBox = new brls::Box();
    brls::Label* labelTitle = new brls::Label();

private:
    void applyFocusStyle(bool focused) {
        if (focused) {
            this->setBorderThickness(3.0f);
            this->setBorderColor(nvgRGB(255, 255, 255));
            this->footerBox->setBackgroundColor(nvgRGB(255, 255, 255));
            this->labelTitle->setTextColor(nvgRGB(17, 20, 24));
        } else {
            this->setBorderThickness(1.5f);
            this->setBorderColor(nvgRGBA(255, 255, 255, 32));
            this->footerBox->setBackgroundColor(nvgRGBA(17, 20, 24, 230));
            this->labelTitle->setTextColor(nvgRGB(255, 255, 255));
        }
    }
};

class MediaFolderDataSource : public RecyclingGridDataSource {
public:
    MediaFolderDataSource(const std::vector<fnos::MediaDbItem>& r) : list(r) {
        brls::Logger::debug("MediaFolderDataSource: create {}", r.size());
    }

    size_t getItemCount() override { return this->list.size(); }

    RecyclingGridItem* cellForRow(RecyclingView* recycler, size_t index) override {
        MediaFolderCell* cell = dynamic_cast<MediaFolderCell*>(recycler->dequeueReusableCell("Cell"));
        auto& item = this->list.at(index);
        cell->labelTitle->setText(item.title);
        std::string poster = item.getFirstPoster();
        if (!poster.empty()) {
            std::string posterUrl = fnos::FnosClient::instance().getPosterUrl(poster, 300);
            Image::with(cell->picture, posterUrl, fnos::FnosClient::instance().getImageHeaders(posterUrl));
        } else {
            cell->picture->setImageFromRes("img/video-card-bg.png");
        }
        return cell;
    }

    void onItemSelected(brls::Box* recycler, size_t index) override {
        auto& item = this->list.at(index);
        recycler->present(new FnosFolderView(item.guid, item.title));
    }

    void clearData() override { this->list.clear(); }

private:
    std::vector<fnos::MediaDbItem> list;
};

class ClassifyCardView : public brls::Box {
public:
    ClassifyCardView(const std::string& title, const std::string& type)
        : type(type) {
        this->setFocusable(true);
        this->setGrow(1.0f);
        this->setHeightPercentage(100);
        this->setCornerRadius(12.0f);
        this->setHighlightCornerRadius(12.0f);
        this->setBackgroundColor(nvgRGB(35, 39, 50));
        this->setAxis(brls::Axis::COLUMN);
        this->setJustifyContent(brls::JustifyContent::FLEX_END);
        this->setAlignItems(brls::AlignItems::STRETCH);
        this->addGestureRecognizer(new brls::TapGestureRecognizer(this));

        this->bgImage = new brls::Image();
        this->bgImage->setPositionType(brls::PositionType::ABSOLUTE);
        this->bgImage->setPositionTop(0);
        this->bgImage->setPositionLeft(0);
        this->bgImage->setPositionRight(0);
        this->bgImage->setPositionBottom(0);
        this->bgImage->setScalingType(brls::ImageScalingType::FILL);
        this->bgImage->setCornerRadius(12.0f);
        this->addView(this->bgImage);

        this->overlay = new brls::Box();
        this->overlay->setPositionType(brls::PositionType::ABSOLUTE);
        this->overlay->setPositionTop(0);
        this->overlay->setPositionLeft(0);
        this->overlay->setPositionRight(0);
        this->overlay->setPositionBottom(0);
        this->overlay->setCornerRadius(12.0f);
        this->overlay->setBackgroundColor(nvgRGBA(14, 18, 26, 165));
        this->addView(this->overlay);

        auto* content = new brls::Box();
        content->setAxis(brls::Axis::ROW);
        content->setAlignItems(brls::AlignItems::CENTER);
        content->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
        content->setPadding(12, 18, 12, 18);

        this->labelTitle = new brls::Label();
        this->labelTitle->setText(title);
        this->labelTitle->setFontSize(22);
        this->labelTitle->setTextColor(nvgRGB(255, 255, 255));
        content->addView(this->labelTitle);

        this->labelCount = new brls::Label();
        this->labelCount->setText("");
        this->labelCount->setFontSize(16);
        this->labelCount->setTextColor(nvgRGBA(220, 226, 238, 220));
        content->addView(this->labelCount);

        this->addView(content);
        this->applyFocusStyle(false);
    }

    ~ClassifyCardView() override {
        if (this->bgImage) Image::cancel(this->bgImage);
    }

    void onFocusGained() override {
        brls::Box::onFocusGained();
        this->applyFocusStyle(true);
    }

    void onFocusLost() override {
        brls::Box::onFocusLost();
        this->applyFocusStyle(false);
    }

    void setPosterPath(const std::string& path) {
        if (path.empty() || path == this->lastPosterPath) return;
        this->lastPosterPath = path;
        std::string url = fnos::FnosClient::instance().getPosterUrl(path, 300);
        if (!url.empty()) {
            Image::with(this->bgImage, url, fnos::FnosClient::instance().getImageHeaders(url));
        }
    }

    void setCount(int64_t count) {
        this->labelCount->setText(fmt::format("{} 部", count));
        this->setVisibility(count > 0 ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    }

    const std::string& getType() const { return this->type; }

private:
    void applyFocusStyle(bool focused) {
        if (focused) {
            this->setBorderThickness(3.0f);
            this->setBorderColor(nvgRGB(255, 255, 255));
            this->overlay->setBackgroundColor(nvgRGBA(24, 34, 52, 120));
        } else {
            this->setBorderThickness(1.5f);
            this->setBorderColor(nvgRGBA(255, 255, 255, 42));
            this->overlay->setBackgroundColor(nvgRGBA(14, 18, 26, 165));
        }
    }

    std::string type;
    std::string lastPosterPath;
    brls::Image* bgImage = nullptr;
    brls::Box* overlay = nullptr;
    brls::Label* labelTitle = nullptr;
    brls::Label* labelCount = nullptr;
};

MediaFolders::MediaFolders() {
    this->inflateFromXMLRes("xml/tabs/media_folder.xml");
    brls::Logger::debug("MediaFolders: create");
    this->recycler->registerCell("Cell", MediaFolderCell::create);
    this->setupClassifyBar();
}

MediaFolders::~MediaFolders() {
    *this->alive = false;
    brls::Logger::debug("MediaFolders: deleted");
}

brls::View* MediaFolders::create() { return new MediaFolders(); }

void MediaFolders::setupClassifyBar() {
    if (!this->classifyBar) return;
    this->classifyBar->clearViews();
    this->classifyCards.clear();

    struct ClassifyDef {
        const char* title;
        const char* type;
    };
    const ClassifyDef defs[] = {
        {"全部", ""},
        {"电影", "Movie"},
        {"电视剧", "TV"},
        {"其他视频", "Video"},
    };
    for (size_t i = 0; i < 4; ++i) {
        std::string title = defs[i].title;
        std::string type = defs[i].type;
        auto* card = new ClassifyCardView(title, type);
        if (i > 0) card->setMarginLeft(14);
        card->registerClickAction([this, title, type](brls::View*) {
            this->present(new FnosFolderView("", title, type));
            return true;
        });
        this->classifyBar->addView(card);
        this->classifyCards.push_back(card);
    }
}

void MediaFolders::updateClassifyBar() {
    if (!this->classifyBar || this->classifyCards.size() < 4) return;
    const std::string bgs[] = {
        this->classifyConfig.bg_all,
        this->classifyConfig.bg_movie,
        this->classifyConfig.bg_tv,
        this->classifyConfig.bg_others,
    };
    const int64_t counts[] = {
        this->mediaSum.all,
        this->mediaSum.movie,
        this->mediaSum.tv,
        this->mediaSum.video,
    };
    int visibleCount = 0;
    for (size_t i = 0; i < 4; ++i) {
        auto* card = dynamic_cast<ClassifyCardView*>(this->classifyCards[i]);
        if (!card) continue;
        card->setPosterPath(bgs[i]);
        if (this->hasMediaSum) {
            card->setCount(counts[i]);
            if (counts[i] > 0) visibleCount++;
        }
    }
    if (this->hasMediaSum) {
        this->classifyBar->setVisibility(visibleCount > 0 ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    }
}

void MediaFolders::onCreate() {
    auto doRefresh = [this](...) {
        this->recycler->showSkeleton();
        this->doRequest();
        return true;
    };
    this->registerAction("hints/refresh"_i18n, brls::BUTTON_BACK, doRefresh);
    this->registerAction(KeyBind::getRefresh(), doRefresh);
    this->registerAction("我的收藏", brls::BUTTON_Y, [this](brls::View*) {
        this->present(new FnosFavoriteView());
        return true;
    });
    this->btnFavorite->registerClickAction([this](brls::View*) {
        this->present(new FnosFavoriteView());
        return true;
    });

    this->doRequest();
}

void MediaFolders::doRequest() {
    std::weak_ptr<bool> weakAlive = this->alive;

    fnos::FnosClient::instance().getSysConfig(
        [this, weakAlive](const fnos::SysClassifyConfig& cfg) {
            if (!weakAlive.lock()) return;
            this->classifyConfig = cfg;
            this->updateClassifyBar();
        },
        [](const std::string& err) {
            brls::Logger::debug("getSysConfig failed: {}", err);
        });

    fnos::FnosClient::instance().getMediaDbSum(
        [this, weakAlive](const fnos::MediaDbSum& sum) {
            if (!weakAlive.lock()) return;
            this->mediaSum = sum;
            this->hasMediaSum = true;
            this->updateClassifyBar();
        },
        [](const std::string& err) {
            brls::Logger::debug("getMediaDbSum failed: {}", err);
        });

    fnos::FnosClient::instance().getMediaDbList(
        [this, weakAlive](const std::vector<fnos::MediaDbItem>& items) {
            if (!weakAlive.lock()) return;
            this->labelCount->setText(fmt::format("共 {} 个媒体库", items.size()));
            if (items.empty()) {
                this->recycler->setEmpty("暂无媒体库", "icon/ico-media.svg");
            } else {
                this->recycler->setDataSource(new MediaFolderDataSource(items));
            }
        },
        [this, weakAlive](const std::string& ex) {
            if (!weakAlive.lock()) return;
            this->recycler->setError(ex);

            auto dialog = new brls::Dialog(ex);
            dialog->addButton("hints/retry"_i18n, [this, weakAlive]() {
                brls::sync([this, weakAlive]() {
                    if (!weakAlive.lock()) return;
                    this->recycler->showSkeleton();
                    this->doRequest();
                });
            });
            dialog->addButton("hints/cancel"_i18n, []() {});
            dialog->open();
        }
    );
}
