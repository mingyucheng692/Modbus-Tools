// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "views/settings/AboutUpdateView.h"

#include "common/AppIcons.h"
#include "common/ThemeUi.h"
#include "views/settings/SettingsSectionWidgets.h"

#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QEvent>
#include <QFont>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSvgRenderer>
#include <QTextBrowser>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QtGlobal>

namespace ui::views::settings {

namespace {

constexpr int kHeroLogoSize = 64;
constexpr int kReleaseNotesMaxHeight = 160;
constexpr int kLinuxCommandHeight = 96;

struct MoreLinkSpec {
    const char* objectName;
    common::AppIcon icon;
    const char* url;
};

constexpr std::array<MoreLinkSpec, 5> kMoreLinks = {{
    {"aboutMoreProjectRow", common::AppIcon::GitHub, "https://github.com/mingyucheng692/Modbus-Tools"},
    {"aboutMoreIssuesRow", common::AppIcon::CircleDot, "https://github.com/mingyucheng692/Modbus-Tools/issues"},
    {"aboutMoreQtRow", common::AppIcon::Blocks, "https://www.qt.io/"},
    {"aboutMoreSpdlogRow", common::AppIcon::FileText, "https://github.com/gabime/spdlog"},
    {"aboutMoreLucideRow", common::AppIcon::Palette, "https://lucide.dev/"},
}};

QPixmap renderHeroLogo(int logicalSize) {
    QSvgRenderer renderer(QStringLiteral(":/assets/logo.svg"));
    if (!renderer.isValid()) {
        return {};
    }
    constexpr qreal kDpr = 2.0;
    const int pixelExtent = qMax(1, qRound(static_cast<qreal>(logicalSize) * kDpr));
    QPixmap pixmap(pixelExtent, pixelExtent);
    pixmap.setDevicePixelRatio(kDpr);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    renderer.render(&painter, QRectF(0.0, 0.0, logicalSize, logicalSize));
    painter.end();
    return pixmap;
}

QString formatLastCheckText(const QString& isoUtc, const QString& neverText) {
    if (isoUtc.trimmed().isEmpty()) {
        return neverText;
    }
    const QDateTime dt = QDateTime::fromString(isoUtc, Qt::ISODate);
    if (!dt.isValid()) {
        return isoUtc;
    }
    return dt.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

bool isAllowedExternalUrl(const QUrl& url) {
    if (!url.isValid()) {
        return false;
    }
    const QString scheme = url.scheme().toLower();
    return scheme == QLatin1String("https") || scheme == QLatin1String("http");
}

} // namespace

AboutUpdateView::AboutUpdateView(QWidget* parent)
    : QWidget(parent),
      appVersion_(QApplication::applicationVersion()) {
    setupUi();
    retranslateUi();
    applyThemeStyles();
}

void AboutUpdateView::setupUi() {
    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(12);

    setupHeroSection(rootLayout);
    setupUpdatesSection(rootLayout);
    setupInlineStatusCard(rootLayout);
    setupMoreSection(rootLayout);
    rootLayout->addStretch(1);
}

void AboutUpdateView::setupHeroSection(QVBoxLayout* rootLayout) {
    auto* heroWidget = new QWidget(this);
    heroWidget->setObjectName(QStringLiteral("aboutHeroSection"));
    auto* heroLayout = new QVBoxLayout(heroWidget);
    heroLayout->setContentsMargins(0, 8, 0, 8);
    heroLayout->setSpacing(8);
    heroLayout->setAlignment(Qt::AlignHCenter);

    logoLabel_ = new QLabel(heroWidget);
    logoLabel_->setObjectName(QStringLiteral("aboutHeroLogoLabel"));
    logoLabel_->setFixedSize(kHeroLogoSize, kHeroLogoSize);
    logoLabel_->setAlignment(Qt::AlignCenter);
    logoLabel_->setPixmap(renderHeroLogo(kHeroLogoSize));
    heroLayout->addWidget(logoLabel_, 0, Qt::AlignHCenter);

    heroTitleLabel_ = new QLabel(QStringLiteral("Modbus-Tools"), heroWidget);
    heroTitleLabel_->setObjectName(QStringLiteral("aboutHeroTitleLabel"));
    QFont titleFont = heroTitleLabel_->font();
    titleFont.setPointSizeF(qMax(12.0, titleFont.pointSizeF() + 4.0));
    titleFont.setBold(true);
    heroTitleLabel_->setFont(titleFont);
    heroTitleLabel_->setAlignment(Qt::AlignCenter);
    heroLayout->addWidget(heroTitleLabel_, 0, Qt::AlignHCenter);

    auto* pillRow = new QHBoxLayout();
    pillRow->setContentsMargins(0, 0, 0, 0);
    pillRow->setSpacing(6);
    pillRow->setAlignment(Qt::AlignCenter);

    versionPillLabel_ = new QLabel(heroWidget);
    versionPillLabel_->setObjectName(QStringLiteral("aboutVersionPillLabel"));
    licensePillLabel_ = new QLabel(QStringLiteral("MIT"), heroWidget);
    licensePillLabel_->setObjectName(QStringLiteral("aboutLicensePillLabel"));
    pillRow->addWidget(versionPillLabel_);
    pillRow->addWidget(licensePillLabel_);
    heroLayout->addLayout(pillRow);

    heroDescLabel_ = new QLabel(heroWidget);
    heroDescLabel_->setObjectName(QStringLiteral("aboutHeroDescLabel"));
    heroDescLabel_->setWordWrap(true);
    heroDescLabel_->setAlignment(Qt::AlignCenter);
    heroLayout->addWidget(heroDescLabel_);

    checkUpdatesBtn_ = new QPushButton(heroWidget);
    checkUpdatesBtn_->setObjectName(QStringLiteral("aboutCheckUpdatesBtn"));
    checkUpdatesBtn_->setCursor(Qt::PointingHandCursor);
    heroLayout->addWidget(checkUpdatesBtn_, 0, Qt::AlignHCenter);

    rootLayout->addWidget(heroWidget);
    connect(checkUpdatesBtn_, &QPushButton::clicked, this, &AboutUpdateView::checkForUpdatesRequested);
}

void AboutUpdateView::setupUpdatesSection(QVBoxLayout* rootLayout) {
    updatesSectionHeader_ = createSettingsSectionHeader(QString(), this);
    rootLayout->addWidget(updatesSectionHeader_);

    updatesCard_ = new SettingsGroupCard(this);
    updatesCard_->setObjectName(QStringLiteral("aboutUpdatesCard"));

    autoCheckRow_ = new SettingsItemRow(updatesCard_);
    autoCheckRow_->setObjectName(QStringLiteral("aboutAutoCheckRow"));
    autoCheckRow_->setIcon(common::AppIcon::RefreshCw);
    autoCheckSwitch_ = new SettingsSwitch(autoCheckRow_);
    autoCheckSwitch_->setObjectName(QStringLiteral("aboutAutoCheckSwitch"));
    autoCheckSwitch_->setChecked(true);
    autoCheckRow_->setRightWidget(autoCheckSwitch_);
    updatesCard_->addRowWidget(autoCheckRow_);

    updateChannelRow_ = new SettingsItemRow(updatesCard_);
    updateChannelRow_->setObjectName(QStringLiteral("aboutUpdateChannelRow"));
    updateChannelRow_->setIcon(common::AppIcon::GitBranch);
    updateChannelCombo_ = new QComboBox(updateChannelRow_);
    updateChannelCombo_->setObjectName(QStringLiteral("aboutUpdateChannelCombo"));
    updateChannelCombo_->addItem(QString(), static_cast<int>(core::update::UpdateChannel::Stable));
    updateChannelCombo_->addItem(QString(), static_cast<int>(core::update::UpdateChannel::Prerelease));
    updateChannelRow_->setRightWidget(updateChannelCombo_);
    updatesCard_->addRowWidget(updateChannelRow_);

    lastCheckRow_ = new SettingsItemRow(updatesCard_);
    lastCheckRow_->setObjectName(QStringLiteral("aboutLastCheckRow"));
    lastCheckRow_->setIcon(common::AppIcon::Info);
    updatesCard_->addRowWidget(lastCheckRow_);

    rootLayout->addWidget(updatesCard_);

    connect(autoCheckSwitch_, &SettingsSwitch::toggled, this, &AboutUpdateView::autoCheckUpdateChanged);
    connect(updateChannelCombo_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (index >= 0) {
            emit updateChannelChanged(static_cast<core::update::UpdateChannel>(
                updateChannelCombo_->itemData(index).toInt()));
        }
    });
}

void AboutUpdateView::setupInlineStatusCard(QVBoxLayout* rootLayout) {
    updateInlineCard_ = new QFrame(this);
    updateInlineCard_->setObjectName(QStringLiteral("aboutUpdateInlineArea"));
    updateInlineCard_->setFrameShape(QFrame::StyledPanel);

    auto* inlineLayout = new QVBoxLayout(updateInlineCard_);
    inlineLayout->setContentsMargins(14, 12, 14, 12);
    inlineLayout->setSpacing(8);

    updateStatusLabel_ = new QLabel(updateInlineCard_);
    updateStatusLabel_->setObjectName(QStringLiteral("aboutUpdateStatusLabel"));
    updateStatusLabel_->setWordWrap(true);
    inlineLayout->addWidget(updateStatusLabel_);

    updateProgressBar_ = new QProgressBar(updateInlineCard_);
    updateProgressBar_->setObjectName(QStringLiteral("aboutUpdateProgressBar"));
    updateProgressBar_->setRange(0, 100);
    inlineLayout->addWidget(updateProgressBar_);

    setupReleaseNotesArea(inlineLayout);

    auto* actionRow = new QHBoxLayout();
    actionRow->setContentsMargins(0, 0, 0, 0);
    actionRow->setSpacing(8);
    updateNowBtn_ = new QPushButton(updateInlineCard_);
    updateNowBtn_->setObjectName(QStringLiteral("aboutUpdateNowBtn"));
    installRestartBtn_ = new QPushButton(updateInlineCard_);
    installRestartBtn_->setObjectName(QStringLiteral("aboutInstallRestartBtn"));
    cancelUpdateBtn_ = new QPushButton(updateInlineCard_);
    cancelUpdateBtn_->setObjectName(QStringLiteral("aboutCancelUpdateBtn"));
    openDownloadBtn_ = new QPushButton(updateInlineCard_);
    openDownloadBtn_->setObjectName(QStringLiteral("aboutOpenDownloadBtn"));
    actionRow->addWidget(updateNowBtn_);
    actionRow->addWidget(installRestartBtn_);
    actionRow->addWidget(cancelUpdateBtn_);
    actionRow->addWidget(openDownloadBtn_);
    actionRow->addStretch(1);
    inlineLayout->addLayout(actionRow);

    setupLinuxCommandArea(inlineLayout);
    rootLayout->addWidget(updateInlineCard_);

    connect(updateNowBtn_, &QPushButton::clicked, this, &AboutUpdateView::startSilentUpdateRequested);
    connect(installRestartBtn_, &QPushButton::clicked, this, &AboutUpdateView::installPreparedUpdateRequested);
    connect(cancelUpdateBtn_, &QPushButton::clicked, this, &AboutUpdateView::cancelUpdateRequested);
    connect(openDownloadBtn_, &QPushButton::clicked, this, [this]() {
        const QUrl url(updateState_.downloadUrl);
        if (isAllowedExternalUrl(url)) {
            emit openExternalUrlRequested(url.toString());
        }
    });
}

void AboutUpdateView::setupReleaseNotesArea(QVBoxLayout* inlineLayout) {
    releaseNotesArea_ = new QWidget(updateInlineCard_);
    releaseNotesArea_->setObjectName(QStringLiteral("aboutReleaseNotesArea"));
    auto* notesLayout = new QVBoxLayout(releaseNotesArea_);
    notesLayout->setContentsMargins(0, 2, 0, 2);
    notesLayout->setSpacing(4);

    releaseNotesHeaderLabel_ = new QLabel(releaseNotesArea_);
    releaseNotesHeaderLabel_->setObjectName(QStringLiteral("aboutReleaseNotesHeaderLabel"));
    QFont notesFont = releaseNotesHeaderLabel_->font();
    notesFont.setWeight(QFont::DemiBold);
    releaseNotesHeaderLabel_->setFont(notesFont);
    notesLayout->addWidget(releaseNotesHeaderLabel_);

    releaseNotesBrowser_ = new QTextBrowser(releaseNotesArea_);
    releaseNotesBrowser_->setObjectName(QStringLiteral("aboutReleaseNotesBrowser"));
    releaseNotesBrowser_->setReadOnly(true);
    releaseNotesBrowser_->setOpenExternalLinks(false);
    releaseNotesBrowser_->setOpenLinks(false);
    releaseNotesBrowser_->setMaximumHeight(kReleaseNotesMaxHeight);
    notesLayout->addWidget(releaseNotesBrowser_);

    releaseNotesArea_->setVisible(false);
    inlineLayout->addWidget(releaseNotesArea_);

    connect(releaseNotesBrowser_, &QTextBrowser::anchorClicked, this, [this](const QUrl& url) {
        if (isAllowedExternalUrl(url)) {
            emit openExternalUrlRequested(url.toString());
        }
    });
}

void AboutUpdateView::setupLinuxCommandArea(QVBoxLayout* inlineLayout) {
    linuxCommandArea_ = new QWidget(updateInlineCard_);
    linuxCommandArea_->setObjectName(QStringLiteral("aboutLinuxCommandArea"));
    auto* layout = new QVBoxLayout(linuxCommandArea_);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(6);

    linuxHintLabel_ = new QLabel(linuxCommandArea_);
    linuxHintLabel_->setWordWrap(true);
    layout->addWidget(linuxHintLabel_);

    linuxCommandEdit_ = new QPlainTextEdit(linuxCommandArea_);
    linuxCommandEdit_->setObjectName(QStringLiteral("aboutLinuxCommandEdit"));
    linuxCommandEdit_->setReadOnly(true);
    linuxCommandEdit_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    linuxCommandEdit_->setFixedHeight(kLinuxCommandHeight);
    layout->addWidget(linuxCommandEdit_);

    linuxShaLabel_ = new QLabel(linuxCommandArea_);
    linuxShaLabel_->setObjectName(QStringLiteral("aboutLinuxShaLabel"));
    linuxShaLabel_->setWordWrap(true);
    linuxShaLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(linuxShaLabel_);

    auto* copyRow = new QHBoxLayout();
    copyCommandBtn_ = new QPushButton(linuxCommandArea_);
    copyCommandBtn_->setObjectName(QStringLiteral("aboutCopyCommandBtn"));
    copyRow->addWidget(copyCommandBtn_);
    copyRow->addStretch(1);
    layout->addLayout(copyRow);
    inlineLayout->addWidget(linuxCommandArea_);

    connect(copyCommandBtn_, &QPushButton::clicked, this, [this]() {
        emit linuxCommandCopyRequested(updateState_.linuxCommand);
        copyFeedbackActive_ = true;
        copyCommandBtn_->setText(tr("Copied"));
        QTimer::singleShot(1500, this, [this]() {
            copyFeedbackActive_ = false;
            if (copyCommandBtn_) {
                copyCommandBtn_->setText(tr("Copy Commands"));
            }
        });
    });
}

void AboutUpdateView::setupMoreSection(QVBoxLayout* rootLayout) {
    moreSectionHeader_ = createSettingsSectionHeader(QString(), this);
    rootLayout->addWidget(moreSectionHeader_);

    moreCard_ = new SettingsGroupCard(this);
    moreCard_->setObjectName(QStringLiteral("aboutMoreCard"));

    for (size_t i = 0; i < kMoreLinks.size(); ++i) {
        const auto& spec = kMoreLinks[i];
        auto* row = new SettingsItemRow(moreCard_);
        row->setObjectName(QString::fromLatin1(spec.objectName));
        row->setIcon(spec.icon);
        row->setTrailingIcon(common::AppIcon::ExternalLink);
        row->setClickable(true);
        const QString url = QString::fromLatin1(spec.url);
        connect(row, &SettingsItemRow::clicked, this, [this, url]() {
            emit openExternalUrlRequested(url);
        });
        moreCard_->addRowWidget(row);
        moreRows_[i] = row;
    }

    rootLayout->addWidget(moreCard_);
}

void AboutUpdateView::setAppVersion(const QString& version) {
    appVersion_ = version;
    renderHero();
}

void AboutUpdateView::setAutoCheckUpdate(bool enabled) {
    if (!autoCheckSwitch_) {
        return;
    }
    const QSignalBlocker blocker(autoCheckSwitch_);
    autoCheckSwitch_->setChecked(enabled);
}

void AboutUpdateView::setUpdateChannel(core::update::UpdateChannel channel) {
    if (!updateChannelCombo_) {
        return;
    }
    const QSignalBlocker blocker(updateChannelCombo_);
    const int idx = updateChannelCombo_->findData(static_cast<int>(channel));
    updateChannelCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
}

void AboutUpdateView::setUpdateState(const application::UpdateInlineState& state) {
    updateState_ = state;
    renderUpdateState();
}

void AboutUpdateView::renderHero() {
    if (!versionPillLabel_) {
        return;
    }
    const QString versionDisplay = appVersion_.trimmed().isEmpty()
        ? QStringLiteral("0.0.0")
        : appVersion_.trimmed();
    versionPillLabel_->setText(QStringLiteral("v%1").arg(versionDisplay));
}

void AboutUpdateView::renderUpdateState() {
    using Phase = application::UpdateInlinePhase;

    if (checkUpdatesBtn_) {
        checkUpdatesBtn_->setEnabled(updateState_.canCheckNow);
    }
    if (updateChannelCombo_) {
        updateChannelCombo_->setEnabled(updateState_.canCheckNow);
    }
    if (lastCheckRow_) {
        lastCheckRow_->setSummaryText(formatLastCheckText(updateState_.lastCheckUtc, tr("Never")));
    }

    const bool showInline = (updateState_.phase != Phase::Idle);
    updateInlineCard_->setVisible(showInline);
    if (!showInline) {
        renderReleaseNotes(false);
        return;
    }

    QString summary;
    QColor statusColor = palette().color(QPalette::WindowText);
    switch (updateState_.phase) {
    case Phase::Idle:
        break;
    case Phase::Checking:
        summary = tr("Checking for updates...");
        statusColor = common::theme_ui::infoTextColor(palette());
        break;
    case Phase::UpToDate:
        summary = updateState_.statusMessage.isEmpty()
            ? tr("You are using the latest version: v%1").arg(updateState_.currentVersion)
            : updateState_.statusMessage;
        statusColor = common::theme_ui::successTextColor(palette());
        break;
    case Phase::Available:
        summary = tr("Update available: v%1 -> v%2").arg(updateState_.currentVersion, updateState_.latestVersion);
        statusColor = common::theme_ui::infoTextColor(palette());
        break;
    case Phase::Downloading:
        summary = tr("Downloading update v%1...").arg(updateState_.latestVersion);
        statusColor = common::theme_ui::infoTextColor(palette());
        break;
    case Phase::Verifying:
        summary = tr("Verifying downloaded package...");
        statusColor = common::theme_ui::infoTextColor(palette());
        break;
    case Phase::ReadyToInstall:
        summary = tr("Update v%1 verified and ready to install.").arg(updateState_.latestVersion);
        statusColor = common::theme_ui::successTextColor(palette());
        break;
    case Phase::Error:
        summary = updateState_.statusMessage.isEmpty() ? tr("Update failed.") : updateState_.statusMessage;
        statusColor = common::theme_ui::errorTextColor(palette());
        break;
    }

    updateStatusLabel_->setText(summary);
    updateStatusLabel_->setStyleSheet(common::theme_ui::colorTextStyleSheet(statusColor, true));

    const bool showNotes = (updateState_.phase == Phase::Available ||
                            updateState_.phase == Phase::Downloading ||
                            updateState_.phase == Phase::Verifying ||
                            updateState_.phase == Phase::ReadyToInstall) &&
                           !updateState_.releaseNotes.trimmed().isEmpty();
    renderReleaseNotes(showNotes);
    renderUpdateActions();
}

void AboutUpdateView::renderReleaseNotes(bool showInlineNotes) {
    if (!releaseNotesArea_ || !releaseNotesBrowser_) {
        return;
    }
    releaseNotesArea_->setVisible(showInlineNotes);
    if (!showInlineNotes) {
        if (!renderedReleaseNotes_.isEmpty()) {
            renderedReleaseNotes_.clear();
            releaseNotesBrowser_->clear();
        }
        return;
    }
    if (renderedReleaseNotes_ != updateState_.releaseNotes) {
        renderedReleaseNotes_ = updateState_.releaseNotes;
        releaseNotesBrowser_->setMarkdown(renderedReleaseNotes_);
    }
}

void AboutUpdateView::renderUpdateActions() {
    using Phase = application::UpdateInlinePhase;
    const bool isDownloading = (updateState_.phase == Phase::Downloading);
    const bool isVerifying = (updateState_.phase == Phase::Verifying);
    const bool isAvailable = (updateState_.phase == Phase::Available);
    const bool isReady = (updateState_.phase == Phase::ReadyToInstall);
    const bool isAutoInstaller =
        (updateState_.installMode == core::update::UpdateInstallMode::AutomaticInstaller) &&
        (updateState_.guidance == core::update::UpdateGuidance::AutomaticInstaller);
    const bool isLinuxCommand =
        isAvailable &&
        (updateState_.guidance == core::update::UpdateGuidance::TerminalCommand) &&
        !updateState_.linuxCommand.isEmpty();

    updateProgressBar_->setVisible(isDownloading || isVerifying);
    if (isVerifying || (isDownloading && updateState_.progressPercent < 0)) {
        updateProgressBar_->setRange(0, 0);
    } else if (isDownloading) {
        updateProgressBar_->setRange(0, 100);
        updateProgressBar_->setValue(qBound(0, updateState_.progressPercent, 100));
    }

    updateNowBtn_->setVisible(isAvailable && isAutoInstaller);
    installRestartBtn_->setVisible(isReady);
    cancelUpdateBtn_->setVisible(isDownloading || isVerifying);
    openDownloadBtn_->setVisible(isAvailable && !updateState_.downloadUrl.isEmpty());
    openDownloadBtn_->setText(isAutoInstaller ? tr("Download Full Package") : tr("Open Download Page"));

    linuxCommandArea_->setVisible(isLinuxCommand);
    if (isLinuxCommand) {
        linuxCommandEdit_->setPlainText(updateState_.linuxCommand);
        linuxShaLabel_->setText(updateState_.linuxSha256.isEmpty()
            ? tr("SHA-256: unavailable for this release")
            : tr("SHA-256: %1").arg(updateState_.linuxSha256));
    }
}

void AboutUpdateView::retranslateUi() {
    heroDescLabel_->setText(tr("An open-source Modbus communication debugging assistant."));
    checkUpdatesBtn_->setText(tr("Check for Updates"));

    updatesSectionHeader_->setText(tr("Updates"));
    autoCheckRow_->setTitle(tr("Auto-Check on Startup"));
    updateChannelRow_->setTitle(tr("Update Channel"));
    {
        const QSignalBlocker blocker(updateChannelCombo_);
        updateChannelCombo_->setItemText(0, tr("Stable"));
        updateChannelCombo_->setItemText(1, tr("Pre-release"));
    }
    lastCheckRow_->setTitle(tr("Last Checked"));

    releaseNotesHeaderLabel_->setText(tr("Release Notes:"));
    updateNowBtn_->setText(tr("Update Main Program"));
    installRestartBtn_->setText(tr("Install & Restart Now"));
    cancelUpdateBtn_->setText(tr("Cancel"));
    linuxHintLabel_->setText(tr("Quit Modbus-Tools before running step 3. Paste each block into a terminal, in order."));
    copyCommandBtn_->setText(copyFeedbackActive_ ? tr("Copied") : tr("Copy Commands"));

    moreSectionHeader_->setText(tr("More"));
    moreRows_[0]->setTitle(tr("Project Homepage"));
    moreRows_[0]->setSubtitle(QStringLiteral("https://github.com/mingyucheng692/Modbus-Tools"));
    moreRows_[1]->setTitle(tr("Issue Tracker"));
    moreRows_[1]->setSubtitle(QStringLiteral("https://github.com/mingyucheng692/Modbus-Tools/issues"));
    moreRows_[2]->setTitle(tr("Qt Framework"));
    moreRows_[2]->setSubtitle(QStringLiteral("v%1 · LGPLv3 · https://www.qt.io/")
                                  .arg(QString::fromLatin1(QT_VERSION_STR)));
    moreRows_[3]->setTitle(QStringLiteral("spdlog"));
    moreRows_[3]->setSubtitle(tr("MIT License · https://github.com/gabime/spdlog"));
    moreRows_[4]->setTitle(QStringLiteral("Lucide Icons"));
    moreRows_[4]->setSubtitle(tr("ISC License · https://lucide.dev/"));

    renderHero();
    renderUpdateState();
}

void AboutUpdateView::applyThemeStyles() {
    const QPalette pal = palette();
    heroDescLabel_->setStyleSheet(common::theme_ui::colorTextStyleSheet(common::theme_ui::mutedTextColor(pal)));
    versionPillLabel_->setStyleSheet(common::theme_ui::tintedBadgeStyleSheet(pal, common::theme_ui::infoTextColor(pal)));
    licensePillLabel_->setStyleSheet(common::theme_ui::tintedBadgeStyleSheet(pal, common::theme_ui::mutedTextColor(pal)));

    updateInlineCard_->setStyleSheet(
        common::theme_ui::sectionCardStyleSheet(pal, updateInlineCard_->objectName()));
    releaseNotesBrowser_->setStyleSheet(
        common::theme_ui::readOnlyBrowserStyleSheet(pal, releaseNotesBrowser_->objectName()));

    const QString primaryCss = common::theme_ui::primaryActionStyleSheet(pal);
    const QString neutralCss = common::theme_ui::neutralActionStyleSheet(pal);
    checkUpdatesBtn_->setStyleSheet(neutralCss);
    checkUpdatesBtn_->setIcon(common::loadIcon(
        common::AppIcon::RefreshCw,
        pal.color(QPalette::ButtonText),
        16));
    updateNowBtn_->setStyleSheet(primaryCss);
    installRestartBtn_->setStyleSheet(primaryCss);
    cancelUpdateBtn_->setStyleSheet(neutralCss);
    openDownloadBtn_->setStyleSheet(neutralCss);
    copyCommandBtn_->setStyleSheet(neutralCss);

    renderUpdateState();
}

void AboutUpdateView::changeEvent(QEvent* event) {
    if (event->type() == QEvent::PaletteChange) {
        applyThemeStyles();
    }
    QWidget::changeEvent(event);
}

} // namespace ui::views::settings
