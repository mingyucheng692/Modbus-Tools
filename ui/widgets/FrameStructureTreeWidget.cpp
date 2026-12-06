// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "FrameStructureTreeWidget.h"
#include <QTreeWidgetItem>

namespace ui::widgets {

namespace {

void appendChildren(QTreeWidgetItem* parentItem, const QVector<::modbus::analyzer::StructureNode>& children) {
    for (const auto& child : children) {
        auto* childItem = new QTreeWidgetItem(parentItem);
        childItem->setText(0, child.field);
        childItem->setText(1, child.value);
        childItem->setText(2, child.description);
        if (!child.children.isEmpty()) {
            appendChildren(childItem, child.children);
        }
    }
}

} // namespace

FrameStructureTreeWidget::FrameStructureTreeWidget(QWidget* parent)
    : QTreeWidget(parent) {
    setColumnCount(3);
    retranslateUi();
    setColumnWidth(0, 200);
    setColumnWidth(1, 150);
}

void FrameStructureTreeWidget::renderTree(const ::modbus::analyzer::StructureNode& rootNode) {
    clear();
    if (rootNode.field.isEmpty() && rootNode.value.isEmpty() && rootNode.children.isEmpty()) {
        return;
    }

    auto* rootItem = new QTreeWidgetItem(this);
    rootItem->setText(0, rootNode.field);
    rootItem->setText(1, rootNode.value);
    rootItem->setText(2, rootNode.description);
    appendChildren(rootItem, rootNode.children);
    expandAll();
}

void FrameStructureTreeWidget::clearTree() {
    clear();
}

void FrameStructureTreeWidget::retranslateUi() {
    setHeaderLabels({tr("Field"), tr("Value"), tr("Description")});
}

} // namespace ui::widgets
