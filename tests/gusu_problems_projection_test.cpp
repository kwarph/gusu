// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Problems projection: merge/dedup, trust, mapping, decorations, gutter marks, tooltip and
// navigation over one open document.

#include "SuDocument.h"
#include "SuEditorProblems.h"
#include "SuEditorSettings.h"
#include "SuIconNames.h"
#include "SuPlainTextViewer.h"
#include "SuProblemManager.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QPair>
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFormat>
#include <QTextStream>
#include <QTemporaryDir>

#include <QcwThemeManager.h>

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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

SuProblem makeProblem(const QString& path,
                      int line,
                      int column,
                      int endLine,
                      int endColumn,
                      SuProblemSeverity severity,
                      const QString& message,
                      const QString& source,
                      const QString& code = {})
{
    SuProblem problem;
    problem.path = path;
    problem.line = line;
    problem.column = column;
    problem.endLine = endLine;
    problem.endColumn = endColumn;
    problem.severity = severity;
    problem.message = message;
    problem.source = source;
    problem.code = code;
    return problem;
}

QList<QTextEdit::ExtraSelection> selectionsOf(SuTextViewer& viewer)
{
    auto* edit = qobject_cast<QPlainTextEdit*>(viewer.inputWidget());
    return edit ? edit->extraSelections() : QList<QTextEdit::ExtraSelection> {};
}

bool hasWave(const QList<QTextEdit::ExtraSelection>& selections)
{
    for (const QTextEdit::ExtraSelection& selection : selections)
    {
        if (selection.format.underlineStyle() == QTextCharFormat::WaveUnderline)
        {
            return true;
        }
    }
    return false;
}

bool hasDotted(const QList<QTextEdit::ExtraSelection>& selections)
{
    for (const QTextEdit::ExtraSelection& selection : selections)
    {
        if (selection.format.underlineStyle() == QTextCharFormat::DotLine)
        {
            return true;
        }
    }
    return false;
}

