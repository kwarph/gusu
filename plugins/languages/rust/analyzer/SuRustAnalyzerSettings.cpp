// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustAnalyzerSettings.h"

#include <QcwSettings.h>

#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

QT_BEGIN_NAMESPACE

SuRustAnalyzerSettings SuRustAnalyzerSettings::load()
{
    const QSettings settings = QcwSettings::get();

    SuRustAnalyzerSettings result;
    result.executable = settings.value(ExecutableKey).toString().trimmed();
    result.extraArguments = settings.value(ExtraArgumentsKey).toStringList();
    result.checkOnSave = settings.value(CheckOnSaveKey, false).toBool();
    const QString command = settings.value(CheckCommandKey, QStringLiteral("check")).toString().trimmed();
    if (command == QLatin1String("check") || command == QLatin1String("clippy"))
    {
        result.checkCommand = command;
    }
    return result;
}

QString SuRustAnalyzerSettings::resolvedExecutable() const
{
    const QString configured = executable.trimmed();
    if (!configured.isEmpty())
    {
        const QFileInfo info { configured };
        if (info.isAbsolute())
        {
            return info.isExecutable() ? info.absoluteFilePath() : QString {};
        }
        return QStandardPaths::findExecutable(configured);
    }

    // rustup installs the component as a shim on PATH; a system package puts the binary there
    // too. An explicit rustup invocation is intentionally not used here: resolving it would
    // need the project's toolchain, which serverEnvironment() supplies instead.
    return QStandardPaths::findExecutable(QStringLiteral("rust-analyzer"));
}

QT_END_NAMESPACE
