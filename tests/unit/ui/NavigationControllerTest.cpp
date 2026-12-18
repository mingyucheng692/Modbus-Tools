// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>

#include "../../../core/Config.h"
#include "../../../ui/shell/NavigationController.h"
#include "../../../ui/MainWindow.h"
#include "../../../ui/common/ThemeController.h"
#include "../../../ui/common/ThemeUi.h"
#include "../../../ui/views/settings/SettingsSectionWidgets.h"
#include "../../../ui/views/tools/UtilitiesView.h"
#include "../../../ui/views/converter/Ieee754ConverterWidget.h"
#include "../../../ui/views/converter/ModbusFrameBuilderWidget.h"
#include "../../../ui/views/analyzer/FrameAnalyzerView.h"
#include "../../../ui/application/analyzer/FrameAnalyzerPresenter.h"
#include "../../../ui/views/modbus/ModbusPage.h"
#include "../../../core/modbus/base/ModbusAduBuilder.h"
#include "../../../infra/platform/PathResolver.h"
#include "../../mocks/UiTestDoubles.h"

#include <QApplication>
#include <QColor>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QListWidget>
#include <QPushButton>
#include <QRect>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QVector>
#include <QToolButton>
#include <QTranslator>
#include <QWidget>

namespace {

TEST(NavigationControllerTest, BindToStackMapsRowsToPages) {
    QListWidget navigationList;
    QWidget navigationPane;
    QToolButton navigationToggleButton;
    ui::shell::NavigationController controller(&navigationList, &navigationPane, &navigationToggleButton);
    controller.initialize({QStringLiteral("TCP"), QStringLiteral("RTU")});

    QStackedWidget stackedWidget;
    QWidget firstPage;
    QWidget secondPage;
    stackedWidget.addWidget(&firstPage);
    stackedWidget.addWidget(&secondPage);

    controller.bindToStack(&stackedWidget, {1, 0});
    EXPECT_EQ(stackedWidget.currentIndex(), 1);

    navigationList.setCurrentRow(1);
    EXPECT_EQ(stackedWidget.currentIndex(), 0);
}

TEST(NavigationControllerTest, CollapseStateToggleUpdatesPaneAndLabels) {
    QListWidget navigationList;
    QWidget navigationPane;
    QToolButton navigationToggleButton;
    ui::shell::NavigationController controller(&navigationList, &navigationPane, &navigationToggleButton);
    controller.initialize({QStringLiteral("TCP"), QStringLiteral("RTU")});

    controller.setCollapsed(true);
    EXPECT_TRUE(controller.isCollapsed());
    EXPECT_EQ(navigationPane.width(), config::Ui::kNavigationCollapsedWidth);
    ASSERT_NE(navigationList.item(0), nullptr);
    EXPECT_TRUE(navigationList.item(0)->text().isEmpty());
    EXPECT_TRUE(navigationToggleButton.text().isEmpty());
    EXPECT_FALSE(navigationToggleButton.icon().isNull());
    EXPECT_EQ(navigationToggleButton.toolButtonStyle(), Qt::ToolButtonIconOnly);
    EXPECT_EQ(navigationToggleButton.toolTip(), QStringLiteral("Expand Navigation"));
    const QPixmap collapsedTogglePm = navigationToggleButton.icon().pixmap(20, 20);

    controller.setCollapsed(false);
    EXPECT_FALSE(controller.isCollapsed());
    EXPECT_EQ(navigationList.item(0)->text(), navigationList.item(0)->toolTip());
    EXPECT_TRUE(navigationToggleButton.text().isEmpty());
    EXPECT_FALSE(navigationToggleButton.icon().isNull());
    EXPECT_EQ(navigationToggleButton.toolTip(), QStringLiteral("Collapse Navigation"));
    const QPixmap expandedTogglePm = navigationToggleButton.icon().pixmap(20, 20);
    EXPECT_NE(collapsedTogglePm.toImage(), expandedTogglePm.toImage());
}

TEST(NavigationControllerTest, UtilitiesInspectChangesMainWindowPageAndParsesFrame) {
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);

