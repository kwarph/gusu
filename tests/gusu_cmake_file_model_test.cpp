// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuCmakeFileModel: parsing a CMake build file into targets/lists, and the golden text edits the
// synchronizer applies. No disk access, no cmake process.

#include "SuCmakeFileModel.h"
#include "SuTextTypes.h"

#include <QCoreApplication>
#include <QElapsedTimer>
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

int offsetFor(const QString& text, const SuTextPosition& position)
{
    int offset = 0;
    int line = 0;
    while (offset < text.size() && line < position.line)
    {
        if (text.at(offset) == QLatin1Char('\n'))
        {
            ++line;
        }
        ++offset;
    }
    return qMin(text.size(), offset + position.character);
}

/// Applies the plan's edits the way SuDocument does: right-to-left, refusing a stale range.
QString applyEdits(const QString& text, const QList<SuTextEdit>& edits)
{
    struct Span
    {
        int start { 0 };
        int end { 0 };
        SuTextEdit edit;
    };
    QList<Span> spans;
    for (const SuTextEdit& edit : edits)
    {
        spans.append({ offsetFor(text, edit.range.start), offsetFor(text, edit.range.end), edit });
    }
    std::sort(spans.begin(), spans.end(), [](const Span& left, const Span& right)
    {
        return left.start < right.start;
    });
    QString result = text;
    for (int i = spans.size() - 1; i >= 0; --i)
    {
        const Span& span = spans.at(i);
        if (!span.edit.expected.isEmpty() && result.mid(span.start, span.end - span.start) != span.edit.expected)
        {
            return QStringLiteral("<stale edit>");
        }
        result.replace(span.start, span.end - span.start, span.edit.replacement);
    }
    return result;
}

const SuCmakeSourceList* listFor(const SuCmakeFileModel& model, const QString& target, const QString& fileSetName = {})
{
    for (const SuCmakeSourceList& list : model.sourceLists())
    {
        if (list.targetName == target && list.fileSetName == fileSetName)
        {
            return &list;
        }
    }
    return nullptr;
}

