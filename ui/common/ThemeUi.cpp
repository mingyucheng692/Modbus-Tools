// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ThemeUi.h"
#include "common/AppIcons.h"

#include <QFrame>
#include <QIcon>
#include <QListWidget>
#include <QMenuBar>
#include <QStyle>
#include <QToolButton>
#include <QWidget>

namespace ui::common::theme_ui {

namespace {

AppIcon iconForThemeMode(Theme::Mode mode) noexcept {
    switch (mode) {
    case Theme::Mode::Auto:
        return AppIcon::ThemeAuto;
    case Theme::Mode::Light:
        return AppIcon::ThemeLight;
    case Theme::Mode::Dark:
        return AppIcon::ThemeDark;
    }
    return AppIcon::ThemeAuto;
}

} // namespace

} // namespace ui::common::theme_ui

// --- Static UI helpers (formerly ThemeUiHelpers.cpp + ThemeVisuals.cpp) ---

bool ui::common::theme_ui::isDarkPalette(const QPalette& palette) noexcept {
    return palette.color(QPalette::Window).lightness() < 128;
}

QColor ui::common::theme_ui::mutedTextColor(const QPalette& palette) noexcept {
    return isDarkPalette(palette) ? QColor(0x9A, 0xA4, 0xB2) : QColor(0x61, 0x61, 0x61);
}

QColor ui::common::theme_ui::errorTextColor(const QPalette& palette) noexcept {
    return isDarkPalette(palette) ? QColor(0xF2, 0x8B, 0x82) : QColor(0xD3, 0x2F, 0x2F);
}

QColor ui::common::theme_ui::warningTextColor(const QPalette& palette) noexcept {
    return isDarkPalette(palette) ? QColor(0xFF, 0xB7, 0x4D) : QColor(0xE6, 0x51, 0x00);
}

QColor ui::common::theme_ui::infoTextColor(const QPalette& palette) noexcept {
    return isDarkPalette(palette) ? QColor(0x58, 0xA6, 0xFF) : QColor(0x19, 0x76, 0xD2);
}

QColor ui::common::theme_ui::successTextColor(const QPalette& palette) noexcept {
    return isDarkPalette(palette) ? QColor(0x3F, 0xB9, 0x50) : QColor(0x38, 0x8E, 0x3C);
}

QString ui::common::theme_ui::colorTextStyleSheet(const QColor& color, bool bold) {
    const QString hex = color.name(QColor::HexRgb);
    return bold ? QStringLiteral("color: %1; font-weight: bold;").arg(hex)
                : QStringLiteral("color: %1;").arg(hex);
}

QString ui::common::theme_ui::inputErrorBorderStyleSheet(const QPalette& palette, const QString& selector) {
    const QString errHex = errorTextColor(palette).name(QColor::HexRgb);
    if (selector.isEmpty()) {
        return QStringLiteral("border: 1px solid %1;").arg(errHex);
    }
    return QStringLiteral("%1 { border: 1px solid %2; }").arg(selector, errHex);
}

QString ui::common::theme_ui::errorBannerStyleSheet(const QPalette& palette, const QString& selector) {
    const QString errHex = errorTextColor(palette).name(QColor::HexRgb);
    const bool dark = isDarkPalette(palette);
    const QString bgHex = dark ? QStringLiteral("#3b1c20") : QStringLiteral("#ffebee");
    const QString borderHex = dark ? QStringLiteral("#8c3740") : QStringLiteral("#ef9a9a");
    const QString target = selector.isEmpty() ? QStringLiteral("QLabel") : selector;
    return QStringLiteral("%1 { color: %2; background-color: %3; border: 1px solid %4; "
                          "border-radius: 4px; font-weight: bold; padding: 4px 8px; }")
        .arg(target, errHex, bgHex, borderHex);
}

QString ui::common::theme_ui::tintedBadgeStyleSheet(const QPalette& palette, const QColor& accent) {
    const int bgAlpha = isDarkPalette(palette) ? 42 : 28;
    return QStringLiteral("QLabel { padding: 3px 8px; border-radius: 4px; "
                          "background-color: rgba(%1, %2, %3, %4); border: 1px solid %5; }")
        .arg(accent.red())
        .arg(accent.green())
        .arg(accent.blue())
        .arg(bgAlpha)
        .arg(accent.name(QColor::HexRgb));
}