    auto* tools = window.findChild<ui::views::tools::UtilitiesView*>();
    auto* analyzer = window.findChild<ui::views::analyzer::FrameAnalyzerView*>();
    QStackedWidget* stack = nullptr;
    for (auto* candidate : window.findChildren<QStackedWidget*>()) {
        if (candidate->count() == 6 && candidate->widget(3)->isAncestorOf(analyzer)) {
            stack = candidate;
        }
    }
    ASSERT_NE(tools, nullptr);
    ASSERT_NE(analyzer, nullptr);
    ASSERT_NE(stack, nullptr);
    auto* builder = tools->findChild<ui::views::converter::ModbusFrameBuilderWidget*>();
    auto* presenter = analyzer->findChild<ui::application::analyzer::FrameAnalyzerPresenter*>();
    ASSERT_NE(builder, nullptr);
    ASSERT_NE(presenter, nullptr);
    auto* inspectBtn = builder->findChild<QPushButton*>(QStringLiteral("builderInspect"));
    ASSERT_NE(inspectBtn, nullptr);

    QSignalSpy parsed(presenter, &ui::application::analyzer::FrameAnalyzerPresenter::parseFinished);
    inspectBtn->click();
    EXPECT_EQ(stack->currentIndex(), 3);
    EXPECT_TRUE(stack->currentWidget()->isAncestorOf(analyzer));
    ASSERT_TRUE(parsed.wait(3000));
    EXPECT_TRUE(qvariant_cast<modbus::parser::ParseResult>(parsed.at(0).at(0)).isValid);
}

TEST(NavigationControllerTest, ManualCollapse_MaintainsStateExplicitly) {
    QListWidget navigationList;
    QWidget navigationPane;
    QToolButton navigationToggleButton;
    ui::shell::NavigationController controller(&navigationList, &navigationPane, &navigationToggleButton);
    controller.initialize({QStringLiteral("TCP"), QStringLiteral("RTU")});

    EXPECT_FALSE(controller.isCollapsed());

    controller.setCollapsed(true);
    EXPECT_TRUE(controller.isCollapsed());
    EXPECT_EQ(navigationPane.width(), config::Ui::kNavigationCollapsedWidth);

    controller.setCollapsed(false);
    EXPECT_FALSE(controller.isCollapsed());
    EXPECT_EQ(navigationPane.width(), config::Ui::kNavigationExpandedWidth);
}

TEST(NavigationControllerTest, MainWindow_ManualNavigationPreservedAcrossWindowResizes) {
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    settings.setValue(QStringLiteral("app/navigationCollapsed"), false);
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);
    window.resize(1200, 800);
    window.show();
    QCoreApplication::processEvents();

    EXPECT_FALSE(window.isNavigationCollapsed());

    // Shrinking across previous 920px boundary does NOT auto-collapse
    window.resize(850, 800);
    QCoreApplication::processEvents();
    EXPECT_FALSE(window.isNavigationCollapsed());

    // Window shrinks down to narrow width; navigation stays expanded per user setting
    window.resize(700, 600);
    QCoreApplication::processEvents();
    EXPECT_FALSE(window.isNavigationCollapsed());

    // Manual collapse by user
    window.setNavigationCollapsed(true);
    EXPECT_TRUE(window.isNavigationCollapsed());

    // Enlarging window across wide boundary does NOT auto-expand
    window.resize(1100, 800);
    QCoreApplication::processEvents();
    EXPECT_TRUE(window.isNavigationCollapsed());

    // State is preserved in settings on close / toggle
    auto* toggleBtn = window.findChild<QToolButton*>(QStringLiteral("navigationToggleButton"));
    ASSERT_NE(toggleBtn, nullptr);
    toggleBtn->click();
    EXPECT_FALSE(window.isNavigationCollapsed());
    EXPECT_FALSE(settings.value(QStringLiteral("app/navigationCollapsed")).toBool());
}

