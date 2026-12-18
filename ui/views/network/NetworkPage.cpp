// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "NetworkPage.h"
#include "Config.h"
#include "core/common/SettingsKeys.h"
#include "infra/config/ISettingsService.h"
#include "../../widgets/CompactStackedWidget.h"
#include "../../widgets/TcpConnectionWidget.h"
#include "../../widgets/UdpConnectionWidget.h"
#include "../../widgets/ByteMonitorWidget.h"
#include "../../widgets/GenericInputWidget.h"
#include "../../widgets/CollapsibleSection.h"
#include "../../widgets/ServerClientPanel.h"
#include "../../common/ChannelSessionViewBinding.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QComboBox>
#include <QSplitter>
#include <QEvent>
#include <QCoreApplication>
#include <QSignalBlocker>

namespace ui::views::network {

namespace {

constexpr auto kTcpClientText = QT_TRANSLATE_NOOP("ui::views::network::Protocol", "TCP Client");
constexpr auto kTcpServerText = QT_TRANSLATE_NOOP("ui::views::network::Protocol", "TCP Server");
constexpr auto kUdpText = QT_TRANSLATE_NOOP("ui::views::network::Protocol", "UDP");

void populateProtocolOptions(QComboBox* combo) {
    if (!combo) return;
    const QSignalBlocker blocker(combo);
    const int currentValue = combo->count() > 0
        ? combo->currentData().toInt()
        : static_cast<int>(NetworkPage::Protocol::TcpClient);
    combo->clear();
    combo->addItem(QCoreApplication::translate("ui::views::network::Protocol", kTcpClientText),
                   static_cast<int>(NetworkPage::Protocol::TcpClient));
    combo->addItem(QCoreApplication::translate("ui::views::network::Protocol", kTcpServerText),
                   static_cast<int>(NetworkPage::Protocol::TcpServer));
    combo->addItem(QCoreApplication::translate("ui::views::network::Protocol", kUdpText),
                   static_cast<int>(NetworkPage::Protocol::Udp));
    const int currentIndex = combo->findData(currentValue);
    combo->setCurrentIndex(currentIndex >= 0 ? currentIndex : 0);
}

} // namespace

NetworkPage::NetworkPage(infra::config::ISettingsService* settingsService, QWidget *parent)
    : QWidget(parent),
      settingsService_(settingsService),
      sessionCtrl_(this),
      disconnectAlertHandler_([this]() {
          if (monitor_) {
              monitor_->appendWarn(tr("Connection lost unexpectedly"));
          }
      }) {
    setupUi();
}

NetworkPage::~NetworkPage() noexcept {
    sessionCtrl_.shutdown();
}

void NetworkPage::setDisconnectAlertHandler(DisconnectAlertHandler handler) noexcept {
    disconnectAlertHandler_ = std::move(handler);
}

bool NetworkPage::isConnected() const noexcept {
    return sessionCtrl_.state() == io::ChannelState::Open;
}

widgets::BaseConnectionWidget* NetworkPage::activeConnectionWidget() const noexcept {
    switch (currentProtocol_) {
    case Protocol::TcpClient: return tcpClientWidget_;
    case Protocol::TcpServer: return tcpServerWidget_;
    case Protocol::Udp: return udpWidget_;
    }
    return tcpClientWidget_;
}

void NetworkPage::setupUi() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx,
                                   config::Ui::kPageOuterMarginPx);
    mainLayout->setSpacing(6);

    // 1. Protocol section & Connection widgets (Top Bar)
    auto* connRow = new QWidget(this);
    auto* connLayout = new QHBoxLayout(connRow);
    connLayout->setContentsMargins(0, 0, 0, 0);
    connLayout->setSpacing(4);
    connLayout->setAlignment(Qt::AlignTop);

    protocolSection_ = new widgets::CollapsibleSection(settingsService_, connRow);
    protocolSection_->setObjectName(QStringLiteral("networkProtocolSection"));
    protocolSection_->setTitle(tr("Protocol:"));
    protocolSection_->setCollapsible(false);
    protocolSection_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);

    auto* protoContentLayout = new QHBoxLayout(protocolSection_->contentWidget());
    protoContentLayout->setContentsMargins(4, 0, 4, 0);
    protoContentLayout->setSpacing(2);

    protocolCombo_ = new QComboBox(protocolSection_->contentWidget());
    protocolCombo_->setObjectName(QStringLiteral("networkProtocolCombo"));
    populateProtocolOptions(protocolCombo_);
    protocolCombo_->setFixedWidth(104);
    protoContentLayout->addWidget(protocolCombo_);

    connLayout->addWidget(protocolSection_, 0, Qt::AlignTop);

    connectionStack_ = new widgets::CompactStackedWidget(connRow);
    connectionStack_->setFrameShape(QFrame::NoFrame);
    connectionStack_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    using namespace core::common::settings_keys;

    tcpClientWidget_ = new widgets::TcpConnectionWidget(widgets::TcpRole::Client, settingsService_, connectionStack_);
    tcpClientWidget_->setSettingsGroup(QString::fromLatin1(groups::kNetworkClient));
    tcpClientWidget_->setDefaultPort(config::Network::kDefaultNetworkPort);
    connectionStack_->addWidget(tcpClientWidget_);

    tcpServerWidget_ = new widgets::TcpConnectionWidget(widgets::TcpRole::Server, settingsService_, connectionStack_);
    tcpServerWidget_->setSettingsGroup(QString::fromLatin1(groups::kNetworkServer));
    tcpServerWidget_->setDefaultPort(config::Network::kDefaultNetworkPort);
    connectionStack_->addWidget(tcpServerWidget_);

    udpWidget_ = new widgets::UdpConnectionWidget(settingsService_, connectionStack_);
    udpWidget_->setSettingsGroup(QString::fromLatin1(groups::kNetworkUdp));
    udpWidget_->setDefaultPort(config::Network::kDefaultNetworkPort);
    connectionStack_->addWidget(udpWidget_);

    connectionStack_->setCurrentIndex(0);
    connLayout->addWidget(connectionStack_, 1);
    mainLayout->addWidget(connRow);

    // Synchronize collapsible folding across all connection widgets and protocolSection_
    auto syncSectionExpanded = [this](bool expanded) {
        if (protocolSection_) {
            protocolSection_->setExpanded(expanded);
        }
        if (connectionStack_) {
            connectionStack_->updateGeometry();
        }
    };
    connect(tcpClientWidget_, &widgets::BaseConnectionWidget::sectionExpandedChanged,
            this, syncSectionExpanded);
    connect(tcpServerWidget_, &widgets::BaseConnectionWidget::sectionExpandedChanged,
            this, syncSectionExpanded);
    connect(udpWidget_, &widgets::BaseConnectionWidget::sectionExpandedChanged,
            this, syncSectionExpanded);

    // 2. Central & Bottom Area (Traffic Monitor + Server Client Panel | Input in QSplitter)
    auto* centerSplitter = new QSplitter(Qt::Horizontal, this);
    centerSplitter->setObjectName(QStringLiteral("networkCenterSplitter"));
    centerSplitter->setChildrenCollapsible(false);

    monitor_ = new widgets::ByteMonitorWidget(settingsService_, centerSplitter);
    monitor_->setSettingsGroup(QString::fromLatin1(groups::kNetworkClientTraffic));
    centerSplitter->addWidget(monitor_);

    serverClientPanel_ = new widgets::ServerClientPanel(centerSplitter);
    serverClientPanel_->setObjectName(QStringLiteral("serverClientPanel"));
    serverClientPanel_->hide();
    centerSplitter->addWidget(serverClientPanel_);
    centerSplitter->setStretchFactor(0, 1);
    centerSplitter->setStretchFactor(1, 0);
    ui::common::bindSplitterPersistence(
        centerSplitter, settingsService_, QStringLiteral("network/server/ui/centerSplitterState"), {460, 200});

    inputWidget_ = new widgets::GenericInputWidget(settingsService_, this);
    inputWidget_->setSettingsGroup(QString::fromLatin1(groups::kNetworkClientInput));

    auto* bodySplitter = ui::common::createVerticalSessionSplitter(
        this, centerSplitter, inputWidget_, settingsService_, QStringLiteral("network/ui/splitterState"));
    bodySplitter->setObjectName(QStringLiteral("networkBodySplitter"));
    mainLayout->addWidget(bodySplitter, 1);

    // Initial snapshot projection
    onSessionSnapshotChanged(sessionCtrl_.currentSnapshot());

    // Protocol selection
    connect(protocolCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &NetworkPage::onProtocolChanged);

    // Connection actions
    connect(tcpClientWidget_, &widgets::TcpConnectionWidget::connectClicked,
            this, &NetworkPage::onConnectClicked);
    connect(tcpClientWidget_, &widgets::TcpConnectionWidget::disconnectClicked,
            this, &NetworkPage::onDisconnectClicked);

    connect(tcpServerWidget_, &widgets::TcpConnectionWidget::startListenClicked,
            this, &NetworkPage::onStartListenClicked);
    connect(tcpServerWidget_, &widgets::TcpConnectionWidget::stopListenClicked,
            this, &NetworkPage::onStopListenClicked);

    connect(udpWidget_, &widgets::UdpConnectionWidget::bindClicked,
            this, &NetworkPage::onBindClicked);
    connect(udpWidget_, &widgets::UdpConnectionWidget::unbindClicked,
            this, &NetworkPage::onUnbindClicked);
    connect(udpWidget_, &widgets::UdpConnectionWidget::remotePeerEdited,
            this, [this](const QString& remoteIp, int remotePort) {
        if (currentProtocol_ == Protocol::Udp) {
            sessionCtrl_.updateUdpRemotePeer(remoteIp, remotePort, false);
        }
    });
    connect(udpWidget_, &widgets::UdpConnectionWidget::remotePeerCommitted,
            this, [this](const QString& remoteIp, int remotePort) {
        if (currentProtocol_ == Protocol::Udp) {
            sessionCtrl_.updateUdpRemotePeer(remoteIp, remotePort, true);
        }
    });

    // Input actions & common session bindings
    connect(inputWidget_, &widgets::GenericInputWidget::sendRequested,
            this, &NetworkPage::onSendRequested);
    connect(monitor_, &widgets::ByteMonitorWidget::fillToSendRequested,
            inputWidget_, &widgets::GenericInputWidget::fillPayload);
    connect(monitor_, &widgets::ByteMonitorWidget::resendRequested,
            this, [this](const QByteArray& data) {
        if (sessionCtrl_.currentSnapshot().sendControlsEnabled) {
            onSendRequested(data);
        }
    });
    connect(monitor_, &widgets::ByteMonitorWidget::replyToPeerRequested,
            this, [this](const QString& peerLabel) {
        if (currentProtocol_ != Protocol::Udp || !udpWidget_) {
            return;
        }
        const int colon = peerLabel.lastIndexOf(QLatin1Char(':'));
        if (colon <= 0) {
            return;
        }
        const QString ip = peerLabel.left(colon);
        bool ok = false;
        const int port = peerLabel.mid(colon + 1).toInt(&ok);
        if (ok && port >= ::config::Network::kMinTcpPort && port <= ::config::Network::kMaxTcpPort) {
            udpWidget_->setRemotePeer(ip, port);
            sessionCtrl_.updateUdpRemotePeer(ip, port, true);
        }
    });
    ui::common::bindCommonSessionSignals(
        this,
        sessionCtrl_,
        inputWidget_,
        monitor_,
        [this](const QByteArray& data) { onSendRequested(data); },
        [this]() {
            emit unexpectedDisconnectDetected();
            if (disconnectAlertHandler_) {
                disconnectAlertHandler_();
            }
        });

    // Session controller signals
    connect(&sessionCtrl_, &application::ChannelSessionController::snapshotChanged,
            this, &NetworkPage::onSessionSnapshotChanged);
    connect(&sessionCtrl_, &application::ChannelSessionController::peerTrafficOccurred,
            monitor_, &widgets::ByteMonitorWidget::appendMessageWithPeer);
    connect(&sessionCtrl_, &application::ChannelSessionController::clientTrafficOccurred,
            monitor_, &widgets::ByteMonitorWidget::appendMessageWithClient);
    connect(&sessionCtrl_, &application::ChannelSessionController::clientConnected,
            this, [this](int clientId, const QString& peerInfo) {
        if (serverClientPanel_) {
            serverClientPanel_->addOrUpdateClient(clientId, peerInfo);
        }
        if (monitor_) {
            monitor_->appendInfo(tr("Client #%1 connected: %2").arg(clientId).arg(peerInfo));
        }
    });
    connect(&sessionCtrl_, &application::ChannelSessionController::clientDisconnected,
            this, [this](int clientId) {
        const bool removed = serverClientPanel_ ? serverClientPanel_->removeClient(clientId) : true;
        if (removed && monitor_) {
            monitor_->appendInfo(tr("Client #%1 disconnected").arg(clientId));
        }
    });
    connect(&sessionCtrl_, &application::ChannelSessionController::errorOccurred,
            this, &NetworkPage::onWorkerError);

    // Server client panel actions
    connect(serverClientPanel_, &widgets::ServerClientPanel::targetSelectionChanged,
            this, [this](bool hasTargets, bool broadcast) {
        sessionCtrl_.setServerTargetState(hasTargets, broadcast);
    });
    connect(serverClientPanel_, &widgets::ServerClientPanel::disconnectClientsRequested,
            this, [this](const QList<int>& clientIds) {
        sessionCtrl_.disconnectClients(clientIds);
    });
    connect(serverClientPanel_, &widgets::ServerClientPanel::disconnectAllClientsRequested,
            this, [this]() {
        sessionCtrl_.disconnectAllClients();
    });

    retranslateUi();

    // Restore persisted protocol
    Protocol initialProtocol = Protocol::TcpClient;
    if (settingsService_ && settingsService_->contains(core::common::settings_keys::kNetworkProtocol)) {
        const int savedVal = settingsService_->value(core::common::settings_keys::kNetworkProtocol).toInt();
        const int foundIndex = protocolCombo_->findData(savedVal);
        if (foundIndex >= 0) {
            const QSignalBlocker blocker(protocolCombo_);
            protocolCombo_->setCurrentIndex(foundIndex);
            initialProtocol = static_cast<Protocol>(savedVal);
        }
    }
    currentProtocol_ = initialProtocol;
    switchToProtocol(initialProtocol);
}

