// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QWidget>
#include <QList>

class QCheckBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QEvent;
class QVBoxLayout;

namespace ui::widgets {

// Role: Displays connected TCP server clients and exposes server-side client actions.
// Thread-safety: Single-threaded (bound to GUI thread).
// Ownership: Owned by QObject parent hierarchy.
class ServerClientPanel : public QWidget {
    Q_OBJECT

public:
    explicit ServerClientPanel(QWidget* parent = nullptr);

    void addOrUpdateClient(int clientId, const QString& peerInfo);
    [[nodiscard]] bool removeClient(int clientId);
    void clearClients();

    [[nodiscard]] QList<int> selectedClientIds() const;
    [[nodiscard]] QList<int> allClientIds() const;
    [[nodiscard]] bool broadcastEnabled() const;
    [[nodiscard]] bool hasClients() const;
    [[nodiscard]] bool hasTargetClients() const;

signals:
    void targetSelectionChanged(bool hasTargets, bool broadcastEnabled);
    void disconnectClientsRequested(const QList<int>& clientIds);
    void disconnectAllClientsRequested();

private slots:
    void onSelectionChanged();
    void onBroadcastToggled(bool checked);
    void onDisconnectSelectedClicked();
    void onDisconnectAllClicked();

private:
    void setupUi();
    void setupActionButtons(QVBoxLayout* mainLayout);
    void retranslateUi();
    void refreshSummary();
    void updateActionState();
    void applyThemeStyles();
    void updateItemText(QListWidgetItem* item) const;
    [[nodiscard]] QListWidgetItem* findClientItem(int clientId) const;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void changeEvent(QEvent* event) override;

    QLabel* summaryLabel_ = nullptr;
    QCheckBox* broadcastCheck_ = nullptr;
    QListWidget* clientList_ = nullptr;
    QLabel* emptyStateLabel_ = nullptr;
    QPushButton* disconnectSelectedButton_ = nullptr;
    QPushButton* disconnectAllButton_ = nullptr;
};

} // namespace ui::widgets
