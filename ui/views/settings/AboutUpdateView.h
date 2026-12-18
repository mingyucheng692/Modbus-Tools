// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include "application/UpdateCoordinator.h"
#include "update/UpdateChecker.h"

#include <QString>
#include <QWidget>
#include <array>

class QComboBox;
class QEvent;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTextBrowser;
class QVBoxLayout;

namespace ui::views::settings {

class SettingsGroupCard;
class SettingsItemRow;
class SettingsSwitch;

// Role: Passive View for About & Updates secondary settings page (Hero,
//   channel toggles, inline update flow, release notes, and open-source links).
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Standard QWidget parent-child ownership; emits signals for all
//   external actions (no direct browser or OS calls).
class AboutUpdateView final : public QWidget {
    Q_OBJECT

public:
    explicit AboutUpdateView(QWidget* parent = nullptr);

    void setAppVersion(const QString& version);
    void setAutoCheckUpdate(bool enabled);
    void setUpdateChannel(core::update::UpdateChannel channel);
    void setUpdateState(const application::UpdateInlineState& state);
    void retranslateUi();

signals:
    void autoCheckUpdateChanged(bool enabled);
    void updateChannelChanged(core::update::UpdateChannel channel);
    void checkForUpdatesRequested();
    void startSilentUpdateRequested();
    void cancelUpdateRequested();
    void installPreparedUpdateRequested();
    void openExternalUrlRequested(const QString& url);
    void linuxCommandCopyRequested(const QString& command);

protected:
    void changeEvent(QEvent* event) override;

private:
    void setupUi();
    void setupHeroSection(QVBoxLayout* rootLayout);
    void setupUpdatesSection(QVBoxLayout* rootLayout);
    void setupInlineStatusCard(QVBoxLayout* rootLayout);
    void setupReleaseNotesArea(QVBoxLayout* inlineLayout);
    void setupLinuxCommandArea(QVBoxLayout* inlineLayout);
    void setupMoreSection(QVBoxLayout* rootLayout);

    void renderHero();
    void renderUpdateState();
    void renderReleaseNotes(bool showInlineNotes);
    void renderUpdateActions();
    void applyThemeStyles();

    QString appVersion_;
    application::UpdateInlineState updateState_;
    QString renderedReleaseNotes_;
    bool copyFeedbackActive_ = false;

    // Hero
    QLabel* logoLabel_ = nullptr;
    QLabel* heroTitleLabel_ = nullptr;
    QLabel* versionPillLabel_ = nullptr;
    QLabel* licensePillLabel_ = nullptr;
    QLabel* heroDescLabel_ = nullptr;
    QPushButton* checkUpdatesBtn_ = nullptr;

    // Updates card
    QLabel* updatesSectionHeader_ = nullptr;
    SettingsGroupCard* updatesCard_ = nullptr;
    SettingsItemRow* autoCheckRow_ = nullptr;
    SettingsSwitch* autoCheckSwitch_ = nullptr;
    SettingsItemRow* updateChannelRow_ = nullptr;
    QComboBox* updateChannelCombo_ = nullptr;
    SettingsItemRow* lastCheckRow_ = nullptr;

    // Inline status + release notes + actions card
    QFrame* updateInlineCard_ = nullptr;
    QLabel* updateStatusLabel_ = nullptr;
    QProgressBar* updateProgressBar_ = nullptr;
    QWidget* releaseNotesArea_ = nullptr;
    QLabel* releaseNotesHeaderLabel_ = nullptr;
    QTextBrowser* releaseNotesBrowser_ = nullptr;
    QPushButton* updateNowBtn_ = nullptr;
    QPushButton* installRestartBtn_ = nullptr;
    QPushButton* cancelUpdateBtn_ = nullptr;
    QPushButton* openDownloadBtn_ = nullptr;

    QWidget* linuxCommandArea_ = nullptr;
    QLabel* linuxHintLabel_ = nullptr;
    QPlainTextEdit* linuxCommandEdit_ = nullptr;
    QLabel* linuxShaLabel_ = nullptr;
    QPushButton* copyCommandBtn_ = nullptr;

    // More card
    QLabel* moreSectionHeader_ = nullptr;
    SettingsGroupCard* moreCard_ = nullptr;
    std::array<SettingsItemRow*, 5> moreRows_{};
};

} // namespace ui::views::settings