void NetworkPage::retranslateUi() {
    if (protocolSection_) {
        protocolSection_->setTitle(tr("Protocol:"));
    }
    populateProtocolOptions(protocolCombo_);
}

void NetworkPage::switchToProtocol(Protocol protocol) {
    if (sessionCtrl_.isAutoSendActive()) {
        sessionCtrl_.setAutoSend(false, 0);
    }
    if (inputWidget_) {
        inputWidget_->setAutoSendEnabled(false);
    }
    const bool logSeparator = (protocol != currentProtocol_) && monitor_ && monitor_->hasEntries();
    currentProtocol_ = protocol;
    if (monitor_) {
        monitor_->resetStats();
    }

    using namespace core::common::settings_keys;

    QString protocolLabel;
    switch (protocol) {
    case Protocol::TcpClient:
        connectionStack_->setCurrentWidget(tcpClientWidget_);
        monitor_->setSettingsGroup(QString::fromLatin1(groups::kNetworkClientTraffic));
        inputWidget_->setSettingsGroup(QString::fromLatin1(groups::kNetworkClientInput));
        if (serverClientPanel_) {
            serverClientPanel_->clearClients();
            serverClientPanel_->hide();
        }
        sessionCtrl_.setRole(application::ChannelRole::TcpClient);
        protocolLabel = QCoreApplication::translate("ui::views::network::Protocol", kTcpClientText);
        break;
    case Protocol::TcpServer:
        connectionStack_->setCurrentWidget(tcpServerWidget_);
        monitor_->setSettingsGroup(QString::fromLatin1(groups::kNetworkServerTraffic));
        inputWidget_->setSettingsGroup(QString::fromLatin1(groups::kNetworkServerInput));
        if (serverClientPanel_) {
            serverClientPanel_->show();
            sessionCtrl_.setServerTargetState(
                serverClientPanel_->hasTargetClients(),
                serverClientPanel_->broadcastEnabled());
        }
        sessionCtrl_.setRole(application::ChannelRole::TcpServer);
        protocolLabel = QCoreApplication::translate("ui::views::network::Protocol", kTcpServerText);
        break;
    case Protocol::Udp:
        connectionStack_->setCurrentWidget(udpWidget_);
        monitor_->setSettingsGroup(QString::fromLatin1(groups::kNetworkUdpTraffic));
        inputWidget_->setSettingsGroup(QString::fromLatin1(groups::kNetworkUdpInput));
        if (serverClientPanel_) {
            serverClientPanel_->clearClients();
            serverClientPanel_->hide();
        }
        if (udpWidget_) {
            sessionCtrl_.updateUdpRemotePeer(udpWidget_->getRemoteIp(), udpWidget_->getRemotePort(), true);
        }
        sessionCtrl_.setRole(application::ChannelRole::Udp);
        protocolLabel = QCoreApplication::translate("ui::views::network::Protocol", kUdpText);
        break;
    }

    if (logSeparator && monitor_ && !protocolLabel.isEmpty()) {
        monitor_->appendInfo(tr("--- Session switched to %1 ---").arg(protocolLabel));
    }

    if (protocolSection_ && activeConnectionWidget()) {
        protocolSection_->setExpanded(activeConnectionWidget()->isSectionExpanded());
    }
    if (connectionStack_) {
        connectionStack_->updateGeometry();
    }
}

