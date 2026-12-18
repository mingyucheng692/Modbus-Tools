// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "ui/widgets/NetworkConnectionWidget.h"
#include "ui/widgets/SerialConnectionWidget.h"
#include "ui/widgets/TcpConnectionWidget.h"
#include "ui/widgets/UdpConnectionWidget.h"
#include "ui/widgets/CollapsibleSection.h"
#include "ui/widgets/modbus/ModbusWorkbenchWidget.h"
#include "ui/widgets/modbus/ModbusTelemetryWidget.h"
#include "ui/views/modbus/ModbusPage.h"
#include "ui/views/serial/SerialPage.h"
#include "ui/widgets/ByteMonitorWidget.h"
#include "ui/application/modbus/ModbusPagePresenter.h"
#include "ui/MainWindow.h"
#include "ui/common/ThemeController.h"
#include "ui/common/ThemeUi.h"
#include "core/common/SettingsKeys.h"
#include "infra/platform/PathResolver.h"
#include "mocks/UiTestDoubles.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTranslator>

namespace {

class ScopedTranslator final {
public:
    explicit ScopedTranslator(const QString& fileName) {
        const QDir appDir(QCoreApplication::applicationDirPath());
        const QStringList candidates{
            QStringLiteral(":/i18n/%1").arg(fileName),
            appDir.filePath(fileName),
            appDir.filePath(QStringLiteral("../%1").arg(fileName)),
            appDir.filePath(QStringLiteral("../../translations/%1").arg(fileName)),
            appDir.filePath(QStringLiteral("../../../translations/%1").arg(fileName)),
        };
        for (const QString& candidate : candidates) {
            if (translator_.load(candidate)) {
                loaded_ = true;
                qApp->installTranslator(&translator_);
                break;
            }
        }
    }

    ~ScopedTranslator() {
        if (loaded_) {
            qApp->removeTranslator(&translator_);
        }
    }

    [[nodiscard]] bool isLoaded() const { return loaded_; }

private:
    QTranslator translator_;
    bool loaded_ = false;
};

void sendLanguageChange(QWidget& widget) {
    QEvent languageChangeEvent(QEvent::LanguageChange);
    QApplication::sendEvent(&widget, &languageChangeEvent);
}

class MapTranslator final : public QTranslator {
public:
    QHash<QString, QString> map;

    bool isEmpty() const override { return map.isEmpty(); }

    QString translate(const char* context,
                      const char* sourceText,
                      const char* disambiguation,
                      int n) const override {
        Q_UNUSED(context);
        Q_UNUSED(disambiguation);
        Q_UNUSED(n);
        return map.value(QString::fromUtf8(sourceText));
    }
};

class ScopedAppTranslator final {
public:
    explicit ScopedAppTranslator(QTranslator* translator)
        : translator_(translator) {
        if (translator_) {
            qApp->installTranslator(translator_);
        }
    }

    ~ScopedAppTranslator() {
        if (translator_) {
            qApp->removeTranslator(translator_);
        }
    }

private:
    QTranslator* translator_;
};

QSpinBox* findRemotePortSpinBox(ui::widgets::UdpConnectionWidget& widget) {
    for (auto* spin : widget.findChildren<QSpinBox*>()) {
        if (spin->minimum() == 0) {
            return spin;
        }
    }
    return nullptr;
}

TEST(ConnectionWidgets, UdpRemotePortZeroDisplaysDashAndAllowsOne) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::UdpConnectionWidget widget(&settings);
    auto* remotePortSpin = findRemotePortSpinBox(widget);
    ASSERT_NE(remotePortSpin, nullptr);

    remotePortSpin->setValue(0);
    EXPECT_EQ(remotePortSpin->text(), QStringLiteral("-"));

    remotePortSpin->setValue(1);
    EXPECT_EQ(remotePortSpin->text(), QStringLiteral("1"));
}

TEST(ConnectionWidgets, UdpSettingsAreScopedPerGroup) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::UdpConnectionWidget first(&settings);
    ui::widgets::UdpConnectionWidget second(&settings);

    first.setSettingsGroup(QStringLiteral("udpGroupA"));
    second.setSettingsGroup(QStringLiteral("udpGroupB"));

    auto* firstRemotePort = findRemotePortSpinBox(first);
    auto* secondRemotePort = findRemotePortSpinBox(second);
    ASSERT_NE(firstRemotePort, nullptr);
    ASSERT_NE(secondRemotePort, nullptr);

    firstRemotePort->setValue(9001);
    secondRemotePort->setValue(9002);

    ui::widgets::UdpConnectionWidget reloaded(&settings);
    reloaded.setSettingsGroup(QStringLiteral("udpGroupA"));
    auto* reloadedRemotePort = findRemotePortSpinBox(reloaded);
    ASSERT_NE(reloadedRemotePort, nullptr);
    EXPECT_EQ(reloadedRemotePort->value(), 9001);
}

