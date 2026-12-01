/*
    Copyright 2023 dragonflylee
*/

#include "tab/search_result.hpp"
#include "view/recycling_grid.hpp"
#include "view/video_card.hpp"
#include "view/fnos_source.hpp"
#include "view/fnos_search.hpp"
#include "api/fnos/client.hpp"

using namespace brls::literals;

SearchResult::SearchResult(const std::string& searchTerm) : searchTerm(searchTerm) {
    brls::Logger::debug("Tab SearchResult: create for '{}'", searchTerm);
    this->inflateFromXMLRes("xml/tabs/media.xml");

    this->recycler->registerCell("Cell", VideoCardCell::create);
    this->recycler->showSkeleton();

    // B button to close
    this->registerAction("hints/back"_i18n, brls::BUTTON_B, [this](...) {
        this->dismiss();
        return true;
    });

    std::weak_ptr<bool> weakAlive = this->alive;
    fnos::FnosClient::instance().search(
        searchTerm,
        [this, weakAlive](const std::vector<fnos::PlayListItem>& items) {
            if (!weakAlive.lock()) return;
            if (items.empty()) {
                this->recycler->setEmpty("未找到关于 \"" + this->searchTerm + "\" 的影视内容", "icon/ico-search.svg");
                return;
            }
            // Actor matches are expanded into their works, so the list shows show titles
            fnos::SearchResolver::resolve(
                items, [this, weakAlive](const std::vector<fnos::SearchEntry>& entries) {
                    if (!weakAlive.lock()) return;
                    if (entries.empty()) {
                        this->recycler->setEmpty("未找到关于 \"" + this->searchTerm + "\" 的影视内容", "icon/ico-search.svg");
                    } else {
                        this->recycler->setDataSource(new fnos::FnosSearchDataSource(entries));
                    }
                });
        },
        [this, weakAlive](const std::string& err) {
            if (!weakAlive.lock()) return;
            this->recycler->setError(err);
        }
    );
}

brls::View* SearchResult::getDefaultFocus() {
    return this->recycler;
}

SearchResult::~SearchResult() {
    *this->alive = false;
    brls::Logger::debug("Tab SearchResult: delete");
}
