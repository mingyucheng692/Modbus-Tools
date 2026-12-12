// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "FrameDecodedTableView.h"
#include "common/ThemeUi.h"
#include "widgets/RegisterTypeDelegate.h"
#include "analyzer/AnalyzerCommon.h"
#include "analyzer/AnalyzerExporter.h"
#include "analyzer/FrameProjection.h"

#include <QHeaderView>
#include <QMenu>
#include <QAction>
#include <QKeyEvent>
#include <QEvent>
#include <QApplication>
#include <QFileDialog>
#include <QMessageBox>
#include <QDateTime>
#include <QItemSelectionModel>
#include <QSignalBlocker>
#include <algorithm>
#include <cmath>

using namespace ::modbus::parser;
using namespace ::modbus::analyzer;

namespace ui::widgets {

FrameDecodedTableView::FrameDecodedTableView(QWidget* parent)
    : QTableWidget(parent)
{
    setupTable();
}

void FrameDecodedTableView::setupTable()
{
    setColumnCount(8);
    retranslateUi();

    setItemDelegateForColumn(4, new RegisterTypeDelegate(this));
    horizontalHeader()->setStretchLastSection(true);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setContextMenuPolicy(Qt::CustomContextMenu);

    connect(this, &QTableWidget::customContextMenuRequested,
            this, &FrameDecodedTableView::onTableContextMenuRequested);
    connect(this, &QTableWidget::itemChanged,
            this, &FrameDecodedTableView::onItemChanged);

    if (selectionModel()) {
        connect(selectionModel(), &QItemSelectionModel::selectionChanged,
                this, &FrameDecodedTableView::onSelectionChanged);
    }
}

void FrameDecodedTableView::retranslateUi()
{
    setHorizontalHeaderLabels({
        tr("Address"),
        tr("Hex"),
        tr("Decimal"),
        tr("Binary"),
        tr("Type"),
        tr("Scale"),
        tr("Value"),
        tr("Description")
    });

    if (currentResult_.isValid) {
        renderData(currentResult_, renderedGlobalType_, registerOrder_, addressBase_);
    }
}

void FrameDecodedTableView::setMetadataMap(const QMap<uint16_t, DataMetadata>& meta)
{
    metadataByAddress_ = meta;
    notifyStateChanged();
}

bool FrameDecodedTableView::hasCustomTypes() const
{
    for (auto it = metadataByAddress_.cbegin(); it != metadataByAddress_.cend(); ++it) {
        if (it.value().customType.has_value()) {
            return true;
        }
    }
    return false;
}

int FrameDecodedTableView::selectedRowCount() const
{
    return selectionModel() ? selectionModel()->selectedRows().size() : 0;
}

void FrameDecodedTableView::notifyStateChanged()
{
    emit selectionOrCustomTypeStateChanged(selectedRowCount(), hasCustomTypes());
}

uint16_t FrameDecodedTableView::rowAddress(int row) const
{
    if (row < 0 || row >= rowCount()) return 0;
    const QTableWidgetItem* addrItem = item(row, 0);
    if (!addrItem) return 0;
    const QVariant data = addrItem->data(Qt::UserRole);
    return data.isValid() ? static_cast<uint16_t>(data.toUInt()) : 0;
}

QVector<int> FrameDecodedTableView::getSelectedPrimaryRowsSorted() const
{
    if (!selectionModel()) return {};
    const auto selectedIndexes = selectionModel()->selectedRows();
    QVector<int> rows;
    rows.reserve(selectedIndexes.size());
    for (const auto& idx : selectedIndexes) {
        rows.append(idx.row());
    }
    std::sort(rows.begin(), rows.end());
    return rows;
}

QVector<uint16_t> FrameDecodedTableView::collectRowAddresses() const
{
    QVector<uint16_t> addrs;
    addrs.reserve(rowCount());
    for (int r = 0; r < rowCount(); ++r) {
        addrs.append(rowAddress(r));
    }
    return addrs;
}

QVector<bool> FrameDecodedTableView::collectEditableFlags() const
{
    QVector<bool> editable;
    editable.reserve(rowCount());
    for (int r = 0; r < rowCount(); ++r) {
        const auto* typeItem = item(r, 4);
        editable.append(typeItem && (typeItem->flags() & Qt::ItemIsEditable));
    }
    return editable;
}

void FrameDecodedTableView::restoreRowSelection(const QVector<int>& rows)
{
    if (!selectionModel()) return;
    QItemSelection selection;
    for (int r : rows) {
        if (r < rowCount()) {
            selection.select(model()->index(r, 0), model()->index(r, columnCount() - 1));
        }
    }
    selectionModel()->select(selection, QItemSelectionModel::ClearAndSelect);
}

void FrameDecodedTableView::applyRowThemeColors(int rowIndex)
{
    auto* typeItem = item(rowIndex, 4);
    auto* scaleItem = item(rowIndex, 5);
    if (!typeItem || !scaleItem) return;

    const QColor mutedColor = ui::common::theme_ui::mutedTextColor(palette());
    const QColor highlightColor = ui::common::theme_ui::infoTextColor(palette());
    if (!(typeItem->flags() & Qt::ItemIsEditable)) {
        for (int c = 4; c <= 7; ++c) {
            if (auto* cell = item(rowIndex, c)) {
                cell->setForeground(mutedColor);
            }
        }
        return;
    }

    const QColor softBg(highlightColor.red(), highlightColor.green(), highlightColor.blue(), 24);
    auto styleCell = [&highlightColor, &softBg](QTableWidgetItem* cell, bool emphasized) {
        QFont f = cell->font();
        f.setBold(emphasized);
        cell->setFont(f);
        cell->setData(Qt::ForegroundRole, emphasized ? QVariant(highlightColor) : QVariant());
        cell->setData(Qt::BackgroundRole, emphasized ? QVariant(softBg) : QVariant());
    };
    styleCell(typeItem, typeItem->data(Qt::UserRole + 2).toBool());
    styleCell(scaleItem, scaleItem->data(Qt::UserRole + 2).toBool());
}

void FrameDecodedTableView::renderProjectedRow(int rowIndex, const DecodedRegisterRow& row)
{
    auto makeReadOnly = [](const QString& text) {
        auto* cell = new QTableWidgetItem(text);
        cell->setFlags(cell->flags() & ~Qt::ItemIsEditable);
        return cell;
    };

    auto* addrItem = makeReadOnly(row.displayAddress);
    addrItem->setData(Qt::UserRole, row.address);
    auto* hexItem = makeReadOnly(row.hexText);
    auto* decItem = makeReadOnly(row.decimalText);
    auto* valItem = makeReadOnly(row.valueText);
    auto* typeItem = new QTableWidgetItem(row.typeText);
    auto* scaleItem = new QTableWidgetItem(row.scaleText);
    auto* descItem = new QTableWidgetItem(row.descriptionText);

    if (row.isSubordinate) {
        typeItem->setFlags(addrItem->flags());
        scaleItem->setFlags(addrItem->flags());
    } else {
        typeItem->setData(Qt::UserRole + 1, row.defaultTypeText);
        typeItem->setData(Qt::UserRole, row.typeUserRole);
        typeItem->setData(Qt::UserRole + 2, row.hasCustomType);
        scaleItem->setData(Qt::UserRole + 2, row.hasCustomScale);
        if (!row.tooltipText.isEmpty()) {
            for (auto* tipCell : {hexItem, decItem, valItem, descItem}) {
                tipCell->setToolTip(row.tooltipText);
            }
        }
    }

    const QList<QTableWidgetItem*> cells{addrItem, hexItem, decItem, makeReadOnly(row.binaryText),
                                         typeItem, scaleItem, valItem, descItem};
    for (int col = 0; col < cells.size(); ++col) {
        setItem(rowIndex, col, cells[col]);
    }
    applyRowThemeColors(rowIndex);
}

void FrameDecodedTableView::renderData(const ParseResult& result,
                                       RegisterDataType globalType,
                                       ::modbus::base::RegisterOrder order,
                                       ::modbus::address::AddressBase addressBase)
{
    currentResult_ = result;
    renderedGlobalType_ = globalType;
    registerOrder_ = order;
    addressBase_ = addressBase;

    isUpdatingTable_ = true;
    setRowCount(0);

    const QVector<DecodedRegisterRow> rows =
        buildDecodedRegisterRows(result, renderedGlobalType_, registerOrder_, addressBase_, metadataByAddress_);
    if (rows.isEmpty()) {
        isUpdatingTable_ = false;
        notifyStateChanged();
        return;
    }

    setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        renderProjectedRow(i, rows[i]);
    }