TEST(ConnectionWidgets, SerialCtorDoesNotPolluteSettingsAndPreservesOfflinePort) {
    tests::mocks::FakeSettingsService settings;
    {
        ui::widgets::SerialConnectionWidget initial(&settings);
        EXPECT_FALSE(settings.contains(QStringLiteral("serial/portName")));
        EXPECT_FALSE(settings.contains(QStringLiteral("modbus/rtu/serial/portName")));
    }

    settings.setValue(QStringLiteral("serialGrp/portName"), QStringLiteral("COM99_OFFLINE_TEST"));
    ui::widgets::SerialConnectionWidget widget(&settings);
    widget.setSettingsGroup(QStringLiteral("serialGrp"));

    auto* portCombo = widget.findChild<QComboBox*>();
    ASSERT_NE(portCombo, nullptr);
    EXPECT_EQ(widget.getConfig().portName, QStringLiteral("COM99_OFFLINE_TEST"));
    EXPECT_TRUE(portCombo->currentText().contains(QStringLiteral("Offline")));

    widget.refreshPorts();
    EXPECT_EQ(widget.getConfig().portName, QStringLiteral("COM99_OFFLINE_TEST"));

    MapTranslator translator;
    translator.map.insert(QStringLiteral("%1 (Offline)"), QStringLiteral("%1 (离线)"));
    ScopedAppTranslator installed(&translator);
    sendLanguageChange(widget);
    EXPECT_EQ(widget.getConfig().portName, QStringLiteral("COM99_OFFLINE_TEST"));
    EXPECT_EQ(portCombo->currentText(), QStringLiteral("COM99_OFFLINE_TEST (离线)"));
}

TEST(ConnectionWidgets, NetworkPreservesDefaultPortWhenPortKeyMissing) {
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("tcpServerGrp/ip"), QStringLiteral("10.0.0.5"));

    ui::widgets::TcpConnectionWidget widget(ui::widgets::TcpRole::Server, &settings);
    widget.setDefaultPort(1502);
    widget.setSettingsGroup(QStringLiteral("tcpServerGrp"));

    EXPECT_EQ(widget.getIpAddress(), QStringLiteral("10.0.0.5"));
    EXPECT_EQ(widget.getPort(), 1502);
}

TEST(ConnectionWidgets, TcpAndUdpRetranslateActiveStateLabels) {
    ScopedTranslator zhCn(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(zhCn.isLoaded());

    tests::mocks::FakeSettingsService settings;
    ui::widgets::TcpConnectionWidget clientWidget(ui::widgets::TcpRole::Client, &settings);
    clientWidget.setDisplayState(ui::widgets::BaseConnectionWidget::DisplayState::Connected);
    sendLanguageChange(clientWidget);

    bool foundChineseHostLabel = false;
    for (auto* label : clientWidget.findChildren<QLabel*>()) {
        if (label->text().contains(QStringLiteral("主机"))) {
            foundChineseHostLabel = true;
        }
    }
    EXPECT_TRUE(foundChineseHostLabel);

    MapTranslator custom;
    custom.map.insert(QStringLiteral("Listen:"), QStringLiteral("监听："));
    custom.map.insert(QStringLiteral("Local:"), QStringLiteral("本地："));
    custom.map.insert(QStringLiteral("Remote:"), QStringLiteral("目标："));
    custom.map.insert(QStringLiteral("Remote Port:"), QStringLiteral("目标端口："));
    ScopedAppTranslator installed(&custom);

    ui::widgets::TcpConnectionWidget serverWidget(ui::widgets::TcpRole::Server, &settings);
    serverWidget.setDisplayState(ui::widgets::BaseConnectionWidget::DisplayState::Listening);
    sendLanguageChange(serverWidget);

    bool foundListenLabel = false;
    for (auto* label : serverWidget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("监听：")) {
            foundListenLabel = true;
        }
    }
    EXPECT_TRUE(foundListenLabel);

    ui::widgets::UdpConnectionWidget udpWidget(&settings);
    udpWidget.setDisplayState(ui::widgets::BaseConnectionWidget::DisplayState::Connected);
    sendLanguageChange(udpWidget);

    bool foundLocalLabel = false;
    bool foundRemoteLabel = false;
    bool foundRemotePortLabel = false;
    for (auto* label : udpWidget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("本地：")) foundLocalLabel = true;
        if (label->text() == QStringLiteral("目标：")) foundRemoteLabel = true;
        if (label->text() == QStringLiteral("目标端口：")) foundRemotePortLabel = true;
    }
    EXPECT_TRUE(foundLocalLabel);
    EXPECT_TRUE(foundRemoteLabel);
    EXPECT_TRUE(foundRemotePortLabel);
}

