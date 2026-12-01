/*
    Copyright 2023 dragonflylee
*/

#pragma once

#include <borealis.hpp>
#include <memory>

class RecyclingGrid;

class SearchResult : public brls::Box {
public:
    SearchResult(const std::string& searchTerm);
    ~SearchResult() override;

    brls::View* getDefaultFocus() override;

private:
    BRLS_BIND(RecyclingGrid, recycler, "media/series");
    std::string searchTerm;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};