QString ui::common::theme_ui::sectionCardStyleSheet(const QPalette& palette, const QString& objectName) {
    const bool dark = isDarkPalette(palette);
    const QColor win = palette.color(QPalette::Window);
    const QColor cardBg = dark ? win.lighter(110) : palette.color(QPalette::Base);
    const QString borderHex = dark ? QStringLiteral("#363d47") : QStringLiteral("#dce1e8");
    const QString selector = objectName.isEmpty()
        ? QStringLiteral("QFrame")
        : QStringLiteral("QFrame#%1").arg(objectName);
    return QStringLiteral("%1 { background-color: %2; border: 1px solid %3; border-radius: 6px; }")
        .arg(selector, cardBg.name(QColor::HexRgb), borderHex);
}

QString ui::common::theme_ui::statusBannerStyleSheet(const QPalette& palette, bool isError) {
    const bool dark = isDarkPalette(palette);
    if (isError) {
        return dark
            ? QStringLiteral("QFrame#modbusStatusBannerWidget { background-color: #3b1c20; border: 1px solid #8c3740; border-radius: 3px; } "
                             "QFrame#modbusStatusBannerWidget QLabel, QFrame#modbusStatusBannerWidget QToolButton { color: #ffb4ab; background: transparent; border: none; }")
            : QStringLiteral("QFrame#modbusStatusBannerWidget { background-color: #ffebee; border: 1px solid #ef9a9a; border-radius: 3px; } "
                             "QFrame#modbusStatusBannerWidget QLabel, QFrame#modbusStatusBannerWidget QToolButton { color: #b71c1c; background: transparent; border: none; }");
    }
    return dark
        ? QStringLiteral("QFrame#modbusStatusBannerWidget { background-color: #362c14; border: 1px solid #8a6d1f; border-radius: 3px; } "
                         "QFrame#modbusStatusBannerWidget QLabel, QFrame#modbusStatusBannerWidget QToolButton { color: #ffe082; background: transparent; border: none; }")
        : QStringLiteral("QFrame#modbusStatusBannerWidget { background-color: #fff8e1; border: 1px solid #ffe082; border-radius: 3px; } "
                         "QFrame#modbusStatusBannerWidget QLabel, QFrame#modbusStatusBannerWidget QToolButton { color: #5d4037; background: transparent; border: none; }");
}

QString ui::common::theme_ui::neutralActionStyleSheet(const QPalette& palette) {
    const bool dark = isDarkPalette(palette);
    const QString textHex = palette.color(QPalette::ButtonText).name(QColor::HexRgb);
    const QString mutedHex = mutedTextColor(palette).name(QColor::HexRgb);
    const QString baseBg = dark ? QStringLiteral("#2b3036") : QStringLiteral("#ffffff");
    const QString baseBorder = dark ? QStringLiteral("#454c54") : QStringLiteral("#cfd5dc");
    const QString baseHoverBg = dark ? QStringLiteral("#343a42") : QStringLiteral("#f3f5f7");
    return QStringLiteral(
        "QPushButton { background-color: %1; border: 1px solid %2; color: %3; "
        "font-weight: normal; border-radius: 3px; padding: 3px 8px; } "
        "QPushButton:hover { background-color: %4; } "
        "QPushButton:disabled { background-color: transparent; border: 1px solid %2; color: %5; }")
        .arg(baseBg, baseBorder, textHex, baseHoverBg, mutedHex);
}

QString ui::common::theme_ui::checkableToggleStyleSheet(const QPalette& palette, ToggleTone tone) {
    QColor accent;
    switch (tone) {
    case ToggleTone::Info:
        accent = infoTextColor(palette);
        break;
    case ToggleTone::Success:
        accent = successTextColor(palette);
        break;
    case ToggleTone::Warning:
        accent = warningTextColor(palette);
        break;
    case ToggleTone::Danger:
        accent = errorTextColor(palette);
        break;
    }
    const bool dark = isDarkPalette(palette);
    const int bgAlpha = dark ? 48 : 30;
    const int hoverAlpha = dark ? 68 : 46;
    const QString accentHex = accent.name(QColor::HexRgb);
    const QString baseBorder = dark ? QStringLiteral("#454c54") : QStringLiteral("#cfd5dc");
    const QString mutedHex = mutedTextColor(palette).name(QColor::HexRgb);
    const QString bgRgba = QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(accent.red()).arg(accent.green()).arg(accent.blue()).arg(bgAlpha);
    const QString hoverRgba = QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(accent.red()).arg(accent.green()).arg(accent.blue()).arg(hoverAlpha);
    return neutralActionStyleSheet(palette) + QStringLiteral(
        " QPushButton:checked { background-color: %1; border: 1px solid %2; color: %2; font-weight: 600; } "
        "QPushButton:checked:hover { background-color: %3; } "
        "QPushButton:checked:disabled { color: %4; border-color: %5; }")
        .arg(bgRgba, accentHex, hoverRgba, mutedHex, baseBorder);
}