    isUpdatingTable_ = false;
    notifyStateChanged();
}

void FrameDecodedTableView::clearTable()
{
    currentResult_ = {};
    setRowCount(0);
    notifyStateChanged();
}

void FrameDecodedTableView::onItemChanged(QTableWidgetItem* itemChanged)
{
    if (isUpdatingTable_ || !itemChanged) return;
    const int col = itemChanged->column();
    if (col != 4 && col != 5 && col != 7) return;

    const uint16_t address = rowAddress(itemChanged->row());

    if (col == 4) {
        const QVariant typeVal = itemChanged->data(Qt::UserRole);
        const std::optional<RegisterDataType> newType =
            (typeVal.isValid() && typeVal.toInt() >= 0)
                ? std::optional<RegisterDataType>(static_cast<RegisterDataType>(typeVal.toInt()))
                : std::nullopt;
        if (!wouldChangeMetadataType(metadataByAddress_, address, newType)) {
            return;
        }
        metadataByAddress_ = setMetadataType(std::move(metadataByAddress_), address, newType);
        if (currentResult_.isValid) {
            renderData(currentResult_, renderedGlobalType_, registerOrder_, addressBase_);
        }
        emit metadataChanged();
        notifyStateChanged();
        return;
    } else if (col == 5) {
        bool ok = false;
        const double parsedScale = itemChanged->text().toDouble(&ok);
        if (!ok || !std::isfinite(parsedScale) || std::fpclassify(parsedScale) == FP_ZERO) {
            QSignalBlocker blocker(this);
            itemChanged->setText(QString::number(metadataByAddress_.value(address).scale, 'g', 12));
            return;
        }
        metadataByAddress_ = setMetadataScale(std::move(metadataByAddress_), address, parsedScale);
        if (currentResult_.isValid) {
            renderData(currentResult_, renderedGlobalType_, registerOrder_, addressBase_);
        }
        emit metadataChanged();
        return;
    } else if (col == 7) {
        metadataByAddress_ = setMetadataDescription(std::move(metadataByAddress_), address, itemChanged->text());
        // Preserve behavior: description edits do not trigger table re-render or notifyStateChanged().
        emit metadataChanged();
    }
}

