// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ThemeUi.h"

#include <QFrame>
#include <QListWidget>
#include <QToolButton>
#include <QWidget>

// --- Static UI helpers (formerly ThemeUiHelpers.cpp + ThemeVisuals.cpp) ---

bool ui::common::theme_ui::isDarkPalette(const QPalette& palette) noexcept {
    const QColor window = palette.color(QPalette::Window);
    if (window.alpha() == 0) {
        return palette.color(QPalette::WindowText).lightness() > 128;
    }
    return window.lightness() < 128;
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

QColor ui::common::theme_ui::subtleBorderColor(const QPalette& palette) noexcept {
    return isDarkPalette(palette) ? QColor(0x36, 0x3D, 0x47) : QColor(0xDC, 0xE1, 0xE8);
}

QColor ui::common::theme_ui::rowHoverColor(const QPalette& palette) noexcept {
    return isDarkPalette(palette) ? QColor(255, 255, 255, 16) : QColor(0, 0, 0, 10);
}

QString ui::common::theme_ui::colorTextStyleSheet(const QColor& color, bool bold) {
    const QString hex = color.name(QColor::HexRgb);
    return bold ? QStringLiteral("color: %1; font-weight: bold;").arg(hex)
                : QStringLiteral("color: %1;").arg(hex);
}

QString ui::common::theme_ui::captionTextStyleSheet(const QColor& color, bool italic) {
    const QString hex = color.name(QColor::HexRgb);
    return italic ? QStringLiteral("color: %1; font-size: 11px; font-style: italic;").arg(hex)
                  : QStringLiteral("color: %1; font-size: 11px;").arg(hex);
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

QString ui::common::theme_ui::tintedBannerStyleSheet(const QPalette& palette,
                                                     const QString& objectName,
                                                     const QColor& accent,
                                                     bool strong) {
    const int bgAlpha = (strong ? 24 : 20) + (isDarkPalette(palette) ? 12 : 0);
    const int borderAlpha = strong ? 110 : 75;
    return QStringLiteral(
        "#%1 { background-color: rgba(%2, %3, %4, %5); border: 1px solid rgba(%2, %3, %4, %6); "
        "border-radius: 4px; padding: 4px 8px; }")
        .arg(objectName)
        .arg(accent.red()).arg(accent.green()).arg(accent.blue())
        .arg(bgAlpha).arg(borderAlpha);
}

QString ui::common::theme_ui::sectionCardStyleSheet(const QPalette& palette, const QString& objectName) {
    const bool dark = isDarkPalette(palette);
    const QColor win = palette.color(QPalette::Window);
    const QColor cardBg = dark ? win.lighter(110) : palette.color(QPalette::Base);
    const QString borderHex = subtleBorderColor(palette).name(QColor::HexRgb);
    const QString selector = objectName.isEmpty()
        ? QStringLiteral("QFrame")
        : QStringLiteral("QFrame#%1").arg(objectName);
    return QStringLiteral("%1 { background-color: %2; border: 1px solid %3; border-radius: 6px; }")
        .arg(selector, cardBg.name(QColor::HexRgb), borderHex);
}

QString ui::common::theme_ui::readOnlyBrowserStyleSheet(const QPalette& palette, const QString& objectName) {
    const bool dark = isDarkPalette(palette);
    const QColor win = palette.color(QPalette::Window);
    const QColor surfaceBg = dark ? win.darker(108) : win.lighter(102);
    const QString borderHex = subtleBorderColor(palette).name(QColor::HexRgb);
    const QString textHex = palette.color(QPalette::WindowText).name(QColor::HexRgb);
    const QString selector = objectName.isEmpty()
        ? QStringLiteral("QTextBrowser")
        : QStringLiteral("QTextBrowser#%1").arg(objectName);
    return QStringLiteral("%1 { background-color: %2; color: %3; border: 1px solid %4; "
                          "border-radius: 6px; padding: 6px 8px; }")
        .arg(selector, surfaceBg.name(QColor::HexRgb), textHex, borderHex);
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
                                                 QListWidget* navigationList,
                                                 QToolButton* themeButton,
                                                 QToolButton* settingsButton,
                                                 QFrame* navigationDivider) {
    if (!navigationPane && !navigationToggleButton && !navigationList &&
        !themeButton && !settingsButton && !navigationDivider) {
        return;
    }

    const bool dark = isDarkPalette(palette);
    const QColor win = palette.color(QPalette::Window);
    const QColor sidebarBg = dark ? win.darker(115) : win.darker(104);
    const QColor accent = infoTextColor(palette);
    const QString textHex = palette.color(QPalette::WindowText).name(QColor::HexRgb);
    const QString accentHex = accent.name(QColor::HexRgb);
    const QString borderHex = dark ? QStringLiteral("#363d47") : QStringLiteral("#dce1e8");
    const QString hoverBg = dark
        ? QStringLiteral("rgba(255, 255, 255, 18)")
        : QStringLiteral("rgba(0, 0, 0, 12)");
    const QString selectedBg = QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(accent.red()).arg(accent.green()).arg(accent.blue()).arg(dark ? 44 : 30);
    const QString selectedHoverBg = QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(accent.red()).arg(accent.green()).arg(accent.blue()).arg(dark ? 62 : 44);

    if (navigationPane) {
        QPalette panePalette = palette;
        panePalette.setColor(QPalette::Window, sidebarBg);
        navigationPane->setAutoFillBackground(true);
        navigationPane->setPalette(panePalette);
    }
    if (navigationDivider) {
        navigationDivider->setStyleSheet(QStringLiteral(
            "QFrame#navigationPaneDivider { color: %1; background-color: %1; border: none; }")
            .arg(borderHex));
    }
    if (navigationToggleButton) {
        navigationToggleButton->setAutoRaise(true);
        navigationToggleButton->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; border: none; border-radius: 6px; padding: 4px; color: %1; } "
            "QToolButton:hover { background-color: %2; }")
            .arg(textHex, hoverBg));
    }
    if (navigationList) {
        navigationList->setAutoFillBackground(false);
        navigationList->setFrameShape(QFrame::NoFrame);
        if (navigationList->viewport()) {
            navigationList->viewport()->setAutoFillBackground(false);
        }
        navigationList->setStyleSheet(QStringLiteral(
            "QListWidget { background: transparent; border: none; outline: none; padding: 4px; } "
            "QListWidget::item { border-radius: 6px; padding: 6px 8px; margin: 1px 0; color: %1; } "
            "QListWidget::item:hover { background-color: %2; } "
            "QListWidget::item:selected { background-color: %3; color: %4; font-weight: 600; } "
            "QListWidget::item:selected:hover { background-color: %5; color: %4; }")
            .arg(textHex, hoverBg, selectedBg, accentHex, selectedHoverBg));
    }
    const QString anchorCss = QStringLiteral(
        "QToolButton { background: transparent; border: none; border-radius: 6px; "
        "padding: 6px 14px; color: %1; } "
        "QToolButton:hover { background-color: %2; } "
        "QToolButton:checked { background-color: %3; color: %4; font-weight: 600; } "
        "QToolButton:checked:hover { background-color: %5; color: %4; }")
        .arg(textHex, hoverBg, selectedBg, accentHex, selectedHoverBg);
    if (themeButton) {
        themeButton->setAutoRaise(true);
        themeButton->setStyleSheet(anchorCss);
    }
    if (settingsButton) {
        settingsButton->setAutoRaise(true);
        settingsButton->setStyleSheet(anchorCss);
    }
}
