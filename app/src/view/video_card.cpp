#include "view/video_card.hpp"
#include "view/svg_image.hpp"
#include "utils/keybind.hpp"

using namespace brls::literals;

VideoCardCell::VideoCardCell() {
    this->inflateFromXMLRes("xml/view/video_card.xml");
}

void BaseCardCell::setWatched(bool played) {
    if (played) {
        this->badgeTopRight->setImageFromSVGRes("icon/ico-checkmark.svg");
        this->badgeTopRight->setVisibility(brls::Visibility::VISIBLE);
    } else {
        this->badgeTopRight->setVisibility(brls::Visibility::GONE);
    }
    // watched clears any resume bar; un-watched also hides it (offset reset)
    this->rectProgress->getParent()->setVisibility(brls::Visibility::GONE);
}

void BaseCardCell::setFavorite(bool favorite) {
    if (favorite) {
        this->badgeFavorite->setImageFromSVGRes("icon/ico-heart.svg");
        this->badgeFavorite->setVisibility(brls::Visibility::VISIBLE);
    } else {
        this->badgeFavorite->setVisibility(brls::Visibility::GONE);
    }
}