TEST(NavigationControllerTest, SeparateShortTitleAndToolTip_PreservesWidthAndCollapsedLabel) {
    QListWidget navigationList;
    QWidget navigationPane;
    QToolButton navigationToggleButton;
    ui::shell::NavigationController controller(&navigationList, &navigationPane, &navigationToggleButton);
    controller.initialize({
        QStringLiteral("Modbus"),
        QStringLiteral("Network"),
        QStringLiteral("Serial"),
        QStringLiteral("Analyzer"),
        QStringLiteral("Utilities")
    });
    controller.setNavigationToolTips({
        QStringLiteral("Modbus"),
        QStringLiteral("Network"),
        QStringLiteral("Serial"),
        QStringLiteral("Modbus Frame Analyzer"),
        QStringLiteral("Utilities")
    });

    EXPECT_EQ(navigationPane.width(), config::Ui::kNavigationExpandedWidth);
    ASSERT_EQ(navigationList.count(), 5);
    EXPECT_EQ(navigationList.item(3)->text(), QStringLiteral("Analyzer"));
    EXPECT_EQ(navigationList.item(3)->toolTip(), QStringLiteral("Modbus Frame Analyzer"));

    controller.setCollapsed(true);
    EXPECT_TRUE(navigationList.item(3)->text().isEmpty());
    EXPECT_EQ(navigationList.item(3)->toolTip(), QStringLiteral("Modbus Frame Analyzer"));

    controller.setCollapsed(false);
    EXPECT_EQ(navigationList.item(3)->text(), QStringLiteral("Analyzer"));
    EXPECT_EQ(navigationList.item(3)->toolTip(), QStringLiteral("Modbus Frame Analyzer"));
}

TEST(NavigationControllerTest, MainWindow_ShortAnalyzerSidebarAndAddressBaseSyncsToAnalyzer) {
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);

    auto* navList = window.findChild<QListWidget*>();
    ASSERT_NE(navList, nullptr);
    ASSERT_EQ(navList->count(), 5);
    EXPECT_EQ(navList->item(3)->text(), QStringLiteral("Analyzer"));
    EXPECT_EQ(navList->item(3)->toolTip(), QStringLiteral("Modbus Frame Analyzer"));
    EXPECT_EQ(navList->item(4)->text(), QStringLiteral("Utilities"));

    auto* analyzer = window.findChild<ui::views::analyzer::FrameAnalyzerView*>();
    auto* modbusPage = window.findChild<ui::views::modbus::ModbusPage*>();
    ASSERT_NE(analyzer, nullptr);
    ASSERT_NE(modbusPage, nullptr);
    auto* presenter = analyzer->findChild<ui::application::analyzer::FrameAnalyzerPresenter*>();
    ASSERT_NE(presenter, nullptr);

    QSignalSpy parsed(presenter, &ui::application::analyzer::FrameAnalyzerPresenter::parseFinished);
    const QByteArray validRtu = ::modbus::base::buildRtuAdu(
        1, ::modbus::base::Pdu(::modbus::base::FunctionCode::ReadHoldingRegisters, QByteArray::fromHex("02000A")));
    analyzer->loadAndParseHex(QString::fromLatin1(validRtu.toHex(' ').toUpper()));
    ASSERT_TRUE(parsed.wait(3000));

    auto* table = analyzer->findChild<QTableWidget*>();
    ASSERT_NE(table, nullptr);
    ASSERT_EQ(table->rowCount(), 1);
    EXPECT_EQ(table->item(0, 0)->text(), QStringLiteral("0 (0x0000)"));

    emit modbusPage->addressBaseChanged(::modbus::address::AddressBase::PlcAddress1Based);
    EXPECT_EQ(table->item(0, 0)->text(), QStringLiteral("1 (0x0000)"));
}

