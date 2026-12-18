// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "DisclaimerDialog.h"

#include "Config.h"
#include "application/LanguageCoordinator.h"
#include "common/AppIcons.h"
#include "common/ThemeUi.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTranslator>
#include <QUrl>
#include <QVBoxLayout>

namespace ui::widgets {

namespace {
constexpr char kDisclaimerContext[] = "ui::widgets::DisclaimerDialog";
constexpr char kDisclaimerTitleSource[] = QT_TRANSLATE_NOOP("ui::widgets::DisclaimerDialog", "Disclaimer");
constexpr char kLanguageLabelSource[] = QT_TRANSLATE_NOOP("ui::widgets::DisclaimerDialog", "Language:");
constexpr char kDisclaimerBodySource[] = QT_TRANSLATE_NOOP(
    "ui::widgets::DisclaimerDialog",
    "This tool is provided \"AS IS\" for testing and analysis only.\n\n"
    "Improper operations may cause equipment damage or data loss.\n\n"
    "You are solely responsible for all operations.");
constexpr char kLearnMoreSource[] = QT_TRANSLATE_NOOP("ui::widgets::DisclaimerDialog", "Learn more");
constexpr char kAcknowledgeSource[] = QT_TRANSLATE_NOOP(
    "ui::widgets::DisclaimerDialog",
    "I have read and accept the license terms and operational risks");
constexpr char kAgreeSource[] = QT_TRANSLATE_NOOP("ui::widgets::DisclaimerDialog", "Agree");
constexpr char kExitSource[] = QT_TRANSLATE_NOOP("ui::widgets::DisclaimerDialog", "Exit");
constexpr char kCloseSource[] = QT_TRANSLATE_NOOP("ui::widgets::DisclaimerDialog", "Close");

constexpr char kRepositoryUrl[] = "https://github.com/mingyucheng692/Modbus-Tools";

QString translateWithLocale(const QTranslator& translator, bool useTranslator, const char* sourceText) {
    if (useTranslator) {
        QString translated = translator.translate(kDisclaimerContext, sourceText);
        if (!translated.isEmpty()) {
            return translated;
        }
    }
    return QString::fromUtf8(sourceText);
}
} // namespace

QString DisclaimerDialog::disclaimerTitleText() {
    return QCoreApplication::translate(kDisclaimerContext, kDisclaimerTitleSource);
}

QString DisclaimerDialog::disclaimerBodyText() {
    return QCoreApplication::translate(kDisclaimerContext, kDisclaimerBodySource);
}

QString DisclaimerDialog::learnMoreText() {
    return QCoreApplication::translate(kDisclaimerContext, kLearnMoreSource);
}

QString DisclaimerDialog::repositoryUrl() {
    return QString::fromLatin1(kRepositoryUrl);
}

DisclaimerDialog::DisclaimerDialog(QWidget* parent, Mode mode)
    : QDialog(parent),
      mode_(mode) {
    setupUi();
    applyLanguage(application::LanguageCoordinator::effectiveAppLocale(
        QString::fromLatin1(config::App::kLocaleSystem)));
    if (languageCombo_) {
        languageCombo_->setFocus();
    }
}

std::optional<QString> DisclaimerDialog::chosenLocale() const {
    if (!languageChangedByUser_ || currentLang_.isEmpty()) {
        return std::nullopt;
    }
    return currentLang_;
}

void DisclaimerDialog::setupUi() {
    setMinimumWidth(560);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 18);
    layout->setSpacing(12);

    titleLabel_ = new QLabel(this);
    titleLabel_->setObjectName(QStringLiteral("disclaimerTitleLabel"));
    titleLabel_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    layout->addWidget(titleLabel_);

    setupLanguageRow(layout);

    separatorLine_ = new QFrame(this);
    separatorLine_->setFrameShape(QFrame::HLine);
    separatorLine_->setFrameShadow(QFrame::Sunken);
    layout->addWidget(separatorLine_);

    contentLabel_ = new QLabel(this);
    contentLabel_->setWordWrap(true);
    contentLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    layout->addWidget(contentLabel_);

    detailButton_ = new QPushButton(this);
    detailButton_->setFlat(true);
    detailButton_->setCursor(Qt::PointingHandCursor);
    layout->addWidget(detailButton_, 0, Qt::AlignLeft);

    setupActionArea(layout);

    connect(detailButton_, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl(DisclaimerDialog::repositoryUrl()));
    });
}

