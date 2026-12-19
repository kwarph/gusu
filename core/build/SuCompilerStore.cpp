// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCompilerStore.h"

#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

QString SuCompilerStore::entriesKey(const QString& providerId)
{
    return QStringLiteral("gusu/toolchain/%1/entries").arg(providerId);
}

QList<SuCompilerEntry> SuCompilerStore::entries(const QString& providerId)
{
    if (providerId.isEmpty())
    {
        return {};
    }
    return compilerEntriesFromJson(QcwSettings::get().value(entriesKey(providerId)).toString());
}

void SuCompilerStore::setEntries(const QString& providerId, const QList<SuCompilerEntry>& entries)
{
    if (providerId.isEmpty())
    {
        return;
    }
    QcwSettings::get().setValue(entriesKey(providerId), compilerEntriesToJson(entries));
}

SuCompilerEntry SuCompilerStore::entry(const QString& providerId, const QString& id)
{
    if (id.isEmpty())
    {
        return {};
    }
    for (const SuCompilerEntry& candidate : entries(providerId))
    {
        if (candidate.id == id)
        {
            return candidate;
        }
    }
    return {};
}

QT_END_NAMESPACE
