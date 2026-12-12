// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "common/AppIcons.h"

#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <array>

namespace ui::common {

namespace {

QLatin1StringView resourcePathForIcon(AppIcon icon) noexcept {
    switch (icon) {
    case AppIcon::Modbus:
        return QLatin1StringView(":/assets/icons/modbus.svg");
    case AppIcon::Network:
        return QLatin1StringView(":/assets/icons/network.svg");
    case AppIcon::Serial:
        return QLatin1StringView(":/assets/icons/serial.svg");
    case AppIcon::Analyzer:
        return QLatin1StringView(":/assets/icons/analyzer.svg");
    case AppIcon::Utilities:
        return QLatin1StringView(":/assets/icons/utilities.svg");
    case AppIcon::Settings:
        return QLatin1StringView(":/assets/icons/settings.svg");
    case AppIcon::Language:
        return QLatin1StringView(":/assets/icons/languages.svg");
    case AppIcon::ThemeAuto:
        return QLatin1StringView(":/assets/icons/theme-auto.svg");
    case AppIcon::ThemeLight:
        return QLatin1StringView(":/assets/icons/theme-light.svg");
    case AppIcon::ThemeDark:
        return QLatin1StringView(":/assets/icons/theme-dark.svg");
    }
    return {};
}

QPixmap renderTintedPixmap(QSvgRenderer& renderer, const QColor& color, int logicalSize, qreal dpr) {
    const int pixelExtent = qMax(1, qRound(static_cast<qreal>(logicalSize) * dpr));
    QPixmap pixmap(pixelExtent, pixelExtent);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    renderer.render(&painter, QRectF(0.0, 0.0, logicalSize, logicalSize));
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(QRectF(0.0, 0.0, logicalSize, logicalSize), color);
    painter.end();
    return pixmap;
}

} // namespace

QIcon loadIcon(AppIcon icon, const QColor& color, int logicalSize) {
    const QLatin1StringView path = resourcePathForIcon(icon);
    if (path.isEmpty()) {
        return {};
    }

    QSvgRenderer renderer{QString(path)};
    if (!renderer.isValid()) {
        return {};
    }

    const int safeSize = qMax(1, logicalSize);
    QIcon result;
    constexpr std::array<qreal, 2> kDevicePixelRatios = {1.0, 2.0};
    for (const qreal dpr : kDevicePixelRatios) {
        result.addPixmap(renderTintedPixmap(renderer, color, safeSize, dpr));
    }
    return result;
}

QIcon loadBadgedIcon(AppIcon icon, const QColor& color, const QColor& badgeColor, int logicalSize) {
    const QLatin1StringView path = resourcePathForIcon(icon);
    if (path.isEmpty()) {
        return {};
    }

    QSvgRenderer renderer{QString(path)};
    if (!renderer.isValid()) {
        return {};
    }

    const int safeSize = qMax(1, logicalSize);
    QIcon result;
    constexpr std::array<qreal, 2> kDevicePixelRatios = {1.0, 2.0};
    for (const qreal dpr : kDevicePixelRatios) {
        QPixmap pixmap = renderTintedPixmap(renderer, color, safeSize, dpr);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(badgeColor);
        constexpr qreal kDotDiameter = 6.0;
        painter.drawEllipse(QRectF(static_cast<qreal>(safeSize) - kDotDiameter, 0.0, kDotDiameter, kDotDiameter));
        painter.end();
        result.addPixmap(pixmap);
    }
    return result;
}

} // namespace ui::common
