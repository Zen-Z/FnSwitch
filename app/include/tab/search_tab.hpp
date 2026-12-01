/*
    Copyright 2023 dragonflylee
*/

#pragma once

#include <view/auto_tab_frame.hpp>
#include <cstdint>

class RecyclingGrid;
class HistoryDataSource;

class SearchTab : public AttachedView {
public:
    SearchTab();
    ~SearchTab();

    void onCreate() override;

    static brls::View* create();

private:
    BRLS_BIND(RecyclingGrid, recyclingKeyboard, "tv/search/keyboard");
    BRLS_BIND(RecyclingGrid, searchSuggest, "tv/search/suggest");
    BRLS_BIND(RecyclingGrid, searchHistory, "tv/search/history");
    BRLS_BIND(brls::Box, historyBox, "tv/history/box");
    BRLS_BIND(brls::Box, searchBox, "tv/search/box");
    BRLS_BIND(brls::Label, inputLabel, "tv/search/input");
    BRLS_BIND(brls::Label, clearLabel, "tv/search/clear");
    BRLS_BIND(brls::Label, deleteLabel, "tv/search/delete");
    BRLS_BIND(brls::Label, searchLabel, "tv/search/label");
    BRLS_BIND(brls::Label, suggestTitle, "tv/search/suggest_title");
    BRLS_BIND(SVGImage, searchSVG, "tv/search/svg");

    void doSuggest();
    void doSearch(const std::string& searchTerm, uint64_t seq);
    void updateInput();
    void recordHistory(const std::string& searchTerm);

    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
    std::string currentSearch;
    uint64_t searchSeq = 0;
    size_t searchDelayIter = 0;
    HistoryDataSource* historyDataSource = nullptr;
};
