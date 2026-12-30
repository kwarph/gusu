// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuInterpreterStore.h"

#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

QString SuInterpreterStore::entriesKey(const QString& providerId)
{
    return QStringLiteral("gusu/toolchain/%1/interpreters").arg(providerId);
}

QList<SuInterpreterEntry> SuInterpreterStore::entries(const QString& providerId)
{
    if (providerId.isEmpty())
    {
        return {};
    }
    return interpreterEntriesFromJson(QcwSettings::get().value(entriesKey(providerId)).toString());
}

void SuInterpreterStore::setEntries(const QString& providerId, const QList<SuInterpreterEntry>& entries)
{
    if (providerId.isEmpty())
    {
        return;
    }
    QcwSettings::get().setValue(entriesKey(providerId), interpreterEntriesToJson(entries));
}

SuInterpreterEntry SuInterpreterStore::entry(const QString& providerId, const QString& id)
{
    if (id.isEmpty())
    {
        return {};
    }
    for (const SuInterpreterEntry& candidate : entries(providerId))
    {
        if (candidate.id == id)
        {
            return candidate;
        }
    }
    return {};
}

QT_END_NAMESPACE
