/*
    Copyright 2026 FnosSwitch
    FNTV 风格输入框实现
*/

#include "view/fnos_input_field.hpp"

FnosInputField::FnosInputField() {
    this->inflateFromXMLRes("xml/view/fnos_input_field.xml");

    this->registerStringXMLAttribute("hint", [this](const std::string& value) {
        this->hint = value;
        this->updateUI();
    });

    this->registerBoolXMLAttribute("password", [this](bool value) {
        this->password = value;
        this->updateUI();
    });

    this->registerClickAction([this](brls::View*) {
        if (this->password) {
            brls::Application::getImeManager()->openForPassword(
                [this](std::string text) { this->setValue(text); }, this->hint, "", this->maxInputLength,
                this->value);
        } else {
            brls::Application::getImeManager()->openForText(
                [this](std::string text) { this->setValue(text); }, this->hint, "", this->maxInputLength,
                this->value);
        }
        return true;
    });

    this->updateUI();
}

void FnosInputField::init(const std::string& hint, bool password, const std::string& value,
                          int maxInputLength) {
    this->hint = hint;
    this->password = password;
    this->value = value;
    this->maxInputLength = maxInputLength;
    this->updateUI();
}

void FnosInputField::setValue(const std::string& value) {
    this->value = value;
    this->updateUI();
}

void FnosInputField::setHint(const std::string& hint) {
    this->hint = hint;
    this->updateUI();
}

void FnosInputField::setPassword(bool password) {
    this->password = password;
    this->updateUI();
}

void FnosInputField::updateUI() {
    brls::Theme theme = brls::Application::getTheme();

    if (this->value.empty()) {
        this->labelValue->setText(this->hint);
        this->labelValue->setTextColor(theme["brls/text_disabled"]);
        return;
    }

    if (this->password) {
        std::string filled;
        for (size_t i = 0; i < this->value.size(); i++) filled += "\u25CF";
        this->labelValue->setText(filled);
    } else {
        this->labelValue->setText(this->value);
    }
    this->labelValue->setTextColor(theme["brls/text"]);
}

brls::View* FnosInputField::create() { return new FnosInputField(); }
