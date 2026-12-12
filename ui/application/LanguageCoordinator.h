// Copyright (c) 2025 - present mingyucheng692. Licensed under the MIT License.

#pragma once

#include <QLatin1StringView>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QStringView>
#include <QTranslator>
#include <span>

namespace core::common {
class SettingsController;
}

namespace ui::application {

struct LanguageDescriptor {
    QLatin1StringView code;
    const char* nativeName;
    QLatin1StringView qtBaseName;
    QLatin1StringView appQmFileName;
};

// Role: Coordinates application locale resolution, persistence, and Qt translator installation.
// Thread-safety: Single-threaded; bound to the GUI thread.
// Ownership: Holds non-owning SettingsController*; owns QTranslator instances.
class LanguageCoordinator final {
public:
    explicit LanguageCoordinator(core::common::SettingsController* settingsController);

    [[nodiscard]] static std::span<const LanguageDescriptor> supportedLanguages() noexcept;
    [[nodiscard]] static const LanguageDescriptor* findLanguageDescriptor(QStringView locale) noexcept;
    [[nodiscard]] static QString normalizedAppLocale(QString locale);
    [[nodiscard]] static QString effectiveAppLocale(const QString& locale);
    [[nodiscard]] static QString resolveSystemLocale(const QStringList& uiLanguages,
                                                     const QLocale& fallbackLocale = QLocale::system());
    [[nodiscard]] static QString translationFileNameForLocale(const QString& locale);

    void initialize();
    void applyLanguage(const QString& locale);

    [[nodiscard]] QString currentLocale() const;
    [[nodiscard]] QString effectiveLocale() const;

private:
    static bool loadAppTranslation(QTranslator& translator, const QString& qmFileName);

    core::common::SettingsController* settingsController_ = nullptr;
    QTranslator qtTranslator_;
    QTranslator appTranslator_;
    QString currentLocale_ = QStringLiteral("en_US");
    QString effectiveLocale_ = QStringLiteral("en_US");
};

} // namespace ui::application
