// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "common/Theme.h"

#include <QStringList>
#include <vector>

class QLabel;
class QListWidget;
class QPalette;
class QStackedWidget;
class QToolButton;
class QWidget;

namespace ui::shell {

// Role: Controls left navigation sidebar collapse/expand, page switching, bottom anchors, and theme-aware SVG icons.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Holds non-owning pointers to MainWindow-owned sidebar widgets.
class NavigationController final {
public:
    NavigationController(QListWidget* navigationList, QWidget* navigationPane, QToolButton* navigationToggleButton);

    void initialize(const QStringList& titles);
    void setNavigationToolTips(const QStringList& toolTips);
    void bindToStack(QStackedWidget* stackedWidget, const std::vector<int>& pageIndexByNavigationRow);
    void bindBottomAnchors(QToolButton* themeButton,
                           QToolButton* settingsButton,
                           QLabel* versionLabel,
                           int settingsStackIndex);

    void showSettingsPage();
    [[nodiscard]] bool isSettingsActive() const noexcept;
    void setUpdateIndicatorVisible(bool visible);
    [[nodiscard]] bool isUpdateIndicatorVisible() const noexcept;

    void setCollapsed(bool collapsed);
    [[nodiscard]] bool isCollapsed() const;
    void refreshIcons(const QPalette& palette);
    void refreshIcons(const QPalette& palette, common::Theme::Mode themeMode);
    void retranslateUi(const QStringList& titles,
                       const QString& expandNavigationText,
                       const QString& collapseNavigationText);

private:
    void updateToggleUi(const QString& expandNavigationText, const QString& collapseNavigationText);
    void refreshToggleIcon(const QPalette& palette);
    void updateBottomAnchorLayout();
    void refreshBottomAnchorIcons(const QPalette& palette);
    void recalculateExpandedWidth();

    QListWidget* navigationList_ = nullptr;
    QWidget* navigationPane_ = nullptr;
    QToolButton* navigationToggleButton_ = nullptr;
    QStackedWidget* stackedWidget_ = nullptr;
    QToolButton* themeButton_ = nullptr;
    QToolButton* settingsButton_ = nullptr;
    QLabel* versionLabel_ = nullptr;
    int settingsStackIndex_ = -1;
    bool collapsed_ = false;
    bool updateIndicatorVisible_ = false;
    common::Theme::Mode themeMode_ = common::Theme::Mode::Auto;
    int expandedWidth_ = 138;
    int collapsedWidth_ = 52;
};

} // namespace ui::shell