void NetworkPage::onProtocolChanged(int index) {
    if (sessionCtrl_.state() != io::ChannelState::Closed && sessionCtrl_.state() != io::ChannelState::Error) {
        return;
    }
    if (protocolCombo_ && !protocolCombo_->isEnabled()) {
        return;
    }
    const Protocol nextProtocol = static_cast<Protocol>(protocolCombo_->itemData(index).toInt());
    if (settingsService_) {
        settingsService_->setValue(core::common::settings_keys::kNetworkProtocol, static_cast<int>(nextProtocol));
    }
    switchToProtocol(nextProtocol);
}

void NetworkPage::onConnectClicked(const QString& ip, int port) {
    sessionCtrl_.openTcp(ip, port);
}

void NetworkPage::onDisconnectClicked() {
    sessionCtrl_.closeChannel();
}

void NetworkPage::onStartListenClicked(const QString& ip, int port) {
    sessionCtrl_.openTcpServer(ip, port);
}

void NetworkPage::onStopListenClicked() {
    sessionCtrl_.closeChannel();
}

void NetworkPage::onBindClicked(const QString& localIp, int localPort,
                                const QString& remoteIp, int remotePort) {
    sessionCtrl_.openUdp(localIp, localPort, remoteIp, remotePort);
}

void NetworkPage::onUnbindClicked() {
    sessionCtrl_.closeChannel();
}

