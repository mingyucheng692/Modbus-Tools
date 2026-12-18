// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QDialog>
#include <QString>
#include <optional>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QPushButton;
class QVBoxLayout;

namespace ui::widgets {

// Role: Displays license/risk disclaimer on first launch or read-only review with local language preview.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Standard QWidget parent-child ownership; owns child controls.
class DisclaimerDialog : public QDialog {
    Q_OBJECT

public:
    enum class Mode {
        FirstLaunch,
        // Transitional until Stage 3C replaces modal review with embedded Settings subpage.
        ReadOnlyReview
    };

    explicit DisclaimerDialog(QWidget* parent = nullptr, Mode mode = Mode::FirstLaunch);

    [[nodiscard]] static QString disclaimerTitleText();
    [[nodiscard]] static QString disclaimerBodyText();
    [[nodiscard]] static QString learnMoreText();
    [[nodiscard]] static QString repositoryUrl();

    void applyLanguage(const QString& lang);
    [[nodiscard]] const QString& currentLanguage() const noexcept { return currentLang_; }
    [[nodiscard]] std::optional<QString> chosenLocale() const;

protected:
    void changeEvent(QEvent* event) override;

private:
    void setupUi();
    void setupLanguageRow(QVBoxLayout* layout);
    void setupActionArea(QVBoxLayout* layout);
    void updateLanguageIcon();

    Mode mode_ = Mode::FirstLaunch;
    QLabel* titleLabel_ = nullptr;
    QLabel* languageIconLabel_ = nullptr;
    QLabel* languageLabel_ = nullptr;
    QComboBox* languageCombo_ = nullptr;
    QFrame* separatorLine_ = nullptr;
    QLabel* contentLabel_ = nullptr;
    QPushButton* detailButton_ = nullptr;
    QCheckBox* acknowledgeCheckBox_ = nullptr;
    QPushButton* acceptButton_ = nullptr;
    QPushButton* exitButton_ = nullptr;
    QPushButton* closeButton_ = nullptr;
    QString currentLang_;
    bool languageChangedByUser_ = false;
};

} // namespace ui::widgets