TEST(ConnectionWidgets, ModbusPage_ProtocolSectionAlignsWithConnectionStack) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage page(&settings);
    page.resize(900, 600);
    page.show();
    QCoreApplication::processEvents();

    auto* protoLabel = page.protocolLabel();
    ASSERT_NE(protoLabel, nullptr);
    auto* protoSection = page.findChild<ui::widgets::CollapsibleSection*>(QStringLiteral("modbusProtocolSection"));
    ASSERT_NE(protoSection, nullptr);
    auto* connStack = page.findChild<QStackedWidget*>();
    ASSERT_NE(connStack, nullptr);

    // Initial state (expanded)
    EXPECT_LE(std::abs(protoSection->geometry().y() - connStack->geometry().y()), 2);
    EXPECT_LE(std::abs(protoSection->height() - connStack->height()), 8);

    // Collapse connection settings
    auto* currentConn = qobject_cast<ui::widgets::BaseConnectionWidget*>(connStack->currentWidget());
    ASSERT_NE(currentConn, nullptr);
    currentConn->setSectionExpanded(false);
    QCoreApplication::processEvents();

    EXPECT_FALSE(protoSection->isExpanded());
    EXPECT_LE(std::abs(protoSection->geometry().y() - connStack->geometry().y()), 2);
    EXPECT_LE(std::abs(protoSection->height() - connStack->height()), 8);

    // Re-expand
    currentConn->setSectionExpanded(true);
    QCoreApplication::processEvents();
    EXPECT_TRUE(protoSection->isExpanded());
    EXPECT_LE(std::abs(protoSection->geometry().y() - connStack->geometry().y()), 2);
    EXPECT_LE(std::abs(protoSection->height() - connStack->height()), 8);
}

TEST(ConnectionWidgets, NetworkConnectionWidget_HostWidthIsBounded) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::TcpConnectionWidget widget(ui::widgets::TcpRole::Client, &settings);
    widget.show();

    auto* ipEdit = widget.findChild<QLineEdit*>();
    ASSERT_NE(ipEdit, nullptr);
    auto* portEdit = widget.findChild<QSpinBox*>();
    ASSERT_NE(portEdit, nullptr);

    EXPECT_EQ(ipEdit->minimumWidth(), 128);
    EXPECT_EQ(ipEdit->maximumWidth(), 196);

    widget.resize(560, 60);
    QCoreApplication::processEvents();
    const int gap560 = portEdit->geometry().x() - ipEdit->geometry().right();
    const int ipWidth560 = ipEdit->width();

    widget.resize(1100, 60);
    QCoreApplication::processEvents();
    const int gap1100 = portEdit->geometry().x() - ipEdit->geometry().right();

    EXPECT_LE(ipEdit->width(), 196);
    // Gap between ipEdit and portEdit remains constant (Host anchor locked)
    EXPECT_EQ(gap560, gap1100);
}

TEST(ConnectionWidgets, SerialConnectionWidget_ResponsiveLayoutNarrowAndWide) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::SerialConnectionWidget widget(&settings);
    widget.show();

    // Narrow / medium width (< 890px): should stay in 2-row layout with low minimum width
    widget.resize(500, 80);
    QCoreApplication::processEvents();
    EXPECT_TRUE(widget.isTwoRowLayout());
    EXPECT_LE(widget.minimumSizeHint().width(), 380);

    widget.resize(820, 80);
    QCoreApplication::processEvents();
    EXPECT_TRUE(widget.isTwoRowLayout());

    // Wide enough for one row: 1-row layout with zero child overlap. The
    // width is deliberately generous because the single-row minimum is
    // font-dependent — wider platform fonts fall back to the two-row
    // layout by design instead of overlapping.
    widget.resize(2000, 60);
    QCoreApplication::processEvents();
    EXPECT_FALSE(widget.isTwoRowLayout());
    if (auto* section = widget.findChild<ui::widgets::CollapsibleSection*>()) {
        QList<QRect> childRects;
        for (auto* child : section->contentWidget()->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
            if (child->isVisibleTo(section->contentWidget())) {
                const QRect rect(child->mapTo(section->contentWidget(), QPoint(0, 0)), child->size());
                for (const QRect& prev : childRects) {
                    EXPECT_FALSE(prev.intersects(rect))
                        << child->objectName().toStdString()
                        << " rect=" << rect.x() << ',' << rect.y() << ','
                        << rect.width() << 'x' << rect.height()
                        << " prev=" << prev.x() << ',' << prev.y() << ','
                        << prev.width() << 'x' << prev.height();
                }
                childRects.append(rect);
            }
        }
        EXPECT_GE(childRects.size(), 10);
    }

    // Narrow width again (< 860px): should fold back to 2-row layout
    widget.resize(520, 80);
    QCoreApplication::processEvents();
    EXPECT_TRUE(widget.isTwoRowLayout());
}

