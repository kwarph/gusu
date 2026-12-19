// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCompilerEntry.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>

QT_BEGIN_NAMESPACE

QJsonObject SuCompilerEntry::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("name"), name);
    object.insert(QStringLiteral("type"), type);
    object.insert(QStringLiteral("cCompiler"), cCompiler);
    object.insert(QStringLiteral("cxxCompiler"), cxxCompiler);
    object.insert(QStringLiteral("platformCodegenFlags"), QJsonArray::fromStringList(platformCodegenFlags));
    object.insert(QStringLiteral("platformLinkerFlags"), QJsonArray::fromStringList(platformLinkerFlags));
    object.insert(QStringLiteral("abi"), abi);
    object.insert(QStringLiteral("targetTriple"), targetTriple);
    object.insert(QStringLiteral("toolchainName"), toolchainName);
    object.insert(QStringLiteral("toolchainFile"), toolchainFile);
    object.insert(QStringLiteral("sysroot"), sysroot);
    object.insert(QStringLiteral("version"), version);
    object.insert(QStringLiteral("source"), source);
    return object;
}

SuCompilerEntry SuCompilerEntry::fromJson(const QJsonObject& object)
{
    SuCompilerEntry entry;
    entry.id = object.value(QStringLiteral("id")).toString();
    entry.name = object.value(QStringLiteral("name")).toString();
    entry.type = object.value(QStringLiteral("type")).toString();
    entry.cCompiler = object.value(QStringLiteral("cCompiler")).toString();
    entry.cxxCompiler = object.value(QStringLiteral("cxxCompiler")).toString();
    for (const QJsonValue& value : object.value(QStringLiteral("platformCodegenFlags")).toArray())
    {
        entry.platformCodegenFlags.append(value.toString());
    }
    for (const QJsonValue& value : object.value(QStringLiteral("platformLinkerFlags")).toArray())
    {
        entry.platformLinkerFlags.append(value.toString());
    }
    entry.abi = object.value(QStringLiteral("abi")).toString();
    entry.targetTriple = object.value(QStringLiteral("targetTriple")).toString();
    entry.toolchainName = object.value(QStringLiteral("toolchainName")).toString();
    entry.toolchainFile = object.value(QStringLiteral("toolchainFile")).toString();
    entry.sysroot = object.value(QStringLiteral("sysroot")).toString();
    entry.version = object.value(QStringLiteral("version")).toString();
    entry.source = object.value(QStringLiteral("source")).toString();
    return entry;
}

QList<SuCompilerEntry> compilerEntriesFromJson(const QString& json)
{
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8());
    if (!document.isArray())
    {
        return {};
    }

    QList<SuCompilerEntry> entries;
    for (const QJsonValue& value : document.array())
    {
        if (value.isObject())
        {
            const SuCompilerEntry entry = SuCompilerEntry::fromJson(value.toObject());
            if (!entry.id.isEmpty())
            {
                entries.append(entry);
            }
        }
    }
    return entries;
}

QString compilerEntriesToJson(const QList<SuCompilerEntry>& entries)
{
    QJsonArray array;
    for (const SuCompilerEntry& entry : entries)
    {
        array.append(entry.toJson());
    }
    return QString::fromUtf8(QJsonDocument { array }.toJson(QJsonDocument::Compact));
}

QT_END_NAMESPACE
