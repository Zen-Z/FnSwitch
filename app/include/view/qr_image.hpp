//
// Created by fang on 2022/6/4.
// Adapted for FnosSwitch
//

#pragma once

#include "view/svg_image.hpp"
#include "utils/qrcodegen.hpp"
#include <sstream>
#include <iomanip>
#include <climits>

using qrcodegen::QrCode;
using qrcodegen::QrSegment;

class QRImage : public SVGImage {
public:
    QRImage();
    ~QRImage() override = default;

    void setImageFromQRContent(const std::string& value);
    void setQRMainColor(NVGcolor c);
    void setQRBackgroundColor(NVGcolor c);
    void setQRBorder(int border);

    void updateQR();
    [[nodiscard]] std::string toSvgString() const;

    static brls::View* create();

private:
    static inline std::string getColor(NVGcolor color) {
        char buf[8];
        snprintf(buf, sizeof(buf), "%02X%02X%02X",
                 static_cast<unsigned char>(color.r * 255),
                 static_cast<unsigned char>(color.g * 255),
                 static_cast<unsigned char>(color.b * 255));
        return std::string(buf);
    }

    QrCode qr = QrCode::encodeText("", QrCode::Ecc::LOW);
    NVGcolor mainColor = nvgRGB(0, 0, 0);
    NVGcolor backgroundColor = nvgRGB(255, 255, 255);
    int QRBorder = 2;
};
