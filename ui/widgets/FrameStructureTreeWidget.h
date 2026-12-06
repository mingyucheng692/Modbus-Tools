// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QTreeWidget>
#include "analyzer/FrameProjection.h"

namespace ui::widgets {

/**
 * Role: Pure display tree widget rendering protocol frame dissection nodes.
 * Thread-safety: Single-threaded (GUI thread only).
 * Ownership: Owned by QObject parent hierarchy.
 */
class FrameStructureTreeWidget : public QTreeWidget {
    Q_OBJECT

public:
    explicit FrameStructureTreeWidget(QWidget* parent = nullptr);
    ~FrameStructureTreeWidget() noexcept override = default;

    void renderTree(const ::modbus::analyzer::StructureNode& rootNode);
    void clearTree();
    void retranslateUi();
};

} // namespace ui::widgets
