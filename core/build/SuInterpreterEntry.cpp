// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuInterpreterEntry.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QT_BEGIN_NAMESPACE

QJsonObject SuInterpreterEntry::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("name"), name);
    object.insert(QStringLiteral("kind"), kind);
    object.insert(QStringLiteral("executable"), executable);
    object.insert(QStringLiteral("environmentPath"), environmentPath);
    object.insert(QStringLiteral("baseExecutable"), baseExecutable);
    object.insert(QStringLiteral("version"), version);
    object.insert(QStringLiteral("abi"), abi);
    object.insert(QStringLiteral("source"), source);
    return object;
}

SuInterpreterEntry SuInterpreterEntry::fromJson(const QJsonObject& object)
{
    SuInterpreterEntry entry;
    entry.id = object.value(QStringLiteral("id")).toString();
    entry.name = object.value(QStringLiteral("name")).toString();
    entry.kind = object.value(QStringLiteral("kind")).toString();
    entry.executable = object.value(QStringLiteral("executable")).toString();
    entry.environmentPath = object.value(QStringLiteral("environmentPath")).toString();
    entry.baseExecutable = object.value(QStringLiteral("baseExecutable")).toString();
    entry.version = object.value(QStringLiteral("version")).toString();
    entry.abi = object.value(QStringLiteral("abi")).toString();
    entry.source = object.value(QStringLiteral("source")).toString();
    return entry;
}

QList<SuInterpreterEntry> interpreterEntriesFromJson(const QString& json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (!document.isArray())
    {
        return {};
    }

    QList<SuInterpreterEntry> entries;
    for (const QJsonValue& value : document.array())
    {
        if (value.isObject())
        {
            const SuInterpreterEntry entry = SuInterpreterEntry::fromJson(value.toObject());
            if (!entry.id.isEmpty())
            {
                entries.append(entry);
            }
        }
    }
    return entries;
}

QString interpreterEntriesToJson(const QList<SuInterpreterEntry>& entries)
{
    QJsonArray array;
    for (const SuInterpreterEntry& entry : entries)
    {
        array.append(entry.toJson());
    }
    return QString::fromUtf8(QJsonDocument { array }.toJson(QJsonDocument::Compact));
}

QT_END_NAMESPACE
