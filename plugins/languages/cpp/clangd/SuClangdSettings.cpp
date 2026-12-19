// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuClangdSettings.h"

#include <QcwSettings.h>

#include <QFileInfo>
#include <QStandardPaths>

QT_BEGIN_NAMESPACE

SuClangdSettings SuClangdSettings::load()
{
    const QSettings settings = QcwSettings::get();

    SuClangdSettings result;
    result.executable = settings.value(ExecutableKey).toString().trimmed();
    result.extraArguments = settings.value(ExtraArgumentsKey).toStringList();
    const QString configuredStyle =
        settings.value(FallbackStyleKey, QString { DefaultFallbackStyle }).toString().trimmed();
    for (const QString& style : fallbackStyles())
    {
        if (style.compare(configuredStyle, Qt::CaseInsensitive) == 0)
        {
            result.fallbackStyle = style;
            break;
        }
    }
    result.backgroundIndex = settings.value(BackgroundIndexKey, true).toBool();
    return result;
}

QStringList SuClangdSettings::fallbackStyles()
{
    return { QStringLiteral("LLVM"),    QStringLiteral("Google"), QStringLiteral("Chromium"),
             QStringLiteral("Mozilla"), QStringLiteral("WebKit"), QStringLiteral("Microsoft"),
             QStringLiteral("GNU") };
}

QString SuClangdSettings::resolvedExecutable() const
{
    const QString configured = executable.trimmed();
    if (configured.isEmpty())
    {
        return QStandardPaths::findExecutable(QStringLiteral("clangd"));
    }

    const QFileInfo info { configured };
    if (info.isAbsolute())
    {
        return info.isExecutable() ? info.absoluteFilePath() : QString {};
    }

    return QStandardPaths::findExecutable(configured);
}

QT_END_NAMESPACE
