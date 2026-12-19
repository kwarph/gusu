// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMarkdownOutlineModel.h"

QT_BEGIN_NAMESPACE

SuMarkdownOutlineModel::SuMarkdownOutlineModel(QObject* parent) :
    SuOutlineModel { parent }
{
}

void SuMarkdownOutlineModel::rebuild(const QString& text, const SuMarkdownRenderer::Result& result)
{
    clearRows();

    const QList<SuMarkdownRenderer::Heading>& headings = result.headings;
    QList<QModelIndex> stack;
    QList<int> stackLevels;
    for (int index = 0; index < headings.size(); ++index)
    {
        const SuMarkdownRenderer::Heading& heading = headings.at(index);
        int rangeEnd = qMax(heading.lineStart, text.size() - 1);
        for (int next = index + 1; next < headings.size(); ++next)
        {
            if (headings.at(next).level <= heading.level)
            {
                rangeEnd = qMax(heading.lineStart, headings.at(next).lineStart - 1);
                break;
            }
        }

        while (!stackLevels.isEmpty() && stackLevels.last() >= heading.level)
        {
            stackLevels.removeLast();
            stack.removeLast();
        }

        SuOutlineEntry entry;
        entry.name = heading.text;
        entry.display = heading.text;
        entry.position = heading.position;
        entry.rangeStart = heading.lineStart;
        entry.rangeEnd = rangeEnd;
        entry.highlightEnd = heading.textEnd;

        const QModelIndex parent = stack.isEmpty() ? QModelIndex {} : stack.last();
        const QModelIndex added = addEntry(entry, parent);
        stackLevels.append(heading.level);
        stack.append(added);
    }
}

QT_END_NAMESPACE