void FrameDecodedTableView::resetSelectedToDefault()
{
    const QVector<int> selectedRows = getSelectedPrimaryRowsSorted();
    if (selectedRows.isEmpty()) return;

    metadataByAddress_ = resetSelectedRegisterTypes(
        std::move(metadataByAddress_), collectRowAddresses(), selectedRows, collectEditableFlags());

    if (currentResult_.isValid) {
        renderData(currentResult_, renderedGlobalType_, registerOrder_, addressBase_);
        restoreRowSelection(selectedRows);
    }
    emit metadataChanged();
    notifyStateChanged();
}

void FrameDecodedTableView::resetAllToDefault()
{
    metadataByAddress_ = resetAllRegisterTypes(std::move(metadataByAddress_));
    if (currentResult_.isValid) {
        renderData(currentResult_, renderedGlobalType_, registerOrder_, addressBase_);
    }
    emit metadataChanged();
    notifyStateChanged();
}

void FrameDecodedTableView::batchSetSelectedType(RegisterDataType targetType)
{
    const QVector<int> selectedRows = getSelectedPrimaryRowsSorted();
    if (selectedRows.isEmpty()) return;

    metadataByAddress_ = applyBatchRegisterType(
        std::move(metadataByAddress_), collectRowAddresses(), selectedRows, targetType);

    if (currentResult_.isValid) {
        renderData(currentResult_, renderedGlobalType_, registerOrder_, addressBase_);
        restoreRowSelection(selectedRows);
    }
    emit metadataChanged();
    notifyStateChanged();
}

void FrameDecodedTableView::onSelectionChanged()
{
    notifyStateChanged();
}

