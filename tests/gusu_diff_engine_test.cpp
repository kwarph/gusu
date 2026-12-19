// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuDiffEngine: line alignment, replacements, hunks, options and the coarse fallback.

#include "SuDiffEngine.h"

#include <QTextStream>

#include <algorithm>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

QStringList rowKinds(const SuDiffResult& result)
{
    QStringList kinds;
    for (const SuDiffRow& row : result.rows)
    {
        switch (row.kind)
        {
        case SuDiffRowKind::Context:
            kinds.append(QStringLiteral("="));
            break;
        case SuDiffRowKind::Added:
            kinds.append(QStringLiteral("+"));
            break;
        case SuDiffRowKind::Removed:
            kinds.append(QStringLiteral("-"));
            break;
        case SuDiffRowKind::Changed:
            kinds.append(QStringLiteral("~"));
            break;
        }
    }
    return kinds;
}

QString line(const QString& text, int index)
{
    const QStringList lines = text.split(QLatin1Char { '\n' });
    return index >= 0 && index < lines.size() ? lines.at(index) : QString {};
}
} // namespace

int main()
{
    {
        const SuDiffResult same =
            SuDiffEngine::compute(QStringLiteral("alpha\nbeta\n"), QStringLiteral("alpha\nbeta\n"));
        check(rowKinds(same) == QStringList { QStringLiteral("="), QStringLiteral("=") },
              QStringLiteral("identical files are context rows"));
        check(same.hunks.isEmpty() && same.stats.added == 0 && same.stats.removed == 0 && same.stats.changed == 0,
              QStringLiteral("identical files have no hunks or statistics"));
        check(!same.coarse, QStringLiteral("an identical comparison is exact"));
    }

    {
        const SuDiffResult trailing = SuDiffEngine::compute(QStringLiteral("alpha\n"), QStringLiteral("alpha"));
        check(rowKinds(trailing) == QStringList { QStringLiteral("=") },
              QStringLiteral("a trailing newline does not create an extra line"));
    }

    {
        const SuDiffResult added = SuDiffEngine::compute(QStringLiteral("a\nb\n"), QStringLiteral("a\nx\nb\n"));
        check(rowKinds(added) == QStringList { QStringLiteral("="), QStringLiteral("+"), QStringLiteral("=") },
              QStringLiteral("an inserted line is an Added row"));
        check(added.stats.added == 1 && added.stats.removed == 0 && added.stats.changed == 0,
              QStringLiteral("the added line is counted"));
        check(added.rows.at(1).leftLine == -1 && added.rows.at(1).rightLine == 1 &&
                  added.rows.at(1).rightText == QStringLiteral("x"),
              QStringLiteral("the added row carries only the right line"));
    }

    {
        const SuDiffResult removed = SuDiffEngine::compute(QStringLiteral("a\nx\nb\n"), QStringLiteral("a\nb\n"));
        check(rowKinds(removed) == QStringList { QStringLiteral("="), QStringLiteral("-"), QStringLiteral("=") },
              QStringLiteral("a deleted line is a Removed row"));
        check(removed.rows.at(1).leftLine == 1 && removed.rows.at(1).rightLine == -1,
              QStringLiteral("the removed row carries only the left line"));
    }

    {
        const SuDiffResult changed = SuDiffEngine::compute(QStringLiteral("a\nb\nc\n"), QStringLiteral("a\nB\nc\n"));
        check(rowKinds(changed) == QStringList { QStringLiteral("="), QStringLiteral("~"), QStringLiteral("=") },
              QStringLiteral("a replaced line is one Changed row"));
        check(changed.stats.changed == 1 && changed.rows.at(1).leftText == QStringLiteral("b") &&
                  changed.rows.at(1).rightText == QStringLiteral("B"),
              QStringLiteral("the changed row keeps both texts"));
    }

    {
        const QString left = QStringLiteral("a\nb\nc\nd\n");
        const QString right = QStringLiteral("a\nx\ny\nd\n");
        const SuDiffResult replaced = SuDiffEngine::compute(left, right);
        check(rowKinds(replaced) ==
                  QStringList { QStringLiteral("="), QStringLiteral("~"), QStringLiteral("~"), QStringLiteral("=") },
              QStringLiteral("a multi-line replacement pairs rows as Changed"));
        check(replaced.stats.changed == 2 && replaced.stats.added == 0 && replaced.stats.removed == 0,
              QStringLiteral("paired replacements count as Changed only"));
    }

    {
        const SuDiffResult fromEmpty = SuDiffEngine::compute(QString(), QStringLiteral("a\nb\n"));
        check(rowKinds(fromEmpty) == QStringList { QStringLiteral("+"), QStringLiteral("+") },
              QStringLiteral("an empty left side produces Added rows"));
        const SuDiffResult bothEmpty = SuDiffEngine::compute(QString(), QString());
        check(bothEmpty.rows.isEmpty() && bothEmpty.hunks.isEmpty(), QStringLiteral("two empty texts produce no rows"));
    }

    {
        const SuDiffResult crlf = SuDiffEngine::compute(QStringLiteral("a\r\nb\r\n"), QStringLiteral("a\nb\n"));
        check(crlf.rows.size() == 2 && crlf.rows.at(0).kind == SuDiffRowKind::Changed,
              QStringLiteral("the engine treats a CR as part of the line text"));
    }

    {
        SuDiffOptions options;
        options.ignoreWhitespace = true;
        const SuDiffResult whitespace =
            SuDiffEngine::compute(QStringLiteral("a  b\n"), QStringLiteral("a b\n"), options);
        check(whitespace.hunks.isEmpty(), QStringLiteral("ignoreWhitespace collapses runs of spaces"));
        check(whitespace.rows.at(0).leftText == QStringLiteral("a  b"),
              QStringLiteral("the row keeps the original whitespace"));

        options = {};
        options.ignoreCase = true;
        const SuDiffResult caseDiff =
            SuDiffEngine::compute(QStringLiteral("Alpha\n"), QStringLiteral("alpha\n"), options);
        check(caseDiff.hunks.isEmpty(), QStringLiteral("ignoreCase matches case-folded lines"));
    }

    {
        QString left;
        QString right;
        for (int index = 0; index < 10; ++index)
        {
            left += QStringLiteral("line %1\n").arg(index);
            right += index == 2 || index == 7 ? QStringLiteral("changed %1\n").arg(index) :
                                                QStringLiteral("line %1\n").arg(index);
        }
        SuDiffOptions options;
        options.contextLines = 1;
        const SuDiffResult grouped = SuDiffEngine::compute(left, right, options);
        check(grouped.hunks.size() == 2, QStringLiteral("distant changes produce separate hunks"));
        check(grouped.hunks.at(0).firstRow == 1 && grouped.hunks.at(0).rowCount == 3,
              QStringLiteral("the first hunk carries one context row on each side"));
        check(grouped.hunks.at(1).leftLine == 6 && grouped.hunks.at(1).rightLine == 6,
              QStringLiteral("the second hunk starts at the changed source line minus context"));
        check(!grouped.coarse, QStringLiteral("the grouped comparison stays exact"));
    }

    {
        const SuDiffResult unicode =
            SuDiffEngine::compute(QStringLiteral("中文\nemoji 😀\n"), QStringLiteral("中文\nemoji 😃\n"));
        check(unicode.rows.size() == 2 && unicode.rows.at(1).kind == SuDiffRowKind::Changed,
              QStringLiteral("unicode lines compare by QString value"));
        check(unicode.rows.at(1).leftText == QStringLiteral("emoji 😀"),
              QStringLiteral("unicode text survives the row model"));
    }

    {
        QString left;
        QString right;
        for (int index = 0; index < 2200; ++index)
        {
            left += QStringLiteral("left %1\n").arg(index);
            right += QStringLiteral("right %1\n").arg(index);
        }
        const SuDiffResult coarse = SuDiffEngine::compute(left, right);
        check(coarse.coarse, QStringLiteral("a comparison past the edit budget falls back to coarse rows"));
        check(!coarse.rows.isEmpty(), QStringLiteral("the coarse fallback still returns rows"));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
