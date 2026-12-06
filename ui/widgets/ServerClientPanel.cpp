// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "ServerClientPanel.h"
#include "common/ThemeUi.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QVBoxLayout>

namespace ui::widgets {

namespace {

constexpr int kClientIdRole = Qt::UserRole + 1;
constexpr int kPeerInfoRole = Qt::UserRole + 2;

} // namespace

ServerClientPanel::ServerClientPanel(QWidget* parent)
    : QWidget(parent)
{
    setupUi();
}

void ServerClientPanel::addOrUpdateClient(int clientId, const QString& peerInfo)
{
    QListWidgetItem* item = findClientItem(clientId);
    if (!item) {
        item = new QListWidgetItem(clientList_);
        item->setData(kClientIdRole, clientId);
    }

    item->setData(kPeerInfoRole, peerInfo);
    updateItemText(item);

    if (clientList_->selectedItems().isEmpty() && !broadcastEnabled()) {
        clientList_->setCurrentItem(item);
        item->setSelected(true);
    }

    refreshSummary();
    updateActionState();
}

bool ServerClientPanel::removeClient(int clientId)
{
    QListWidgetItem* item = findClientItem(clientId);
    if (!item) {
        return false;
    }

    const int row = clientList_->row(item);
    delete clientList_->takeItem(row);

    if (clientList_->count() > 0 && clientList_->selectedItems().isEmpty() && !broadcastEnabled()) {
        clientList_->setCurrentRow(0);
        if (clientList_->item(0)) {
            clientList_->item(0)->setSelected(true);
        }
    }

    if (clientList_->count() == 0 && broadcastBtn_) {
        broadcastBtn_->setChecked(false);
    }

    refreshSummary();
    updateActionState();
    return true;
}

void ServerClientPanel::clearClients()
{
    clientList_->clear();
    if (broadcastBtn_) {
        broadcastBtn_->setChecked(false);
    }
    refreshSummary();
    updateActionState();
}

QList<int> ServerClientPanel::selectedClientIds() const
{
    QList<int> clientIds;
    const QList<QListWidgetItem*> items = clientList_->selectedItems();
    clientIds.reserve(items.size());
    for (QListWidgetItem* item : items) {
        clientIds.append(item->data(kClientIdRole).toInt());
    }
    return clientIds;
}

QList<int> ServerClientPanel::allClientIds() const
{
    QList<int> clientIds;
    clientIds.reserve(clientList_->count());
    for (int index = 0; index < clientList_->count(); ++index) {
        if (QListWidgetItem* item = clientList_->item(index)) {
            clientIds.append(item->data(kClientIdRole).toInt());
        }
    }
    return clientIds;
}

bool ServerClientPanel::broadcastEnabled() const
{
    return broadcastBtn_ && broadcastBtn_->isChecked();
}

bool ServerClientPanel::hasClients() const
{
    return clientList_ && clientList_->count() > 0;
}

bool ServerClientPanel::hasTargetClients() const
{
    return broadcastEnabled() ? hasClients() : !selectedClientIds().isEmpty();
}

void ServerClientPanel::onSelectionChanged()
{
    refreshSummary();
    updateActionState();
}

void ServerClientPanel::onBroadcastToggled(bool enabled)
{
    if (clientList_) {
        clientList_->setEnabled(!enabled && clientList_->count() > 0);
    }
    refreshSummary();
    updateActionState();
}

void ServerClientPanel::onDisconnectSelectedClicked()
{
    const QList<int> clientIds = selectedClientIds();
    if (!clientIds.isEmpty()) {
        emit disconnectClientsRequested(clientIds);
    }
}

void ServerClientPanel::onDisconnectAllClicked()
{
    if (hasClients()) {
        emit disconnectAllClientsRequested();
    }
}

void ServerClientPanel::setupUi()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(6);

    summaryLabel_ = new QLabel(this);
    summaryLabel_->setObjectName(QStringLiteral("serverClientSummaryLabel"));
    summaryLabel_->setWordWrap(true);
    mainLayout->addWidget(summaryLabel_);

    broadcastBtn_ = new QPushButton(this);
    broadcastBtn_->setObjectName(QStringLiteral("serverBroadcastBtn"));
    broadcastBtn_->setCheckable(true);
    connect(broadcastBtn_, &QPushButton::toggled, this, &ServerClientPanel::onBroadcastToggled);
    mainLayout->addWidget(broadcastBtn_);

    clientList_ = new QListWidget(this);
    clientList_->setObjectName(QStringLiteral("serverClientList"));
    clientList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    clientList_->setMinimumWidth(150);
    clientList_->setMinimumHeight(120);
    connect(clientList_, &QListWidget::itemSelectionChanged,
            this, &ServerClientPanel::onSelectionChanged);
    if (clientList_->viewport()) {
        emptyStateLabel_ = new QLabel(clientList_->viewport());
        emptyStateLabel_->setObjectName(QStringLiteral("serverClientEmptyLabel"));
        emptyStateLabel_->setAlignment(Qt::AlignCenter);
        emptyStateLabel_->setWordWrap(true);
        emptyStateLabel_->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        clientList_->viewport()->installEventFilter(this);
    }
    mainLayout->addWidget(clientList_, 1);

