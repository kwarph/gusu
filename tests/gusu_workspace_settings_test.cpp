// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The process-global workspace settings: they must be available before QcwSettings (which is
// per workspace) is installed.

#include "SuWorkspaceSettings.h"

#include <QCoreApplication>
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

int main(int argc, char* argv[])
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-workspace-settings-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    SuWorkspaceSettings::setAskAtStartup(false);
    SuWorkspaceSettings::setLastWorkspace(QString());
    check(!SuWorkspaceSettings::askAtStartup(), QStringLiteral("ask-at-startup defaults to false"));
    check(SuWorkspaceSettings::lastWorkspace().isEmpty(), QStringLiteral("no last workspace is stored"));

    SuWorkspaceSettings::setAskAtStartup(true);
    SuWorkspaceSettings::setLastWorkspace(QStringLiteral("demo"));
    check(SuWorkspaceSettings::askAtStartup(), QStringLiteral("ask-at-startup round-trips"));
    check(SuWorkspaceSettings::lastWorkspace() == QStringLiteral("demo"), QStringLiteral("last workspace round-trips"));

    SuWorkspaceSettings::setAskAtStartup(false);
    SuWorkspaceSettings::setLastWorkspace(QString());
    check(!SuWorkspaceSettings::askAtStartup() && SuWorkspaceSettings::lastWorkspace().isEmpty(),
          QStringLiteral("both values can be cleared"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