void DisclaimerDialog::setupLanguageRow(QVBoxLayout* layout) {
    auto* langRow = new QHBoxLayout();
    languageIconLabel_ = new QLabel(this);
    languageIconLabel_->setObjectName(QStringLiteral("disclaimerLanguageIconLabel"));
    languageIconLabel_->setFixedSize(16, 16);
    langRow->addWidget(languageIconLabel_);

    languageLabel_ = new QLabel(this);
    langRow->addWidget(languageLabel_);
    updateLanguageIcon();

    languageCombo_ = new QComboBox(this);
    languageCombo_->setObjectName(QStringLiteral("disclaimerLanguageCombo"));
    for (const auto& entry : application::LanguageCoordinator::supportedLanguages()) {
        if (entry.code == QLatin1StringView(config::App::kLocaleSystem) || entry.nativeName == nullptr) {
            continue;
        }
        languageCombo_->addItem(QString::fromUtf8(entry.nativeName), QString(entry.code));
    }
    langRow->addWidget(languageCombo_);
    langRow->addStretch(1);
    layout->addLayout(langRow);

    connect(languageCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index < 0) {
            return;
        }
        const QString selected = languageCombo_->itemData(index).toString();
        if (!selected.isEmpty() && selected != currentLang_) {
            languageChangedByUser_ = true;
            applyLanguage(selected);
        }
    });
}

void DisclaimerDialog::setupActionArea(QVBoxLayout* layout) {
    if (mode_ == Mode::FirstLaunch) {
        acknowledgeCheckBox_ = new QCheckBox(this);
        acknowledgeCheckBox_->setObjectName(QStringLiteral("disclaimerAcknowledgeCheckBox"));
        acknowledgeCheckBox_->setChecked(false);
        layout->addWidget(acknowledgeCheckBox_);
    }

    auto* buttonsRow = new QHBoxLayout();
    buttonsRow->addStretch(1);
    if (mode_ == Mode::FirstLaunch) {
        acceptButton_ = new QPushButton(this);
        acceptButton_->setObjectName(QStringLiteral("disclaimerAcceptButton"));
        acceptButton_->setEnabled(false);
        acceptButton_->setAutoDefault(false);
        acceptButton_->setDefault(false);

        exitButton_ = new QPushButton(this);
        exitButton_->setObjectName(QStringLiteral("disclaimerExitButton"));
        exitButton_->setAutoDefault(false);
        exitButton_->setDefault(false);

        buttonsRow->addWidget(acceptButton_);
        buttonsRow->addWidget(exitButton_);

        connect(acknowledgeCheckBox_, &QCheckBox::toggled, acceptButton_, &QPushButton::setEnabled);
        connect(acceptButton_, &QPushButton::clicked, this, &QDialog::accept);
        connect(exitButton_, &QPushButton::clicked, this, &QDialog::reject);
    } else {
        closeButton_ = new QPushButton(this);
        closeButton_->setObjectName(QStringLiteral("disclaimerCloseButton"));
        buttonsRow->addWidget(closeButton_);
        connect(closeButton_, &QPushButton::clicked, this, &QDialog::accept);
    }
    buttonsRow->addStretch(1);
    layout->addLayout(buttonsRow);
}

void DisclaimerDialog::applyLanguage(const QString& lang) {
    currentLang_ = application::LanguageCoordinator::effectiveAppLocale(lang);

    if (languageCombo_) {
        const QSignalBlocker blocker(languageCombo_);
        const int idx = languageCombo_->findData(currentLang_);
        if (idx >= 0) {
            languageCombo_->setCurrentIndex(idx);
        }
    }

    QTranslator translator;
    bool loaded = false;
    const QString qmFile = application::LanguageCoordinator::translationFileNameForLocale(currentLang_);
    if (!qmFile.isEmpty()) {
        loaded = translator.load(QStringLiteral(":/i18n/%1").arg(qmFile));
    }

    const QString titleText = translateWithLocale(translator, loaded, kDisclaimerTitleSource);
    setWindowTitle(titleText);
    titleLabel_->setText(titleText);
    languageLabel_->setText(translateWithLocale(translator, loaded, kLanguageLabelSource));
    contentLabel_->setText(translateWithLocale(translator, loaded, kDisclaimerBodySource));
    detailButton_->setText(translateWithLocale(translator, loaded, kLearnMoreSource));

    if (acknowledgeCheckBox_) {
        acknowledgeCheckBox_->setText(translateWithLocale(translator, loaded, kAcknowledgeSource));
    }
    if (acceptButton_) {
        acceptButton_->setText(translateWithLocale(translator, loaded, kAgreeSource));
    }
    if (exitButton_) {
        exitButton_->setText(translateWithLocale(translator, loaded, kExitSource));
    }
    if (closeButton_) {
        closeButton_->setText(translateWithLocale(translator, loaded, kCloseSource));
    }
}

void DisclaimerDialog::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange) {
        updateLanguageIcon();
    }
    QDialog::changeEvent(event);
}

void DisclaimerDialog::updateLanguageIcon() {
    if (!languageIconLabel_) {
        return;
    }
    const QIcon icon = common::loadIcon(common::AppIcon::Language,
                                        common::theme_ui::mutedTextColor(palette()),
                                        16);
    languageIconLabel_->setPixmap(icon.pixmap(16, 16));
}

} // namespace ui::widgets