    setupActionButtons(mainLayout);

    applyThemeStyles();
    retranslateUi();
    refreshSummary();
    updateActionState();
}

void ServerClientPanel::setupActionButtons(QVBoxLayout* mainLayout)
{
    auto* buttonLayout = new QHBoxLayout();
    buttonLayout->setContentsMargins(0, 0, 0, 0);
    buttonLayout->setSpacing(6);

    disconnectSelectedButton_ = new QPushButton(this);
    disconnectSelectedButton_->setObjectName(QStringLiteral("serverDisconnectSelectedButton"));
    connect(disconnectSelectedButton_, &QPushButton::clicked,
            this, &ServerClientPanel::onDisconnectSelectedClicked);
    buttonLayout->addWidget(disconnectSelectedButton_);

    disconnectAllButton_ = new QPushButton(this);
    disconnectAllButton_->setObjectName(QStringLiteral("serverDisconnectAllButton"));
    connect(disconnectAllButton_, &QPushButton::clicked,
            this, &ServerClientPanel::onDisconnectAllClicked);
    buttonLayout->addWidget(disconnectAllButton_);

    mainLayout->addLayout(buttonLayout);
}

void ServerClientPanel::retranslateUi()
{
    if (emptyStateLabel_) {
        emptyStateLabel_->setText(tr("Waiting for TCP clients to connect..."));
    }
    if (broadcastBtn_) {
        broadcastBtn_->setText(tr("Broadcast To All Clients"));
    }
    if (disconnectSelectedButton_) {
        disconnectSelectedButton_->setText(tr("Disconnect Selected"));
    }
    if (disconnectAllButton_) {
        disconnectAllButton_->setText(tr("Disconnect All Clients"));
    }

    for (int index = 0; index < clientList_->count(); ++index) {
        updateItemText(clientList_->item(index));
    }

    refreshSummary();
}

void ServerClientPanel::refreshSummary()
{
    if (!summaryLabel_) {
        return;
    }

    const int clientCount = clientList_ ? clientList_->count() : 0;
    const QString targetText = broadcastEnabled()
        ? tr("all clients")
        : tr("%1 selected").arg(selectedClientIds().size());
    summaryLabel_->setText(tr("Connected Clients: %1 | Send Target: %2")
                               .arg(clientCount)
                               .arg(targetText));
}

void ServerClientPanel::updateActionState()
{
    const bool hasAnyClients = hasClients();
    const bool hasSelection = !selectedClientIds().isEmpty();
    const bool broadcast = broadcastEnabled();

    if (broadcastBtn_) {
        broadcastBtn_->setEnabled(hasAnyClients);
    }
    if (clientList_) {
        clientList_->setEnabled(hasAnyClients && !broadcast);
    }
    if (emptyStateLabel_) {
        emptyStateLabel_->setVisible(!hasAnyClients);
        if (clientList_ && clientList_->viewport()) {
            emptyStateLabel_->setGeometry(clientList_->viewport()->rect());
        }
    }
    if (disconnectSelectedButton_) {
        disconnectSelectedButton_->setEnabled(hasSelection && !broadcast);
    }
    if (disconnectAllButton_) {
        disconnectAllButton_->setEnabled(hasAnyClients);
    }

    emit targetSelectionChanged(hasTargetClients(), broadcast);
}

void ServerClientPanel::applyThemeStyles()
{
    if (broadcastBtn_) {
        broadcastBtn_->setStyleSheet(ui::common::theme_ui::checkableToggleStyleSheet(
            palette(), ui::common::theme_ui::ToggleTone::Warning));
    }
    if (emptyStateLabel_) {
        emptyStateLabel_->setStyleSheet(ui::common::theme_ui::colorTextStyleSheet(
            ui::common::theme_ui::mutedTextColor(palette())));
    }
}

bool ServerClientPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (clientList_ && watched == clientList_->viewport() && event && event->type() == QEvent::Resize) {
        if (emptyStateLabel_) {
            emptyStateLabel_->setGeometry(clientList_->viewport()->rect());
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ServerClientPanel::updateItemText(QListWidgetItem* item) const
{
    if (!item) {
        return;
    }

    const int clientId = item->data(kClientIdRole).toInt();
    const QString peerInfo = item->data(kPeerInfoRole).toString();
    item->setText(tr("Client #%1 - %2").arg(clientId).arg(peerInfo));
}

QListWidgetItem* ServerClientPanel::findClientItem(int clientId) const
{
    if (!clientList_) {
        return nullptr;
    }

    for (int index = 0; index < clientList_->count(); ++index) {
        QListWidgetItem* item = clientList_->item(index);
        if (item && item->data(kClientIdRole).toInt() == clientId) {
            return item;
        }
    }
    return nullptr;
}

void ServerClientPanel::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    } else if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
    }
    QWidget::changeEvent(event);
}

} // namespace ui::widgets
