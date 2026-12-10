// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "BaseConnectionWidget.h"
#include "CollapsibleSection.h"
#include "common/SettingsKeys.h"
#include "../common/ThemeUi.h"
#include "infra/config/ISettingsService.h"
#include "infra/io/IChannel.h"
#include <QPushButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QEvent>

namespace ui::widgets {

BaseConnectionWidget::BaseConnectionWidget(infra::config::ISettingsService* settingsService, QWidget* parent)
    : QWidget(parent),
      settingsService_(settingsService) {
}

BaseConnectionWidget::~BaseConnectionWidget() = default;

void BaseConnectionWidget::setSettingsGroup(const QString& group) {
    settingsGroup_ = group;
    if (section_) {
        using namespace core::common::settings_keys;
        section_->setSettingsKey(makeKey(settingsGroup_, QLatin1StringView(suffixes::kConnectionCollapsed)));
    }
    loadSettings();
}

void BaseConnectionWidget::addSectionHeaderWidget(QWidget* widget) {
    if (section_) {
        section_->addHeaderWidget(widget);
    }
}

void BaseConnectionWidget::setDisplayState(DisplayState state) {
    displayState_ = state;
    applyDisplayState();
}

void BaseConnectionWidget::applyChannelState(io::ChannelState state) {
    switch (state) {
    case io::ChannelState::Closed:
        setDisplayState(DisplayState::Disconnected);
        break;
    case io::ChannelState::Opening:
        setDisplayState(DisplayState::Connecting);
        break;
    case io::ChannelState::Open:
        setDisplayState(connectedState());
        break;
    case io::ChannelState::Closing:
        setDisplayState(DisplayState::Disconnecting);
        break;
    case io::ChannelState::Error:
        setDisplayState(DisplayState::Disconnected);
        break;
    }
}

bool BaseConnectionWidget::inputsLocked(DisplayState state) noexcept {
    return state != DisplayState::Disconnected;
}

void BaseConnectionWidget::applyDisplayState() {
    // Template method: common skeleton shared by Serial and Network
    // connection widgets. Subclasses supply data via getStateDisplayInfo()
    // and per-widget enabling via applyInputWidgetsState(); protocol-specific
    // refresh is delegated to updateProtocolUi().
    const auto info = getStateDisplayInfo(displayState_);

    connectBtn_->setText(info.buttonText);
    statusLabel_->setText(info.statusText);
    statusLabel_->setStyleSheet(info.statusStyle);

    const bool enabled = !inputsLocked(displayState_);
    applyInputWidgetsState(enabled);
    connectBtn_->setEnabled(displayState_ != DisplayState::Disconnecting);

    updateProtocolUi();
}

void BaseConnectionWidget::createCommonWidgets(QWidget* parent) {
    connectBtn_ = new QPushButton(parent);
    
    statusLabel_ = new QLabel(parent);
    statusLabel_->setStyleSheet(statusStyleForState(displayState_));
}

QString BaseConnectionWidget::statusStyleForState(DisplayState state) const {
    const QPalette& pal = palette();
    switch (state) {
    case DisplayState::Connecting:
    case DisplayState::Disconnecting:
        return ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::warningTextColor(pal), true);
    case DisplayState::Connected:
    case DisplayState::Listening:
    case DisplayState::Bound:
        return ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::successTextColor(pal), true);
    case DisplayState::Disconnected:
    default:
        return ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::errorTextColor(pal), true);
    }
}

void BaseConnectionWidget::setupCommonConnections() {
}

void BaseConnectionWidget::loadCommonSettings() {
}

void BaseConnectionWidget::saveCommonSettings() {
}

void BaseConnectionWidget::retranslateCommonUi() {
    if (section_) {
        section_->setTitle(tr("Connection Settings"));
    }
}

bool BaseConnectionWidget::isSectionExpanded() const {
    return section_ ? section_->isExpanded() : true;
}

void BaseConnectionWidget::setSectionExpanded(bool expanded) {
    if (section_) {
        section_->setExpanded(expanded);
    }
}

QHBoxLayout* BaseConnectionWidget::setupBaseUi() {
    auto* layout = new QHBoxLayout();
    layout->setContentsMargins(4, 0, 4, 0);
    layout->setSpacing(2);
    setupBaseUiWithLayout(layout);
    return layout;
}

void BaseConnectionWidget::setupBaseUiWithLayout(QLayout* contentLayout) {
    auto* mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    section_ = new CollapsibleSection(settingsService_, this);
    connect(section_, &CollapsibleSection::expandedChanged,
            this, &BaseConnectionWidget::sectionExpandedChanged);

    if (contentLayout) {
        section_->contentWidget()->setLayout(contentLayout);
    }
}

void BaseConnectionWidget::finishBaseUi(const QString& sectionSettingsKey) {
    // Add common widgets to the layout (must be called after subclass has
    // added its widgets, since createCommonWidgets creates the widgets).
    createCommonWidgets(section_->contentWidget());
    auto* layout = qobject_cast<QHBoxLayout*>(section_->contentWidget()->layout());
    if (layout) {
        layout->addSpacing(4);
        layout->addWidget(connectBtn_);
        layout->addWidget(statusLabel_);
        layout->addStretch();
    }

    // Find the main layout and add the section
    auto* mainLayout = qobject_cast<QHBoxLayout*>(this->layout());
    if (mainLayout) {
        mainLayout->addWidget(section_);
    }

    setupCommonConnections();
    loadSettings();

    if (!sectionSettingsKey.isEmpty()) {
        section_->setSettingsKey(sectionSettingsKey);
    }

    retranslateUi();
}

void BaseConnectionWidget::retranslateUi() {
    retranslateCommonUi();
    applyDisplayState();
}

void BaseConnectionWidget::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::PaletteChange) {
        applyDisplayState();
    }
    QWidget::changeEvent(event);
}

} // namespace ui::widgets
