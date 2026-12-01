//
// Created by fang on 2022/8/15.
//

#include "view/video_progress_slider.hpp"
#include "view/svg_image.hpp"

using namespace brls::literals;

VideoProgressSlider::VideoProgressSlider() {
    input = brls::Application::getPlatform()->getInputManager();

    line = new brls::Rectangle();
    lineEmpty = new brls::Rectangle();
    pointerIcon = new SVGImage();
    pointer = new brls::Box();

    line->detach();
    lineEmpty->detach();
    pointer->detach();

    setHeight(40);

    line->setHeight(7);
    line->setCornerRadius(3.5f);

    lineEmpty->setHeight(7);
    lineEmpty->setCornerRadius(3.5f);

    pointerIcon->setDimensions(22, 22);
    pointerIcon->setImageFromSVGRes("icon/ico-circle.svg");

    pointer->setDimensions(30, 30);
    pointer->setFocusable(true);
    pointer->setHighlightCornerRadius(30);
    pointer->setHideHighlightBackground(true);
    pointer->setHideClickAnimation(true);
    pointer->setAlignItems(brls::AlignItems::CENTER);
    pointer->setJustifyContent(brls::JustifyContent::CENTER);
    pointer->addView(pointerIcon);

    this->registerFloatXMLAttribute("pointer", [this](float value) { pointer->setDimensions(value, value); });

    addView(pointer);
    addView(line);
    addView(lineEmpty);

    brls::Theme theme = brls::Application::getTheme();

    line->setColor(theme["brls/slider/line_filled"]);
    lineEmpty->setColor(theme["brls/slider/line_empty"]);

    pointer->registerAction(
        "hints/back"_i18n, brls::BUTTON_B,
        [this](brls::View* view) {
            if (!this->pointerSelected) return false;
            this->pointerSelected = false;
            this->setProgressInternal(this->lastProgress);
            this->progressCancelEvent.fire();
            return true;
        },
        true);

    pointer->registerAction(
        "hints/ok"_i18n, brls::BUTTON_A,
        [this](brls::View* view) {
            if (!this->pointerSelected) return false;
            this->pointerSelected = false;
            brls::Application::getPlatform()->getAudioPlayer()->play(brls::SOUND_SLIDER_RELEASE);
            this->progressSetEvent.fire(this->progress);
            return true;
        },
        true);

    pointer->registerAction(
        "Seek Left", brls::BUTTON_NAV_LEFT,
        [this](brls::View* view) {
            if (!this->pointerSelected) {
                this->lastProgress = this->progress;
                this->pointerSelected = true;
            }
            this->setProgressInternal(this->progress - 0.005f);
            this->progressEvent.fire(this->progress);
            if (this->progress <= 0.0f) {
                this->pointer->shakeHighlight(brls::FocusDirection::LEFT);
            }
            return true;
        },
        true, true, brls::SOUND_NONE);

    pointer->registerAction(
        "Seek Right", brls::BUTTON_NAV_RIGHT,
        [this](brls::View* view) {
            if (!this->pointerSelected) {
                this->lastProgress = this->progress;
                this->pointerSelected = true;
            }
            this->setProgressInternal(this->progress + 0.005f);
            this->progressEvent.fire(this->progress);
            if (this->progress >= 1.0f) {
                this->pointer->shakeHighlight(brls::FocusDirection::RIGHT);
            }
            return true;
        },
        true, true, brls::SOUND_NONE);

    pointer->addGestureRecognizer(new brls::PanGestureRecognizer(
        [this](brls::PanGestureStatus status, brls::Sound* soundToPlay) {
            brls::Application::giveFocus(pointer);

            if (status.state == brls::GestureState::UNSURE) {
                *soundToPlay = brls::SOUND_FOCUS_CHANGE;
                return;
            }

            else if (status.state == brls::GestureState::INTERRUPTED || status.state == brls::GestureState::FAILED) {
                this->pointerSelected = false;
                *soundToPlay = brls::SOUND_TOUCH_UNFOCUS;
                return;
            }

            else if (status.state == brls::GestureState::START) {
                lastProgress = progress;
                this->pointerSelected = true;
            }

            float paddingWidth = getWidth() - pointer->getWidth();
            float delta = status.position.x - status.startPosition.x;

            setProgressInternal(lastProgress + delta / paddingWidth);
            progressEvent.fire(this->progress);

            if (status.state == brls::GestureState::END) {
                this->pointerSelected = false;
                brls::Application::getPlatform()->getAudioPlayer()->play(brls::SOUND_SLIDER_RELEASE);
                progressSetEvent.fire(this->progress);
                brls::Application::giveFocus(this->getParentActivity()->getContentView());
            }
        },
        brls::PanAxis::HORIZONTAL));

    this->addGestureRecognizer(
        new brls::TapGestureRecognizer([this](brls::TapGestureStatus status, brls::Sound* soundToPlay) {
            if (status.state != brls::GestureState::END) return;
            this->pointerSelected = false;
            float paddingWidth = getWidth() - pointer->getWidth();
            float localX       = status.position.x - getX();
            setProgressInternal((localX - pointer->getWidth() / 2.0f) / paddingWidth);
            progressSetEvent.fire(this->progress);
            brls::Application::giveFocus(this->getParentActivity()->getContentView());
        }));

    progress = 0;
}

