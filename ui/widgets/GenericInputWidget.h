// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QList>
#include <QString>
#include <QWidget>

class QButtonGroup;
class QComboBox;
class QEvent;
class QGridLayout;
class QLabel;
class QMenu;
class QPushButton;
class QResizeEvent;
class QShortcut;
class QSpinBox;
class QTextEdit;
class QVBoxLayout;

namespace infra::config {
class ISettingsService;
}

namespace ui::widgets {

class GenericInputWidget : public QWidget {
    Q_OBJECT

public:
    struct HistoryEntry {
        QString text;
        bool isHex = true;
        int lineEnding = 0;
        int encoding = 0;
    };

    explicit GenericInputWidget(infra::config::ISettingsService* settingsService, QWidget* parent = nullptr);
    ~GenericInputWidget() override;

    void setSettingsGroup(const QString& group);
    [[nodiscard]] QByteArray getData() const;
    [[nodiscard]] bool tryBuildPayload(QByteArray* out, QString* errorOut = nullptr) const;
    void setSendControlsEnabled(bool enabled, const QString& disabledTooltip = {});
    void setAutoSendEnabled(bool enabled);
    [[nodiscard]] bool isAutoSendEnabled() const;
    void fillPayload(const QByteArray& data, bool asHex);

signals:
    void sendRequested(const QByteArray& data);
    void autoSendToggled(bool checked, int intervalMs);
    void autoSendIntervalChanged(int intervalMs);
    void validationFailed(const QString& reason);

private slots:
    void onSendClicked();
    void onAutoSendToggled(bool checked);
    void onFormatClicked();
    void onModeToggled(int id);
    void onStopAutoSendTriggered();

private:
    void setupUi();
    void setupControlBar(QVBoxLayout* mainLayout);
    void applyControlLayout(bool twoRow);
    void updateControlLayout(int availableWidth);
    void setupConnections();
    void applyThemeStyles();
    void updateFormatControlState();
    void updateSendButtonState();
    void updateStatusHint();
    void rebuildHistoryMenu();
    void applyHistoryEntry(const HistoryEntry& entry);
    void loadSettings();
    void saveSettings();
    void retranslateUi();
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

    void addToHistory(const HistoryEntry& entry);
    void saveHistory();
    void loadHistory();

    QTextEdit* inputEdit_ = nullptr;
    QButtonGroup* formatGroup_ = nullptr;
    QPushButton* hexBtn_ = nullptr;
    QPushButton* asciiBtn_ = nullptr;
    QPushButton* formatBtn_ = nullptr;
    QComboBox* lineEndingCombo_ = nullptr;
    QComboBox* encodingCombo_ = nullptr;
    QPushButton* autoSendBtn_ = nullptr;
    QSpinBox* intervalSpin_ = nullptr;
    QPushButton* historyBtn_ = nullptr;
    QMenu* historyMenu_ = nullptr;
    QLabel* statusHintLabel_ = nullptr;
    QPushButton* clearBtn_ = nullptr;
    QPushButton* sendBtn_ = nullptr;
    QGridLayout* controlGrid_ = nullptr;
    QWidget* controlLeft_ = nullptr;
    QWidget* controlRight_ = nullptr;
    bool controlTwoRow_ = false;
    QShortcut* stopShortcut_ = nullptr;

    QList<HistoryEntry> historyEntries_;
    QString lastValidationError_;
    bool hasInputError_ = false;
    bool sendControlsEnabled_ = true;
    bool autoSendRunning_ = false;
    QString disabledTooltip_;
    QString settingsGroup_;
    infra::config::ISettingsService* settingsService_ = nullptr;
};

} // namespace ui::widgets
