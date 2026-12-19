// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeOutlineModel.h"

#include "SuCmakeFileModel.h"

QT_BEGIN_NAMESPACE

SuCmakeOutlineModel::SuCmakeOutlineModel(QObject* parent) :
    SuOutlineModel { parent }
{
}

void SuCmakeOutlineModel::rebuild(const SuCmakeFileModel& model)
{
    clearRows();
    if (!model.isParsed())
    {
        return;
    }

    // Functions and macros first, in source order: they are what a build script author navigates.
    for (const SuCmakeCommand& command : model.commands())
    {
        if (command.name != QLatin1String("function") && command.name != QLatin1String("macro"))
        {
            continue;
        }
        if (command.arguments.isEmpty())
        {
            continue;
        }
        const SuCmakeArgument& name = command.arguments.first();
        SuOutlineEntry entry;
        entry.name = name.value;
        entry.display = QStringLiteral("%1 %2").arg(command.name, name.value);
        entry.position = name.start;
        entry.rangeStart = command.start;
        entry.rangeEnd = command.blockEnd > command.start ? command.blockEnd : command.end;
        addEntry(entry);
    }

    // One row per target, its literal sources as children.
    for (const QString& targetName : model.targetNames())
    {
        SuOutlineEntry target;
        target.name = targetName;
        target.display = targetName;
        int targetStart = -1;
        int targetEnd = -1;
        QStringList sourceLabels;
        QList<SuOutlineEntry> children;
        for (const SuCmakeSourceList& list : model.sourceLists())
        {
            if (list.targetName != targetName || list.commandIndex < 0 || list.commandIndex >= model.commands().size())
            {
                continue;
            }
            const SuCmakeCommand& command = model.commands().at(list.commandIndex);
            targetStart = targetStart < 0 ? command.start : qMin(targetStart, command.start);
            targetEnd = targetEnd < 0 ? command.end : qMax(targetEnd, command.end);
            for (const SuCmakeArgument& source : list.sources)
            {
                if (sourceLabels.contains(source.value))
                {
                    continue;
                }
                sourceLabels.append(source.value);
                SuOutlineEntry child;
                child.name = source.value;
                child.position = source.start;
                child.rangeStart = source.start;
                child.rangeEnd = source.end;
                children.append(child);
            }
        }
        if (targetStart < 0)
        {
            continue;
        }
        target.position = targetStart;
        target.rangeStart = targetStart;
        target.rangeEnd = targetEnd;
        const QModelIndex parent = addEntry(target);
        for (const SuOutlineEntry& child : children)
        {
            addEntry(child, parent);
        }
    }
}

QT_END_NAMESPACE