brls::View* VideoProgressSlider::create() { return new VideoProgressSlider(); }

void VideoProgressSlider::onLayout() {
    Box::onLayout();
    updateUI();
}

void VideoProgressSlider::onChildFocusLost(brls::View* directChild, brls::View* focusedView) {
    Box::onChildFocusLost(directChild, focusedView);
    if (this->pointerSelected) {
        this->pointerSelected = false;
        this->setProgressInternal(this->lastProgress);
        this->progressCancelEvent.fire();
    }
}

brls::View* VideoProgressSlider::getDefaultFocus() { return pointer; }

void VideoProgressSlider::setProgress(float progress) {
    if (this->pointerSelected) {
        this->lastProgress = progress;
        if (this->lastProgress < 0) this->lastProgress = 0;
        if (this->lastProgress > 1) this->lastProgress = 1;
        return;
    }
    this->setProgressInternal(progress);
}

void VideoProgressSlider::setProgressInternal(float progress) {
    this->progress = progress;
    if (this->progress < 0) this->progress = 0;
    if (this->progress > 1) this->progress = 1;
    updateUI();
}

void VideoProgressSlider::updateUI() {
    float paddingWidth = getWidth() - pointer->getWidth();
    float lineStart = pointer->getWidth() / 2;
    float lineStartWidth = paddingWidth * progress;
    float lineEnd = paddingWidth * progress + pointer->getWidth() / 2;
    float lineEndWidth = paddingWidth * (1 - progress);
    float lineYPos = getHeight() / 2 - line->getHeight() / 2;

    line->setDetachedPosition(lineStart, lineYPos);
    line->setWidth(lineStartWidth);

    lineEmpty->setDetachedPosition(round(lineEnd), lineYPos);
    lineEmpty->setWidth(lineEndWidth);

    pointer->setDetachedPosition(lineEnd - pointer->getWidth() / 2, getHeight() / 2 - pointer->getHeight() / 2);
}

VideoProgressSlider::~VideoProgressSlider() = default;

void VideoProgressSlider::clearClipPoint() { clipPointList.clear(); }

void VideoProgressSlider::setClipPoint(const std::vector<float>& data) { clipPointList = data; }

void VideoProgressSlider::draw(
    NVGcontext* vg, float x, float y, float width, float height, brls::Style style, brls::FrameContext* ctx) {
    for (View* child : this->getChildren()) {
        if (child == this->pointer) {
            float wp = pointer->getWidth();
            // draw clip point before pointer
            nvgBeginPath(vg);
            nvgFillColor(vg, a(nvgRGBf(1.0f, 1.0f, 1.0f)));
            for (auto& i : clipPointList) {
                nvgCircle(vg, x + wp / 2.0f + i * (width - wp), y + height / 2, 3);
            }
            nvgFill(vg);
        }
        child->frame(ctx);
    }
}