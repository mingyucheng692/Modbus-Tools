// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "shell/NavigationController.h"

#include "Config.h"
#include "common/AppIcons.h"
#include "common/ThemeUi.h"

#include <QColor>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QIcon>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPalette>
#include <QSize>
#include <QStackedWidget>
#include <QStyle>
#include <QToolButton>
#include <QWidget>
#include <array>

namespace {

constexpr int kTitleRole = Qt::UserRole;

constexpr std::array<ui::common::AppIcon, 5> kNavigationIcons = {
    ui::common::AppIcon::Modbus,
    ui::common::AppIcon::Network,
    ui::common::AppIcon::Serial,
    ui::common::AppIcon::Analyzer,
    ui::common::AppIcon::Utilities,
};

void applyNavigationItemIcons(QListWidget* navigationList, const QPalette& palette) {
    if (!navigationList) {
        return;
    }

    const int iconExtent = qMax(16, navigationList->iconSize().width());
    const int currentRow = navigationList->currentRow();
    const QColor activeColor = palette.color(QPalette::Highlight);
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

    QObject::connect(navigationList_, &QListWidget::currentRowChanged, navigationList_,
                     [list = navigationList_](int) {
                         applyNavigationItemIcons(list, list->palette());
                     });

    applyNavigationItemIcons(navigationList_, navigationList_->palette());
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

void NavigationController::setCollapsed(bool collapsed) {
    collapsed_ = collapsed;
    if (navigationPane_) {
        navigationPane_->setFixedWidth(collapsed_ ? collapsedWidth_ : expandedWidth_);
    }
    if (navigationList_) {
        for (int i = 0; i < navigationList_->count(); ++i) {
            auto* item = navigationList_->item(i);
            const QString title = item->data(kTitleRole).toString();
            item->setText(collapsed_ ? QString() : title);
            item->setTextAlignment(collapsed_ ? Qt::AlignCenter : (Qt::AlignLeft | Qt::AlignVCenter));
        }
    }
    updateToggleUi(QCoreApplication::translate("ui::shell::NavigationController", "Expand Navigation"),
                   QCoreApplication::translate("ui::shell::NavigationController", "Collapse Navigation"));
}

bool NavigationController::isCollapsed() const {
    return collapsed_;
}

void NavigationController::refreshIcons(const QPalette& palette) {
    applyNavigationItemIcons(navigationList_, palette);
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
    navigationToggleButton_->setText(collapsed_ ? QStringLiteral("≫") : QStringLiteral("≪"));
    navigationToggleButton_->setToolTip(collapsed_ ? expandNavigationText : collapseNavigationText);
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
