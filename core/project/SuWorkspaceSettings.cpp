// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuWorkspaceSettings.h"

#include <QSettings>

QT_BEGIN_NAMESPACE

namespace
{

QSettings store()
{
    return QSettings {};
}

QString key(QLatin1String name)
{
    return QStringLiteral("%1/%2").arg(QString { SuWorkspaceSettings::WorkspaceGroup }, QString { name });
}

} // namespace

QString SuWorkspaceSettings::lastWorkspace()
{
    return store().value(key(LastWorkspace)).toString();
}

void SuWorkspaceSettings::setLastWorkspace(const QString& workspace)
{
    QSettings settings = store();
    if (workspace.isEmpty())
    {
        settings.remove(key(LastWorkspace));
    }
    else
    {
        settings.setValue(key(LastWorkspace), workspace);
    }
    settings.sync();
}

bool SuWorkspaceSettings::askAtStartup()
{
    return store().value(AskAtStartupKey, false).toBool();
}

void SuWorkspaceSettings::setAskAtStartup(bool ask)
{
    QSettings settings = store();
    settings.setValue(AskAtStartupKey, ask);
    settings.sync();
}

QT_END_NAMESPACE
