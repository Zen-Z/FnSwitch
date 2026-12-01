#pragma once

#include <borealis.hpp>
#include "view/presenter.hpp"
#include "view/h_recycling.hpp"
#include "view/text_box.hpp"
#include "view/icon_button.hpp"
#include "api/fnos/types.hpp"
#include <vector>
#include <memory>

class FnosDetailView : public brls::Box, public Presenter {
public:
    FnosDetailView(const fnos::PlayListItem& item);
    ~FnosDetailView() override;

    void doRequest() override;

private:
    void loadDetail();
    void loadEpisodes();
    void loadSeasonEpisodes(const std::string& seasonGuid);
    void showSeasonSelector();
    void loadActors();
    void updateFavoriteButton(bool fav);
    void updateWatchedButton(bool watched);
    void openActorDetail(const fnos::ActorItem& actor);
    void playMedia(int episodeIndex = 0);

    BRLS_BIND(brls::Box, bannerBox, "detail/banner");
    BRLS_BIND(brls::Image, imageBackdrop, "detail/image/backdrop");
    BRLS_BIND(brls::Image, imageFade, "detail/banner/fade");
    BRLS_BIND(brls::Image, imagePoster, "detail/image/poster");
    BRLS_BIND(brls::Label, labelTitle, "detail/label/title");
    BRLS_BIND(brls::Label, labelOriginalTitle, "detail/label/original_title");
    BRLS_BIND(brls::Box, pillYear, "detail/pill/year");
    BRLS_BIND(brls::Label, labelYear, "detail/label/year");
    BRLS_BIND(brls::Box, pillDuration, "detail/pill/duration");
    BRLS_BIND(brls::Label, labelDuration, "detail/label/duration");
    BRLS_BIND(brls::Box, pillRating, "detail/pill/rating");
    BRLS_BIND(brls::Label, labelRating, "detail/label/rating");
    BRLS_BIND(brls::Label, labelGenres, "detail/label/genres");
    BRLS_BIND(brls::Label, labelStreamInfo, "detail/label/stream_info");
    BRLS_BIND(IconButton, btnPlay, "detail/btn/play");
    BRLS_BIND(IconButton, btnFavorite, "detail/btn/favorite");
    BRLS_BIND(IconButton, btnWatched, "detail/btn/watched");
    BRLS_BIND(IconButton, btnSeason, "detail/btn/season");
    BRLS_BIND(TextBox, labelOverview, "detail/label/overview");

    BRLS_BIND(brls::Header, headerEpisodes, "detail/header/episodes");
    BRLS_BIND(HRecyclerFrame, recyclerEpisodes, "detail/recycler/episodes");

    BRLS_BIND(brls::Header, headerActors, "detail/header/actors");
    BRLS_BIND(HRecyclerFrame, recyclerActors, "detail/recycler/actors");

    fnos::PlayListItem item;
    std::vector<fnos::SeasonItem> seasonList;
    int currentSeasonIndex = 0;
    std::vector<fnos::EpisodeItem> episodeList;
    std::vector<fnos::ActorItem> actorList;
    bool isFavorite = false;
    bool isWatched = false;
    std::shared_ptr<bool> alive = std::make_shared<bool>(true);
};
