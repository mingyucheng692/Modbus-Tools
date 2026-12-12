// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include <gtest/gtest.h>
#include "ui/widgets/modbus/TelemetryTableModel.h"

using namespace ui::widgets::modbus;
using namespace ui::common;

TEST(TelemetryTableModelTest, InitialStateAndHeaders) {
    TelemetryTableModel model;
    EXPECT_EQ(model.rowCount(), 0);
    EXPECT_EQ(model.columnCount(), TelemetryTableModel::ColumnCount);

    EXPECT_EQ(model.headerData(TelemetryTableModel::ColTimestamp, Qt::Horizontal).toString(), "Time");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColDirection, Qt::Horizontal).toString(), "Dir");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColLength, Qt::Horizontal).toString(), "Len");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColPayload, Qt::Horizontal).toString(), "HEX / Summary");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColStatus, Qt::Horizontal).toString(), "Status");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColPayload, Qt::Horizontal, Qt::TextAlignmentRole).toInt(),
              static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter));
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColTimestamp, Qt::Horizontal, Qt::ToolTipRole).toString(), "Timestamp (ms)");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColDirection, Qt::Horizontal, Qt::ToolTipRole).toString(), "Direction (TX / RX / SYS)");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColLength, Qt::Horizontal, Qt::ToolTipRole).toString(), "Length (bytes)");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColPayload, Qt::Horizontal, Qt::ToolTipRole).toString(), "Message HEX / Summary");

    model.setCompactHeaders(false);
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColTimestamp, Qt::Horizontal).toString(), "Timestamp (ms)");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColDirection, Qt::Horizontal).toString(), "Direction");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColLength, Qt::Horizontal).toString(), "Length");
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColPayload, Qt::Horizontal).toString(), "Message HEX / Summary");
}

TEST(TelemetryTableModelTest, AppendAndReadData) {
    TelemetryTableModel model;

    TelemetryRowView row1;
    row1.rowId = model.nextRowId();
    row1.event.direction = TrafficDirection::Tx;
    row1.event.payload = QByteArray("\x01\x03\x00\x00\x00\x02", 6);
    row1.statusText = "-";
    row1.statusColor = QColor(108, 117, 125);

    TelemetryRowView row2;
    row2.rowId = model.nextRowId();
    row2.event.direction = TrafficDirection::Rx;
    row2.event.payload = QByteArray("\x01\x03\x04\x00\x01\x00\x02", 7);
    row2.statusText = "Success";
    row2.statusColor = QColor(25, 135, 84);

    TelemetryRowView row3;
    row3.rowId = model.nextRowId();
    row3.event.direction = TrafficDirection::None;
    row3.event.summary = "Connected";
    row3.statusText = "Info";
    row3.statusColor = QColor(13, 110, 253);

    model.appendRows({row1, row2, row3});
    EXPECT_EQ(model.rowCount(), 3);

    // Row 0 (TX)
    QModelIndex idx0Dir = model.index(0, TelemetryTableModel::ColDirection);
    EXPECT_EQ(model.data(idx0Dir, Qt::DisplayRole).toString(), "TX");
    QModelIndex idx0Len = model.index(0, TelemetryTableModel::ColLength);
    EXPECT_EQ(model.data(idx0Len, Qt::DisplayRole).toString(), "6");
    QModelIndex idx0Pay = model.index(0, TelemetryTableModel::ColPayload);
    EXPECT_EQ(model.data(idx0Pay, Qt::DisplayRole).toString(), "01 03 00 00 00 02");

    // Row 1 (RX)
    QModelIndex idx1Dir = model.index(1, TelemetryTableModel::ColDirection);
    EXPECT_EQ(model.data(idx1Dir, Qt::DisplayRole).toString(), "RX");
    QModelIndex idx1Stat = model.index(1, TelemetryTableModel::ColStatus);
    EXPECT_EQ(model.data(idx1Stat, Qt::DisplayRole).toString(), "Success");

    // Row 2 (SYS)
    QModelIndex idx2Dir = model.index(2, TelemetryTableModel::ColDirection);
    EXPECT_EQ(model.data(idx2Dir, Qt::DisplayRole).toString(), "SYS");
    QModelIndex idx2Len = model.index(2, TelemetryTableModel::ColLength);
    EXPECT_EQ(model.data(idx2Len, Qt::DisplayRole).toString(), "-");
    QModelIndex idx2Pay = model.index(2, TelemetryTableModel::ColPayload);
    EXPECT_EQ(model.data(idx2Pay, Qt::DisplayRole).toString(), "Connected");

    // Query by pointer & ID
    const TelemetryRowView* pRow1 = model.rowAt(0);
    ASSERT_NE(pRow1, nullptr);
    EXPECT_EQ(pRow1->rowId, row1.rowId);
    EXPECT_EQ(model.findRowById(row2.rowId), 1);
    EXPECT_EQ(model.findRowById(99999), -1);
}

TEST(TelemetryTableModelTest, RingBufferEviction) {
    TelemetryTableModel model;
    model.setMaxRows(5);

    QList<TelemetryRowView> batch1;
    for (int i = 0; i < 3; ++i) {
        TelemetryRowView r;
        r.rowId = model.nextRowId();
        r.event.summary = QString("Row %1").arg(r.rowId);
        batch1.append(r);
    }
    model.appendRows(batch1);
    EXPECT_EQ(model.rowCount(), 3);

    QList<TelemetryRowView> batch2;
    for (int i = 0; i < 4; ++i) {
        TelemetryRowView r;
        r.rowId = model.nextRowId();
        r.event.summary = QString("Row %1").arg(r.rowId);
        batch2.append(r);
    }
    model.appendRows(batch2);
    // 3 + 4 = 7, max = 5 -> oldest 2 dropped (rowId 1 and 2), keeping 3, 4, 5, 6, 7
    EXPECT_EQ(model.rowCount(), 5);
    EXPECT_EQ(model.findRowById(1), -1);
    EXPECT_EQ(model.findRowById(2), -1);
    EXPECT_EQ(model.findRowById(3), 0);
    EXPECT_EQ(model.findRowById(7), 4);
}