TEST(ConnectionWidgets, ModbusPage_SplitterZeroOverlapInNarrowWindow) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage page(&settings);
    page.resize(720, 520);
    page.show();
    QCoreApplication::processEvents();

    auto* workbench = page.findChild<ui::widgets::modbus::ModbusWorkbenchWidget*>();
    auto* telemetry = page.findChild<ui::widgets::modbus::ModbusTelemetryWidget*>();
    auto* splitter = page.findChild<QSplitter*>();
    ASSERT_NE(workbench, nullptr);
    ASSERT_NE(telemetry, nullptr);
    ASSERT_NE(splitter, nullptr);

    EXPECT_FALSE(splitter->childrenCollapsible());
    EXPECT_LE(workbench->geometry().right(), telemetry->geometry().left());
    EXPECT_EQ(workbench->geometry().bottom(), telemetry->geometry().bottom());
}

TEST(ConnectionWidgets, ModbusPage_DefaultWorkbenchWidthWidenedAndSplitterShiftedRight) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage page(&settings);
    page.resize(1140, 720);
    page.show();
    QCoreApplication::processEvents();

    auto* workbench = page.findChild<ui::widgets::modbus::ModbusWorkbenchWidget*>();
    auto* telemetry = page.findChild<ui::widgets::modbus::ModbusTelemetryWidget*>();
    ASSERT_NE(workbench, nullptr);
    ASSERT_NE(telemetry, nullptr);

    EXPECT_GE(workbench->width(), 308);
    EXPECT_LE(workbench->width(), 336);
    EXPECT_LE(workbench->geometry().right(), telemetry->geometry().left());
    EXPECT_GE(telemetry->width(), 600);
}

