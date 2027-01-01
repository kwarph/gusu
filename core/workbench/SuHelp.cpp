// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuHelp.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>

QT_BEGIN_NAMESPACE

namespace
{

constexpr QLatin1String OnlineManualUrl { "https://kwarph.github.io/gusu/" };
constexpr QLatin1String ProjectUrl { "https://github.com/kwarph/gusu" };

/// An installed HTML manual lives below the prefix's share/doc directory. The relative lookup
/// also finds the staged tree: <prefix>/bin/gusu_cpp -> <prefix>/share/doc/gusu/manual.
QString installedManualPage()
{
    const QString prefix = QDir(QCoreApplication::applicationDirPath()).absoluteFilePath(QStringLiteral(".."));
    const QString manual = QDir(prefix).absoluteFilePath(QStringLiteral("share/doc/gusu/manual/index.html"));
    return QFileInfo::exists(manual) ? QDir::cleanPath(manual) : QString {};
}

} // namespace

QUrl SuHelp::userManualUrl()
{
    const QString installed = installedManualPage();
    if (!installed.isEmpty())
    {
        return QUrl::fromLocalFile(installed);
    }
    return QUrl { QString { OnlineManualUrl } };
}

QUrl SuHelp::projectUrl()
{
    return QUrl { QString { ProjectUrl } };
}

QUrl SuHelp::issueTrackerUrl()
{
    return QUrl { QString { ProjectUrl } + QStringLiteral("/issues") };
}

bool SuHelp::openUserManual(QWidget* parent)
{
    const QUrl url = userManualUrl();
    if (QDesktopServices::openUrl(url))
    {
        return true;
    }
    if (parent)
    {
        QMessageBox::warning(parent, QCoreApplication::translate("SuHelp", "User Manual"),
                             QCoreApplication::translate("SuHelp", "Could not open the user manual at %1.")
                                 .arg(url.toString()));
    }
    return false;
}

QT_END_NAMESPACE
