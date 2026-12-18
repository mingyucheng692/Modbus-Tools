// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "shell/NavigationController.h"

#include "Config.h"
#include "common/AppIcons.h"
#include "common/ThemeUi.h"

#include <QColor>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPalette>
#include <QPointer>
#include <QSignalBlocker>
#include <QSize>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QWidget>
#include <array>

namespace {

constexpr int kTitleRole = Qt::UserRole;
constexpr int kBottomAnchorIconExtent = 20;

constexpr std::array<ui::common::AppIcon, 5> kNavigationIcons = {
    ui::common::AppIcon::Modbus,
    ui::common::AppIcon::Network,
    ui::common::AppIcon::Serial,
    ui::common::AppIcon::Analyzer,
    ui::common::AppIcon::Utilities,
};

ui::common::AppIcon iconForThemeMode(ui::common::Theme::Mode mode) noexcept {
    switch (mode) {
    case ui::common::Theme::Mode::Auto:
        return ui::common::AppIcon::ThemeAuto;
    case ui::common::Theme::Mode::Light:
        return ui::common::AppIcon::ThemeLight;
    case ui::common::Theme::Mode::Dark:
        return ui::common::AppIcon::ThemeDark;
    }
    return ui::common::AppIcon::ThemeAuto;
}

void applyNavigationItemIcons(QListWidget* navigationList, const QPalette& palette) {
    if (!navigationList) {
        return;
    }

    const int iconExtent = qMax(16, navigationList->iconSize().width());
    const int currentRow = navigationList->currentRow();
    const QColor activeColor = ui::common::theme_ui::infoTextColor(palette);
    const QColor inactiveColor = ui::common::theme_ui::mutedTextColor(palette);

    const int itemCount = qMin(navigationList->count(), static_cast<int>(kNavigationIcons.size()));
    for (int i = 0; i < itemCount; ++i) {
        auto* item = navigationList->item(i);
        if (!item) {
            continue;
        }
        const QColor color = (i == currentRow) ? activeColor : inactiveColor;
        const QIcon icon = ui::common::loadIcon(kNavigationIcons[static_cast<std::size_t>(i)], color, iconExtent);
        item->setIcon(icon.isNull() ? navigationList->style()->standardIcon(QStyle::SP_FileIcon) : icon);
    }
}

void applySettingsButtonIcon(QToolButton* settingsButton, const QPalette& palette, bool hasBadge) {
    if (!settingsButton) {
        return;
    }
    const QColor iconColor = settingsButton->isChecked()
        ? ui::common::theme_ui::infoTextColor(palette)
        : ui::common::theme_ui::mutedTextColor(palette);
    const QIcon icon = hasBadge
        ? ui::common::loadBadgedIcon(ui::common::AppIcon::Settings,
                                     iconColor,
                                     ui::common::theme_ui::errorTextColor(palette),
                                     kBottomAnchorIconExtent)
        : ui::common::loadIcon(ui::common::AppIcon::Settings, iconColor, kBottomAnchorIconExtent);
    settingsButton->setIcon(icon);
}

} // namespace

