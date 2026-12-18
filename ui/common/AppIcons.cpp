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
    case AppIcon::PanelLeftClose:
        return QLatin1StringView(":/assets/icons/panel-left-close.svg");
    case AppIcon::PanelLeftOpen:
        return QLatin1StringView(":/assets/icons/panel-left-open.svg");
    case AppIcon::Language:
        return QLatin1StringView(":/assets/icons/languages.svg");
    case AppIcon::ThemeAuto:
        return QLatin1StringView(":/assets/icons/theme-auto.svg");
    case AppIcon::ThemeLight:
        return QLatin1StringView(":/assets/icons/theme-light.svg");
    case AppIcon::ThemeDark:
        return QLatin1StringView(":/assets/icons/theme-dark.svg");
    case AppIcon::ChevronRight:
        return QLatin1StringView(":/assets/icons/chevron-right.svg");
    case AppIcon::ArrowLeft:
        return QLatin1StringView(":/assets/icons/arrow-left.svg");
    case AppIcon::ExternalLink:
        return QLatin1StringView(":/assets/icons/external-link.svg");
    case AppIcon::Palette:
        return QLatin1StringView(":/assets/icons/palette.svg");
    case AppIcon::Sliders:
        return QLatin1StringView(":/assets/icons/sliders-horizontal.svg");
    case AppIcon::FileText:
        return QLatin1StringView(":/assets/icons/file-text.svg");
    case AppIcon::Scale:
        return QLatin1StringView(":/assets/icons/scale.svg");
    case AppIcon::Info:
        return QLatin1StringView(":/assets/icons/info.svg");
    case AppIcon::RefreshCw:
        return QLatin1StringView(":/assets/icons/refresh-cw.svg");
    case AppIcon::GitBranch:
        return QLatin1StringView(":/assets/icons/git-branch.svg");
    case AppIcon::Code:
        return QLatin1StringView(":/assets/icons/code.svg");
    case AppIcon::Check:
        return QLatin1StringView(":/assets/icons/check.svg");
    case AppIcon::GitHub:
        return QLatin1StringView(":/assets/icons/github.svg");
    case AppIcon::CircleDot:
        return QLatin1StringView(":/assets/icons/circle-dot.svg");
    case AppIcon::Blocks:
        return QLatin1StringView(":/assets/icons/blocks.svg");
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

void addPixmapForAllActiveModes(QIcon& icon, const QPixmap& pixmap) {
    // Populate Selected alongside Normal/Active so item views never wash out
    // tinted monochrome vectors through QStyle::generatedIconPixmap().
    icon.addPixmap(pixmap, QIcon::Normal, QIcon::Off);
    icon.addPixmap(pixmap, QIcon::Normal, QIcon::On);
    icon.addPixmap(pixmap, QIcon::Active, QIcon::Off);
    icon.addPixmap(pixmap, QIcon::Active, QIcon::On);
    icon.addPixmap(pixmap, QIcon::Selected, QIcon::Off);
    icon.addPixmap(pixmap, QIcon::Selected, QIcon::On);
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
        addPixmapForAllActiveModes(result, renderTintedPixmap(renderer, color, safeSize, dpr));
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
        addPixmapForAllActiveModes(result, pixmap);
    }
    return result;
}

} // namespace ui::common
