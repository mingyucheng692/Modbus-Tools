// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#include "application/LanguageCoordinator.h"

#include "Config.h"
#include "../core/common/SettingsController.h"

#include <QApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <array>
#include <spdlog/spdlog.h>

namespace ui::application {

namespace {

constexpr std::array<LanguageDescriptor, 4> kSupportedLanguages = {{
    {QLatin1StringView(config::App::kLocaleSystem), nullptr, {}, {}},
    {QLatin1StringView(config::App::kLocaleEn), "English", {}, {}},
    {QLatin1StringView(config::App::kLocaleZhCn),
     "简体中文",
     QLatin1StringView("qtbase_zh_CN"),
     QLatin1StringView("Modbus-Tools_zh_CN.qm")},
    {QLatin1StringView(config::App::kLocaleZhTw),
     "繁體中文",
     QLatin1StringView("qtbase_zh_TW"),
     QLatin1StringView("Modbus-Tools_zh_TW.qm")},
}};

QString matchUiLanguageTag(const QString& rawTag) {
    QString normalized = rawTag.trimmed();
    normalized.replace(QLatin1Char('_'), QLatin1Char('-'));
    const QStringList parts = normalized.toLower().split(QLatin1Char('-'), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return {};
    }

    if (parts.first() == QLatin1StringView("zh")) {
        for (int i = 1; i < parts.size(); ++i) {
            const QString& subtag = parts.at(i);
            if (subtag == QLatin1StringView("hant") ||
                subtag == QLatin1StringView("tw") ||
                subtag == QLatin1StringView("hk") ||
                subtag == QLatin1StringView("mo")) {
                return QString::fromLatin1(config::App::kLocaleZhTw);
            }
            if (subtag == QLatin1StringView("hans") ||
                subtag == QLatin1StringView("cn") ||
                subtag == QLatin1StringView("sg")) {
                return QString::fromLatin1(config::App::kLocaleZhCn);
            }
        }
        return QString::fromLatin1(config::App::kLocaleZhCn);
    }

    if (parts.first() == QLatin1StringView("en")) {
        return QString::fromLatin1(config::App::kLocaleEn);
    }
    return {};
}

QString resolveLocaleFallback(const QLocale& locale) {
    if (locale.language() == QLocale::Chinese) {
        if (locale.script() == QLocale::TraditionalChineseScript ||
            locale.territory() == QLocale::Taiwan ||
            locale.territory() == QLocale::HongKong ||
            locale.territory() == QLocale::Macau) {
            return QString::fromLatin1(config::App::kLocaleZhTw);
        }
        return QString::fromLatin1(config::App::kLocaleZhCn);
    }
    return QString::fromLatin1(config::App::kLocaleEn);
}

} // namespace

LanguageCoordinator::LanguageCoordinator(core::common::SettingsController* settingsController)
    : settingsController_(settingsController) {
    Q_ASSERT(settingsController_);
}

std::span<const LanguageDescriptor> LanguageCoordinator::supportedLanguages() noexcept {
    return kSupportedLanguages;
}

const LanguageDescriptor* LanguageCoordinator::findLanguageDescriptor(QStringView locale) noexcept {
    for (const auto& entry : kSupportedLanguages) {
        if (locale == entry.code) {
            return &entry;
        }
    }
    return nullptr;
}

void LanguageCoordinator::initialize() {
    applyLanguage(settingsController_->language());
}

void LanguageCoordinator::applyLanguage(const QString& locale) {
    qApp->removeTranslator(&qtTranslator_);
    qApp->removeTranslator(&appTranslator_);

    currentLocale_ = normalizedAppLocale(locale);
    effectiveLocale_ = effectiveAppLocale(currentLocale_);
    settingsController_->setLanguage(currentLocale_);

    const LanguageDescriptor* descriptor = findLanguageDescriptor(effectiveLocale_);
    if (!descriptor) {
        return;
    }

    if (!descriptor->qtBaseName.isEmpty()) {
        if (qtTranslator_.load(QString(descriptor->qtBaseName),
                               QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
            qApp->installTranslator(&qtTranslator_);
        }
    }
    if (!descriptor->appQmFileName.isEmpty() &&
        loadAppTranslation(appTranslator_, QString(descriptor->appQmFileName))) {
        qApp->installTranslator(&appTranslator_);
    }
}

QString LanguageCoordinator::currentLocale() const {
    return currentLocale_;
}

QString LanguageCoordinator::effectiveLocale() const {
    return effectiveLocale_;
}

QString LanguageCoordinator::normalizedAppLocale(QString locale) {
    locale = locale.trimmed();
    if (findLanguageDescriptor(locale) != nullptr) {
        return locale;
    }
    return QString::fromLatin1(config::App::kLocaleSystem);
}

QString LanguageCoordinator::effectiveAppLocale(const QString& locale) {
    const QString normalized = normalizedAppLocale(locale);
    if (normalized != QLatin1StringView(config::App::kLocaleSystem)) {
        return normalized;
    }

    const QLocale systemLocale = QLocale::system();
    return resolveSystemLocale(systemLocale.uiLanguages(), systemLocale);
}

QString LanguageCoordinator::resolveSystemLocale(const QStringList& uiLanguages,
                                                 const QLocale& fallbackLocale) {
    if (!uiLanguages.isEmpty()) {
        for (const QString& tag : uiLanguages) {
            const QString matched = matchUiLanguageTag(tag);
            if (!matched.isEmpty()) {
                return matched;
            }
        }
        return QString::fromLatin1(config::App::kLocaleEn);
    }
    return resolveLocaleFallback(fallbackLocale);
}

QString LanguageCoordinator::translationFileNameForLocale(const QString& locale) {
    const LanguageDescriptor* descriptor = findLanguageDescriptor(locale);
    if (!descriptor || descriptor->appQmFileName.isEmpty()) {
        return {};
    }
    return QString(descriptor->appQmFileName);
}

bool LanguageCoordinator::loadAppTranslation(QTranslator& translator, const QString& qmFileName) {
    if (qmFileName.isEmpty()) {
        return false;
    }

    const QString resourcePath = QStringLiteral(":/i18n/%1").arg(qmFileName);
    if (translator.load(resourcePath)) {
        SPDLOG_INFO("Loaded app translation from embedded resource: {}", resourcePath.toStdString());
        return true;
    }

    SPDLOG_WARN("Failed to load app translation '{}' from embedded resource '{}'",
                 qmFileName.toStdString(),
                 resourcePath.toStdString());
    return false;
}

} // namespace ui::application