void FrameDecodedTableView::onTableContextMenuRequested(const QPoint& pos)
{
    if (rowCount() == 0) return;

    const auto selectedRows = getSelectedPrimaryRowsSorted();
    const int count = selectedRows.size();
    const bool hasCustom = hasCustomTypes();

    QMenu menu(this);

    auto* resetSelectedAction = menu.addAction(
        count > 0 ? tr("Reset Selected Type to Default (%1)\tDelete").arg(count)
                  : tr("Reset Selected Type to Default\tDelete"));
    resetSelectedAction->setEnabled(count > 0);
    connect(resetSelectedAction, &QAction::triggered, this, &FrameDecodedTableView::resetSelectedToDefault);

    menu.addSeparator();

    auto* batchMenu = menu.addMenu(tr("Batch Set Selected Type to..."));
    batchMenu->setEnabled(count > 0);

    auto addBatchTypeAction = [this, batchMenu](const QString& text, RegisterDataType type) {
        auto* action = batchMenu->addAction(text);
        connect(action, &QAction::triggered, this, [this, type]() {
            batchSetSelectedType(type);
        });
    };

    addBatchTypeAction(tr("UInt16 (1 Reg)"), RegisterDataType::UInt16);
    addBatchTypeAction(tr("Int16 (1 Reg)"), RegisterDataType::Int16);
    addBatchTypeAction(tr("Float32 (Real, 2 Regs)"), RegisterDataType::Float32);
    addBatchTypeAction(tr("Int32 (DInt, 2 Regs)"), RegisterDataType::Int32);
    addBatchTypeAction(tr("UInt32 (UDInt, 2 Regs)"), RegisterDataType::UInt32);
    addBatchTypeAction(tr("Float64 (Double, 4 Regs)"), RegisterDataType::Float64);

    menu.addSeparator();

    auto* resetAllAction = menu.addAction(tr("Reset All Custom Types to Default"));
    resetAllAction->setEnabled(hasCustom);
    connect(resetAllAction, &QAction::triggered, this, &FrameDecodedTableView::resetAllToDefault);

    menu.exec(mapToGlobal(pos));
}

void FrameDecodedTableView::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        QWidget* fw = QApplication::focusWidget();
        if (fw && fw != this && fw != viewport()) {
            QTableWidget::keyPressEvent(event);
            return;
        }
        if (selectionModel() && !selectionModel()->selectedRows().isEmpty()) {
            resetSelectedToDefault();
            event->accept();
            return;
        }
    }
    QTableWidget::keyPressEvent(event);
}

void FrameDecodedTableView::changeEvent(QEvent* event)
{
    if (event && event->type() == QEvent::PaletteChange && currentResult_.isValid) {
        const bool prevUpdating = isUpdatingTable_;
        isUpdatingTable_ = true;
        for (int r = 0; r < rowCount(); ++r) {
            applyRowThemeColors(r);
        }
        isUpdatingTable_ = prevUpdating;
    }
    QTableWidget::changeEvent(event);
}

bool FrameDecodedTableView::exportCsvToFile(const QString& filePath, QString* error) const
{
    const QVector<DecodedRegisterRow> projected =
        buildDecodedRegisterRows(currentResult_, renderedGlobalType_, registerOrder_, addressBase_, metadataByAddress_);
    if (!currentResult_.isValid || projected.isEmpty()) {
        if (error) {
            *error = tr("There is no data to export.");
        }
        return false;
    }

    QStringList headers;
    headers.reserve(columnCount());
    for (int c = 0; c < columnCount(); ++c) {
        const auto* headerItem = horizontalHeaderItem(c);
        headers << (headerItem ? headerItem->text() : QString());
    }

    QVector<QStringList> cellRows;
    cellRows.reserve(projected.size());
    for (const DecodedRegisterRow& r : projected) {
        cellRows.append({r.displayAddress, r.hexText, r.decimalText, r.binaryText,
                         r.typeText, r.scaleText, r.valueText, r.descriptionText});
    }

    const QStringList lines = buildDecodedCsvLines(headers, cellRows);
    return exporter::writeCsvFile(filePath, lines, error);
}

void FrameDecodedTableView::exportCsv()
{
    if (!currentResult_.isValid || rowCount() == 0) {
        QMessageBox::information(this, tr("No Data"), tr("There is no data to export."));
        return;
    }

    const QString filePath = QFileDialog::getSaveFileName(this, tr("Export CSV"),
        QStringLiteral("analysis_%1.csv").arg(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd_HHmmss'Z'"))),
        tr("CSV Files (*.csv)"));
    if (filePath.isEmpty()) return;

    QString error;
    if (!exportCsvToFile(filePath, &error)) {
        QMessageBox::warning(this, tr("Export Failed"), error);
    }
}

} // namespace ui::widgets