bool hasFullWidth(const QList<QTextEdit::ExtraSelection>& selections)
{
    for (const QTextEdit::ExtraSelection& selection : selections)
    {
        if (selection.format.property(QTextFormat::FullWidthSelection).toBool())
        {
            return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-problems-projection-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QcwThemeManager* themeRegistry = QcwThemeManager::instance();
    themeRegistry->initialize();
    const bool hasThemes =
        themeManager->hasTheme(QStringLiteral("QcwDark")) && themeManager->hasTheme(QStringLiteral("QcwLight"));
    if (hasThemes)
    {
        check(themeRegistry->changeTheme(QStringLiteral("QcwDark")), QStringLiteral("the dark test theme applies"));
        QCoreApplication::processEvents();
    }

    problemManager->clearAll();

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/sample.cpp");
    check(writeFile(path, QByteArray { "int main() {\n    int value = 0;\n\n    return value;\n}\n" }),
          QStringLiteral("the fixture is written"));

    SuDocument document;
    check(document.load(path), QStringLiteral("the fixture loads"));

    SuPlainTextViewer viewer;
    viewer.setDocument(document.document());
    viewer.resize(640, 400);
    viewer.show();

    SuEditorProblems projection { &document, &viewer };
    QCoreApplication::processEvents();

    const QTextBlock valueBlock = document.document()->findBlockByNumber(1);
    const int valuePosition = valueBlock.position() + 8;

    const SuProblem error =
        makeProblem(path, 2, 9, 0, 0, SuProblemSeverity::Error, QStringLiteral("use of undeclared identifier 'value'"),
                    QStringLiteral("compiler"), QStringLiteral("E001"));
    const SuProblem warning = makeProblem(path, 4, 12, 4, 17, SuProblemSeverity::Warning,
                                          QStringLiteral("unused result"), QStringLiteral("compiler"));
    const SuProblem lineFallback = makeProblem(path, 3, 1, 0, 0, SuProblemSeverity::Error,
                                               QStringLiteral("missing expression"), QStringLiteral("compiler"));
    const SuProblem unmapped = makeProblem(path, 999, 1, 0, 0, SuProblemSeverity::Error,
                                           QStringLiteral("stale location"), QStringLiteral("compiler"));
    problemManager->replaceProblems(QStringLiteral("build/proj/build-1"), { error, warning, lineFallback, unmapped });
    QCoreApplication::processEvents();

    check(projection.path() == path, QStringLiteral("the projection follows the document path"));
    check(projection.problemCount() == 4, QStringLiteral("all records for the path are retained"));
    check(projection.counts() == QPair<int, int> { 3, 1 }, QStringLiteral("errors and warnings are counted"));
    check(projection.unmappedCount() == 1, QStringLiteral("a line beyond the document is unmapped"));
    check(projection.hasProblems(), QStringLiteral("mapped problems make the projection active"));

    QList<QTextEdit::ExtraSelection> selections = selectionsOf(viewer);
    check(selections.size() == 3, QStringLiteral("two token ranges and one full-line fallback are drawn"));
    check(hasWave(selections), QStringLiteral("trusted errors/warnings use wave underlines"));
    check(hasFullWidth(selections), QStringLiteral("a no-range diagnostic on an empty line uses a line tint"));
    check(viewer.gutterMarks(QStringLiteral("problems")).size() == 3,
          QStringLiteral("one gutter mark per diagnosed line"));

    QHash<int, QColor> diagnosticColors;
    QHash<int, QString> diagnosticIcons;
    bool sawErrorIcon = false;
    bool sawWarningIcon = false;
    for (const SuGutterMark& mark : viewer.gutterMarks(QStringLiteral("problems")))
    {
        diagnosticColors.insert(mark.block, mark.color);
        diagnosticIcons.insert(mark.block, mark.icon);
        sawErrorIcon = sawErrorIcon || mark.icon == SuIconNames::SeverityError;
        sawWarningIcon = sawWarningIcon || mark.icon == SuIconNames::SeverityWarning;
    }
    check(sawErrorIcon && sawWarningIcon,
          QStringLiteral("error and warning gutter marks use the codicons severity icons"));

    // Switching QcwDark -> QcwLight must keep the gutter marks and must not recolor them: the
    // diagnostic palette is deliberately theme-independent.
    if (hasThemes)
    {
        check(themeRegistry->changeTheme(QStringLiteral("QcwLight")), QStringLiteral("the light test theme applies"));
        QCoreApplication::processEvents();
        check(projection.problemCount() == 4 && projection.hasProblems(),
              QStringLiteral("a theme switch keeps the projection records and groups"));
        check(viewer.gutterMarks(QStringLiteral("problems")).size() == 3,
              QStringLiteral("a dark-to-light theme switch keeps the gutter marks"));
        bool stableColors = true;
        bool stableIcons = true;
        for (const SuGutterMark& mark : viewer.gutterMarks(QStringLiteral("problems")))
        {
            stableColors = stableColors && diagnosticColors.value(mark.block) == mark.color;
            stableIcons = stableIcons && diagnosticIcons.value(mark.block) == mark.icon;
        }
        check(stableColors, QStringLiteral("diagnostic colors do not follow the light/dark theme"));
        check(stableIcons, QStringLiteral("diagnostic icons do not follow the light/dark theme"));
        auto* gutter = viewer.inputWidget()->findChild<QWidget*>(QStringLiteral("suLineNumberArea"));
        check(gutter && !gutter->isHidden() && gutter->width() >= 14,
              QStringLiteral("a dark-to-light theme switch keeps the severity gutter visible"));
        check(viewer.viewportWidget()->geometry().left() >= 14,
              QStringLiteral("a dark-to-light theme switch keeps the gutter viewport margin"));

        const auto coloredPixels = [gutter]()
        {
            int colored = 0;
            if (!gutter)
            {
                return colored;
            }
            const QImage painted = gutter->grab().toImage();
            for (int y = 0; y < painted.height(); ++y)
            {
                for (int x = 0; x < painted.width(); ++x)
                {
                    const QColor pixel = painted.pixelColor(x, y);
                    if (pixel.saturation() > 60 && pixel.value() < 245)
                    {
                        ++colored;
                    }
                }
            }
            return colored;
        };
        check(coloredPixels() > 0, QStringLiteral("the theme switch still paints severity icons"));

        const auto firstColoredColumn = [gutter]()
        {
            if (!gutter)
            {
                return -1;
            }
            const QImage painted = gutter->grab().toImage();
            for (int x = 0; x < painted.width(); ++x)
            {
                for (int y = 0; y < painted.height(); ++y)
                {
                    const QColor pixel = painted.pixelColor(x, y);
                    if (pixel.saturation() > 60 && pixel.value() < 245)
                    {
                        return x;
                    }
                }
            }
            return -1;
        };
        check(firstColoredColumn() >= 3, QStringLiteral("the severity icon keeps a 3-4 px gap from the left border"));

        document.document()->setModified(true);
        QCoreApplication::processEvents();
        check(viewer.gutterMarks(QStringLiteral("problems")).size() == 3 &&
                  viewer.gutterMarks(QStringLiteral("problems")).first().hollow,
              QStringLiteral("an edited buffer turns the gutter marks hollow"));
        check(themeRegistry->changeTheme(QStringLiteral("QcwDark")), QStringLiteral("the dark theme applies again"));
        QCoreApplication::processEvents();
        check(themeRegistry->changeTheme(QStringLiteral("QcwLight")), QStringLiteral("the light theme applies again"));
        QCoreApplication::processEvents();
        check(viewer.gutterMarks(QStringLiteral("problems")).size() == 3,
              QStringLiteral("a second theme switch keeps the hollow gutter marks"));
        check(coloredPixels() > 0, QStringLiteral("hollow marks are still painted after a theme switch"));
        document.document()->setModified(false);

        // The theme may be switched from Preferences while this editor is a background tab.
        viewer.hide();
        QCoreApplication::processEvents();
        check(themeRegistry->changeTheme(QStringLiteral("QcwDark")),
              QStringLiteral("the dark theme applies while the editor is hidden"));
        QCoreApplication::processEvents();
        viewer.show();
        QCoreApplication::processEvents();
        check(themeRegistry->changeTheme(QStringLiteral("QcwLight")),
              QStringLiteral("the light theme applies after the editor is shown again"));
        QCoreApplication::processEvents();
        check(viewer.gutterMarks(QStringLiteral("problems")).size() == 3,
              QStringLiteral("a hidden editor keeps its gutter marks across the theme switch"));
        check(viewer.viewportWidget()->geometry().left() >= 14,
              QStringLiteral("a hidden editor keeps its gutter margin across the theme switch"));

        // A reader with line numbers off sees only the severity column; the gutter must still
        // reserve its margin after a theme switch.
        viewer.setLineNumbersVisible(false);
        QCoreApplication::processEvents();
        check(viewer.viewportWidget()->geometry().left() >= 14,
              QStringLiteral("the severity column keeps its margin without line numbers"));
        check(themeRegistry->changeTheme(QStringLiteral("QcwDark")),
              QStringLiteral("the dark theme applies without line numbers"));
        QCoreApplication::processEvents();
        check(viewer.viewportWidget()->geometry().left() >= 14,
              QStringLiteral("a theme switch keeps the severity margin without line numbers"));
        check(viewer.gutterMarks(QStringLiteral("problems")).size() == 3,
              QStringLiteral("a theme switch keeps the marks without line numbers"));
        check(themeRegistry->changeTheme(QStringLiteral("QcwLight")),
              QStringLiteral("the light theme applies without line numbers again"));
        QCoreApplication::processEvents();
        check(viewer.viewportWidget()->geometry().left() >= 14,
              QStringLiteral("the severity margin survives a second theme switch"));

        // A stylesheet re-polish must not release the viewport margin (the line-number area is
        // then covered by the viewport and the marks look gone).
        QEvent styleEvent { QEvent::StyleChange };
        QCoreApplication::sendEvent(viewer.inputWidget(), &styleEvent);
        QCoreApplication::processEvents();
        check(viewer.viewportWidget()->geometry().left() >= 14,
              QStringLiteral("a style change keeps the severity margin"));
        check(viewer.gutterMarks(QStringLiteral("problems")).size() == 3,
              QStringLiteral("a style change keeps the gutter marks"));
    }

    QString toolTip = projection.toolTipHtmlAt(valuePosition);
    check(toolTip.contains(QStringLiteral("undeclared")) && toolTip.contains(QStringLiteral("compiler")),
          QStringLiteral("the tooltip carries the message and the source"));

    // The same message at the same place from another owner is one visual problem.
    const SuProblem clangdDuplicate = makeProblem(path, 2, 9, 0, 0, SuProblemSeverity::Error, error.message,
                                                  QStringLiteral("clangd"), QStringLiteral("E001"));
    problemManager->addProblems(QStringLiteral("clangd/%1").arg(path), { clangdDuplicate });
    QCoreApplication::processEvents();
    check(projection.problemCount() == 5, QStringLiteral("the duplicate is retained in the record set"));
    check(selectionsOf(viewer).size() == 3, QStringLiteral("the duplicate does not add a decoration"));
    toolTip = projection.toolTipHtmlAt(valuePosition);
    check(toolTip.contains(QStringLiteral("compiler")) && toolTip.contains(QStringLiteral("clangd")),
          QStringLiteral("the tooltip lists every source of the merged problem"));

    // A different message at the same range stays a second record; drawing still merges the range.
    const SuProblem otherWording =
        makeProblem(path, 2, 9, 0, 0, SuProblemSeverity::Error,
                    QStringLiteral("'value' was not declared in this scope"), QStringLiteral("clangd"));
    problemManager->addProblems(QStringLiteral("clangd/%1").arg(path), { otherWording });
    QCoreApplication::processEvents();
    check(selectionsOf(viewer).size() == 3, QStringLiteral("overlapping ranges are merged for drawing"));
    toolTip = projection.toolTipHtmlAt(valuePosition);
    check(toolTip.count(QStringLiteral("<b>Error</b>")) == 2,
          QStringLiteral("both differently-worded records appear in the tooltip"));

    // Editing the buffer marks every owner on the path stale until it publishes again.
    QTextCursor insertCursor { document.document() };
    insertCursor.movePosition(QTextCursor::Start);
    insertCursor.insertText(QStringLiteral("// edited\n"));
    document.document()->setModified(true);
    QCoreApplication::processEvents();
    check(projection.staleCount() == projection.problemCount(),
          QStringLiteral("every owner is stale after a buffer edit"));
    selections = selectionsOf(viewer);
    check(hasWave(selections), QStringLiteral("stale diagnostics keep the wave underline"));
    check(!hasDotted(selections), QStringLiteral("stale diagnostics never switch to a dotted underline"));

    projection.refreshFromStore();
    check(projection.staleCount() == projection.problemCount(),
          QStringLiteral("a remap does not silently refresh records"));

    // clangd republishing the same document retrusts its owner; build records stay stale.
    problemManager->replaceProblems(QStringLiteral("clangd/%1").arg(path), { clangdDuplicate });
    QCoreApplication::processEvents();
    check(projection.staleCount() < projection.problemCount(),
          QStringLiteral("a fresh clangd batch retrusts only the clangd owner"));
    selections = selectionsOf(viewer);
    check(hasWave(selections), QStringLiteral("a group with a fresh record is drawn trusted"));

    // Navigation follows the mapped groups and wraps.
    int firstStart = -1;
    int firstEnd = -1;
    int secondStart = -1;
    int secondEnd = -1;
    check(projection.nextProblem(0, true, &firstStart, &firstEnd),
          QStringLiteral("nextProblem finds the first problem"));
    check(projection.nextProblem(firstStart, true, &secondStart, &secondEnd),
          QStringLiteral("nextProblem moves past the current problem"));
    check(secondStart != firstStart, QStringLiteral("the next problem is a different range"));
    bool wrapped = false;
    int cursorStart = secondStart;
    for (int step = 0; step <= projection.problemCount(); ++step)
    {
        int nextStart = -1;
        int nextEnd = -1;
        if (!projection.nextProblem(cursorStart, true, &nextStart, &nextEnd))
        {
            break;
        }
        if (nextStart == firstStart)
        {
            wrapped = true;
            break;
        }
        cursorStart = nextStart;
    }
    check(wrapped, QStringLiteral("nextProblem wraps around to the first problem"));
    int previousStart = -1;
    int previousEnd = -1;
    check(projection.nextProblem(firstStart, false, &previousStart, &previousEnd) && previousStart != firstStart,
          QStringLiteral("previousProblem moves before the current problem"));

    int blockStart = -1;
    int blockEnd = -1;
    const int firstBlock = document.document()->findBlock(firstStart).blockNumber();
    check(projection.problemAtBlock(firstBlock, &blockStart, &blockEnd) && blockStart == firstStart,
          QStringLiteral("problemAtBlock returns the first diagnostic on the line"));

    // Clearing the store clears the view; the editor never writes the store itself.
    problemManager->clearAll();
    QCoreApplication::processEvents();
    check(projection.problemCount() == 0 && !projection.hasProblems(),
          QStringLiteral("clearAll empties the projection"));
    check(selectionsOf(viewer).isEmpty(), QStringLiteral("clearing records clears the decorations"));
    check(viewer.gutterMarks(QStringLiteral("problems")).isEmpty(),
          QStringLiteral("clearing records clears the gutter marks"));

    // A path change rebinds to the new document and its records.
    const QString secondPath = directory.path() + QStringLiteral("/other.cpp");
    check(writeFile(secondPath, QByteArray { "void other() {}\n" }), QStringLiteral("the second fixture is written"));
    problemManager->replaceProblems(QStringLiteral("build/proj/build-2"),
                                    { makeProblem(secondPath, 1, 6, 1, 11, SuProblemSeverity::Warning,
                                                  QStringLiteral("other warning"), QStringLiteral("compiler")) });
    check(document.load(secondPath), QStringLiteral("the editor loads the second fixture"));
    QCoreApplication::processEvents();
    check(projection.path() == secondPath, QStringLiteral("the projection follows the new path"));
    check(projection.problemCount() == 1, QStringLiteral("the new path's records replace the old set"));
    check(selectionsOf(viewer).size() == 1, QStringLiteral("the new path is decorated"));

    // HTML in a producer message is escaped, not interpreted by the tooltip.
    const SuProblem htmlProblem = makeProblem(secondPath, 1, 1, 1, 5, SuProblemSeverity::Error,
                                              QStringLiteral("<b>not markup</b>"), QStringLiteral("linter"));
    problemManager->addProblems(QStringLiteral("linter/%1").arg(secondPath), { htmlProblem });
    QCoreApplication::processEvents();
    const QString htmlToolTip = projection.toolTipHtmlAt(0);
    check(htmlToolTip.contains(QStringLiteral("&lt;b&gt;not markup&lt;/b&gt;")),
          QStringLiteral("tooltip messages are HTML-escaped"));

    // Display settings: inline decorations, gutter column, info underlines and error-line tint.
    const SuProblem infoProblem = makeProblem(secondPath, 1, 12, 1, 14, SuProblemSeverity::Info, QStringLiteral("hint"),
                                              QStringLiteral("clangd"));
    problemManager->addProblems(QStringLiteral("clangd/%1").arg(secondPath), { infoProblem });
    QCoreApplication::processEvents();

    SuEditorSettings display = SuEditorSettings::defaults();
    display.informationProblems = true;
    SuEditorSettings::save(display);
    projection.applyDisplaySettings();
    int waveUnderlines = 0;
    for (const QTextEdit::ExtraSelection& selection : selectionsOf(viewer))
    {
        if (selection.format.underlineStyle() == QTextCharFormat::WaveUnderline)
        {
            ++waveUnderlines;
        }
    }
    check(waveUnderlines == 3,
          QStringLiteral("the information setting adds the same wave underline as the other severities"));

    display.problemsInline = false;
    SuEditorSettings::save(display);
    projection.applyDisplaySettings();
    check(selectionsOf(viewer).isEmpty(), QStringLiteral("the inline setting removes the text decorations"));
    check(viewer.gutterMarks(QStringLiteral("problems")).size() == 1,
          QStringLiteral("turning inline problems off leaves the gutter marks"));

    display.problemGutter = false;
    SuEditorSettings::save(display);
    projection.applyDisplaySettings();
    check(!viewer.diagnosticsColumnVisible(), QStringLiteral("the gutter setting hides the severity column"));
    check(viewer.gutterMarks(QStringLiteral("problems")).isEmpty(),
          QStringLiteral("the gutter setting clears the marks"));

    SuEditorSettings lineSettings = SuEditorSettings::defaults();
    lineSettings.problemLines = true;
    SuEditorSettings::save(lineSettings);
    projection.applyDisplaySettings();
    check(hasFullWidth(selectionsOf(viewer)), QStringLiteral("the error-line setting adds a full-width line tint"));

    SuEditorSettings::save(SuEditorSettings::defaults());
    projection.applyDisplaySettings();
    check(viewer.diagnosticsColumnVisible(), QStringLiteral("the defaults restore the severity column"));
    check(viewer.gutterMarks(QStringLiteral("problems")).size() == 1,
          QStringLiteral("the defaults restore the gutter marks"));
    check(!selectionsOf(viewer).isEmpty(), QStringLiteral("the defaults restore the inline decorations"));

    // A missing path and a destroyed projection must not leave a handler behind.
    {
        SuPlainTextViewer secondViewer;
        secondViewer.setDocument(document.document());
        SuEditorProblems second { &document, &secondViewer };
        QCoreApplication::processEvents();
    }

    problemManager->clearAll();
    return failures == 0 ? 0 : 1;
}
