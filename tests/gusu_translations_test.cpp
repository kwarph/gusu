// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The gusu catalogs are discoverable, install through QcwTranslations and use the same class
// contexts the source strings are extracted from.

#include "QcwPreferencesManager.h"
#include "QcwSettings.h"
#include "QcwTranslations.h"
#include "SuGlobalPreferencesPage.h"
#include "SuPreferenceCategories.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QSettings>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>

namespace
{

int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    QTemporaryDir store;
    check(store.isValid(), QStringLiteral("a temporary settings directory is available"));
    if (!store.isValid())
    {
        return 1;
    }
    const QString settingsPath = QDir { store.path() }.filePath(QStringLiteral("QcwSettings.ini"));
    QcwSettings::initialize([settingsPath]()
    {
        return QSettings(settingsPath, QSettings::IniFormat);
    });

    QcwTranslations::setCatalogDirectories({ QStringLiteral(GUSU_TRANSLATIONS_DIR) });
    QcwTranslations::registerCatalogBase(QStringLiteral("gusu"));

    const QStringList locales = QcwTranslations::availableLocales();
    check(locales.contains(QStringLiteral("zh_CN")), QStringLiteral("the Simplified Chinese catalog is offered"));
    check(locales.contains(QStringLiteral("zh_TW")), QStringLiteral("the Traditional Chinese catalog is offered"));

    const QString source = QStringLiteral("File Changed");
    const QString english = QCoreApplication::translate("SuTextEditor", "File Changed");
    check(english == source, QStringLiteral("the source language is the fallback"));

    QcwTranslations::setLanguage(QStringLiteral("zh_CN"));
    const QString simplified = QCoreApplication::translate("SuTextEditor", "File Changed");
    check(simplified != source && simplified.contains(QStringLiteral("文件")),
          QStringLiteral("Simplified Chinese translates the SuTextEditor context"));

    QcwTranslations::setLanguage(QStringLiteral("zh_TW"));
    const QString traditional = QCoreApplication::translate("SuTextEditor", "File Changed");
    check(traditional != source && traditional != simplified && traditional.contains(QStringLiteral("檔案")),
          QStringLiteral("Traditional Chinese translates the SuTextEditor context"));

    QcwTranslations::setLanguage(QStringLiteral("zh_CN"));
    const QString settingsPage = QCoreApplication::translate(
        "SuBuildSettingsPage", "Override the workspace defaults for this section");
    check(settingsPage != QStringLiteral("Override the workspace defaults for this section"),
          QStringLiteral("a preference page context is translated"));

    // Category titles are registered from a shared translation table. lupdate extracts the
    // literal labels through QT_TRANSLATE_NOOP in SuPreferenceCategories.cpp; these labels are
    // visible in the preferences tree even though the groups have no page of their own.
    registerGusuPreferenceCategories();
    auto* preferences = QcwPreferencesManager::instance();
    check(preferences->categoryLabel(QStringLiteral("lsp")) == QStringLiteral("语言服务"),
          QStringLiteral("the Language Service category is translated"));
    check(preferences->categoryLabel(QStringLiteral("vcs")) == QStringLiteral("版本控制"),
          QStringLiteral("the Version Control category is translated"));
    check(preferences->categoryLabel(QStringLiteral("cpp/build")) == QStringLiteral("构建与运行"),
          QStringLiteral("the Build & Run category is translated"));
    check(preferences->categoryLabel(QStringLiteral("cpp/build/systems")) == QStringLiteral("构建系统"),
          QStringLiteral("the Build Systems category is translated"));

    // A gusu page follows the language event without being reconstructed. The shared page
    // base routes QEvent::LanguageChange to retranslateUi(); this checks the real event path.
    QcwTranslations::setLanguage(QStringLiteral("zh_CN"));
    SuGlobalPreferencesPage page;
    auto* askAtStartup = page.findChild<QCheckBox*>(QStringLiteral("globalAskAtStartup"));
    check(askAtStartup != nullptr, QStringLiteral("the preferences page has its startup checkbox"));
    if (askAtStartup)
    {
        check(askAtStartup->text() == QCoreApplication::translate("SuGlobalPreferencesPage",
                                                                  "Ask me to choose a workspace at startup"),
              QStringLiteral("the page starts in the current language"));
        QcwTranslations::setLanguage(QStringLiteral("en"));
        QEvent languageChange { QEvent::LanguageChange };
        QCoreApplication::sendEvent(&page, &languageChange);
        check(askAtStartup->text() == QStringLiteral("Ask me to choose a workspace at startup"),
              QStringLiteral("the page relabels on the language change event"));
    }

    QcwTranslations::setLanguage(QStringLiteral("en"));
    check(QCoreApplication::translate("SuTextEditor", "File Changed") == source,
          QStringLiteral("switching back to the source language uninstalls the catalog"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