TEST(ConnectionWidgets, ModbusPage_GeometryInvariants_AcrossMatrix) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage page(&settings);
    page.show();

    auto* workbench = page.findChild<ui::widgets::modbus::ModbusWorkbenchWidget*>();
    auto* telemetry = page.findChild<ui::widgets::modbus::ModbusTelemetryWidget*>();
    auto* splitter = page.findChild<QSplitter*>();
    auto* protoCombo = page.protocolCombo();
    auto* execGroup = page.findChild<QGroupBox*>(QStringLiteral("workbenchExecutionGroup"));
    ASSERT_NE(workbench, nullptr);
    ASSERT_NE(telemetry, nullptr);
    ASSERT_NE(splitter, nullptr);
    ASSERT_NE(protoCombo, nullptr);
    ASSERT_NE(execGroup, nullptr);

    const std::vector<QSize> targetSizes = {
        QSize(720, 520),
        QSize(800, 600),
        QSize(860, 640),
        QSize(920, 700),
        QSize(1024, 639),
        QSize(952, 1024),
        QSize(1040, 768),
        QSize(1440, 900)
    };

    // Protocols: 0 (TCP), 1 (RTU), 2 (ASCII)
    // Modes: 0 (Standard), 1 (Raw Frame)
    for (int protoIdx = 0; protoIdx < 3; ++protoIdx) {
        protoCombo->setCurrentIndex(protoIdx);
        for (int modeIdx = 0; modeIdx < 2; ++modeIdx) {
            workbench->setMode(modeIdx);
            for (const auto& size : targetSizes) {
                page.resize(size);
                QCoreApplication::processEvents();

                // 1. Splitter zero overlap & bottom alignment
                EXPECT_LE(workbench->geometry().right(), telemetry->geometry().left());
                EXPECT_EQ(workbench->geometry().bottom(), telemetry->geometry().bottom());

                // 2. Sticky execution bar visible in page rect
                const QPoint execTopLeft = execGroup->mapTo(&page, QPoint(0, 0));
                EXPECT_GE(execTopLeft.y(), 0);
                EXPECT_LE(execTopLeft.y() + execGroup->height(), page.height());

                // 3. Host QLineEdit width bounded in TCP mode
                if (protoIdx == 0) {
                    auto* ipEdit = page.findChild<QLineEdit*>();
                    if (ipEdit && ipEdit->isVisible()) {
                        EXPECT_LE(ipEdit->width(), 196);
                        EXPECT_GE(ipEdit->width(), 128);
                    }
                }

                // 4. Telemetry toolbar button metrics: width >= minimumSizeHint().width()
                auto* autoScrollBtn = telemetry->findChild<QPushButton*>(QStringLiteral("telemetryAutoScrollBtn"));
                auto* clearBtn = telemetry->findChild<QPushButton*>(QStringLiteral("telemetryClearBtn"));
                auto* exportBtn = telemetry->findChild<QPushButton*>(QStringLiteral("telemetryExportBtn"));
                auto* linkageBtn = telemetry->findChild<QPushButton*>(QStringLiteral("telemetryLiveAnalyzerBtn"));
                auto* pollFramesBtn = telemetry->findChild<QPushButton*>(QStringLiteral("telemetryPollFramesBtn"));
                if (autoScrollBtn && autoScrollBtn->isVisible()) EXPECT_GE(autoScrollBtn->width(), autoScrollBtn->minimumSizeHint().width());
                if (clearBtn && clearBtn->isVisible()) EXPECT_GE(clearBtn->width(), clearBtn->minimumSizeHint().width());
                if (exportBtn && exportBtn->isVisible()) EXPECT_GE(exportBtn->width(), exportBtn->minimumSizeHint().width());
                if (linkageBtn && linkageBtn->isVisible()) EXPECT_GE(linkageBtn->width(), linkageBtn->minimumSizeHint().width());
                if (pollFramesBtn && pollFramesBtn->isVisible()) EXPECT_GE(pollFramesBtn->width(), pollFramesBtn->minimumSizeHint().width());

                // 5. Workbench scroll area: no horizontal scrollbar, and no
                //    vertical scrollbar for heights >= 639 in Standard mode.
                auto* scrollArea = workbench->findChild<QScrollArea*>(QStringLiteral("workbenchScrollArea"));
                if (scrollArea && scrollArea->horizontalScrollBar()) {
                    EXPECT_FALSE(scrollArea->horizontalScrollBar()->isVisible());
                }
                if (modeIdx == 0 && size.height() >= 639 && scrollArea && scrollArea->verticalScrollBar()) {
                    EXPECT_FALSE(scrollArea->verticalScrollBar()->isVisible());
                }

                // 6. Right-edge alignment across addressing, write, and execution groups
                if (modeIdx == 0) {
                    auto* addrGroup = workbench->findChild<QGroupBox*>(QStringLiteral("workbenchAddressingGroup"));
                    auto* writeGroup = workbench->findChild<QGroupBox*>(QStringLiteral("workbenchWriteGroup"));
                    if (addrGroup && writeGroup && execGroup) {
                        const int addrRight = addrGroup->mapTo(&page, QPoint(addrGroup->width(), 0)).x();
                        const int writeRight = writeGroup->mapTo(&page, QPoint(writeGroup->width(), 0)).x();
                        const int execRight = execGroup->mapTo(&page, QPoint(execGroup->width(), 0)).x();
                        EXPECT_NEAR(addrRight, writeRight, 1);
                        if (!scrollArea->verticalScrollBar()->isVisible()) {
                            EXPECT_NEAR(writeRight, execRight, 1);
                        }
                    }
                }

                // 7. Order combo compact width
                auto* orderCombo = telemetry->findChild<QComboBox*>(QStringLiteral("inspectorOrderCombo"));
                if (orderCombo && orderCombo->isVisible()) {
                    EXPECT_LE(orderCombo->width(), orderCombo->sizeHint().width() + 8);
                }

                // 7. Tall window execution docking
                if (modeIdx == 0 && size.height() >= 900) {
                    auto* writeGroup = workbench->findChild<QGroupBox*>(QStringLiteral("workbenchWriteGroup"));
                    if (writeGroup && execGroup) {
                        const QPoint writeBottomInPage = writeGroup->mapTo(&page, QPoint(0, writeGroup->height()));
                        const QPoint execTopInPage = execGroup->mapTo(&page, QPoint(0, 0));
                        EXPECT_LE(execTopInPage.y() - writeBottomInPage.y(), 20);
                        EXPECT_GT(execTopInPage.y(), writeBottomInPage.y());
                    }
                }
            }
        }
    }
}