namespace ui::shell {

NavigationController::NavigationController(QListWidget* navigationList, QWidget* navigationPane, QToolButton* navigationToggleButton)
    : navigationList_(navigationList),
      navigationPane_(navigationPane),
      navigationToggleButton_(navigationToggleButton),
      expandedWidth_(config::Ui::kNavigationExpandedWidth),
      collapsedWidth_(config::Ui::kNavigationCollapsedWidth) {}

void NavigationController::initialize(const QStringList& titles) {
    if (!navigationList_) {
        return;
    }

    navigationList_->clear();
    const int itemCount = qMin(titles.size(), static_cast<int>(kNavigationIcons.size()));
    for (int i = 0; i < itemCount; ++i) {
        auto* item = new QListWidgetItem(titles[i]);
        item->setData(kTitleRole, titles[i]);
        item->setToolTip(titles[i]);
        navigationList_->addItem(item);
    }

    QPointer<QWidget> weakPane(navigationPane_);
    QObject::connect(navigationList_, &QListWidget::currentRowChanged, navigationList_,
                     [list = navigationList_, weakPane](int) {
                         const QPalette& pal = weakPane ? weakPane->palette() : list->palette();
                         applyNavigationItemIcons(list, pal);
                     });

    applyNavigationItemIcons(navigationList_, navigationPane_ ? navigationPane_->palette() : navigationList_->palette());
    recalculateExpandedWidth();
    setCollapsed(collapsed_);
}

void NavigationController::setNavigationToolTips(const QStringList& toolTips) {
    if (!navigationList_) {
        return;
    }

    const int itemCount = qMin(toolTips.size(), navigationList_->count());
    for (int i = 0; i < itemCount; ++i) {
        if (auto* item = navigationList_->item(i)) {
            item->setToolTip(toolTips[i]);
        }
    }
}

void NavigationController::bindToStack(QStackedWidget* stackedWidget, const std::vector<int>& pageIndexByNavigationRow) {
    stackedWidget_ = stackedWidget;
    if (!navigationList_ || !stackedWidget) {
        return;
    }

    QObject::connect(navigationList_, &QListWidget::currentRowChanged, stackedWidget,
                     [stackedWidget, pageIndexByNavigationRow](int row) {
                         if (row < 0 || row >= static_cast<int>(pageIndexByNavigationRow.size())) {
                             return;
                         }
                         stackedWidget->setCurrentIndex(pageIndexByNavigationRow[static_cast<std::size_t>(row)]);
                     });
    navigationList_->setCurrentRow(0);
}

void NavigationController::bindBottomAnchors(QToolButton* themeButton,
                                             QToolButton* settingsButton,
                                             int settingsStackIndex) {
    themeButton_ = themeButton;
    settingsButton_ = settingsButton;
    settingsStackIndex_ = settingsStackIndex;

    if (navigationList_ && settingsButton_) {
        QPointer<QToolButton> weakSettings(settingsButton_);
        QPointer<QWidget> weakPane(navigationPane_);
        QObject::connect(navigationList_, &QListWidget::currentRowChanged, settingsButton_,
                         [weakSettings](int row) {
                             if (row >= 0 && weakSettings && weakSettings->isChecked()) {
                                 weakSettings->setChecked(false);
                             }
                         });
        QObject::connect(settingsButton_, &QToolButton::toggled, settingsButton_,
                         [weakSettings, weakPane](bool) {
                             if (weakSettings) {
                                 const bool hasBadge = weakSettings->property("hasUpdateBadge").toBool();
                                 const QPalette& pal = weakPane ? weakPane->palette() : weakSettings->palette();
                                 applySettingsButtonIcon(weakSettings, pal, hasBadge);
                             }
                         });
    }

    updateBottomAnchorLayout();
    refreshBottomAnchorIcons(navigationPane_ ? navigationPane_->palette() : QPalette());
}

void NavigationController::showSettingsPage() {
    if (!stackedWidget_ || settingsStackIndex_ < 0 || settingsStackIndex_ >= stackedWidget_->count()) {
        return;
    }
    if (navigationList_) {
        const QSignalBlocker blocker(navigationList_);
        navigationList_->clearSelection();
        navigationList_->setCurrentRow(-1);
        const QPalette& pal = navigationPane_ ? navigationPane_->palette() : navigationList_->palette();
        applyNavigationItemIcons(navigationList_, pal);
    }
    if (settingsButton_) {
        settingsButton_->setChecked(true);
    }
    stackedWidget_->setCurrentIndex(settingsStackIndex_);
}

bool NavigationController::isSettingsActive() const noexcept {
    return settingsButton_ && settingsButton_->isChecked();
}

void NavigationController::setUpdateIndicatorVisible(bool visible) {
    updateIndicatorVisible_ = visible;
    if (settingsButton_) {
        settingsButton_->setProperty("hasUpdateBadge", visible);
        const QPalette& pal = navigationPane_ ? navigationPane_->palette() : settingsButton_->palette();
        applySettingsButtonIcon(settingsButton_, pal, visible);
    }
}

bool NavigationController::isUpdateIndicatorVisible() const noexcept {
    return updateIndicatorVisible_;
}

void NavigationController::setCollapsed(bool collapsed) {
    collapsed_ = collapsed;
    if (navigationPane_) {
        navigationPane_->setFixedWidth(collapsed_ ? collapsedWidth_ : expandedWidth_);
    }
    if (navigationList_) {
        const int collapsedHeight = qMax(
            36, qMax(navigationList_->iconSize().height() + 14, navigationList_->fontMetrics().height() + 16));
        for (int i = 0; i < navigationList_->count(); ++i) {
            auto* item = navigationList_->item(i);
            const QString title = item->data(kTitleRole).toString();
            item->setText(collapsed_ ? QString() : title);
            item->setTextAlignment(collapsed_ ? Qt::AlignCenter : (Qt::AlignLeft | Qt::AlignVCenter));
            item->setSizeHint(collapsed_ ? QSize(1, collapsedHeight) : QSize());
        }
        navigationList_->doItemsLayout();
    }
    updateBottomAnchorLayout();
    updateToggleUi(QCoreApplication::translate("ui::shell::NavigationController", "Expand Navigation"),
                   QCoreApplication::translate("ui::shell::NavigationController", "Collapse Navigation"));
}

bool NavigationController::isCollapsed() const {
    return collapsed_;
}

void NavigationController::refreshIcons(const QPalette& palette) {
    applyNavigationItemIcons(navigationList_, palette);
    refreshToggleIcon(palette);
    refreshBottomAnchorIcons(palette);
}

void NavigationController::refreshIcons(const QPalette& palette, common::Theme::Mode themeMode) {
    themeMode_ = themeMode;
    refreshIcons(palette);
}

void NavigationController::retranslateUi(const QStringList& titles,
                                         const QString& expandNavigationText,
                                         const QString& collapseNavigationText) {
    if (!navigationList_) {
        return;
    }

    const int itemCount = qMin(titles.size(), navigationList_->count());
    for (int i = 0; i < itemCount; ++i) {
        auto* item = navigationList_->item(i);
        const QString prevTitle = item->data(kTitleRole).toString();
        item->setData(kTitleRole, titles[i]);
        if (item->toolTip().isEmpty() || item->toolTip() == prevTitle) {
            item->setToolTip(titles[i]);
        }
        item->setText(collapsed_ ? QString() : titles[i]);
    }

    recalculateExpandedWidth();
    if (navigationPane_) {
        navigationPane_->setFixedWidth(collapsed_ ? collapsedWidth_ : expandedWidth_);
    }
    updateToggleUi(expandNavigationText, collapseNavigationText);
}

void NavigationController::updateToggleUi(const QString& expandNavigationText, const QString& collapseNavigationText) {
    if (!navigationToggleButton_) {
        return;
    }
    navigationToggleButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    navigationToggleButton_->setText(QString());
    navigationToggleButton_->setToolTip(collapsed_ ? expandNavigationText : collapseNavigationText);
    refreshToggleIcon(navigationPane_ ? navigationPane_->palette() : navigationToggleButton_->palette());
}

void NavigationController::refreshToggleIcon(const QPalette& palette) {
    if (!navigationToggleButton_) {
        return;
    }
    if (navigationToggleButton_->iconSize().isEmpty()) {
        navigationToggleButton_->setIconSize(QSize(kBottomAnchorIconExtent, kBottomAnchorIconExtent));
    }
    const ui::common::AppIcon icon = collapsed_
        ? ui::common::AppIcon::PanelLeftOpen
        : ui::common::AppIcon::PanelLeftClose;
    const int iconExtent = qBound(16, navigationToggleButton_->iconSize().width(), 24);
    navigationToggleButton_->setIcon(
        ui::common::loadIcon(icon, ui::common::theme_ui::mutedTextColor(palette), iconExtent));
}

void NavigationController::updateBottomAnchorLayout() {
    const Qt::ToolButtonStyle style = collapsed_ ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon;
    if (themeButton_) {
        themeButton_->setToolButtonStyle(style);
    }
    if (settingsButton_) {
        settingsButton_->setToolButtonStyle(style);
    }
}

void NavigationController::refreshBottomAnchorIcons(const QPalette& palette) {
    if (themeButton_) {
        themeButton_->setIcon(common::loadIcon(iconForThemeMode(themeMode_),
                                               common::theme_ui::mutedTextColor(palette),
                                               kBottomAnchorIconExtent));
    }
    if (settingsButton_) {
        settingsButton_->setProperty("hasUpdateBadge", updateIndicatorVisible_);
        applySettingsButtonIcon(settingsButton_, palette, updateIndicatorVisible_);
    }
}

void NavigationController::recalculateExpandedWidth() {
    if (!navigationList_) {
        expandedWidth_ = config::Ui::kNavigationExpandedWidth;
        return;
    }

    const QFontMetrics metrics(navigationList_->fontMetrics());
    int maxTextWidth = 0;
    for (int i = 0; i < navigationList_->count(); ++i) {
        maxTextWidth = qMax(maxTextWidth, metrics.horizontalAdvance(navigationList_->item(i)->data(kTitleRole).toString()));
    }
    expandedWidth_ = qMax(config::Ui::kNavigationExpandedWidth, maxTextWidth + 60);
}

} // namespace ui::shell