TEST(NavigationControllerTest, MainWindow_Narrow720x480_NoScrollWrapperZeroClipAndOverlap) {
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);

    auto* navList = window.findChild<QListWidget*>();
    ASSERT_NE(navList, nullptr);
    navList->setCurrentRow(3);

    window.show();
    window.resize(720, 480);
    QResizeEvent resizeEvt(QSize(720, 480), QSize(1280, 800));
    QApplication::sendEvent(&window, &resizeEvt);
    if (window.layout()) window.layout()->activate();

    auto* analyzer = window.findChild<ui::views::analyzer::FrameAnalyzerView*>();
    ASSERT_NE(analyzer, nullptr);
    EXPECT_NE(qobject_cast<QStackedWidget*>(analyzer->parentWidget()), nullptr);
    if (analyzer->layout()) analyzer->layout()->activate();

    const QStringList controlNames{
        QStringLiteral("frameAnalyzerProtocolCombo"),
        QStringLiteral("frameAnalyzerClearBtn"),
        QStringLiteral("frameAnalyzerPasteBtn"),
        QStringLiteral("frameAnalyzerParseBtn"),
        QStringLiteral("frameAnalyzerDecodeTypeCombo"),
        QStringLiteral("frameAnalyzerOrderCombo"),
        QStringLiteral("frameAnalyzerConfigBtn"),
        QStringLiteral("frameAnalyzerCsvBtn"),
        QStringLiteral("frameAnalyzerHistoryToggleBtn"),
    };

    QVector<QRect> rects;
    for (const QString& name : controlNames) {
        auto* widget = analyzer->findChild<QWidget*>(name);
        ASSERT_NE(widget, nullptr) << name.toStdString();
        ASSERT_TRUE(widget->isVisible()) << name.toStdString();
        const QPoint topLeft = widget->mapTo(analyzer, QPoint(0, 0));
        const QRect bounds(topLeft, widget->size());
        EXPECT_GT(bounds.width(), 0) << name.toStdString();
        EXPECT_GT(bounds.height(), 0) << name.toStdString();
        EXPECT_GE(bounds.left(), 0) << name.toStdString();
        EXPECT_LE(bounds.right(), analyzer->width()) << name.toStdString();
        rects.append(bounds);
    }

    for (int i = 0; i < rects.size(); ++i) {
        for (int j = i + 1; j < rects.size(); ++j) {
            EXPECT_TRUE(rects[i].intersected(rects[j]).isEmpty())
                << controlNames[i].toStdString() << " overlaps " << controlNames[j].toStdString();
        }
    }

    // With dynamic threshold, collapsed 720x480 keeps each toolbar cleanly aligned on 1 row.
    EXPECT_LT(std::abs(rects[0].center().y() - rects[3].center().y()), 6);
    EXPECT_LT(std::abs(rects[4].center().y() - rects[8].center().y()), 6);

    auto* historyList = analyzer->findChild<QListWidget*>();
    ASSERT_NE(historyList, nullptr);
    EXPECT_FALSE(historyList->isVisible());
    window.close();
}

