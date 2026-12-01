#include "view/recyling_video.hpp"
#include "view/h_recycling.hpp"
#include "view/video_card.hpp"

const std::string recylingVideoContentXML = R"xml(
    <brls:Box
        width="auto"
        height="auto"
        axis="column">

        <brls:Header
            height="40"
            id="recycler/title" />

        <HRecyclerFrame
            id="recycler/videos" />

    </brls:Box>
)xml";

brls::View* RecylingVideo::create() { return new RecylingVideo(); }

RecylingVideo::RecylingVideo() {
    this->inflateFromXMLString(recylingVideoContentXML);

    this->registerStringXMLAttribute("title", [this](std::string value) { this->setTitle(value); });

    this->registerFloatXMLAttribute("frameHeight", [this](float value) { this->setFrameHeight(value); });

    this->registerFloatXMLAttribute("itemWidth", [this](float value) { this->setItemWidth(value); });

    this->registerFloatXMLAttribute("itemSpace", [this](float value) {
        this->recycler->estimatedRowSpace = value;
        this->recycler->reloadData();
    });

    this->registerFloatXMLAttribute("pageSize", [this](float value) { this->setPageSize(value); });

    this->registerAutoXMLAttribute(
        "nextPage", [this]() { this->recycler->onNextPage([this]() { this->doRequest(); }); });

    this->recycler->registerCell("Cell", VideoCardCell::create);
}

RecylingVideo::~RecylingVideo() {}

void RecylingVideo::setTitle(const std::string& text) { this->title->setTitle(text); }

void RecylingVideo::setFrameHeight(float height) { this->recycler->setHeight(height); }

void RecylingVideo::setItemWidth(float width) {
    this->recycler->estimatedRowWidth = width;
    this->recycler->reloadData();
}

void RecylingVideo::setPageSize(size_t pageSize) { this->pageSize = pageSize; }

void RecylingVideo::onQuery(const Callback& callback) { this->queryCallback = callback; }

void RecylingVideo::doRequest(bool refresh) { (void)refresh; }

void RecylingVideo::doLatest(bool refresh) { (void)refresh; }

void RecylingVideo::doLiveTV(bool refresh) { (void)refresh; }