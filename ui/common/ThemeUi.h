// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "Theme.h"
#include <QColor>
#include <QPalette>
#include <QString>

class QFrame;
class QListWidget;
class QToolButton;
class QWidget;

namespace ui::common::theme_ui {

enum class ToggleTone {
    Info,
    Success,
    Warning,
    Danger
};

[[nodiscard]] bool isDarkPalette(const QPalette& palette) noexcept;
[[nodiscard]] QColor mutedTextColor(const QPalette& palette) noexcept;
[[nodiscard]] QColor errorTextColor(const QPalette& palette) noexcept;
[[nodiscard]] QColor warningTextColor(const QPalette& palette) noexcept;
[[nodiscard]] QColor infoTextColor(const QPalette& palette) noexcept;
[[nodiscard]] QColor successTextColor(const QPalette& palette) noexcept;
[[nodiscard]] QColor subtleBorderColor(const QPalette& palette) noexcept;
[[nodiscard]] QColor rowHoverColor(const QPalette& palette) noexcept;
[[nodiscard]] QString colorTextStyleSheet(const QColor& color, bool bold = false);
[[nodiscard]] QString captionTextStyleSheet(const QColor& color, bool italic = false);
[[nodiscard]] QString inputErrorBorderStyleSheet(const QPalette& palette, const QString& selector = {});
[[nodiscard]] QString errorBannerStyleSheet(const QPalette& palette, const QString& selector = {});
[[nodiscard]] QString tintedBadgeStyleSheet(const QPalette& palette, const QColor& accent);
[[nodiscard]] QString tintedBannerStyleSheet(const QPalette& palette,
                                             const QString& objectName,
                                             const QColor& accent,
                                             bool strong = false);
[[nodiscard]] QString sectionCardStyleSheet(const QPalette& palette, const QString& objectName = {});
[[nodiscard]] QString readOnlyBrowserStyleSheet(const QPalette& palette, const QString& objectName = {});
[[nodiscard]] QString statusBannerStyleSheet(const QPalette& palette, bool isError);
[[nodiscard]] QString checkableToggleStyleSheet(const QPalette& palette, ToggleTone tone);
[[nodiscard]] QString neutralActionStyleSheet(const QPalette& palette);
[[nodiscard]] QString primaryActionStyleSheet(const QPalette& palette);

void applyNavigationTheme(const QPalette& palette,
                          QWidget* navigationPane,
                          QToolButton* navigationToggleButton,
                          QListWidget* navigationList,
                          QToolButton* themeButton = nullptr,
                          QToolButton* settingsButton = nullptr,
                          QFrame* navigationDivider = nullptr);

} // namespace ui::common::theme_ui
