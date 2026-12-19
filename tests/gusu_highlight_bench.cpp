// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Manual benchmark (not a ctest): full rehighlight and edit latency for the tree-sitter engine.
//
// Usage: gusu_highlight_bench [KiB] | gusu_highlight_bench --file <path>
//
// The synthetic document is comment-dense (one statement per line, functions around them). The
// edit loops report the plain highlighter path, the same path with the folding controller
// installed, the folds query alone and the C++ normalizer alone, so a change can be attributed
// to the engine, the folding consumer or the editor's own bookkeeping.

#include "SuDocumentSyntax.h"
#include "SuFoldingController.h"
#include "SuEditorTheme.h"
#include "SuSyntaxTree.h"
#include "SuTreeSitterHighlighter.h"
#include "SuTreeSitterLanguage.h"
#include "SuCppTreeSitter.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTextCursor>
#include <QPlainTextDocumentLayout>
#include <QTextDocument>
#include <QTextStream>

#include <tree_sitter/api.h>

#include <algorithm>

struct TSLanguage;
extern "C" const TSLanguage* tree_sitter_cpp(void);

namespace
{
SuTreeSitterLanguage cppLanguage()
{
    QFile queryFile { QStringLiteral(GUSU_CPP_HIGHLIGHTS) };
    SuTreeSitterLanguage language;
    language.id = QStringLiteral("cpp");
    language.grammarFn = &tree_sitter_cpp;
    if (queryFile.open(QIODevice::ReadOnly))
    {
        language.queries.insert(QStringLiteral("highlights"), queryFile.readAll());
    }

    QFile foldsFile { QStringLiteral(GUSU_CPP_FOLDS) };
    if (foldsFile.open(QIODevice::ReadOnly))
    {
        language.queries.insert(QStringLiteral("folds"), foldsFile.readAll());
    }
    language.captureRoles.insert(QStringLiteral("variable.builtin"), SuHighlightRole::Builtin);
    // The benchmark measures the engine at the measured boundary size, so it deliberately
    // disables the editor's 128 KiB cut-off.
    language.sizeLimit = -1;
    return language;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-highlight-bench"));

    // Optional size in KiB, so the interactive cut-off can be measured at any boundary; with
    // --file the source is a real document instead of the synthetic one.
    const bool useFile = argc > 2 && QByteArray { argv[1] } == "--file";
    const QString filePath = useFile ? QString::fromLocal8Bit(argv[2]) : QString();
    const int kib = useFile ? 0 : (argc > 1 ? QByteArray { argv[1] }.toInt() : 64);
    const int targetBytes = qMax(1, kib) * 1024;

    // Real source has multi-line bodies, so the folds query has something to match. Each
    // 24-statement function is one compound_statement fold, at the same comment density as the
    // original one-statement-per-line document.
    QString source;
    if (useFile)
    {
        QFile file { filePath };
        if (file.open(QIODevice::ReadOnly))
        {
            source = QString::fromUtf8(file.readAll());
        }
    }
    for (int line = 0, function = 0; !useFile && source.size() < targetBytes; ++function)
    {
        source += QStringLiteral("void function%1()\n{\n").arg(function);
        for (int inner = 0; inner < 24; ++inner, ++line)
        {
            source += QStringLiteral("    int value%1 = %1; // comment for line %1\n").arg(line);
        }
        source += QStringLiteral("}\n");
    }

    QTextDocument document;
    document.setDocumentLayout(new QPlainTextDocumentLayout { &document });
    document.setPlainText(source);
    SuDocumentSyntax syntax { &document, cppLanguage() };
    SuTreeSitterHighlighter highlighter { &document, &syntax };
    highlighter.setTheme(SuEditorTheme::light());
    document.adjustSize();

    QElapsedTimer timer;
    QVector<qint64> treeTimes;
    for (int run = 0; run < 5; ++run)
    {
        SuSyntaxTree tree { tree_sitter_cpp() };
        timer.start();
        tree.reset(source);
        treeTimes.append(timer.nsecsElapsed());
    }

    QVector<qint64> fullTimes;
    for (int run = 0; run < 5; ++run)
    {
        timer.start();
        highlighter.rehighlight();
        fullTimes.append(timer.nsecsElapsed());
    }

    QVector<qint64> insertTimes;
    QVector<qint64> removeTimes;
    QTextCursor cursor { &document };
    for (int edit = 0; edit < 50; ++edit)
    {
        const int position = (edit * 997) % qMax(1, document.characterCount() - 2);
        cursor.setPosition(position);
        timer.start();
        cursor.insertText(QStringLiteral("x"));
        insertTimes.append(timer.nsecsElapsed());
        timer.start();
        cursor.deletePreviousChar();
        removeTimes.append(timer.nsecsElapsed());
    }

    // Repeat the plain loop once before folding is installed: the second pass runs with the
    // document already edited and laid out, so the difference to the first pass is warm-up,
    // not the folding consumer.
    QVector<qint64> insertWarmTimes;
    QVector<qint64> removeWarmTimes;
    for (int edit = 0; edit < 50; ++edit)
    {
        const int position = (edit * 997) % qMax(1, document.characterCount() - 2);
        cursor.setPosition(position);
        timer.start();
        cursor.insertText(QStringLiteral("x"));
        insertWarmTimes.append(timer.nsecsElapsed());
        timer.start();
        cursor.deletePreviousChar();
        removeWarmTimes.append(timer.nsecsElapsed());
    }

    // The folding controller is the second synchronous consumer of the same session: after
    // every edit it re-runs the folds query and walks the blocks, before the highlighter's own
    // pass. Measure the edit loop again with it installed to see the real key-press cost.
    SuFoldingController folding { &document, &syntax };
    // The C++ editor normalizes the whole UTF-8 mirror on every edit (macro-like tokens are
    // blanked so the grammar accepts them). Measure that pass on its own.
    QVector<qint64> normalizeTimes;
    for (int run = 0; run < 5; ++run)
    {
        QByteArray mirror = source.toUtf8();
        timer.start();
        suCppSourceNormalizer(mirror);
        normalizeTimes.append(timer.nsecsElapsed());
    }

    // The folds query is a whole-tree scan, unlike the highlighter's changed-range pass.
    // Measure it alone so the fold rebuild cost can be split into query and bookkeeping.
    QVector<qint64> foldsQueryTimes;
    if (TSQuery* foldsQuery = syntax.query(QStringLiteral("folds")))
    {
        for (int run = 0; run < 5; ++run)
        {
            timer.start();
            TSQueryCursor* queryCursor = ts_query_cursor_new();
            ts_query_cursor_exec(queryCursor, foldsQuery, ts_tree_root_node(syntax.tree()->tree()));
            TSQueryMatch queryMatch;
            while (ts_query_cursor_next_match(queryCursor, &queryMatch))
            {
            }
            ts_query_cursor_delete(queryCursor);
            foldsQueryTimes.append(timer.nsecsElapsed());
        }
    }

    QVector<qint64> insertFoldTimes;
    QVector<qint64> removeFoldTimes;
    for (int edit = 0; edit < 50; ++edit)
    {
        const int position = (edit * 997) % qMax(1, document.characterCount() - 2);
        cursor.setPosition(position);
        timer.start();
        cursor.insertText(QStringLiteral("x"));
        insertFoldTimes.append(timer.nsecsElapsed());
        timer.start();
        cursor.deletePreviousChar();
        removeFoldTimes.append(timer.nsecsElapsed());
    }

    const auto percentile = [](QVector<qint64> values, double fraction)
    {
        if (values.isEmpty())
        {
            return qint64 { 0 };
        }
        std::sort(values.begin(), values.end());
        const int index = qBound(0, static_cast<int>(values.size() * fraction), values.size() - 1);
        return values.at(index);
    };

    QTextStream out { stdout };
    out << "source=" << (useFile ? filePath : QStringLiteral("synthetic-%1KiB").arg(kib))
        << " bytes=" << source.toUtf8().size() << " blocks=" << document.blockCount()
        << " folds=" << folding.markers().size() << '\n';
    out << "tree_reset_ms=" << (percentile(treeTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(treeTimes, 0.95) / 1'000'000.0) << ")\n";
    out << "full_ms=" << (percentile(fullTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(fullTimes, 0.95) / 1'000'000.0) << ")\n";
    out << "insert_ms=" << (percentile(insertTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(insertTimes, 0.95) / 1'000'000.0) << ")\n";
    out << "remove_ms=" << (percentile(removeTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(removeTimes, 0.95) / 1'000'000.0) << ")\n";
    out << "normalize_ms=" << (percentile(normalizeTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(normalizeTimes, 0.95) / 1'000'000.0) << ")\n";
    if (!foldsQueryTimes.isEmpty())
    {
        out << "folds_query_ms=" << (percentile(foldsQueryTimes, 0.5) / 1'000'000.0) << " (p95 "
            << (percentile(foldsQueryTimes, 0.95) / 1'000'000.0) << ")\n";
    }
    out << "insert_warm_ms=" << (percentile(insertWarmTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(insertWarmTimes, 0.95) / 1'000'000.0) << ")\n";
    out << "remove_warm_ms=" << (percentile(removeWarmTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(removeWarmTimes, 0.95) / 1'000'000.0) << ")\n";
    out << "insert_fold_ms=" << (percentile(insertFoldTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(insertFoldTimes, 0.95) / 1'000'000.0) << ")\n";
    out << "remove_fold_ms=" << (percentile(removeFoldTimes, 0.5) / 1'000'000.0) << " (p95 "
        << (percentile(removeFoldTimes, 0.95) / 1'000'000.0) << ")\n";
    return 0;
}
