/*
    Copyright 2023 dragonflylee
*/

#include "tab/search_tab.hpp"
#include "view/recycling_grid.hpp"
#include "view/svg_image.hpp"
#include "view/video_card.hpp"
#include "view/fnos_source.hpp"
#include "view/fnos_search.hpp"
#include "tab/search_result.hpp"
#include "utils/dialog.hpp"
#include "utils/keybind.hpp"
#include "api/fnos/client.hpp"
#include <algorithm>
#include <fstream>

using namespace brls::literals;  // for _i18n

namespace {

constexpr size_t MAX_SEARCH_HISTORY = 10;
constexpr size_t SEARCH_DEBOUNCE_MS = 250;

// Remove the last UTF-8 code point without splitting multi-byte characters.
void popUtf8Char(std::string& s) {
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) {
        s.pop_back();
    }
    if (!s.empty()) {
        s.pop_back();
    }
}

}  // namespace

typedef brls::Event<char> KeyboardEvent;

class KeyboardButton : public RecyclingGridItem {
public:
    KeyboardButton() {
        key = new brls::Label();
        key->setVerticalAlign(brls::VerticalAlign::CENTER);
        key->setHorizontalAlign(brls::HorizontalAlign::CENTER);
        this->setBackgroundColor(brls::Application::getTheme().getColor("color/grey_2"));
        this->setAlignItems(brls::AlignItems::CENTER);
        this->setJustifyContent(brls::JustifyContent::CENTER);
        this->setCornerRadius(4);
        this->addView(key);
    }

    void setValue(const std::string& value) { key->setText(value); }

    static RecyclingGridItem* create() { return new KeyboardButton(); }

private:
    brls::Label* key = nullptr;
};

class DataSourceKeyboard : public RecyclingGridDataSource {
public:
    explicit DataSourceKeyboard(KeyboardEvent::Callback cb) {
        for (int i = 'A'; i <= 'Z'; i++) list.push_back(i);
        for (int i = '1'; i <= '9'; i++) list.push_back(i);
        list.push_back('0');

        this->event.subscribe(cb);
    }

    RecyclingGridItem* cellForRow(RecyclingView* recycler, size_t index) override {
        auto* cell = dynamic_cast<KeyboardButton*>(recycler->dequeueReusableCell("Cell"));
        cell->setValue(std::string{this->list[index]});
        return cell;
    }

    size_t getItemCount() override { return list.size(); }

    void onItemSelected(brls::Box* recycler, size_t index) override { this->event.fire(list[index]); }

    void clearData() override { this->list.clear(); }

private:
    std::vector<char> list;
    KeyboardEvent event;
};

class SearchCard : public RecyclingGridItem {
public:
    SearchCard() { this->inflateFromXMLRes("xml/view/search_card.xml"); }

    static RecyclingGridItem* create() { return new SearchCard(); }

    BRLS_BIND(brls::Label, order, "search/card/order");
    BRLS_BIND(brls::Label, content, "search/card/content");
};

class FnosSuggestDataSource : public RecyclingGridDataSource {
public:
    explicit FnosSuggestDataSource(const std::vector<fnos::PlayListItem>& r) : list(r) {}

    size_t getItemCount() override { return list.size(); }

    RecyclingGridItem* cellForRow(RecyclingView* recycler, size_t index) override {
        auto* cell = dynamic_cast<SearchCard*>(recycler->dequeueReusableCell("Card"));
        if (!cell) return nullptr;
        cell->order->setText(std::to_string(index + 1));
        cell->content->setText(this->list[index].getDisplayTitle());
        return cell;
    }

    void onItemSelected(brls::Box* recycler, size_t index) override {
        if (index < list.size()) {
            FnosDataSource::handleItemClick(list[index]);
        }
    }

    void clearData() override { this->list.clear(); }

private:
    std::vector<fnos::PlayListItem> list;
};

class HistoryDataSource : public RecyclingGridDataSource {
public:
    HistoryDataSource() {
        this->path = AppConfig::instance().configDir() + "/search.json";
        std::ifstream readFile(this->path);
        if (readFile.is_open()) {
            try {
                this->list = nlohmann::json::parse(readFile);
            } catch (const std::exception& e) {
                brls::Logger::error("load search history: {}", e.what());
            }
        }
    }

    size_t getItemCount() override { return this->list.size(); }

    RecyclingGridItem* cellForRow(RecyclingView* recycler, size_t index) override {
        auto* cell = dynamic_cast<SearchCard*>(recycler->dequeueReusableCell("Card"));
        cell->order->setText(std::to_string(index + 1));
        cell->content->setText(this->list[index]);
        return cell;
    }

