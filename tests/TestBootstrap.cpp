// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Process-wide test bootstrap. Linked into every test executable as an object library so it
// runs before main(), before any test can construct a QSettings.

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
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

        // Tests share the product's "absolute and clean, not canonical" path contract. Kylin
        // V11 links /tmp to /var/tmp, so an unresolved temp root makes Git's canonical worktree
        // root and the test's caller paths disagree. Resolve it once for every QTemporaryDir.
        const QString tempRoot = QDir::tempPath();
        const QString canonicalTempRoot = QFileInfo { tempRoot }.canonicalFilePath();
        if (!canonicalTempRoot.isEmpty() && canonicalTempRoot != tempRoot)
        {
            const QByteArray resolved = canonicalTempRoot.toLocal8Bit();
            qputenv("TMPDIR", resolved);
            qputenv("TMP", resolved);
            qputenv("TEMP", resolved);
        }

        static QTemporaryDir settingsRoot;
        const QString root = settingsRoot.isValid() ? settingsRoot.path() : QDir::tempPath();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root);
    }
};

const TestSettingsBootstrap testSettingsBootstrap;

} // namespace