TEST(TelemetryTableModelTest, ClearModel) {
    TelemetryTableModel model;
    TelemetryRowView r;
    r.rowId = model.nextRowId();
    model.appendRows({r});
    EXPECT_EQ(model.rowCount(), 1);

    model.clear();
    EXPECT_EQ(model.rowCount(), 0);
}

TEST(TelemetryTableModelTest, AsciiProtocol_FormatsWireTextAndLocalTimestamp) {
    TelemetryTableModel model;
    model.setProtocolType(::modbus::parser::ProtocolType::Ascii);
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColPayload, Qt::Horizontal).toString(),
              QStringLiteral("ASCII / Summary"));
    EXPECT_EQ(model.headerData(TelemetryTableModel::ColPayload, Qt::Horizontal, Qt::ToolTipRole).toString(),
              QStringLiteral("Message ASCII / Summary"));

    TelemetryRowView row;
    row.rowId = model.nextRowId();
    row.event.timestamp = QDateTime::fromString(QStringLiteral("2026-11-29T08:00:00.123Z"), Qt::ISODateWithMs);
    row.event.direction = TrafficDirection::Tx;
    row.event.payload = QByteArrayLiteral(":01030000000AF2\r\n");
    deriveRowStatus(row);

    model.appendRows({row});
    EXPECT_EQ(model.data(model.index(0, TelemetryTableModel::ColPayload), Qt::DisplayRole).toString(),
              QStringLiteral(":01030000000AF2"));
    EXPECT_EQ(model.data(model.index(0, TelemetryTableModel::ColTimestamp), Qt::DisplayRole).toString(),
              row.event.timestamp.toLocalTime().toString(QStringLiteral("hh:mm:ss.zzz")));
}

TEST(TelemetryTableModelTest, DarkMode_AdaptsDirectionAndDerivedStatusColors) {
    TelemetryTableModel model;

    TelemetryRowView txRow;
    txRow.rowId = model.nextRowId();
    txRow.event.direction = TrafficDirection::Tx;
    txRow.event.payload = QByteArray::fromHex("010300000002");
    deriveRowStatus(txRow);

    TelemetryRowView sysErrRow;
    sysErrRow.rowId = model.nextRowId();
    sysErrRow.event.direction = TrafficDirection::None;
    sysErrRow.event.level = TrafficEventLevel::Error;
    sysErrRow.event.summary = QStringLiteral("Timeout");
    deriveRowStatus(sysErrRow);

    TelemetryRowView customRow;
    customRow.rowId = model.nextRowId();
    customRow.event.direction = TrafficDirection::None;
    customRow.statusText = QStringLiteral("Custom");
    customRow.statusColor = QColor(12, 34, 56);

    model.appendRows({txRow, sysErrRow, customRow});
    EXPECT_FALSE(model.isDarkMode());
    EXPECT_EQ(model.data(model.index(0, TelemetryTableModel::ColDirection), Qt::ForegroundRole).value<QColor>(),
              QColor(13, 110, 253));

    model.setDarkMode(true);
    EXPECT_TRUE(model.isDarkMode());
    EXPECT_EQ(model.data(model.index(0, TelemetryTableModel::ColDirection), Qt::ForegroundRole).value<QColor>(),
              QColor(0x58, 0xA6, 0xFF));
    EXPECT_EQ(model.data(model.index(1, TelemetryTableModel::ColStatus), Qt::ForegroundRole).value<QColor>(),
              QColor(0xF2, 0x8B, 0x82));
    // Custom status rows keep caller-provided color
    EXPECT_EQ(model.data(model.index(2, TelemetryTableModel::ColStatus), Qt::ForegroundRole).value<QColor>(),
              QColor(12, 34, 56));
}

TEST(TelemetryTableModelTest, BuildCsvLinesAndJsonBytes_SerializeAuthoritativeRows) {
    TelemetryTableModel model;
    model.setProtocolType(::modbus::parser::ProtocolType::Ascii);

    TelemetryRowView row;
    row.rowId = model.nextRowId();
    row.event.timestamp = QDateTime::fromString(QStringLiteral("2026-11-29T08:00:00.123Z"), Qt::ISODateWithMs);
    row.event.direction = TrafficDirection::Tx;
    row.event.payload = QByteArrayLiteral(":01030000000AF2\r\n");
    deriveRowStatus(row);
    model.appendRows({row});

    const QStringList csv = model.buildCsvLines();
    ASSERT_EQ(csv.size(), 2);
    EXPECT_EQ(csv.at(0), QStringLiteral("RowId,Timestamp,Direction,Length,PayloadHex,Status"));
    EXPECT_TRUE(csv.at(1).contains(QStringLiteral(",TX,")));
    EXPECT_TRUE(csv.at(1).contains(QStringLiteral(":01030000000AF2")));

    const QByteArray json = model.buildJsonBytes();
    EXPECT_TRUE(json.contains("\"direction\": \"TX\""));
    EXPECT_TRUE(json.contains("\"payloadAscii\": \":01030000000AF2\""));
}

