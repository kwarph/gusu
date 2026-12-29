// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppFilePair.h"

#include <QDir>
#include <QFileInfo>
#include <QStringList>

QT_BEGIN_NAMESPACE

namespace
{
QStringList candidateSuffixes(const QString& suffix)
{
    if (suffix == QLatin1String { "h" } || suffix == QLatin1String { "hh" } || suffix == QLatin1String { "hpp" } ||
        suffix == QLatin1String { "hxx" })
    {
        return { QStringLiteral("cpp"), QStringLiteral("cc"), QStringLiteral("cxx"), QStringLiteral("c") };
    }
    if (suffix == QLatin1String { "c" } || suffix == QLatin1String { "cc" } || suffix == QLatin1String { "cpp" } ||
        suffix == QLatin1String { "cxx" })
    {
        return { QStringLiteral("h"), QStringLiteral("hpp"), QStringLiteral("hh"), QStringLiteral("hxx") };
    }
    return {};
}
} // namespace

QString SuCppFilePair::counterpart(const QString& filePath)
{
    const QFileInfo info { filePath };
    if (!info.isFile())
    {
        return {};
    }

    const QStringList suffixes = candidateSuffixes(info.suffix().toLower());
    if (suffixes.isEmpty())
    {
        return {};
    }

    QDir directory = info.absoluteDir();
    for (int depth = 0; depth < 3; ++depth)
    {
        for (const QString& suffix : suffixes)
        {
            const QString candidate = directory.filePath(info.completeBaseName() + QLatin1Char { '.' } + suffix);
            const QFileInfo candidateInfo { candidate };
            if (candidateInfo.isFile())
            {
                return QDir::cleanPath(candidateInfo.absoluteFilePath());
            }
        }

        for (const QString& folder : { QStringLiteral("include"), QStringLiteral("src") })
        {
            for (const QString& suffix : suffixes)
            {
                const QString candidate = directory.filePath(folder + QLatin1Char { '/' } + info.completeBaseName() +
                                                             QLatin1Char { '.' } + suffix);
                const QFileInfo candidateInfo { candidate };
                if (candidateInfo.isFile())
                {
                    return QDir::cleanPath(candidateInfo.absoluteFilePath());
                }
            }
        }

        if (!directory.cdUp())
        {
            break;
        }
    }

    return {};
}

QT_END_NAMESPACE