TEST(ConnectionWidgets, MainWindow_AllFivePages_ZeroOverlapAtMinimumDimensions) {
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);

    // 1. Minimum dimensions 720x520
    window.resize(720, 520);
    window.setNavigationCollapsed(true);
    window.show();
    QCoreApplication::processEvents();

    EXPECT_TRUE(window.isNavigationCollapsed());

    QStackedWidget* stack = nullptr;
    for (auto* candidate : window.findChildren<QStackedWidget*>()) {
        if (candidate->count() == 6) {
            stack = candidate;
            break;
        }
    }
    ASSERT_NE(stack, nullptr);

    // Switch across all 6 pages (5 main modules + SettingsPage)
    for (int pageIdx = 0; pageIdx < 6; ++pageIdx) {
        stack->setCurrentIndex(pageIdx);
        QCoreApplication::processEvents();

        auto* currentWidget = stack->currentWidget();
        ASSERT_NE(currentWidget, nullptr);
        EXPECT_GT(currentWidget->width(), 0);
        EXPECT_LE(currentWidget->width(), stack->width());
        EXPECT_GT(currentWidget->height(), 0);
        EXPECT_LE(currentWidget->height(), stack->height());

        // Ensure child CollapsibleSections (if present) are bounded
        const auto collapsibleSections = currentWidget->findChildren<ui::widgets::CollapsibleSection*>();
        for (auto* section : collapsibleSections) {
            if (section->isVisible() && section->parentWidget()) {
                EXPECT_LE(section->width(), section->parentWidget()->width());
            }
            // Test collapsible toggling without crash/overflow
            section->setExpanded(false);
            QCoreApplication::processEvents();
            EXPECT_FALSE(section->isExpanded());
            section->setExpanded(true);
            QCoreApplication::processEvents();
            EXPECT_TRUE(section->isExpanded());
        }
    }

    // 2. Wide dimensions 1280x800
    window.resize(1280, 800);
    window.setNavigationCollapsed(false);
    QCoreApplication::processEvents();
    EXPECT_FALSE(window.isNavigationCollapsed());

    for (int pageIdx = 0; pageIdx < 6; ++pageIdx) {
        stack->setCurrentIndex(pageIdx);
        QCoreApplication::processEvents();

        auto* currentWidget = stack->currentWidget();
        ASSERT_NE(currentWidget, nullptr);
        EXPECT_GT(currentWidget->width(), 0);
        EXPECT_LE(currentWidget->width(), stack->width());
    }
}

TEST(ConnectionWidgets, ModbusPage_ResetStatsButton_TriggersPresenterAndUpdatesUI) {
    tests::mocks::FakeSettingsService settings;
    ui::views::modbus::ModbusPage page(&settings);
    ui::application::modbus::ModbusPagePresenter presenter(&page, ::modbus::base::ModbusMode::TCP);
    page.bindPresenter(&presenter);

    // Seed initial metrics
    page.updateMetrics(10, 8, 2, 45);

    auto* txLabel = page.findChild<QLabel*>(QStringLiteral("telemetryTxStatsLabel"));
    if (!txLabel) txLabel = page.findChild<QLabel*>(QStringLiteral("txStatsLabel"));
    auto* rxLabel = page.findChild<QLabel*>(QStringLiteral("telemetryRxStatsLabel"));
    if (!rxLabel) rxLabel = page.findChild<QLabel*>(QStringLiteral("rxStatsLabel"));
    auto* errLabel = page.findChild<QLabel*>(QStringLiteral("telemetryErrStatsLabel"));
    if (!errLabel) errLabel = page.findChild<QLabel*>(QStringLiteral("errStatsLabel"));
    auto* rttLabel = page.findChild<QLabel*>(QStringLiteral("telemetryRttStatsLabel"));
    if (!rttLabel) rttLabel = page.findChild<QLabel*>(QStringLiteral("rttStatsLabel"));
    auto* resetBtn = page.findChild<QPushButton*>(QStringLiteral("telemetryResetStatsBtn"));
    if (!resetBtn) resetBtn = page.findChild<QPushButton*>(QStringLiteral("resetStatsBtn"));

    ASSERT_NE(txLabel, nullptr);
    ASSERT_NE(rxLabel, nullptr);
    ASSERT_NE(errLabel, nullptr);
    ASSERT_NE(rttLabel, nullptr);
    ASSERT_NE(resetBtn, nullptr);

    EXPECT_TRUE(txLabel->text().contains(QStringLiteral("10")));
    EXPECT_TRUE(rxLabel->text().contains(QStringLiteral("8")));
    EXPECT_TRUE(errLabel->text().contains(QStringLiteral("2")));
    EXPECT_TRUE(rttLabel->text().contains(QStringLiteral("45")));

    // Click reset stats button
    resetBtn->click();

    // Verify metrics are reset across the whole MVP pipeline
    EXPECT_TRUE(txLabel->text().contains(QStringLiteral("0")));
    EXPECT_TRUE(rxLabel->text().contains(QStringLiteral("0")));
    EXPECT_TRUE(errLabel->text().contains(QStringLiteral("0")));
    EXPECT_TRUE(rttLabel->text().contains(QStringLiteral("--")));
}