    void onItemSelected(brls::Box* recycler, size_t index) override {
        if (index >= this->list.size()) return;
        std::string term = this->list[index];
        this->appendData(term);
        recycler->present(new SearchResult(term));
    }

    void clearData() override {
        this->list.clear();
        this->save();
    }

    void appendData(const std::string& searchTerm) {
        if (searchTerm.empty()) return;
        auto it = std::find(this->list.begin(), this->list.end(), searchTerm);
        if (it != this->list.end()) {
            this->list.erase(it);
        }
        this->list.insert(this->list.begin(), searchTerm);
        if (this->list.size() > MAX_SEARCH_HISTORY) {
            this->list.resize(MAX_SEARCH_HISTORY);
        }
        this->save();
    }

    void save() {
        std::ofstream writeFile(this->path);
        if (writeFile.is_open()) {
            nlohmann::json j(this->list);
            writeFile << j.dump(2);
            writeFile.close();
        }
    }

private:
    std::string path;
    std::vector<std::string> list;
};

SearchTab::SearchTab() {
    // Inflate the tab from the XML file
    this->inflateFromXMLRes("xml/tabs/search_tv.xml");
    brls::Logger::debug("SearchTab: create");

    if (brls::Application::getThemeVariant() == brls::ThemeVariant::LIGHT) {
        this->searchSVG->setImageFromSVGRes("img/header-search-dark.svg");
    } else {
        this->searchSVG->setImageFromSVGRes("img/header-search.svg");
    }

    this->searchBox->registerClickAction([this](brls::View* view) {
        brls::Application::getImeManager()->openForText(
            [this](const std::string& text) {
                this->currentSearch = text;
                this->updateInput();
            },
            "main/search/hint"_i18n, "", 32, this->currentSearch, 0);
        return true;
    });
    this->searchBox->addGestureRecognizer(new brls::TapGestureRecognizer(this->searchBox));
    this->recyclingKeyboard->registerCell("Cell", KeyboardButton::create);
    this->recyclingKeyboard->setDataSource(new DataSourceKeyboard([this](char key) {
        this->currentSearch += key;
        this->updateInput();
    }));
    this->searchSuggest->registerCell("Card", SearchCard::create);
    this->searchSuggest->registerCell("Cell", VideoCardCell::create);

    this->historyDataSource = new HistoryDataSource();
    this->searchHistory->registerCell("Card", SearchCard::create);
    this->searchHistory->setDataSource(this->historyDataSource);
    if (this->historyDataSource->getItemCount() == 0) {
        this->searchHistory->setEmpty("main/search/no_history"_i18n, "icon/ico-search.svg");
    }
    this->searchHistory->registerAction("main/search/clear"_i18n, brls::BUTTON_X, [this](brls::View* view) {
        Dialog::cancelable("main/search/clear_history"_i18n, [this]() {
            this->searchHistory->setEmpty("main/search/no_history"_i18n, "icon/ico-search.svg");
            brls::sync([this]() { brls::Application::giveFocus(this->searchBox); });
        });
        return true;
    });

    this->clearLabel->registerClickAction([this](brls::View* view) {
        this->currentSearch.clear();
        this->updateInput();
        return true;
    });
    this->clearLabel->addGestureRecognizer(new brls::TapGestureRecognizer(clearLabel));

    this->deleteLabel->registerClickAction([this](brls::View* view) {
        if (!currentSearch.empty()) {
            popUtf8Char(this->currentSearch);
            this->updateInput();
        }
        return true;
    });
    this->deleteLabel->addGestureRecognizer(new brls::TapGestureRecognizer(deleteLabel));

    this->searchLabel->registerClickAction([this](brls::View* view) {
        if (!this->currentSearch.empty()) {
            this->recordHistory(this->currentSearch);
            this->present(new SearchResult(this->currentSearch));
        }
        return true;
    });
    this->searchLabel->addGestureRecognizer(new brls::TapGestureRecognizer(searchLabel));
}

void SearchTab::onCreate() {
    this->registerAction("hints/refresh"_i18n, brls::BUTTON_BACK, [this](...) {
        this->updateInput();
        return true;
    });
    this->registerAction(KeyBind::getRefresh(), [this](...) {
        this->updateInput();
        return true;
    });
    this->updateInput();
}

SearchTab::~SearchTab() {
    *this->alive = false;
    brls::cancelDelay(this->searchDelayIter);
    brls::Logger::debug("SearchTab: deleted");
}

brls::View* SearchTab::create() { return new SearchTab(); }

void SearchTab::recordHistory(const std::string& searchTerm) {
    if (!this->historyDataSource || searchTerm.empty()) return;
    this->historyDataSource->appendData(searchTerm);
    this->searchHistory->reloadData();
}

