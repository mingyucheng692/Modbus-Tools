// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "views/analyzer/FrameAnalyzerView.h"
#include "widgets/FrameDecodedTableView.h"
#include "widgets/ModbusSettingsDialog.h"
#include "widgets/RegisterTypeDelegate.h"
#include "modbus/parser/ModbusFrameParser.h"
#include "../../mocks/UiTestDoubles.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QEvent>
#include <QFile>
#include <QPalette>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>
#include <spdlog/spdlog.h>

namespace {

::modbus::parser::ParseResult makeValidHoldingRegisterResult() {
    ::modbus::parser::ParseResult res;
    res.isValid = true;
    res.protocol = ::modbus::parser::ProtocolType::Rtu;
    res.type = ::modbus::parser::FrameType::Response;
    res.slaveId = 1;
    res.functionCode = ::modbus::base::FunctionCode::ReadHoldingRegisters;
    ::modbus::parser::DataItem d0;
    d0.address = 0;
    d0.rawBytes = QByteArray::fromHex("42F6");
    d0.hexString = QStringLiteral("42F6");
    ::modbus::parser::DataItem d1;
    d1.address = 1;
    d1.rawBytes = QByteArray::fromHex("E979");
    d1.hexString = QStringLiteral("E979");
    res.dataItems = {d0, d1};
    res.rawFrame = QByteArray::fromHex("01030442F6E979ABCD");
    return res;
}

} // namespace

TEST(FrameDecodedTableViewTest, DelegateDefaultAndCustomCommitTriggersSingleRecalcAndPreservesDefaultLabel) {
    ui::widgets::FrameDecodedTableView table;
    table.renderData(makeValidHoldingRegisterResult(),
                     ::modbus::analyzer::RegisterDataType::UInt16,
                     ::modbus::base::RegisterOrder::ABCD,
                     ::modbus::address::AddressBase::Offset0Based);
    ASSERT_EQ(table.rowCount(), 2);

    auto* typeItem = table.item(0, 4);
    ASSERT_NE(typeItem, nullptr);
    EXPECT_EQ(typeItem->text(), QStringLiteral("Default (UInt16)"));

    QSignalSpy metadataSpy(&table, &ui::widgets::FrameDecodedTableView::metadataChanged);
    auto* delegate = qobject_cast<ui::widgets::RegisterTypeDelegate*>(table.itemDelegateForColumn(4));
    ASSERT_NE(delegate, nullptr);

    const QModelIndex idx0 = table.model()->index(0, 4);
    std::unique_ptr<QWidget> editor(delegate->createEditor(&table, QStyleOptionViewItem{}, idx0));
    auto* combo = qobject_cast<QComboBox*>(editor.get());
    ASSERT_NE(combo, nullptr);

    // Selecting Default (-1) when already Default should not emit redundant updates.
    combo->setCurrentIndex(combo->findData(-1));
    delegate->setModelData(combo, table.model(), idx0);
    EXPECT_EQ(metadataSpy.count(), 0);
    EXPECT_EQ(table.item(0, 4)->text(), QStringLiteral("Default (UInt16)"));

    // Selecting Float32 emits exactly once.
    const int float32Idx = combo->findData(static_cast<int>(::modbus::analyzer::RegisterDataType::Float32));
    ASSERT_GE(float32Idx, 0);
    combo->setCurrentIndex(float32Idx);
    delegate->setModelData(combo, table.model(), idx0);
    EXPECT_EQ(metadataSpy.count(), 1);
    EXPECT_EQ(table.item(0, 4)->text(), QStringLiteral("Float32"));

    // Resetting back to Default emits once and preserves "Default (UInt16)".
    combo->setCurrentIndex(combo->findData(-1));
    delegate->setModelData(combo, table.model(), table.model()->index(0, 4));
    EXPECT_EQ(metadataSpy.count(), 2);
    EXPECT_EQ(table.item(0, 4)->text(), QStringLiteral("Default (UInt16)"));
}

TEST(FrameDecodedTableViewTest, ScaleValidationRejectsNonFiniteAndZeroValues) {
    ui::widgets::FrameDecodedTableView table;
    table.renderData(makeValidHoldingRegisterResult(),
                     ::modbus::analyzer::RegisterDataType::UInt16,
                     ::modbus::base::RegisterOrder::ABCD,
                     ::modbus::address::AddressBase::Offset0Based);
    ASSERT_EQ(table.rowCount(), 2);

    auto* scaleItem = table.item(0, 5);
    ASSERT_NE(scaleItem, nullptr);
    const QString initialScale = scaleItem->text();

    for (const QString& badScale : {QStringLiteral("nan"), QStringLiteral("inf"), QStringLiteral("-inf"), QStringLiteral("0"), QStringLiteral("0.0")}) {
        scaleItem->setText(badScale);
        EXPECT_EQ(scaleItem->text(), initialScale) << badScale.toStdString();
    }
}