TEST(ConnectionWidgets, StatusLabelAdaptsToPaletteChangeViaThemeUi) {
    tests::mocks::FakeSettingsService settings;
    ui::widgets::TcpConnectionWidget widget(ui::widgets::TcpRole::Client, &settings);

    QPalette darkPal = widget.palette();
    darkPal.setColor(QPalette::Window, QColor(0x1E, 0x1E, 0x1E));
    widget.setPalette(darkPal);
    QCoreApplication::processEvents();

    const QString expectedDarkErr = ui::common::theme_ui::errorTextColor(widget.palette()).name(QColor::HexRgb);
    bool foundStatusStyle = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("Disconnected") && label->styleSheet().contains(expectedDarkErr)) {
            foundStatusStyle = true;
            break;
        }
    }
    EXPECT_TRUE(foundStatusStyle);

    widget.setDisplayState(ui::widgets::DisplayState::Connected);
    const QString expectedDarkSuccess = ui::common::theme_ui::successTextColor(widget.palette()).name(QColor::HexRgb);
    bool foundSuccessStyle = false;
    for (auto* label : widget.findChildren<QLabel*>()) {
        if (label->text() == QStringLiteral("Connected") && label->styleSheet().contains(expectedDarkSuccess)) {
            foundSuccessStyle = true;
            break;
        }
    }
    EXPECT_TRUE(foundSuccessStyle);
}

TEST(ConnectionWidgets, SerialPageAndResponsiveToolbars_ZeroHorizontalClippingAtMinimumWidth) {
    auto verifySerialPageAtNarrowWidth = []() {
        tests::mocks::FakeSettingsService settings;
        ui::views::serial::SerialPage page(&settings);
        page.setFixedSize(652, 456);
        page.show();
        QCoreApplication::processEvents();

        auto* controlStrip = page.findChild<QWidget*>(QStringLiteral("serialControlStrip"));
        auto* conn = page.findChild<ui::widgets::SerialConnectionWidget*>();
        ASSERT_NE(controlStrip, nullptr);
        ASSERT_NE(conn, nullptr);
        EXPECT_LE(controlStrip->width(), 100);
        EXPECT_LE(controlStrip->height(), 28);
        EXPECT_GE(conn->width(), 560);
        EXPECT_TRUE(conn->isTwoRowLayout());

        auto* section = conn->findChild<ui::widgets::CollapsibleSection*>();
        ASSERT_NE(section, nullptr);
        const int contentW = section->contentWidget()->width();
        for (auto* child : section->contentWidget()->findChildren<QWidget*>()) {
            if (child->isVisibleTo(section->contentWidget())) {
                EXPECT_LE(child->geometry().right(), contentW) << child->objectName().toStdString();
            }
        }
    };

    verifySerialPageAtNarrowWidth();
    ScopedTranslator zhCn(QStringLiteral("Modbus-Tools_zh_CN.qm"));
    ASSERT_TRUE(zhCn.isLoaded());
    verifySerialPageAtNarrowWidth();

    tests::mocks::FakeSettingsService settings;
    ui::widgets::UdpConnectionWidget udp(&settings);
    udp.show();
    udp.resize(480, 120);
    QCoreApplication::processEvents();
    EXPECT_TRUE(udp.isTwoRowLayout());
    udp.resize(700, 80);
    QCoreApplication::processEvents();
    EXPECT_FALSE(udp.isTwoRowLayout());

    ui::widgets::ByteMonitorWidget monitor(&settings);
    monitor.show();
    monitor.resize(480, 240);
    QCoreApplication::processEvents();
    auto* pauseBtn = monitor.findChild<QPushButton*>(QStringLiteral("byteMonitorPauseBtn"));
    auto* modeCombo = monitor.findChild<QComboBox*>(QStringLiteral("byteMonitorDisplayModeCombo"));
    ASSERT_NE(pauseBtn, nullptr);
    ASSERT_NE(modeCombo, nullptr);
    EXPECT_GT(pauseBtn->mapTo(&monitor, QPoint(0, 0)).y(),
              modeCombo->mapTo(&monitor, QPoint(0, 0)).y());

    monitor.resize(660, 240);
    QCoreApplication::processEvents();
    EXPECT_LE(std::abs(pauseBtn->mapTo(&monitor, QPoint(0, 0)).y()
                       - modeCombo->mapTo(&monitor, QPoint(0, 0)).y()), 4);

    auto* timestampCombo = monitor.findChild<QComboBox*>(QStringLiteral("byteMonitorTimestampCombo"));
    auto* filterCombo = monitor.findChild<QComboBox*>(QStringLiteral("byteMonitorFilterCombo"));
    auto* filterEdit = monitor.findChild<QLineEdit*>(QStringLiteral("byteMonitorFilterEdit"));
    auto* autoScrollBtn = monitor.findChild<QPushButton*>(QStringLiteral("byteMonitorAutoScrollBtn"));
    auto* clearBtn = monitor.findChild<QPushButton*>(QStringLiteral("byteMonitorClearBtn"));
    auto* saveBtn = monitor.findChild<QPushButton*>(QStringLiteral("byteMonitorSaveBtn"));
    ASSERT_NE(timestampCombo, nullptr);
    ASSERT_NE(filterCombo, nullptr);
    ASSERT_NE(filterEdit, nullptr);
    ASSERT_NE(autoScrollBtn, nullptr);
    ASSERT_NE(clearBtn, nullptr);
    ASSERT_NE(saveBtn, nullptr);
    const std::vector<QWidget*> rowWidgets = {
        modeCombo, timestampCombo, filterCombo, filterEdit, autoScrollBtn, pauseBtn, clearBtn, saveBtn
    };
    for (size_t i = 0; i + 1 < rowWidgets.size(); ++i) {
        const QRect leftRect(rowWidgets[i]->mapTo(&monitor, QPoint(0, 0)), rowWidgets[i]->size());
        const QRect rightRect(rowWidgets[i + 1]->mapTo(&monitor, QPoint(0, 0)), rowWidgets[i + 1]->size());
        EXPECT_FALSE(leftRect.intersects(rightRect)) << "Overlap between toolbar widget " << i << " and " << (i + 1);
    }

    // Wide monitor: combos must remain bounded instead of stretching infinitely
    monitor.resize(1200, 240);
    QCoreApplication::processEvents();
    EXPECT_LE(modeCombo->width(), 112);
    EXPECT_LE(timestampCombo->width(), 116);
    EXPECT_GE(timestampCombo->width(), 94);
    EXPECT_LE(filterCombo->width(), 112);
}

