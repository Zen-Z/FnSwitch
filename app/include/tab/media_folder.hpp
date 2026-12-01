/*
    Copyright 2023 dragonflylee
*/

#pragma once

#include <memory>
#include <vector>
#include <view/auto_tab_frame.hpp>
#include "api/fnos/types.hpp"

class RecyclingGrid;

class MediaFolders : public AttachedView {
public:
    MediaFolders();
    ~MediaFolders();

    void onCreate() override;

    static brls::View* create();

private:
    BRLS_BIND(RecyclingGrid, recycler, "media/folders");
    BRLS_BIND(brls::Box, classifyBar, "media/classify/bar");
    BRLS_BIND(brls::Label, labelCount, "media/folder/count");
    BRLS_BIND(brls::Button, btnFavorite, "media/folder/btn_favorite");
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
    fnos::SysClassifyConfig classifyConfig;
    fnos::MediaDbSum mediaSum;
    bool hasMediaSum = false;
    std::vector<brls::Box*> classifyCards;

    void doRequest();
    void setupClassifyBar();
    void updateClassifyBar();
};
