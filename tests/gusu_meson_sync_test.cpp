// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMesonFileModel.h"

#include <QTextStream>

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
} // namespace

int main()
{
    const QString text = QStringLiteral(
        "project('demo', 'cpp')\n"
        "executable('demo', 'main.cpp', 'util.cpp', install: true)\n");
    SuMesonFileModel model { text };
    check(!model.hasErrors(), QStringLiteral("the literal target parses"));
    check(model.targets().size() == 1 && model.sources().size() == 2, QStringLiteral("both sources are found"));
    const SuMesonSource* util = model.sourceFor(QStringLiteral("util.cpp"));
    check(util != nullptr, QStringLiteral("a source can be looked up"));
    const QString added = model.withSourceAdded(QStringLiteral("new.cpp"));
    check(added.contains(QStringLiteral("\n  'new.cpp'")) && added.contains(QStringLiteral("install: true")),
          QStringLiteral("a source is inserted on its own line before the keyword arguments"));
    if (util)
    {
        check(!model.withSourceRemoved(*util).contains(QStringLiteral("'util.cpp'")),
              QStringLiteral("a source is removed with its comma"));
        check(model.withSourceReplaced(*util, QStringLiteral("renamed.cpp")).contains(QStringLiteral("'renamed.cpp'")),
              QStringLiteral("a source value is replaced"));
    }

    SuMesonFileModel files { QStringLiteral("executable('demo', files('a.cpp', 'b.cpp'))\n") };
    check(!files.hasErrors() && files.sources().size() == 2 && files.sources().first().inFiles,
          QStringLiteral("files() sources are editable"));

    SuMesonFileModel multiline { QStringLiteral(
        "executable(\n"
        "  'demo',\n"
        "  'main.cpp',\n"
        "  'util.cpp',\n"
        ")\n") };
    check(!multiline.hasErrors() && multiline.sources().size() == 2,
          QStringLiteral("a multiline source list parses"));
    const QString multilineAdded = multiline.withSourceAdded(QStringLiteral("new.cpp"));
    check(multilineAdded.contains(QStringLiteral("\n  'new.cpp'")),
          QStringLiteral("a source is added on its own line to a multiline list"));
    const SuMesonSource* multilineUtil = multiline.sourceFor(QStringLiteral("util.cpp"));
    check(multilineUtil && !multiline.withSourceRemoved(*multilineUtil).contains(QStringLiteral("'util.cpp'")),
          QStringLiteral("a source is removed from a multiline list"));

    SuMesonFileModel dynamic { QStringLiteral("sources = files('a.cpp')\nexecutable('demo', sources)\n") };
    check(!dynamic.hasErrors() && dynamic.targets().first().dynamic, QStringLiteral("a variable source is dynamic"));

    SuMesonFileModel multiple { QStringLiteral("executable('a', 'a.cpp')\nexecutable('b', 'b.cpp')\n") };
    check(multiple.hasErrors(), QStringLiteral("multiple targets are refused"));

    return failures == 0 ? 0 : 1;
}
