// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebuggerStore.h"

#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

QString SuDebuggerStore::entriesKey(const QString& scope)
{
    return QStringLiteral("gusu/debug/%1/debuggers").arg(scope);
}

QString SuDebuggerStore::defaultKey(const QString& scope)
{
    return QStringLiteral("gusu/debug/%1/default").arg(scope);
}

QList<SuDebuggerEntry> SuDebuggerStore::entries(const QString& scope)
{
    if (scope.isEmpty())
    {
        return {};
    }
    return debuggerEntriesFromJson(QcwSettings::get().value(entriesKey(scope)).toString());
}

void SuDebuggerStore::setEntries(const QString& scope, const QList<SuDebuggerEntry>& entries)
{
    if (scope.isEmpty())
    {
        return;
    }
    QcwSettings::get().setValue(entriesKey(scope), debuggerEntriesToJson(entries));
}

SuDebuggerEntry SuDebuggerStore::entry(const QString& scope, const QString& id)
{
    if (id.isEmpty())
    {
        return {};
    }
    for (const SuDebuggerEntry& candidate : entries(scope))
    {
        if (candidate.id == id)
        {
            return candidate;
        }
    }
    return {};
}

QString SuDebuggerStore::defaultId(const QString& scope)
{
    return QcwSettings::get().value(defaultKey(scope)).toString();
}

void SuDebuggerStore::setDefaultId(const QString& scope, const QString& id)
{
    if (id.isEmpty())
    {
        QcwSettings::get().remove(defaultKey(scope));
        return;
    }
    QcwSettings::get().setValue(defaultKey(scope), id);
}

SuDebuggerEntry SuDebuggerStore::defaultEntry(const QString& scope)
{
    const QString id = defaultId(scope);
    if (!id.isEmpty())
    {
        const SuDebuggerEntry configured = entry(scope, id);
        if (configured.isValid())
        {
            return configured;
        }
    }
    const QList<SuDebuggerEntry> all = entries(scope);
    return all.isEmpty() ? SuDebuggerEntry {} : all.first();
}

QT_END_NAMESPACE
