// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Process-wide test bootstrap. Linked into every test executable as an object library so it
// runs before main(), before any test can construct a QSettings.

#include <QCoreApplication>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>

namespace
{

/// Keep tests hermetic across platforms.
///
/// The test runner sets XDG_CONFIG_HOME for Linux, but QSettings ignores that variable on
/// Windows and defaults to the registry. Use one per-process temporary INI tree instead. The
/// default names also keep tests that do not set their own names from writing to a shared
/// registry key.
struct TestSettingsBootstrap
{
    TestSettingsBootstrap()
    {
        if (QCoreApplication::organizationName().isEmpty())
        {
            QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
        }
        if (QCoreApplication::applicationName().isEmpty())
        {
            QCoreApplication::setApplicationName(QStringLiteral("gusu-test"));
        }

        static QTemporaryDir settingsRoot;
        const QString root = settingsRoot.isValid() ? settingsRoot.path() : QDir::tempPath();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root);
    }
};

const TestSettingsBootstrap testSettingsBootstrap;

} // namespace