void NetworkPage::onWorkerStateChanged(io::ChannelState state, quint64 gen) {
    sessionCtrl_.onWorkerStateChanged(state, gen);
}

void NetworkPage::onSendRequested(const QByteArray& data) {
    if (currentProtocol_ == Protocol::TcpServer) {
        if (!serverClientPanel_) {
            return;
        }
        const QList<int> targetClientIds = serverClientPanel_->broadcastEnabled()
            ? serverClientPanel_->allClientIds()
            : serverClientPanel_->selectedClientIds();
        if (targetClientIds.isEmpty()) {
            if (monitor_) {
                monitor_->appendWarn(serverClientPanel_->broadcastEnabled()
                                         ? tr("Server mode: no connected clients available")
                                         : tr("Server mode: select at least one client"));
            }
            return;
        }
        sessionCtrl_.writeToClients(targetClientIds, data);
    } else {
        sessionCtrl_.write(data);
    }
}

void NetworkPage::onSessionSnapshotChanged(const application::SessionUiSnapshot& snap) {
    if (protocolCombo_) {
        protocolCombo_->setEnabled(snap.protocolSelectorEnabled);
    }
    if (auto* active = activeConnectionWidget()) {
        active->applyChannelState(snap.state);
    }
    QString milestoneText;
    if (snap.stateChanged) {
        if (snap.state == io::ChannelState::Open) {
            if (currentProtocol_ == Protocol::TcpClient && tcpClientWidget_) {
                milestoneText = tr("Connected: %1:%2")
                    .arg(tcpClientWidget_->getIpAddress())
                    .arg(tcpClientWidget_->getPort());
            } else if (currentProtocol_ == Protocol::TcpServer && tcpServerWidget_) {
                milestoneText = tr("Listening: %1:%2")
                    .arg(tcpServerWidget_->getIpAddress())
                    .arg(tcpServerWidget_->getPort());
            } else if (currentProtocol_ == Protocol::Udp && udpWidget_) {
                const QString remoteIp = udpWidget_->getRemoteIp().trimmed();
                const int remotePort = udpWidget_->getRemotePort();
                milestoneText = (!remoteIp.isEmpty() && remotePort > 0)
                    ? tr("Bound: %1:%2 -> %3:%4")
                          .arg(udpWidget_->getIpAddress()).arg(udpWidget_->getPort())
                          .arg(remoteIp).arg(remotePort)
                    : tr("Bound: %1:%2")
                          .arg(udpWidget_->getIpAddress()).arg(udpWidget_->getPort());
            }
        } else if (snap.state == io::ChannelState::Closed) {
            milestoneText = snap.stateText;
        }
    }
    ui::common::applyCommonSessionSnapshot(snap, inputWidget_, monitor_, milestoneText);
}

void NetworkPage::onWorkerError(const QString& deviceHint, io::ChannelErrorCode code, const QString& error) {
    ui::common::appendLocalizedChannelError(
        monitor_, static_cast<int>(code), error, deviceHint);
}

void NetworkPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
        sessionCtrl_.refreshSnapshot();
    }
    QWidget::changeEvent(event);
}

} // namespace ui::views::network
