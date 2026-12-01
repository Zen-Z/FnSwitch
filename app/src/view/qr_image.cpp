//
// Created by fang on 2022/6/4.
// Adapted for FnosSwitch
//

#include "view/qr_image.hpp"

QRImage::QRImage() {
    this->registerStringXMLAttribute("QRContent", [this](const std::string& value) {
        this->setImageFromQRContent(value);
    });

    this->registerColorXMLAttribute("QRBackground", [this](NVGcolor value) {
        this->setQRBackgroundColor(value);
    });

    this->registerColorXMLAttribute("QRColor", [this](NVGcolor value) {
        this->setQRMainColor(value);
    });

    this->registerFloatXMLAttribute("QRBorder", [this](float value) {
        this->setQRBorder(static_cast<int>(value));
    });
}

void QRImage::setImageFromQRContent(const std::string& value) {
    if (value.empty()) {
        this->qr = QrCode::encodeText("", QrCode::Ecc::LOW);
        this->setImageFromSVGString("");
        return;
    }
    this->qr = QrCode::encodeText(value.c_str(), QrCode::Ecc::LOW);
    this->updateQR();
}

void QRImage::setQRMainColor(NVGcolor c) {
    this->mainColor = c;
    this->updateQR();
}

void QRImage::setQRBackgroundColor(NVGcolor c) {
    this->backgroundColor = c;
    this->updateQR();
}

void QRImage::setQRBorder(int border) {
    this->QRBorder = border;
    this->updateQR();
}

void QRImage::updateQR() {
    this->setImageFromSVGString(this->toSvgString());
}

std::string QRImage::toSvgString() const {
    int size = qr.getSize();
    if (size <= 0) return "";
    int border = this->QRBorder;
    if (border < 0) border = 0;

    std::ostringstream sb;
    sb << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    sb << "<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" "
          "viewBox=\"0 0 ";
    sb << (size + border * 2) << " " << (size + border * 2) << "\" stroke=\"none\">\n";
    sb << "\t<rect width=\"100%\" height=\"100%\" fill=\"#";
    sb << getColor(this->backgroundColor);
    sb << "\"/>\n";
    sb << "\t<path d=\"";
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            if (qr.getModule(x, y)) {
                if (x != 0 || y != 0) sb << " ";
                sb << "M" << (x + border) << "," << (y + border) << "h1v1h-1z";
            }
        }
    }
    sb << "\" fill=\"#";
    sb << getColor(this->mainColor);
    sb << "\"/>\n";
    sb << "</svg>\n";
    return sb.str();
}

brls::View* QRImage::create() {
    return new QRImage();
}
