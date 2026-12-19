// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The right-side overview ruler: owner-keyed marks merge by kind priority, the rail maps
// blocks to its own height, a click reports the block, and the editor publishes its
// occurrences/problems there without touching the left gutter.

#include "SuDocument.h"
#include "SuEditorSettings.h"
#include "SuOverviewRuler.h"
#include "SuPlainTextViewer.h"
#include "SuProblemManager.h"
#include "SuSearchTypes.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QImage>
#include <QMouseEvent>
#include <QPalette>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>

#include <QcwTabFolder.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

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

void settle()
{
    QCoreApplication::processEvents();
    QCoreApplication::processEvents();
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

const SuOverviewMark* markForBlock(const QList<SuOverviewMark>& marks, int block)
{
    for (const SuOverviewMark& mark : marks)
    {
        if (mark.block == block)
        {
            return &mark;
        }
    }
    return nullptr;
}

class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-overview-ruler-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    // --- The rail itself: visibility, scale, owner merge and click -------------------------
    QTextDocument document;
    QStringList lines;
    for (int i = 0; i < 200; ++i)
    {
        lines.append(QStringLiteral("line %1").arg(i));
    }
    document.setPlainText(lines.join(QLatin1Char { '\n' }));

    SuPlainTextViewer viewer;
    viewer.setDocument(&document);
    viewer.resize(480, 400);
    viewer.show();
    settle();

    auto* ruler = viewer.findChild<SuOverviewRuler*>(QStringLiteral("suOverviewRuler"));
    check(ruler != nullptr, QStringLiteral("the viewer owns an overview ruler"));
    if (!ruler)
    {
        return 1;
    }

    check(!viewer.isOverviewRulerVisible() && ruler->isHidden(), QStringLiteral("the ruler is hidden by default"));
    viewer.setOverviewRulerVisible(true);
    settle();
    check(viewer.isOverviewRulerVisible() && ruler->isVisible(), QStringLiteral("the setting shows the ruler"));
    check(ruler->width() == 12, QStringLiteral("the ruler keeps a 12 px rail"));
    check(ruler->blockCount() == 200, QStringLiteral("the ruler follows the document's block count"));

    // The rail continues the gutter: it paints the gutter background (Window), not the
    // AlternateBase slot that now carries the current-line tint.
    {
        QPalette palette = viewer.palette();
        palette.setColor(QPalette::Window, QColor(200, 210, 220));
        palette.setColor(QPalette::AlternateBase, QColor(250, 200, 200));
        viewer.setPalette(palette);
        QCoreApplication::processEvents();
        const QImage rail = ruler->grab().toImage();
        check(rail.pixelColor(rail.width() / 2, rail.height() / 2).rgb() == QColor(200, 210, 220).rgb(),
              QStringLiteral("the rail uses the gutter background, not the current-line tint"));
    }

    SuOverviewMark problem;
    problem.block = 10;
    problem.kind = SuOverviewKind::Error;
    problem.color = QColor { 220, 40, 40 };
    problem.toolTip = QStringLiteral("1 error");

    SuOverviewMark search;
    search.block = 20;
    search.kind = SuOverviewKind::Search;
    search.color = QColor { 40, 80, 220 };
    search.toolTip = QStringLiteral("2 search hits");

    SuOverviewMark occurrence;
    occurrence.block = 20;
    occurrence.kind = SuOverviewKind::Occurrence;
    occurrence.color = QColor { 120, 120, 120 };
    occurrence.toolTip = QStringLiteral("1 occurrence");

    SuOverviewMark searchLater;
    searchLater.block = 30;
    searchLater.kind = SuOverviewKind::Search;
    searchLater.color = search.color;
    searchLater.position = 1234;

    SuOverviewMark occurrenceLater;
    occurrenceLater.block = 40;
    occurrenceLater.kind = SuOverviewKind::Occurrence;
    occurrenceLater.color = occurrence.color;

    viewer.setOverviewMarks(QStringLiteral("problems"), { problem });
    viewer.setOverviewMarks(QStringLiteral("search/results"), { search, searchLater });
    viewer.setOverviewMarks(QStringLiteral("occurrences"), { occurrence, occurrenceLater });
    settle();

    check(viewer.overviewMarks(QStringLiteral("problems")).size() == 1, QStringLiteral("owners keep their own marks"));
    QList<SuOverviewMark> merged = ruler->marks();
    check(merged.size() == 4, QStringLiteral("one mark per block is drawn"));
    const SuOverviewMark* sameLine = markForBlock(merged, 20);
    check(sameLine && sameLine->kind == SuOverviewKind::Search,
          QStringLiteral("search outranks an occurrence on the same line"));
    check(sameLine && sameLine->toolTip.contains(QStringLiteral("2 search hits")) &&
              sameLine->toolTip.contains(QStringLiteral("1 occurrence")),
          QStringLiteral("the tooltip aggregates every owner on the line"));
    check(sameLine && sameLine->toolTip.startsWith(QStringLiteral("<b>Line 21</b><br>")),
          QStringLiteral("the merged tooltip starts with the bold 1-based line header"));

    const SuOverviewMark* errorLine = markForBlock(merged, 10);
    check(errorLine && errorLine->toolTip.startsWith(QStringLiteral("<b>Line 11</b><br>")) &&
              errorLine->toolTip.contains(QStringLiteral("1 error")),
          QStringLiteral("block 10's merged tooltip names line 11"));

    // A mark whose owner sent no tooltip still answers "where am I?" on hover.
    const SuOverviewMark* bareLine = markForBlock(merged, 40);
    check(bareLine && bareLine->toolTip == QStringLiteral("<b>Line 41</b>"),
          QStringLiteral("a mark without an owner tooltip still gets the line header"));

    viewer.clearOverviewMarks(QStringLiteral("occurrences"));
    merged = ruler->marks();
    sameLine = markForBlock(merged, 20);
    check(sameLine && sameLine->kind == SuOverviewKind::Search &&
              !sameLine->toolTip.contains(QStringLiteral("occurrence")),
          QStringLiteral("clearing one owner keeps the other owner's mark"));
    viewer.clearOverviewMarks(QStringLiteral("search/results"));
    merged = ruler->marks();
    check(merged.size() == 1 && merged.first().block == 10 &&
              merged.first().toolTip.startsWith(QStringLiteral("<b>Line 11</b><br>")),
          QStringLiteral("clearing an owner removes only its blocks"));

    viewer.setOverviewMarks(QStringLiteral("search/results"), { search, searchLater });
    settle();

    // The click target is derived from the same line scale the rail paints with.
    int searchY = -1;
    for (int y = 0; y < ruler->height(); ++y)
    {
        if (ruler->blockAtY(y) == 30)
        {
            searchY = y;
            break;
        }
    }
    check(searchY >= 0, QStringLiteral("the rail exposes the nearest block for a y position"));

    int clickedBlock = -1;
    int clickedPosition = -1;
    QObject::connect(&viewer, &SuTextViewer::overviewMarkClicked, &viewer,
                     [&clickedBlock, &clickedPosition](int block, int position)
    {
        clickedBlock = block;
        clickedPosition = position;
    });
    QMouseEvent press { QEvent::MouseButtonPress, QPointF(5, searchY), QPointF(5, searchY),
                        Qt::LeftButton,           Qt::LeftButton,      Qt::NoModifier };
    QCoreApplication::sendEvent(ruler, &press);
    check(clickedBlock == 30, QStringLiteral("a click on a mark reports its block"));
    check(clickedPosition == 1234, QStringLiteral("a click reports the mark's exact position"));

    // Empty rail: a press must not report a block.
    clickedBlock = -1;
    clickedPosition = -1;
    QMouseEvent emptyPress { QEvent::MouseButtonPress, QPointF(5, 1),  QPointF(5, 1),
                             Qt::LeftButton,           Qt::LeftButton, Qt::NoModifier };
    QCoreApplication::sendEvent(ruler, &emptyPress);
    check(clickedBlock == -1, QStringLiteral("a click on empty rail does nothing"));

    viewer.setOverviewRulerVisible(false);
    settle();
    check(!ruler->isVisible(), QStringLiteral("turning the setting off hides the ruler"));

    // --- The editor publishes occurrences and problems to the rail -------------------------
    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/sample.cpp");
    check(writeFile(path, QByteArray { "int color = 0;\n"
                                       "void paint() { color++; }\n"
                                       "int colour = 0;\n" }),
          QStringLiteral("the editor fixture is written"));

    // The rail is independent of the inline/gutter switches: turn both off and the problems
    // marks must still be published.
    SuEditorSettings settings = SuEditorSettings::load();
    settings.problemsInline = false;
    settings.problemGutter = false;
    settings.informationProblems = false;
    SuEditorSettings::save(settings);

    SuTextEditor editor;
    editor.openPath(path);
    auto* editorViewer = editor.findChild<SuTextViewer*>();
    auto* editorRuler = editorViewer ? editorViewer->findChild<SuOverviewRuler*>() : nullptr;
    check(editorViewer != nullptr && editorRuler != nullptr, QStringLiteral("the editor has a ruler"));
    if (!editorViewer || !editorRuler)
    {
        return 1;
    }
    editorViewer->setOverviewRulerVisible(true);
    editor.show();
    settle();

    check(!editorViewer->diagnosticsColumnVisible(), QStringLiteral("the gutter column is off"));

    const int colorAt = editor.text().indexOf(QStringLiteral("color"));
    check(colorAt >= 0, QStringLiteral("the fixture contains the symbol"));
    QTextCursor cursor { editor.document() };
    cursor.setPosition(colorAt + 2);
    editorViewer->setTextCursor(cursor);
    settle();

    const QList<SuOverviewMark> occurrenceMarks = editorViewer->overviewMarks(QStringLiteral("occurrences"));
    check(occurrenceMarks.size() == 2, QStringLiteral("the two same-word occurrences get rail marks"));
    for (const SuOverviewMark& mark : occurrenceMarks)
    {
        check(mark.kind == SuOverviewKind::Occurrence, QStringLiteral("occurrence marks use the occurrence kind"));
        check(mark.toolTip.contains(QStringLiteral("color")),
              QStringLiteral("an occurrence tooltip names the word under the caret"));
    }
    check(!occurrenceMarks.isEmpty() &&
              occurrenceMarks.first().toolTip == QStringLiteral("<span>1 occurrence of color</span>"),
          QStringLiteral("an occurrence owner tooltip is rich text with the symbol"));

    const QList<SuOverviewMark> occurrenceMerged = editorRuler->marks();
    const SuOverviewMark* colorOccurrence = markForBlock(occurrenceMerged, 0);
    check(colorOccurrence && colorOccurrence->toolTip.contains(QStringLiteral("color")) &&
              colorOccurrence->toolTip.contains(QStringLiteral("Line 1")),
          QStringLiteral("the merged occurrence tooltip names the symbol and the line"));
    check(colorOccurrence &&
              colorOccurrence->toolTip.contains(QStringLiteral("<span>1 occurrence of color</span>")),
          QStringLiteral("merging keeps the occurrence tooltip's rich text unescaped"));

    // Clicking an occurrence mark must land on the occurrence, not on the line start; otherwise
    // the caret leaves the symbol and the cursor-based occurrences disappear right after the
    // navigation. Search Results marks are independent of the caret and stay visible anyway.
    int occurrenceY = -1;
    for (int y = 0; y < editorRuler->height(); ++y)
    {
        if (editorRuler->blockAtY(y) == 1)
        {
            occurrenceY = y;
            break;
        }
    }
    check(occurrenceY >= 0, QStringLiteral("the second occurrence's rail mark is clickable"));
    QMouseEvent occurrencePress { QEvent::MouseButtonPress, QPointF(5, occurrenceY), QPointF(5, occurrenceY),
                                  Qt::LeftButton,           Qt::LeftButton,          Qt::NoModifier };
    QCoreApplication::sendEvent(editorRuler, &occurrencePress);
    settle();

    const QString secondLine = editor.text().split(QLatin1Char { '\n' }).value(1);
    const int expectedColumn = secondLine.indexOf(QStringLiteral("color"));
    const QTextCursor occurrenceCursor = editorViewer->textCursor();
    check(occurrenceCursor.blockNumber() == 1 && occurrenceCursor.positionInBlock() == expectedColumn,
          QStringLiteral("clicking an occurrence mark puts the caret on the occurrence"));
    check(editorViewer->overviewMarks(QStringLiteral("occurrences")).size() == 2,
          QStringLiteral("occurrences stay visible after clicking one of their rail marks"));

    // --- The search owner names the matched keyword in its tooltip -------------------------
    // The standalone editor above has no window/topic service, so a real QcwWindow hosts a
    // second editor and publishes win/gusu/search/matches for its path.
    TestWindow window;
    window.setId(QStringLiteral("overview-ruler-search"));
    window.setupUi();
    window.show();

    auto* folder = window.sharedFolder();
    check(folder != nullptr, QStringLiteral("the search window has a shared folder"));
    if (!folder)
    {
        return 1;
    }
    auto* searchEditor = new SuTextEditor;
    folder->addTab(searchEditor, QStringLiteral("sample.cpp"), QIcon {});
    settle();

    searchEditor->openPath(path);
    settle();

    auto* searchViewer = searchEditor->findChild<SuTextViewer*>();
    auto* searchRuler = searchViewer ? searchViewer->findChild<SuOverviewRuler*>() : nullptr;
    auto* topics = window.topicService();
    check(searchViewer != nullptr && searchRuler != nullptr && topics != nullptr,
          QStringLiteral("the search editor is attached to the window's topic service"));
    if (!searchViewer || !searchRuler || !topics)
    {
        return 1;
    }
    searchViewer->setOverviewRulerVisible(true);

    QVariantList searchRanges;
    searchRanges.append(QVariant { QVariantList { 1, 5, 1, 10 } });  // "color" on line 1
    searchRanges.append(QVariant { QVariantList { 2, 16, 2, 21 } }); // "color" on line 2
    QVariantMap searchPayload;
    searchPayload.insert(QString(SuSearchTopics::Path), path);
    searchPayload.insert(QString(SuSearchTopics::Ranges), searchRanges);
    topics->publish(QString(SuSearchTopics::Matches), searchPayload);
    settle();

    const QList<SuOverviewMark> searchOwnerMarks = searchViewer->overviewMarks(QStringLiteral("search/results"));
    check(searchOwnerMarks.size() == 2, QStringLiteral("both search hits on distinct lines get rail marks"));
    for (const SuOverviewMark& mark : searchOwnerMarks)
    {
        check(mark.toolTip.contains(QStringLiteral("color")),
              QStringLiteral("a search-hit tooltip includes the matched keyword"));
    }
    check(!searchOwnerMarks.isEmpty() &&
              searchOwnerMarks.first().toolTip == QStringLiteral("<span>1 search hit: color</span>"),
          QStringLiteral("a search owner tooltip is rich text with the keyword"));

    const QList<SuOverviewMark> searchMerged = searchRuler->marks();
    const SuOverviewMark* firstSearch = markForBlock(searchMerged, 0);
    const SuOverviewMark* secondSearch = markForBlock(searchMerged, 1);
    check(firstSearch && firstSearch->toolTip.contains(QStringLiteral("color")) &&
              firstSearch->toolTip.contains(QStringLiteral("Line 1")),
          QStringLiteral("the merged search tooltip names the keyword and line 1"));
    check(secondSearch && secondSearch->toolTip.contains(QStringLiteral("color")) &&
              secondSearch->toolTip.contains(QStringLiteral("Line 2")),
          QStringLiteral("the merged search tooltip names the keyword and line 2"));
    check(firstSearch && firstSearch->toolTip.contains(QStringLiteral("<span>1 search hit: color</span>")),
          QStringLiteral("merging keeps the search tooltip's rich text unescaped"));

    SuProblem problemRecord;
    problemRecord.ownerId = QStringLiteral("ruler-test");
    problemRecord.path = path;
    problemRecord.line = 2;
    problemRecord.column = 1;
    problemRecord.severity = SuProblemSeverity::Warning;
    problemRecord.message = QStringLiteral("unused value");
    problemRecord.source = QStringLiteral("compiler");
    problemManager->replaceProblems(QStringLiteral("ruler-test"), { problemRecord });
    settle();

    const QList<SuOverviewMark> problemMarks = editorViewer->overviewMarks(QStringLiteral("problems"));
    check(problemMarks.size() == 1 && problemMarks.first().block == 1,
          QStringLiteral("problems reach the rail even with the gutter and inline marks off"));
    check(editorRuler->marks().size() == 2, QStringLiteral("the rail draws one bar per marked block"));
    const SuOverviewMark* warningLine = markForBlock(editorRuler->marks(), 1);
    check(warningLine && warningLine->kind == SuOverviewKind::Warning,
          QStringLiteral("a warning outranks an occurrence on the same line"));

    problemManager->clearAll();
    return failures == 0 ? 0 : 1;
}