QString sourcesOf(const SuCmakeSourceList& list)
{
    QStringList values;
    for (const SuCmakeArgument& source : list.sources)
    {
        values.append(source.value);
    }
    return values.join(QLatin1Char(','));
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    // --- A generated project: one literal target, one literal source --------------------
    {
        const QString text = QStringLiteral("cmake_minimum_required(VERSION 3.20)\n"
                                            "project(demo LANGUAGES CXX)\n"
                                            "add_executable(demo main.cpp)\n");
        SuCmakeFileModel model { text };
        check(model.isParsed() && !model.hasErrors(), QStringLiteral("the generated project parses"));
        check(model.targetNames() == QStringList { QStringLiteral("demo") }, QStringLiteral("one target is found"));
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("demo"));
        check(list != nullptr, QStringLiteral("the target has a source list"));
        if (list)
        {
            check(sourcesOf(*list) == QStringLiteral("main.cpp"), QStringLiteral("the literal source is found"));
            const SuCmakeEditPlan plan = model.planAdd(*list, QStringLiteral("util.cpp"));
            check(plan.ok() && plan.edits.size() == 1, QStringLiteral("adding a source plans one edit"));
            const QString after = applyEdits(text, plan.edits);
            check(after == QStringLiteral("cmake_minimum_required(VERSION 3.20)\n"
                                          "project(demo LANGUAGES CXX)\n"
                                          "add_executable(demo main.cpp\n"
                                          "    util.cpp\n"
                                          ")\n"),
                  QStringLiteral("a single-line list gets the new source on its own line"));
        }
    }

    // --- Multiline list with a trailing comment ------------------------------------------
    {
        const QString text = QStringLiteral("add_executable(demo main.cpp\n"
                                            "  util.cpp # keep\n"
                                            ")\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("demo"));
        check(list != nullptr, QStringLiteral("the multiline target is found"));
        if (list)
        {
            const QString after = applyEdits(text, model.planAdd(*list, QStringLiteral("added.cpp")).edits);
            check(after == QStringLiteral("add_executable(demo main.cpp\n"
                                          "  util.cpp # keep\n"
                                          "  added.cpp\n"
                                          ")\n"),
                  QStringLiteral("a trailing comment keeps its line and the new argument gets its own"));
        }
    }

    // --- Duplicate add is a no-op ---------------------------------------------------------
    {
        const QString text = QStringLiteral("add_library(lib a.cpp b.cpp)\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("lib"));
        check(list && model.planAdd(*list, QStringLiteral("a.cpp")).ok() &&
                  model.planAdd(*list, QStringLiteral("a.cpp")).edits.isEmpty(),
              QStringLiteral("adding a listed source does nothing"));
        check(list && model.planAdd(*list, QStringLiteral("./a.cpp")).edits.isEmpty(),
              QStringLiteral("the duplicate check normalizes a leading ./"));
    }

    // --- Removal --------------------------------------------------------------------------
    {
        const QString text = QStringLiteral("add_executable(demo\n"
                                            "  main.cpp\n"
                                            "  util.cpp\n"
                                            ")\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("demo"));
        check(list != nullptr, QStringLiteral("the removal target is found"));
        if (list)
        {
            const QString after = applyEdits(text, model.planRemove(*list, QStringLiteral("main.cpp")).edits);
            check(after == QStringLiteral("add_executable(demo\n"
                                          "  util.cpp\n"
                                          ")\n"),
                  QStringLiteral("removing a line-owning source leaves no blank line"));
            SuCmakeFileModel afterModel { after };
            const SuCmakeSourceList* afterList = listFor(afterModel, QStringLiteral("demo"));
            const QString again =
                afterList ? applyEdits(after, afterModel.planRemove(*afterList, QStringLiteral("main.cpp")).edits) :
                            QStringLiteral("<no list>");
            check(again == after, QStringLiteral("removing an absent source is a no-op"));
        }
    }

    // --- set() resolution: the gusu style -------------------------------------------------
    {
        const QString text = QStringLiteral("set(TARGET core)\n"
                                            "add_library(${TARGET} SHARED)\n"
                                            "target_sources(${TARGET} PRIVATE\n"
                                            "  a.cpp\n"
                                            "  b.cpp\n"
                                            ")\n");
        SuCmakeFileModel model { text };
        check(model.targetNames() == QStringList { QStringLiteral("core") },
              QStringLiteral("a same-file set() resolves the target name"));
        const SuCmakeSourceList* declaration = listFor(model, QStringLiteral("core"));
        const SuCmakeSourceList* sources = nullptr;
        for (const SuCmakeSourceList& list : model.sourceLists())
        {
            if (list.targetName == QStringLiteral("core") && !list.sources.isEmpty())
            {
                sources = &list;
            }
        }
        check(declaration != nullptr && sources != nullptr,
              QStringLiteral("the declaration and the target_sources list are both found"));
        if (sources)
        {
            check(sourcesOf(*sources) == QStringLiteral("a.cpp,b.cpp"),
                  QStringLiteral("target_sources sources are found"));
            const QString after = applyEdits(text, model.planAdd(*sources, QStringLiteral("c.cpp")).edits);
            check(after.contains(QStringLiteral("  b.cpp\n  c.cpp\n)\n")),
                  QStringLiteral("target_sources insertion keeps the multiline layout"));
        }
    }

    // --- Keywords are not sources ---------------------------------------------------------
    {
        const QString text = QStringLiteral("add_executable(demo WIN32 EXCLUDE_FROM_ALL main.cpp)\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("demo"));
        check(list && sourcesOf(*list) == QStringLiteral("main.cpp"),
              QStringLiteral("target keywords are not sources"));
    }

    // --- Qt target commands ---------------------------------------------------------------
    {
        const QString text = QStringLiteral("qt_add_executable(app main.cpp)\n");
        SuCmakeFileModel model { text };
        check(model.targetNames() == QStringList { QStringLiteral("app") },
              QStringLiteral("qt_add_executable declares a target"));
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("app"));
        check(list && sourcesOf(*list) == QStringLiteral("main.cpp"),
              QStringLiteral("qt_add_executable lists its literal sources"));
        if (list)
        {
            const QString after = applyEdits(text, model.planAdd(*list, QStringLiteral("util.cpp")).edits);
            check(after == QStringLiteral("qt_add_executable(app main.cpp\n"
                                          "    util.cpp\n"
                                          ")\n"),
                  QStringLiteral("a source is appended to qt_add_executable"));
        }

        const QString quoted = QStringLiteral("qt_add_executable(app MANUAL_FINALIZATION main.cpp)\n");
        SuCmakeFileModel quotedModel { quoted };
        const SuCmakeSourceList* quotedList = listFor(quotedModel, QStringLiteral("app"));
        check(quotedList && sourcesOf(*quotedList) == QStringLiteral("main.cpp"),
              QStringLiteral("MANUAL_FINALIZATION is a keyword, not a source"));
    }

    {
        const QString text = QStringLiteral("qt_add_library(lib SHARED a.cpp b.cpp)\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("lib"));
        check(list && sourcesOf(*list) == QStringLiteral("a.cpp,b.cpp"),
              QStringLiteral("qt_add_library lists its literal sources"));
        const QString after = list ? applyEdits(text, model.planAdd(*list, QStringLiteral("c.cpp")).edits) : QString {};
        check(after == QStringLiteral("qt_add_library(lib SHARED a.cpp b.cpp\n"
                                      "    c.cpp\n"
                                      ")\n"),
              QStringLiteral("a source is appended to qt_add_library"));
    }

    {
        const QString text = QStringLiteral("qt_add_plugin(myplugin SHARED CLASS_NAME MyPlugin\n"
                                            "    OUTPUT_TARGETS out_targets\n"
                                            "    myplugin.cpp\n"
                                            ")\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("myplugin"));
        check(list && sourcesOf(*list) == QStringLiteral("myplugin.cpp"),
              QStringLiteral("qt_add_plugin's CLASS_NAME/OUTPUT_TARGETS values are not sources"));
        const QString after =
            list ? applyEdits(text, model.planAdd(*list, QStringLiteral("extra.cpp")).edits) : QString {};
        check(after.contains(QStringLiteral("    myplugin.cpp\n    extra.cpp\n)")),
              QStringLiteral("a source is appended after qt_add_plugin's last source"));
        const std::optional<SuCmakeReference> classValue = model.referenceAt(text.indexOf(QStringLiteral("MyPlugin")));
        check(!classValue.has_value(), QStringLiteral("the CLASS_NAME value is not a file reference"));
        const std::optional<SuCmakeReference> source = model.referenceAt(text.indexOf(QStringLiteral("myplugin.cpp")));
        check(source.has_value() && source->value == QStringLiteral("myplugin.cpp"),
              QStringLiteral("a qt_add_plugin source is a file reference"));
    }

    {
        const QString text = QStringLiteral("qt6_add_library(lib STATIC a.cpp)\n");
        SuCmakeFileModel model { text };
        check(model.targetNames() == QStringList { QStringLiteral("lib") },
              QStringLiteral("the qt6_ spelling declares a target too"));
    }

    // --- FILE_SET: a header belongs to the header file set --------------------------------
    {
        const QString text = QStringLiteral("target_sources(app PRIVATE\n"
                                            "  a.cpp\n"
                                            "  FILE_SET headers TYPE HEADERS\n"
                                            "    BASE_DIRS include\n"
                                            "    FILES\n"
                                            "      a.h\n"
                                            "      b.h)\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* plain = listFor(model, QStringLiteral("app"));
        const SuCmakeSourceList* headers = listFor(model, QStringLiteral("app"), QStringLiteral("headers"));
        check(plain && sourcesOf(*plain) == QStringLiteral("a.cpp"),
              QStringLiteral("the plain target_sources run holds the source"));
        check(headers && headers->fileSetIsHeaders && sourcesOf(*headers) == QStringLiteral("a.h,b.h"),
              QStringLiteral("the FILE_SET run holds the headers and knows its type"));
        if (headers)
        {
            const QString after = applyEdits(text, model.planAdd(*headers, QStringLiteral("c.h")).edits);
            check(after.contains(QStringLiteral("      b.h\n      c.h\n)")),
                  QStringLiteral("adding a header stays inside the FILE_SET and gets its own line"));
        }
    }

    // --- Added sources stay in their directory block -------------------------------------
    {
        const QString text = QStringLiteral("target_sources(core PRIVATE\n"
                                            "    build/A.cpp\n"
                                            "    build/B.cpp\n"
                                            "\n"
                                            "    common/A.cpp\n"
                                            "    common/B.cpp\n"
                                            "\n"
                                            "    workbench/A.cpp\n"
                                            ")\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("core"));
        check(list != nullptr, QStringLiteral("the grouped source list is found"));
        if (list)
        {
            const QString after = applyEdits(text, model.planAdd(*list, QStringLiteral("common/C.cpp")).edits);
            check(after == QStringLiteral("target_sources(core PRIVATE\n"
                                          "    build/A.cpp\n"
                                          "    build/B.cpp\n"
                                          "\n"
                                          "    common/A.cpp\n"
                                          "    common/B.cpp\n"
                                          "    common/C.cpp\n"
                                          "\n"
                                          "    workbench/A.cpp\n"
                                          ")\n"),
                  QStringLiteral("an added source follows the last source in its directory block"));
        }
    }

    // --- Inline arguments keep their neighbours separated ---------------------------------
    {
        const QString text = QStringLiteral("add_executable(app a.cpp b.cpp c.cpp)\n");
        SuCmakeFileModel model { text };
        const SuCmakeSourceList* list = listFor(model, QStringLiteral("app"));
        check(list != nullptr, QStringLiteral("the inline list is found"));
        if (list)
        {
            const QString after = applyEdits(text, model.planRemove(*list, QStringLiteral("b.cpp")).edits);
            check(after == QStringLiteral("add_executable(app a.cpp c.cpp)\n"),
                  QStringLiteral("removing an inline middle argument keeps its neighbours apart"));
            const QString last = applyEdits(text, model.planRemove(*list, QStringLiteral("c.cpp")).edits);
            check(last == QStringLiteral("add_executable(app a.cpp b.cpp)\n"),
                  QStringLiteral("removing an inline last argument removes one separator"));
            const QString first = applyEdits(text, model.planRemove(*list, QStringLiteral("a.cpp")).edits);
            check(first == QStringLiteral("add_executable(app b.cpp c.cpp)\n"),
                  QStringLiteral("removing the first inline argument keeps the rest"));
        }
    }

    // --- Ctrl+click references ------------------------------------------------------------
    {
        const QString text = QStringLiteral("add_executable(app main.cpp)\n"
                                            "target_sources(app PRIVATE util.cpp)\n"
                                            "add_subdirectory(src)\n"
                                            "include(cmake/helpers.cmake)\n");
        SuCmakeFileModel model { text };
        const std::optional<SuCmakeReference> source = model.referenceAt(text.indexOf(QStringLiteral("main.cpp")) + 2);
        check(source.has_value() && source->kind == SuCmakeReference::Kind::File &&
                  source->value == QStringLiteral("main.cpp"),
              QStringLiteral("a source argument is a file reference"));
        check(!model.referenceAt(text.indexOf(QStringLiteral("app")) + 1).has_value(),
              QStringLiteral("the target name is not a file reference"));
        check(!model.referenceAt(text.indexOf(QStringLiteral("PRIVATE")) + 1).has_value(),
              QStringLiteral("a keyword is not a file reference"));
        const std::optional<SuCmakeReference> directory = model.referenceAt(text.indexOf(QStringLiteral("src)")) + 1);
        check(directory.has_value() && directory->kind == SuCmakeReference::Kind::Directory &&
                  directory->value == QStringLiteral("src"),
              QStringLiteral("add_subdirectory names a directory"));
        const std::optional<SuCmakeReference> included =
            model.referenceAt(text.indexOf(QStringLiteral("cmake/helpers.cmake")) + 3);
        check(included.has_value() && included->kind == SuCmakeReference::Kind::File &&
                  included->value == QStringLiteral("cmake/helpers.cmake"),
              QStringLiteral("include names a file"));
        check(!model.referenceAt(text.size() - 1).has_value(), QStringLiteral("the end of the file has no reference"));
        check(!model.referenceAt(0).has_value(), QStringLiteral("the command name is not a reference"));
    }

    // --- Bracket arguments ----------------------------------------------------------------
    {
        const QString text = QStringLiteral("add_executable(app [[main.cpp]])\n");
        SuCmakeFileModel model { text };
        const QList<SuCmakeCommand> commands = model.commandsNamed(QStringLiteral("add_executable"));
        check(commands.size() == 1, QStringLiteral("a command with a bracket argument is found"));
        const QList<SuCmakeArgument> arguments =
            commands.isEmpty() ? QList<SuCmakeArgument> {} : commands.first().arguments;
        check(arguments.size() == 2, QStringLiteral("the bracket argument is a separate argument"));
        check(!arguments.isEmpty() && arguments.last().kind == SuCmakeArgument::Kind::Bracket &&
                  arguments.last().value == QStringLiteral("main.cpp"),
              QStringLiteral("the bracket argument's content is captured"));
        const std::optional<SuCmakeReference> reference =
            model.referenceAt(text.indexOf(QStringLiteral("[[main.cpp]]")) + 4);
        check(reference.has_value() && reference->value == QStringLiteral("main.cpp"),
              QStringLiteral("a bracket argument is a file reference"));
    }

    // --- Quoting --------------------------------------------------------------------------
    {
        check(SuCmakeFileModel::argumentFor(QStringLiteral("src/a.cpp")) == QStringLiteral("src/a.cpp"),
              QStringLiteral("a plain path stays unquoted"));
        check(SuCmakeFileModel::argumentFor(QStringLiteral("src/a b.cpp")) == QStringLiteral("\"src/a b.cpp\""),
              QStringLiteral("a path with a space is quoted"));
        check(SuCmakeFileModel::argumentFor(QStringLiteral("src/a;b.cpp")) == QStringLiteral("\"src/a;b.cpp\""),
              QStringLiteral("a path with a semicolon is quoted"));
        check(SuCmakeFileModel::isHeaderPath(QStringLiteral("x.hpp")) &&
                  SuCmakeFileModel::isSourcePath(QStringLiteral("x.hpp")) &&
                  !SuCmakeFileModel::isSourcePath(QStringLiteral("x.txt")),
              QStringLiteral("headers and sources are classified by suffix"));
    }

    // --- A broken file is never edited ----------------------------------------------------
    {
        const QString text = QStringLiteral("add_executable(app main.cpp)\n)\n");
        SuCmakeFileModel model { text };
        check(model.hasErrors(), QStringLiteral("a file with a syntax error is marked"));
        check(!model.sourceLists().isEmpty(), QStringLiteral("the parsed command is still found"));
        const SuCmakeEditPlan plan = model.sourceLists().isEmpty() ?
                                         SuCmakeEditPlan {} :
                                         model.planAdd(model.sourceLists().first(), QStringLiteral("x.cpp"));
        check(!plan.ok(), QStringLiteral("planning refuses a file with a syntax error"));
    }

    // --- add_subdirectory rename ----------------------------------------------------------
    {
        const QString text = QStringLiteral("add_subdirectory(src)\n");
        SuCmakeFileModel model { text };
        const QList<SuCmakeCommand> commands = model.commandsNamed(QStringLiteral("add_subdirectory"));
        check(commands.size() == 1, QStringLiteral("the add_subdirectory command is found"));
        if (commands.size() == 1)
        {
            const QString after =
                applyEdits(text, model.planRenameSubdirectory(commands.first(), QStringLiteral("sources")).edits);
            check(after == QStringLiteral("add_subdirectory(sources)\n"),
                  QStringLiteral("add_subdirectory is renamed in place"));
        }
    }

    // --- A function definition keeps its whole range for the Outline ---------------------
    {
        const QString text = QStringLiteral("function(gusu_add_test target)\n"
                                            "  add_executable(${target} ${ARGN})\n"
                                            "endfunction()\n");
        SuCmakeFileModel model { text };
        const QList<SuCmakeCommand> functions = model.commandsNamed(QStringLiteral("function"));
        check(functions.size() == 1 && functions.first().arguments.first().value == QStringLiteral("gusu_add_test"),
              QStringLiteral("the function name is its first argument"));
        check(functions.size() == 1 && functions.first().blockEnd > functions.first().end,
              QStringLiteral("the definition range covers the body"));
    }

    // --- A large build file parses in linear time ------------------------------------------
    {
        QString text;
        text.reserve(240000);
        for (int i = 0; i < 4000; ++i)
        {
            text += QStringLiteral("set(VAR_%1 value_%1 \"quoted_%1\" PRIVATE) # note %1\n").arg(i);
        }

        QElapsedTimer timer;
        timer.start();
        SuCmakeFileModel model { text };
        const qint64 elapsed = timer.elapsed();
        check(model.isParsed() && model.commands().size() == 4000,
              QStringLiteral("a 4000-command build file is parsed"));
        check(elapsed < 5000,
              QStringLiteral("the large build file parses in linear time (%1 ms)").arg(elapsed));
    }

    return failures == 0 ? 0 : 1;
}