TEST(NavigationControllerTest, MainWindow_Utilities720x480And1440x900_ZeroClipOverlapAndNoButtonStretch) {
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    settings.setValue(QStringLiteral("app/navigationCollapsed"), false);
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);

    auto* navList = window.findChild<QListWidget*>();
    auto* tools = window.findChild<ui::views::tools::UtilitiesView*>();
    auto* tabs = tools ? tools->findChild<QTabWidget*>() : nullptr;
    auto* ieee = tools ? tools->findChild<ui::views::converter::Ieee754ConverterWidget*>() : nullptr;
    auto* builder = tools ? tools->findChild<ui::views::converter::ModbusFrameBuilderWidget*>() : nullptr;
    ASSERT_NE(navList, nullptr);
    ASSERT_NE(tools, nullptr);
    ASSERT_NE(tabs, nullptr);
    ASSERT_NE(ieee, nullptr);
    ASSERT_NE(builder, nullptr);
    EXPECT_NE(qobject_cast<QStackedWidget*>(tools->parentWidget()), nullptr);

    navList->setCurrentRow(4);
    window.show();

    for (const QSize winSize : {QSize(720, 480), QSize(1440, 900)}) {
        const QSize prev = window.size();
        window.resize(winSize);
        QResizeEvent winEvt(winSize, prev);
        QApplication::sendEvent(&window, &winEvt);
        if (window.layout()) window.layout()->activate();

        tabs->setCurrentIndex(0);
        if (ieee->layout()) ieee->layout()->activate();
        auto* presetsBox = ieee->findChild<QWidget*>(QStringLiteral("ieeePresetsContainer"));
        ASSERT_NE(presetsBox, nullptr);
        for (auto* btn : presetsBox->findChildren<QPushButton*>()) {
            const QRect r(btn->mapTo(tools, QPoint(0, 0)), btn->size());
            EXPECT_GE(r.left(), 0);
            EXPECT_LE(r.right(), tools->width());
            EXPECT_LE(btn->width(), btn->sizeHint().width() + 8);
        }

        tabs->setCurrentIndex(1);
        if (builder->layout()) builder->layout()->activate();
        QVector<QRect> btnRects;
        for (const char* name : {"builderCopySpaced", "builderCopyCompact", "builderCopyCArray", "builderInspect"}) {
            auto* btn = builder->findChild<QPushButton*>(QString::fromLatin1(name));
            ASSERT_NE(btn, nullptr) << name;
            const QRect r(btn->mapTo(tools, QPoint(0, 0)), btn->size());
            EXPECT_GE(r.left(), 0) << name;
            EXPECT_LE(r.right(), tools->width()) << name;
            EXPECT_LE(btn->width(), btn->sizeHint().width() + 8) << name;
            btnRects.append(r);
        }
        for (int i = 0; i < btnRects.size(); ++i) {
            for (int j = i + 1; j < btnRects.size(); ++j) {
                EXPECT_TRUE(btnRects[i].intersected(btnRects[j]).isEmpty());
            }
        }
    }

    QPalette darkPal;
    darkPal.setColor(QPalette::Window, QColor(28, 30, 34));
    ieee->setPalette(darkPal);
    builder->setPalette(darkPal);
    QEvent palEvt(QEvent::PaletteChange);
    QApplication::sendEvent(ieee, &palEvt);
    QApplication::sendEvent(builder, &palEvt);
    auto* inspectBtn = builder->findChild<QPushButton*>(QStringLiteral("builderInspect"));
    ASSERT_NE(inspectBtn, nullptr);
    EXPECT_FALSE(inspectBtn->styleSheet().isEmpty());

    window.close();
}