void SearchTab::doSuggest() {
    std::weak_ptr<bool> weakAlive = this->alive;
    uint64_t seq = this->searchSeq;
    fnos::FnosClient::instance().getMediaDbList(
        [this, weakAlive, seq](const std::vector<fnos::MediaDbItem>& dbs) {
            if (!weakAlive.lock() || seq != this->searchSeq || !this->currentSearch.empty()) return;
            if (dbs.empty()) {
                this->searchSuggest->setEmpty("main/search/no_suggest"_i18n, "icon/ico-search.svg");
                return;
            }
            std::string guid = dbs.front().guid;
            fnos::FnosClient::instance().getItemList(
                guid, 1, 24,
                [this, weakAlive, seq](const fnos::ItemListResponse& resp) {
                    if (!weakAlive.lock() || seq != this->searchSeq || !this->currentSearch.empty()) return;
                    if (resp.list.empty()) {
                        this->searchSuggest->setEmpty("main/search/no_suggest"_i18n, "icon/ico-search.svg");
                    } else {
                        this->searchSuggest->setDataSource(new FnosSuggestDataSource(resp.list));
                    }
                },
                [this, weakAlive, seq](const std::string& ex) {
                    if (!weakAlive.lock() || seq != this->searchSeq || !this->currentSearch.empty()) return;
                    this->searchSuggest->setError(ex);
                }
            );
        },
        [this, weakAlive, seq](const std::string& ex) {
            if (!weakAlive.lock() || seq != this->searchSeq || !this->currentSearch.empty()) return;
            this->searchSuggest->setError(ex);
        }
    );
}

void SearchTab::doSearch(const std::string& searchTerm, uint64_t seq) {
    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().search(
        searchTerm,
        [this, weakAlive, seq, searchTerm](const std::vector<fnos::PlayListItem>& r) {
            if (!weakAlive.lock() || seq != this->searchSeq) return;
            if (r.empty()) {
                this->suggestTitle->setText("搜索结果 (0)");
                this->searchSuggest->setEmpty("main/search/no_results"_i18n, "icon/ico-search.svg");
                return;
            }
            // Actor matches are expanded into their works, so the list shows show titles
            fnos::SearchResolver::resolve(
                r, [this, weakAlive, seq, searchTerm](const std::vector<fnos::SearchEntry>& entries) {
                    if (!weakAlive.lock() || seq != this->searchSeq) return;
                    this->suggestTitle->setText("搜索结果 (" + std::to_string(entries.size()) + ")");
                    if (entries.empty()) {
                        this->searchSuggest->setEmpty("main/search/no_results"_i18n, "icon/ico-search.svg");
                    } else {
                        this->searchSuggest->setDataSource(new fnos::FnosSearchDataSource(
                            entries, [this, weakAlive, searchTerm]() {
                                if (weakAlive.lock()) this->recordHistory(searchTerm);
                            }));
                    }
                });
        },
        [this, weakAlive, seq](const std::string& ex) {
            if (!weakAlive.lock() || seq != this->searchSeq) return;
            brls::Logger::warning("SearchTab doSearch error: {}", ex);
            this->searchSuggest->setError(ex);
        });
}

void SearchTab::updateInput() {
    brls::cancelDelay(this->searchDelayIter);
    uint64_t seq = ++this->searchSeq;

    if (this->currentSearch.empty()) {
        this->inputLabel->setText("main/search/hint"_i18n);
        this->inputLabel->setTextColor(brls::Application::getTheme().getColor("font/grey"));
        this->suggestTitle->setText("main/search/suggest"_i18n);
        if (this->historyBox->getVisibility() == brls::Visibility::GONE) {
            this->historyBox->setVisibility(brls::Visibility::VISIBLE);
        }
        this->searchSuggest->spanCount = 1;
        this->searchSuggest->estimatedRowHeight = 30;
        this->searchSuggest->showSkeleton();
        this->doSuggest();
    } else {
        this->inputLabel->setText(this->currentSearch);
        this->inputLabel->setTextColor(brls::Application::getTheme().getColor("brls/text"));
        this->suggestTitle->setText("搜索结果");
        if (this->historyBox->getVisibility() == brls::Visibility::VISIBLE) {
            this->historyBox->setVisibility(brls::Visibility::GONE);
        }
        this->searchSuggest->spanCount = brls::getStyle().getMetric("app/grid/5");
        this->searchSuggest->estimatedRowHeight = brls::getStyle().getMetric("app/album/height");
        this->searchSuggest->showSkeleton();

        std::weak_ptr<bool> weakAlive = this->alive;
        std::string term = this->currentSearch;
        this->searchDelayIter = brls::delay(SEARCH_DEBOUNCE_MS, [this, weakAlive, term, seq]() {
            if (!weakAlive.lock() || seq != this->searchSeq) return;
            this->doSearch(term, seq);
        });
    }
}