TEST(FrameDecodedTableViewTest, ExportCsvToFileHandlesNullCellsAndWritesCleanly) {
    ui::widgets::FrameDecodedTableView table;
    QMap<uint16_t, ::modbus::analyzer::DataMetadata> meta;
    meta[0].description = QStringLiteral("Bus Voltage");
    table.setMetadataMap(meta);
    table.renderData(makeValidHoldingRegisterResult(),
                     ::modbus::analyzer::RegisterDataType::UInt16,
                     ::modbus::base::RegisterOrder::ABCD,
                     ::modbus::address::AddressBase::Offset0Based);
    ASSERT_GE(table.rowCount(), 1);
    // Simulate missing/null item in a cell: export must still use authoritative FrameProjection data.
    delete table.takeItem(0, 7);

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString csvPath = tempDir.filePath(QStringLiteral("decoded.csv"));
    QString error;
    EXPECT_TRUE(table.exportCsvToFile(csvPath, &error)) << error.toStdString();

    QFile file(csvPath);
    ASSERT_TRUE(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString content = QString::fromUtf8(file.readAll());
    EXPECT_TRUE(content.contains(QStringLiteral("42F6")));
    EXPECT_TRUE(content.contains(QStringLiteral("Bus Voltage")));
}

TEST(ModbusSettingsDialogTest, OutOfRangeLogLevelFallsBackToInfoAndTogglesRetryControls) {
    ui::widgets::ModbusSettingsDialog::Settings initial{
        1000, 3, 100, false, 999, 0
    };
    ui::widgets::ModbusSettingsDialog dialog(initial);

    auto combos = dialog.findChildren<QComboBox*>();
    ASSERT_GE(combos.size(), 2);
    EXPECT_EQ(combos.at(0)->currentData().toInt(), static_cast<int>(spdlog::level::info));
    EXPECT_EQ(dialog.settings().logLevel, static_cast<int>(spdlog::level::info));

    auto* retryCheck = dialog.findChild<QCheckBox*>();
    ASSERT_NE(retryCheck, nullptr);
    auto spinBoxes = dialog.findChildren<QSpinBox*>();
    ASSERT_GE(spinBoxes.size(), 3);
    EXPECT_FALSE(spinBoxes.at(1)->isEnabled());
    EXPECT_FALSE(spinBoxes.at(2)->isEnabled());

    retryCheck->setChecked(true);
    EXPECT_TRUE(spinBoxes.at(1)->isEnabled());
    EXPECT_TRUE(spinBoxes.at(2)->isEnabled());
}

TEST(FrameDecodedTableViewTest, MultiDecodeTooltipCustomHighlightAddressBaseAndPaletteRefresh) {
    ui::widgets::FrameDecodedTableView table;
    table.renderData(makeValidHoldingRegisterResult(),
                     ::modbus::analyzer::RegisterDataType::Float32,
                     ::modbus::base::RegisterOrder::ABCD,
                     ::modbus::address::AddressBase::Offset0Based);
    ASSERT_EQ(table.rowCount(), 2);

    const QString tip = table.item(0, 6)->toolTip();
    EXPECT_TRUE(tip.contains(QStringLiteral("UInt16:")));
    EXPECT_TRUE(tip.contains(QStringLiteral("Int16:")));
    EXPECT_TRUE(tip.contains(QStringLiteral("Float32 (ABCD):")));
    EXPECT_TRUE(tip.contains(QStringLiteral("Int32 (ABCD):")));
    EXPECT_TRUE(tip.contains(QStringLiteral("UInt32 (ABCD):")));
    EXPECT_EQ(table.item(1, 7)->text(), QStringLiteral("(Subordinate word of address 0)"));

    table.renderData(makeValidHoldingRegisterResult(),
                     ::modbus::analyzer::RegisterDataType::Float32,
                     ::modbus::base::RegisterOrder::ABCD,
                     ::modbus::address::AddressBase::PlcAddress1Based);
    EXPECT_EQ(table.item(0, 0)->text(), QStringLiteral("1 (0x0000)"));
    EXPECT_EQ(table.item(1, 7)->text(), QStringLiteral("(Subordinate word of address 1)"));

    table.selectRow(0);
    table.batchSetSelectedType(::modbus::analyzer::RegisterDataType::Float32);
    table.item(0, 5)->setText(QStringLiteral("10"));
    EXPECT_TRUE(table.item(0, 4)->font().bold());
    EXPECT_TRUE(table.item(0, 5)->font().bold());
    ASSERT_TRUE(table.item(0, 4)->data(Qt::ForegroundRole).isValid());

    QPalette lightPal;
    lightPal.setColor(QPalette::Window, QColor(245, 245, 245));
    table.setPalette(lightPal);
    QEvent lightEvent(QEvent::PaletteChange);
    QApplication::sendEvent(&table, &lightEvent);
    const QColor lightCustomFg = table.item(0, 4)->foreground().color();
    const QColor lightSubFg = table.item(1, 7)->foreground().color();

    QPalette darkPal;
    darkPal.setColor(QPalette::Window, QColor(30, 32, 36));
    table.setPalette(darkPal);
    QEvent darkEvent(QEvent::PaletteChange);
    QApplication::sendEvent(&table, &darkEvent);
    const QColor darkCustomFg = table.item(0, 4)->foreground().color();
    const QColor darkSubFg = table.item(1, 7)->foreground().color();

    EXPECT_NE(lightCustomFg, darkCustomFg);
    EXPECT_NE(lightSubFg, darkSubFg);
}

TEST(FrameDecodedTableViewTest, DescriptionEditDoesNotTriggerRerenderOrStateChange) {
    ui::widgets::FrameDecodedTableView table;
    table.renderData(makeValidHoldingRegisterResult(),
                     ::modbus::analyzer::RegisterDataType::UInt16,
                     ::modbus::base::RegisterOrder::ABCD,
                     ::modbus::address::AddressBase::Offset0Based);
    ASSERT_EQ(table.rowCount(), 2);

    auto* valueItemBefore = table.item(0, 6);
    auto* descItem = table.item(0, 7);
    ASSERT_NE(valueItemBefore, nullptr);
    ASSERT_NE(descItem, nullptr);

    QSignalSpy metadataSpy(&table, &ui::widgets::FrameDecodedTableView::metadataChanged);
    QSignalSpy stateSpy(&table, &ui::widgets::FrameDecodedTableView::selectionOrCustomTypeStateChanged);

    descItem->setText(QStringLiteral("Phase A Voltage"));
    EXPECT_EQ(metadataSpy.count(), 1);
    EXPECT_EQ(stateSpy.count(), 0);
    // Item pointer remains identical because col 7 edits do not re-render the table.
    EXPECT_EQ(table.item(0, 6), valueItemBefore);
    EXPECT_EQ(table.metadataMap().value(0).description, QStringLiteral("Phase A Voltage"));
}

TEST(FrameDecodedTableViewTest, EmptyExportCsvReturnsWithoutModalAndFileExportRejectsEmpty) {
    ui::widgets::FrameDecodedTableView table;
    EXPECT_EQ(table.rowCount(), 0);
    // Must return immediately without launching any modal dialog.
    table.exportCsv();

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    QString error;
    EXPECT_FALSE(table.exportCsvToFile(tempDir.filePath(QStringLiteral("empty.csv")), &error));
    EXPECT_FALSE(error.isEmpty());
}

TEST(FrameAnalyzerViewTest, ExportCsvButtonDisabledWhenEmptyAndEnabledWithDecodedRows) {
    tests::mocks::FakeSettingsService settings;
    ui::views::analyzer::FrameAnalyzerView view(&settings);

    auto* exportBtn = view.findChild<QPushButton*>(QStringLiteral("frameAnalyzerCsvBtn"));
    ASSERT_NE(exportBtn, nullptr);
    EXPECT_FALSE(exportBtn->isEnabled());

    // Live PDU with 2 holding registers enables CSV export without async thread waits.
    const ::modbus::base::Pdu pdu(
        ::modbus::base::FunctionCode::ReadHoldingRegisters,
        QByteArray::fromHex("0412345678"));
    view.processLivePdu(pdu, ::modbus::parser::ProtocolType::Rtu, 0);
    EXPECT_TRUE(exportBtn->isEnabled());

    auto* clearBtn = view.findChild<QPushButton*>(QStringLiteral("frameAnalyzerClearBtn"));
    ASSERT_NE(clearBtn, nullptr);
    clearBtn->click();
    EXPECT_FALSE(exportBtn->isEnabled());
}
