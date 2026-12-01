/*
    Copyright 2026 FnosSwitch
    FNTV 风格输入框：标签在上、边框输入区域在下（与飞牛影视 TV 端一致）
*/

#pragma once

#include <borealis.hpp>

class FnosInputField : public brls::Box {
public:
    FnosInputField();
    ~FnosInputField() override = default;

    void init(const std::string& hint, bool password = false, const std::string& value = "",
              int maxInputLength = 64);

    void setValue(const std::string& value);
    std::string getValue() const { return this->value; }

    void setHint(const std::string& hint);
    void setPassword(bool password);

    static brls::View* create();

private:
    BRLS_BIND(brls::Label, labelValue, "field/value");

    std::string value;
    std::string hint;
    bool password = false;
    int maxInputLength = 64;

    void updateUI();
};