QString ui::common::theme_ui::primaryActionStyleSheet(const QPalette& palette) {
    const QColor accent = infoTextColor(palette);
    const QColor muted = mutedTextColor(palette);
    const QString accentHex = accent.name(QColor::HexRgb);
    const QString mutedHex = muted.name(QColor::HexRgb);
    const QString hoverHex = accent.lighter(isDarkPalette(palette) ? 112 : 108).name(QColor::HexRgb);
    return QStringLiteral(
        "QPushButton { background-color: %1; border: 1px solid %1; color: #ffffff; "
        "font-weight: 600; border-radius: 3px; padding: 3px 10px; } "
        "QPushButton:hover { background-color: %2; border-color: %2; } "
        "QPushButton:disabled { background-color: transparent; border: 1px solid %3; color: %3; font-weight: normal; }")
        .arg(accentHex, hoverHex, mutedHex);
}

void ui::common::theme_ui::applyNavigationTheme(const QPalette& palette,
                                                 QWidget* navigationPane,
                                                 QToolButton* navigationToggleButton,
                                                 QListWidget* navigationList) {
    if (!navigationPane && !navigationToggleButton && !navigationList) {
        return;
    }

    if (navigationPane) {
        navigationPane->setAutoFillBackground(true);
        navigationPane->setPalette(palette);
    }
    if (navigationToggleButton) {
        QPalette togglePalette = palette;
        togglePalette.setColor(QPalette::Button, palette.color(QPalette::Window));
        togglePalette.setColor(QPalette::ButtonText, palette.color(QPalette::WindowText));
        navigationToggleButton->setAutoRaise(true);
        navigationToggleButton->setPalette(togglePalette);
    }
    if (navigationList) {
        QPalette listPalette = palette;
        QColor softHighlight = palette.color(QPalette::Highlight);
        softHighlight.setAlpha(qBound(48, softHighlight.alpha(), 96));
        listPalette.setColor(QPalette::Base, palette.color(QPalette::Window));
        listPalette.setColor(QPalette::AlternateBase, palette.color(QPalette::Window));
        listPalette.setColor(QPalette::Text, palette.color(QPalette::WindowText));
        listPalette.setColor(QPalette::Highlight, softHighlight);
        listPalette.setColor(QPalette::HighlightedText, palette.color(QPalette::WindowText));

        navigationList->setStyleSheet(QString());
        navigationList->setAutoFillBackground(true);
        navigationList->setFrameShape(QFrame::NoFrame);
        navigationList->setPalette(listPalette);
        if (navigationList->viewport()) {
            navigationList->viewport()->setAutoFillBackground(true);
            navigationList->viewport()->setPalette(listPalette);
        }
    }
}

void ui::common::theme_ui::applyThemeToggleAppearance(const QPalette& palette,
                                                      QMenuBar* menuBar,
                                                      QStyle* style,
                                                      QToolButton* themeToggleButton,
                                                      Theme::Mode mode) {
    if (!menuBar || !style || !themeToggleButton) {
        return;
    }

    const int textHeight = menuBar->fontMetrics().height();
    const int iconExtent = qMax(textHeight, style->pixelMetric(QStyle::PM_SmallIconSize));
    const int buttonExtent = qMax(iconExtent + 6, style->pixelMetric(QStyle::PM_SmallIconSize) + 2);

    themeToggleButton->setFixedSize(buttonExtent, buttonExtent);
    themeToggleButton->setIconSize(QSize(iconExtent, iconExtent));
    themeToggleButton->setIcon(loadIcon(iconForThemeMode(mode), palette.color(QPalette::ButtonText), iconExtent));
}