TEST(ConnectionWidgets, ModbusPage_RtuAsciiDynamicSettingsGroupIsolation) {
    using namespace core::common::settings_keys;
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QString::fromLatin1(kModbusRtuBaudRate), QStringLiteral("19200"));
    settings.setValue(QString::fromLatin1(kModbusRtuDataBits), QStringLiteral("8"));
    settings.setValue(QString::fromLatin1(kModbusRtuParity), QStringLiteral("none"));
    settings.setValue(QString::fromLatin1(kModbusAsciiBaudRate), QStringLiteral("9600"));
    settings.setValue(QString::fromLatin1(kModbusAsciiDataBits), QStringLiteral("7"));
    settings.setValue(QString::fromLatin1(kModbusAsciiParity), QStringLiteral("even"));

    ui::views::modbus::ModbusPage page(&settings);
    auto* serialWidget = page.findChild<ui::widgets::SerialConnectionWidget*>();
    ASSERT_NE(serialWidget, nullptr);

    QComboBox* baudCombo = nullptr;
    for (auto* combo : serialWidget->findChildren<QComboBox*>()) {
        if (combo->findText(QStringLiteral("115200")) >= 0 && combo->findText(QStringLiteral("19200")) >= 0) {
            baudCombo = combo;
            break;
        }
    }
    ASSERT_NE(baudCombo, nullptr);

    // 1. Switch to RTU: must load RTU settings group without touching ASCII group.
    page.setProtocolType(::modbus::parser::ProtocolType::Rtu);
    EXPECT_EQ(serialWidget->getConfig().baudRate, 19200);
    EXPECT_EQ(serialWidget->getConfig().dataBits, 8);
    EXPECT_EQ(serialWidget->getConfig().parity, QSerialPort::NoParity);

    // Update baud rate in RTU mode: persists only to modbus/rtu/serial.
    baudCombo->setCurrentText(QStringLiteral("38400"));
    EXPECT_EQ(settings.value(QString::fromLatin1(kModbusRtuBaudRate)).toString(), QStringLiteral("38400"));
    EXPECT_EQ(settings.value(QString::fromLatin1(kModbusAsciiBaudRate)).toString(), QStringLiteral("9600"));

    // 2. Switch to ASCII: must load ASCII settings group without touching RTU group.
    page.setProtocolType(::modbus::parser::ProtocolType::Ascii);
    EXPECT_EQ(serialWidget->getConfig().baudRate, 9600);
    EXPECT_EQ(serialWidget->getConfig().dataBits, 7);
    EXPECT_EQ(serialWidget->getConfig().parity, QSerialPort::EvenParity);

    // Update baud rate in ASCII mode: persists only to modbus/ascii/serial.
    baudCombo->setCurrentText(QStringLiteral("115200"));
    EXPECT_EQ(settings.value(QString::fromLatin1(kModbusAsciiBaudRate)).toString(), QStringLiteral("115200"));
    EXPECT_EQ(settings.value(QString::fromLatin1(kModbusRtuBaudRate)).toString(), QStringLiteral("38400"));

    // 3. Switch back to RTU: updated RTU baud rate must still be intact.
    page.setProtocolType(::modbus::parser::ProtocolType::Rtu);
    EXPECT_EQ(serialWidget->getConfig().baudRate, 38400);
}

} // namespace
