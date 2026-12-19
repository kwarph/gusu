// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebuggerEntry.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

QT_BEGIN_NAMESPACE

QJsonObject SuDebuggerEntry::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("name"), name);
    object.insert(QStringLiteral("path"), path);
    object.insert(QStringLiteral("type"), type);
    object.insert(QStringLiteral("abi"), abi);
    object.insert(QStringLiteral("version"), version);
    object.insert(QStringLiteral("workingDirectory"), workingDirectory);
    object.insert(QStringLiteral("adapterProgram"), adapterProgram);
    object.insert(QStringLiteral("adapterArguments"), QJsonArray::fromStringList(adapterArguments));
    object.insert(QStringLiteral("dapSupported"), dapSupported);
    object.insert(QStringLiteral("source"), source);
    return object;
}

SuDebuggerEntry SuDebuggerEntry::fromJson(const QJsonObject& object)
{
    SuDebuggerEntry entry;
    entry.id = object.value(QStringLiteral("id")).toString();
    entry.name = object.value(QStringLiteral("name")).toString();
    entry.path = object.value(QStringLiteral("path")).toString();
    entry.type = object.value(QStringLiteral("type")).toString();
    entry.abi = object.value(QStringLiteral("abi")).toString();
    entry.version = object.value(QStringLiteral("version")).toString();
    entry.workingDirectory = object.value(QStringLiteral("workingDirectory")).toString();
    entry.adapterProgram = object.value(QStringLiteral("adapterProgram")).toString();
    for (const QJsonValue& value : object.value(QStringLiteral("adapterArguments")).toArray())
    {
        entry.adapterArguments.append(value.toString());
    }
    entry.dapSupported = object.value(QStringLiteral("dapSupported")).toBool(true);
    entry.source = object.value(QStringLiteral("source")).toString();
    return entry;
}

QList<SuDebuggerEntry> debuggerEntriesFromJson(const QString& json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (!document.isArray())
    {
        return {};
    }

    QList<SuDebuggerEntry> entries;
    for (const QJsonValue& value : document.array())
    {
        if (value.isObject())
        {
            const SuDebuggerEntry entry = SuDebuggerEntry::fromJson(value.toObject());
            if (!entry.id.isEmpty())
            {
                entries.append(entry);
            }
        }
    }
    return entries;
}

QString debuggerEntriesToJson(const QList<SuDebuggerEntry>& entries)
{
    QJsonArray array;
    for (const SuDebuggerEntry& entry : entries)
    {
        array.append(entry.toJson());
    }
    return QString::fromUtf8(QJsonDocument { array }.toJson(QJsonDocument::Compact));
}

QT_END_NAMESPACE