TEST(NavigationControllerTest, MainWindow_SidebarBottomAnchorsSettingsMutexThemeAndBadge) {
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);

    auto* navList = window.findChild<QListWidget*>();
    auto* divider = window.findChild<QFrame*>(QStringLiteral("navigationPaneDivider"));
    auto* themeBtn = window.findChild<QToolButton*>(QStringLiteral("sidebarThemeButton"));
    auto* settingsBtn = window.findChild<QToolButton*>(QStringLiteral("sidebarSettingsButton"));
    auto* versionLabel = window.findChild<QLabel*>(QStringLiteral("sidebarVersionLabel"));
    QStackedWidget* stack = nullptr;
    for (auto* candidate : window.findChildren<QStackedWidget*>()) {
        if (candidate->count() == 6) {
            stack = candidate;
            break;
        }
    }
    ASSERT_NE(navList, nullptr);
    ASSERT_NE(divider, nullptr);
    EXPECT_EQ(divider->width(), config::Ui::kSidebarBorderWidthPx);
    ASSERT_NE(themeBtn, nullptr);
    ASSERT_NE(settingsBtn, nullptr);
    EXPECT_EQ(versionLabel, nullptr);
    ASSERT_NE(stack, nullptr);
    EXPECT_EQ(navList->count(), 5);
    EXPECT_FALSE(settingsBtn->styleSheet().isEmpty());
    EXPECT_FALSE(themeBtn->styleSheet().isEmpty());

    // Click Settings -> activates page 5 and clears main list selection.
    settingsBtn->click();
    EXPECT_EQ(stack->currentIndex(), 5);
    EXPECT_EQ(navList->currentRow(), -1);
    EXPECT_TRUE(settingsBtn->isChecked());

    // Clicking previous page (row 0) switches back and unchecks Settings.
    navList->setCurrentRow(0);
    EXPECT_EQ(stack->currentIndex(), 0);
    EXPECT_FALSE(settingsBtn->isChecked());

    // Bottom Theme button syncs with ThemeController, Settings theme summary, and checkmark.
    auto* themeRow = window.findChild<ui::views::settings::SettingsItemRow*>(QStringLiteral("settingsThemeRow"));
    auto* lightOption = window.findChild<ui::views::settings::SettingsItemRow*>(QStringLiteral("settingsThemeOption_Light"));
    ASSERT_NE(themeRow, nullptr);
    ASSERT_NE(lightOption, nullptr);
    auto* themeSummary = themeRow->findChild<QLabel*>(QStringLiteral("settingsRowSummaryLabel"));
    auto* lightCheck = lightOption->findChild<QLabel*>(QStringLiteral("settingsRowTrailingIconLabel"));
    ASSERT_NE(themeSummary, nullptr);
    ASSERT_NE(lightCheck, nullptr);

    themeBtn->click();
    EXPECT_EQ(theme.currentMode(), ui::common::Theme::Mode::Light);
    EXPECT_EQ(themeSummary->text(), QStringLiteral("Light"));
    EXPECT_FALSE(lightCheck->isHidden());

    // Transparent stylesheet on navList/settingsBtn must not trigger dark-mode washed-out icon tint after clicks.
    const QColor expectedLightActive(0x19, 0x76, 0xD2);
    const QColor expectedLightMuted(0x61, 0x61, 0x61);
    auto sampleOpaqueColor = [](const QIcon& icon, int size) -> QColor {
        const QImage img = icon.pixmap(size, size).toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x) {
                const QColor c = img.pixelColor(x, y);
                if (c.alpha() >= 200) {
                    return c;
                }
            }
        }
        return {};
    };
    navList->setCurrentRow(1);
    navList->setCurrentRow(0);
    EXPECT_FALSE(ui::common::theme_ui::isDarkPalette(navList->palette()));
    EXPECT_FALSE(ui::common::theme_ui::isDarkPalette(settingsBtn->palette()));
    const QColor activePx = sampleOpaqueColor(navList->item(0)->icon(), 24);
    const QColor mutedPx = sampleOpaqueColor(navList->item(1)->icon(), 24);
    EXPECT_NEAR(activePx.red(), expectedLightActive.red(), 2);
    EXPECT_NEAR(activePx.green(), expectedLightActive.green(), 2);
    EXPECT_NEAR(activePx.blue(), expectedLightActive.blue(), 2);
    EXPECT_NEAR(mutedPx.red(), expectedLightMuted.red(), 2);
    EXPECT_NEAR(mutedPx.green(), expectedLightMuted.green(), 2);
    EXPECT_NEAR(mutedPx.blue(), expectedLightMuted.blue(), 2);

    // Update indicator badge toggles on both Settings sidebar button and Settings About row.
    auto* aboutRow = window.findChild<ui::views::settings::SettingsItemRow*>(QStringLiteral("settingsAboutRow"));
    ASSERT_NE(aboutRow, nullptr);
    auto* aboutBadge = aboutRow->findChild<QWidget*>(QStringLiteral("settingsRowBadgeDot"));
    ASSERT_NE(aboutBadge, nullptr);
    static_cast<ui::application::IUpdateInteractionView&>(window).setUpdateIndicatorVisible(true);
    EXPECT_TRUE(settingsBtn->property("hasUpdateBadge").toBool());
    EXPECT_FALSE(settingsBtn->icon().isNull());
    EXPECT_FALSE(aboutBadge->isHidden());
    static_cast<ui::application::IUpdateInteractionView&>(window).setUpdateIndicatorVisible(false);
    EXPECT_FALSE(settingsBtn->property("hasUpdateBadge").toBool());
    EXPECT_TRUE(aboutBadge->isHidden());
    const QColor settingsMutedPx = sampleOpaqueColor(settingsBtn->icon(), 20);
    EXPECT_NEAR(settingsMutedPx.red(), expectedLightMuted.red(), 2);
    EXPECT_NEAR(settingsMutedPx.green(), expectedLightMuted.green(), 2);
    EXPECT_NEAR(settingsMutedPx.blue(), expectedLightMuted.blue(), 2);

    // Collapsed mode removes horizontal scrollbar overflow and switches bottom buttons to icon-only.
    window.resize(1280, 800);
    window.show();
    window.setNavigationCollapsed(true);
    QCoreApplication::processEvents();
    EXPECT_EQ(navList->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
    EXPECT_EQ(navList->horizontalScrollBar()->maximum(), 0);
    for (int i = 0; i < navList->count(); ++i) {
        EXPECT_LE(navList->visualItemRect(navList->item(i)).width(), navList->viewport()->width());
    }
    EXPECT_EQ(themeBtn->toolButtonStyle(), Qt::ToolButtonIconOnly);
    EXPECT_EQ(settingsBtn->toolButtonStyle(), Qt::ToolButtonIconOnly);
    window.setNavigationCollapsed(false);
    QCoreApplication::processEvents();
    EXPECT_EQ(themeBtn->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
    EXPECT_EQ(settingsBtn->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
    window.close();
}

TEST(NavigationControllerTest, MainWindow_AllSixPagesAlignLeftEdgeAtUnifiedOuterMargin) {
    QTemporaryDir sandbox;
    ASSERT_TRUE(sandbox.isValid());
    infra::platform::PathResolver resolver(sandbox.path());
    tests::mocks::FakeSettingsService settings;
    settings.setValue(QStringLiteral("app/disclaimerAccepted"), true);
    settings.setValue(QStringLiteral("app/autoCheckUpdate"), false);
    settings.setValue(QStringLiteral("app/language"), QStringLiteral("en_US"));
    ui::common::ThemeController theme(settings);
    ui::MainWindow window(&settings, &theme, resolver);
    window.resize(1280, 800);
    window.show();
    QCoreApplication::processEvents();

    QStackedWidget* stack = nullptr;
    for (auto* candidate : window.findChildren<QStackedWidget*>()) {
        if (candidate->count() == 6) {
            stack = candidate;
            break;
        }
    }
    ASSERT_NE(stack, nullptr);

    // Every top-level page (0..4) uses uniform kPageOuterMarginPx left margin.
    for (int i = 0; i < 5; ++i) {
        stack->setCurrentIndex(i);
        QCoreApplication::processEvents();
        QWidget* page = stack->widget(i);
        ASSERT_NE(page, nullptr);
        ASSERT_NE(page->layout(), nullptr);
        int left = 0, top = 0, right = 0, bottom = 0;
        page->layout()->getContentsMargins(&left, &top, &right, &bottom);
        EXPECT_EQ(left, config::Ui::kPageOuterMarginPx) << "page index=" << i;
        EXPECT_EQ(top, config::Ui::kPageOuterMarginPx) << "page index=" << i;
    }

    // SettingsPage aligns its cards container on the same left axis (no left stretch void).
    auto* settingsBtn = window.findChild<QToolButton*>(QStringLiteral("sidebarSettingsButton"));
    ASSERT_NE(settingsBtn, nullptr);
    settingsBtn->click();
    QCoreApplication::processEvents();

    auto* settingsContainer = window.findChild<QWidget*>(QStringLiteral("settingsCardsContainer"));
    ASSERT_NE(settingsContainer, nullptr);
    const int settingsLeftInStack = settingsContainer->mapTo(stack, QPoint(0, 0)).x();
    EXPECT_EQ(settingsLeftInStack, config::Ui::kPageOuterMarginPx);
    EXPECT_EQ(settingsContainer->maximumWidth(), QWIDGETSIZE_MAX);
    EXPECT_GE(settingsContainer->width(), stack->width() - 2 * config::Ui::kPageOuterMarginPx - 24);
    EXPECT_GT(settingsContainer->width(), 760);

    window.close();
}

} // namespace
