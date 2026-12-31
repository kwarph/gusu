// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuTextEditor: open/edit/save, title, position mapping, command handlers, session state.

#include "SuDocument.h"
#include "SuEditorActionIds.h"
#include "SuEditorProblems.h"
#include "SuEditorSettings.h"
#include "SuFindBar.h"
#include "SuFindController.h"
#include "SuProblemManager.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QFrame>
#include <QImage>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFormat>
#include <QTextStream>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QWheelEvent>

#include <QcwCommandHandler.h>
#include <QcwWindowActionIds.h>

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

QString readFile(const QString& path)
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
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

void appendText(SuTextEditor& editor, const QString& text)
{
    QTextCursor cursor { editor.document() };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(text);
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-editor-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/editor.txt");
    check(writeFile(path, QByteArray { "alpha beta\nsecond alpha\n" }), QStringLiteral("the fixture is written"));

    SuTextEditor editor;
    auto* textViewer = editor.findChild<SuTextViewer*>();
    check(textViewer != nullptr, QStringLiteral("the editor has a text viewer"));
    check(textViewer && textViewer->isCurrentLineHighlighted(),
          QStringLiteral("the editor highlights the current line by default"));
    check(textViewer && textViewer->font().family() == SuEditorSettings::systemFont().family(),
          QStringLiteral("the editor uses the fixed font when no setting is applied"));
    check(editor.filePath().isEmpty(), QStringLiteral("a new editor has no file"));
    check(editor.windowTitle() == QStringLiteral("Untitled"), QStringLiteral("a new editor is titled Untitled"));
    check(editor.statusBarWidget() != nullptr, QStringLiteral("the editor contributes a status widget"));

    // --- Zoom: shortcuts, Ctrl+wheel, status-bar percentage and reset ----------------------
    {
        auto* zoomButton = editor.statusBarWidget() ?
                               editor.statusBarWidget()->findChild<QToolButton*>(QStringLiteral("editorZoomButton")) :
                               nullptr;
        check(zoomButton != nullptr && zoomButton->text() == QStringLiteral("100%"),
              QStringLiteral("the status bar shows the current zoom"));

        auto* zoomInAction = editor.findChild<QAction*>(QStringLiteral("editorZoomInAction"));
        auto* zoomOutAction = editor.findChild<QAction*>(QStringLiteral("editorZoomOutAction"));
        auto* zoomResetAction = editor.findChild<QAction*>(QStringLiteral("editorZoomResetAction"));
        check(zoomInAction && zoomInAction->shortcuts().contains(QKeySequence { Qt::CTRL | Qt::Key_Plus }) &&
                  zoomInAction->shortcuts().contains(QKeySequence { Qt::CTRL | Qt::Key_Equal }),
              QStringLiteral("Ctrl++ and Ctrl+= zoom in"));
        check(zoomOutAction && zoomOutAction->shortcuts().contains(QKeySequence { Qt::CTRL | Qt::Key_Minus }) &&
                  zoomResetAction && zoomResetAction->shortcuts().contains(QKeySequence { Qt::CTRL | Qt::Key_0 }),
              QStringLiteral("Ctrl+- zooms out and Ctrl+0 resets"));

        const QFont baseFont = textViewer ? textViewer->font() : QFont {};
        editor.zoomIn();
        check(editor.zoomPercent() == 110 && textViewer && textViewer->font() != baseFont,
              QStringLiteral("zoomIn scales the editor font"));
        check(zoomButton && zoomButton->text() == QStringLiteral("110%"),
              QStringLiteral("the status bar follows the zoom percentage"));

        if (textViewer)
        {
            const QPointF viewportPos { 20, 20 };
            QWheelEvent wheel { viewportPos,
                                textViewer->viewportWidget()->mapToGlobal(viewportPos.toPoint()),
                                QPoint {},
                                QPoint { 0, 120 },
                                Qt::NoButton,
                                Qt::ControlModifier,
                                Qt::NoScrollPhase,
                                false };
            QApplication::sendEvent(textViewer->viewportWidget(), &wheel);
        }
        check(editor.zoomPercent() == 120, QStringLiteral("Ctrl+wheel zooms the editor"));

        editor.zoomOut();
        check(editor.zoomPercent() == 110, QStringLiteral("zoomOut scales down by one step"));
        if (zoomButton)
        {
            zoomButton->click();
        }
        check(editor.zoomPercent() == 100 && textViewer && textViewer->font() == baseFont,
              QStringLiteral("clicking the status-bar percentage resets the zoom to 100%"));

        for (int i = 0; i < 40; ++i)
        {
            editor.zoomOut();
        }
        check(editor.zoomPercent() == SuEditorSettings::MinZoomPercent,
              QStringLiteral("zoomOut stops at the minimum percentage"));
        editor.resetZoom();
        check(editor.zoomPercent() == 100, QStringLiteral("resetZoom returns to 100%"));
    }

    // --- Word wrap shows a continuation glyph in the line-number gutter ---------------------
    {
        SuTextEditor wrapEditor;
        wrapEditor.resize(360, 240);
        wrapEditor.show();
        auto* wrapViewer = wrapEditor.findChild<SuTextViewer*>();
        auto* wrapEdit = wrapViewer ? qobject_cast<QPlainTextEdit*>(wrapViewer->inputWidget()) : nullptr;
        auto* gutter = wrapEditor.findChild<QWidget*>(QStringLiteral("suLineNumberArea"));
        check(wrapViewer && wrapEdit && gutter, QStringLiteral("the wrap fixture has a line-number gutter"));
        if (wrapViewer && wrapEdit && gutter)
        {
            // Keep the viewport height independent of the horizontal scrollbar so the two grabs
            // differ only in the wrap glyph rather than in their geometry.
            wrapEdit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            QTextCursor cursor { wrapEditor.document() };
            cursor.select(QTextCursor::Document);
            cursor.insertText(QString(600, QLatin1Char { 'x' }));
            wrapViewer->setWordWrap(false);
            QCoreApplication::processEvents();
            const QImage unwrapped = gutter->grab().toImage();
            wrapViewer->setWordWrap(true);
            QCoreApplication::processEvents();
            const QImage wrapped = gutter->grab().toImage();
            check(wrapViewer->wordWrap() && unwrapped.size() == wrapped.size() && unwrapped != wrapped,
                  QStringLiteral("wrapping paints a continuation glyph in the line-number gutter"));
        }
        wrapEditor.hide();
    }

    editor.openPath(path);
    check(editor.filePath() == path, QStringLiteral("openPath sets the file path"));
    check(editor.text() == QStringLiteral("alpha beta\nsecond alpha\n"), QStringLiteral("openPath loads the text"));
    check(!editor.isModified(), QStringLiteral("a freshly opened file is clean"));
    check(qobject_cast<SuDocument*>(editor.document()->parent()) != nullptr,
          QStringLiteral("the viewer borrows the document instead of taking it"));
    check(editor.windowTitle() == QStringLiteral("editor.txt"), QStringLiteral("the tab title is the file name"));

    // The Problems projection follows the open path and drives the status label, the gutter and
    // the squiggle. A buffer edit turns the remaining producer records stale; the wave stays and
    // only its alpha and the gutter icon fade.
    SuProblem buildProblem;
    buildProblem.path = path;
    buildProblem.line = 2;
    buildProblem.column = 1;
    buildProblem.endLine = 2;
    buildProblem.endColumn = 6;
    buildProblem.severity = SuProblemSeverity::Error;
    buildProblem.message = QStringLiteral("fixture error");
    buildProblem.source = QStringLiteral("compiler");
    problemManager->replaceProblems(QStringLiteral("build/editor-test/build-1"), { buildProblem });
    QCoreApplication::processEvents();

    SuEditorProblems* projection = editor.problemsProjection();
    check(projection != nullptr, QStringLiteral("the editor owns a Problems projection"));
    check(projection && projection->problemCount() == 1, QStringLiteral("the projection reads the build record"));
    auto* problemsLabel = editor.statusBarWidget() ?
                              editor.statusBarWidget()->findChild<QLabel*>(QStringLiteral("editorProblemsLabel")) :
                              nullptr;
    check(problemsLabel != nullptr && !problemsLabel->isHidden() &&
              problemsLabel->text().contains(QStringLiteral("1 error")),
          QStringLiteral("the status bar shows the file's error count"));
    check(textViewer && textViewer->gutterMarks(QStringLiteral("problems")).size() == 1,
          QStringLiteral("the projection places a gutter mark on the diagnosed line"));
    auto* plainEdit = textViewer ? qobject_cast<QPlainTextEdit*>(textViewer->inputWidget()) : nullptr;
    const auto problemDecorations = [plainEdit]()
    {
        int count = 0;
        if (!plainEdit)
        {
            return count;
        }
        for (const QTextEdit::ExtraSelection& selection : plainEdit->extraSelections())
        {
            const auto underline = selection.format.underlineStyle();
            if (underline == QTextCharFormat::WaveUnderline || underline == QTextCharFormat::DotLine)
            {
                ++count;
            }
        }
        return count;
    };
    check(problemDecorations() == 1, QStringLiteral("the projection draws one problem decoration"));

    editor.document()->setModified(true);
    QCoreApplication::processEvents();
    check(projection && projection->staleCount() == 1, QStringLiteral("a buffer edit marks the build record stale"));
    check(problemsLabel && problemsLabel->text().contains(QStringLiteral("out of date")),
          QStringLiteral("the status label marks the stale count"));

    QString saveError;
    check(editor.saveDocument(&saveError), QStringLiteral("saving a stale buffer succeeds"));
    check(projection && projection->staleCount() == 1, QStringLiteral("saving does not retrust the build record"));

    problemManager->clearAll();
    QCoreApplication::processEvents();
    check(problemDecorations() == 0, QStringLiteral("clearing the store clears the decorations"));
    check(problemsLabel && problemsLabel->isHidden(), QStringLiteral("clearing the store hides the status count"));

    check(editor.positionAt(1, 1) == 0, QStringLiteral("line 1 column 1 is offset 0"));
    check(editor.positionAt(2, 1) == 11, QStringLiteral("line 2 column 1 is the next block start"));
    check(editor.positionAt(1, 100) == 10, QStringLiteral("a column past the line end is clamped"));

    editor.revealPosition(5);
    QVariantMap state;
    editor.saveExtraState(state);
    check(state.value(QStringLiteral("cursor")).toInt() == 5, QStringLiteral("revealPosition moves the cursor"));

    // Navigation results select the match so it can be copied or replaced, and a later plain
    // reveal drops the selection again.
    editor.revealRange(2, 6);
    check(textViewer && textViewer->textCursor().selectionStart() == 2 && textViewer->textCursor().selectionEnd() == 6,
          QStringLiteral("revealRange selects the requested range"));
    editor.revealPosition(0);
    check(textViewer && !textViewer->textCursor().hasSelection(),
          QStringLiteral("revealPosition clears a previous navigation selection"));
    check(state.value(QStringLiteral("path")).toString() == path, QStringLiteral("session state carries the path"));

    appendText(editor, QStringLiteral("third\n"));
    check(editor.isModified(), QStringLiteral("editing marks the document modified"));

    QString error;
    check(editor.saveDocument(&error), QStringLiteral("saveDocument writes the file"));
    check(!editor.isModified(), QStringLiteral("saving clears the modified state"));
    check(readFile(path) == QStringLiteral("alpha beta\nsecond alpha\nthird\n"),
          QStringLiteral("the saved file has the edited text"));

    // A branch switch replaces files behind the editor; reloadDocument() adopts the new content
    // without opening a new tab.
    check(writeFile(path, QByteArray { "branch alpha\nbranch beta\n" }),
          QStringLiteral("the file changes on disk for the reload fixture"));
    QString reloadError;
    check(editor.reloadDocument(&reloadError),
          QStringLiteral("reloadDocument re-reads the file: %1").arg(reloadError));
    check(editor.text() == QStringLiteral("branch alpha\nbranch beta\n") && !editor.isModified(),
          QStringLiteral("reloadDocument adopts the new file content and stays clean"));
    check(writeFile(path, QByteArray { "alpha beta\nsecond alpha\nthird\n" }) &&
              editor.reloadDocument(&reloadError),
          QStringLiteral("the reload fixture restores the original file"));

    const auto handlers = editor.commandHandlers();
    check(handlers.contains(QcwWindowActionIds::ActionSave.toString()), QStringLiteral("the editor handles Save"));
    check(handlers.contains(QcwWindowActionIds::ActionCopy.toString()), QStringLiteral("the editor handles Copy"));
    check(handlers.contains(QcwWindowActionIds::ActionUndo.toString()), QStringLiteral("the editor handles Undo"));
    check(handlers.contains(SuEditorActionIds::NextProblem.toString()),
          QStringLiteral("the editor handles Next Problem"));
    check(handlers.contains(SuEditorActionIds::PreviousProblem.toString()),
          QStringLiteral("the editor handles Previous Problem"));

    bool closeAllowed = false;
    editor.canClose([&closeAllowed](bool allowed)
    {
        closeAllowed = allowed;
    });
    check(closeAllowed, QStringLiteral("a clean editor closes without a prompt"));

    // --- applyTextEdits: one undo step and stale-range refusal ----------------------------
    SuTextEdit firstEdit;
    firstEdit.range = { { 0, 0 }, { 0, 5 } };
    firstEdit.expected = QStringLiteral("alpha");
    firstEdit.replacement = QStringLiteral("ALPHA");
    SuTextEdit secondEdit;
    secondEdit.range = { { 1, 7 }, { 1, 12 } };
    secondEdit.expected = QStringLiteral("alpha");
    secondEdit.replacement = QStringLiteral("ALPHA");
    check(editor.applyTextEdits({ firstEdit, secondEdit }) == 2, QStringLiteral("the editor applies both edits"));
    check(editor.text() == QStringLiteral("ALPHA beta\nsecond ALPHA\nthird\n"),
          QStringLiteral("applyTextEdits changes the editor buffer"));
    check(editor.isModified(), QStringLiteral("applyTextEdits marks the editor dirty"));

    SuTextEdit staleEdit;
    staleEdit.range = { { 0, 0 }, { 0, 5 } };
    staleEdit.expected = QStringLiteral("alpha");
    staleEdit.replacement = QStringLiteral("NOPE");
    check(editor.applyTextEdits({ staleEdit }) == 0, QStringLiteral("a stale edit is refused"));
    check(editor.text() == QStringLiteral("ALPHA beta\nsecond ALPHA\nthird\n"),
          QStringLiteral("the refused edit leaves the buffer alone"));

    editor.document()->undo();
    check(editor.text() == QStringLiteral("alpha beta\nsecond alpha\nthird\n"),
          QStringLiteral("one undo restores both edits"));
    check(!editor.isModified(), QStringLiteral("undo returns to the saved state"));

    // --- In-editor find/replace ----------------------------------------------------------
    SuFindBar* findBar = editor.findBar();
    SuFindController* findController = editor.findController();
    check(findBar != nullptr && findController != nullptr, QStringLiteral("the editor has a find bar"));
    if (findBar && findController)
    {
        check(findBar->isHidden(), QStringLiteral("the editor find bar starts hidden"));
        editor.revealPosition(0);
        findController->showFind();
        findBar->setFindText(QStringLiteral("alpha"));
        findController->updateMatches();
        check(findController->matchCount() == 2, QStringLiteral("the editor find bar finds both matches"));
        findController->findNext();
        check(findController->currentMatchIndex() == 0, QStringLiteral("find selects the first match"));

        // Ctrl+R seeds the find field from the selection like Ctrl+F does.
        findBar->setFindText({});
        findController->showReplace();
        check(findBar->findText() == QStringLiteral("alpha"),
              QStringLiteral("showReplace seeds the find field from the selection"));
        findBar->setReplacementText(QStringLiteral("omega"));
        findController->replaceAll();
        check(editor.text() == QStringLiteral("omega beta\nsecond omega\nthird\n"),
              QStringLiteral("Replace All changes every match"));
        check(findController->matchCount() == 0, QStringLiteral("old matches disappear after replacement"));
        editor.document()->undo();
        check(editor.text() == QStringLiteral("alpha beta\nsecond alpha\nthird\n"),
              QStringLiteral("Replace All is one undo step"));

        // The debounced refresh drops the current index while the viewer keeps showing the
        // selected match. Replace has to use that selection instead of acting as Find Next,
        // which would skip the selected occurrence and make Replace every other match.
        editor.revealPosition(0);
        findBar->setFindText(QStringLiteral("alpha"));
        findBar->setReplacementText(QStringLiteral("omega"));
        findController->updateMatches();
        findController->findNext();
        check(findController->currentMatchIndex() == 0, QStringLiteral("Replace starts from the first match"));
        findController->updateMatches();
        findController->replaceCurrent();
        check(editor.text() == QStringLiteral("omega beta\nsecond alpha\nthird\n"),
              QStringLiteral("Replace replaces the selected match after a refresh"));
        check(findController->currentMatchIndex() == 0, QStringLiteral("Replace advances to the next match"));
        findController->replaceCurrent();
        check(editor.text() == QStringLiteral("omega beta\nsecond omega\nthird\n"),
              QStringLiteral("the next Replace replaces the following match"));

        // The replace toggle reflects the requested mode, not the child's isVisible(): when the
        // bar is hidden, the replace fields and frame are not visible yet, but the mode is on.
        findController->closeFindBar();
        findController->showReplace();
        auto* replaceToggle = findBar->findChild<QToolButton*>(QStringLiteral("showReplaceButton"));
        auto* replaceFrame = findBar->findChild<QFrame*>(QStringLiteral("replaceFrame"));
        check(replaceToggle && replaceFrame && !replaceFrame->isHidden() &&
                  replaceToggle->text() == QStringLiteral("Hide Replace"),
              QStringLiteral("showReplace updates the toggle while the bar is hidden"));
        if (replaceToggle)
        {
            replaceToggle->click();
            check(replaceFrame && replaceFrame->isHidden() && replaceToggle->text() == QStringLiteral("Show Replace"),
                  QStringLiteral("the toggle hides the replace row again"));
        }

        findController->closeFindBar();
        check(findBar->isHidden(), QStringLiteral("closing the editor find bar hides it"));
    }

    // --- Regex, Preserve Case and focus behavior -----------------------------------------
    {
        SuTextEditor regexEditor;
        SuFindBar* regexBar = regexEditor.findBar();
        SuFindController* regexController = regexEditor.findController();
        check(regexBar && regexController, QStringLiteral("the regex fixture has a find bar"));
        const auto resetText = [&regexEditor](const QString& text)
        {
            QTextCursor cursor { regexEditor.document() };
            cursor.select(QTextCursor::Document);
            cursor.insertText(text);
        };

        resetText(QStringLiteral("omega omega\n"));
        regexEditor.revealPosition(0);
        regexBar->setFindText(QStringLiteral("o.ega"));
        regexBar->setRegex(false);
        regexController->updateMatches();
        check(regexController->matchCount() == 0, QStringLiteral("literal mode treats regex syntax as text"));
        regexBar->setRegex(true);
        regexController->updateMatches();
        check(regexController->matchCount() == 2, QStringLiteral("regex mode matches both occurrences"));

        resetText(QStringLiteral("Alpha ALPHA alpha\n"));
        regexEditor.revealPosition(0);
        regexBar->setFindText(QStringLiteral("alpha"));
        regexBar->setRegex(true);
        regexBar->setCaseSensitive(false);
        regexController->updateMatches();
        check(regexController->matchCount() == 3, QStringLiteral("a regex follows the case-insensitive option"));
        regexBar->setCaseSensitive(true);
        regexController->updateMatches();
        check(regexController->matchCount() == 1, QStringLiteral("Match Case applies to a regex"));
        regexBar->setCaseSensitive(false);

        regexBar->setReplacementText(QStringLiteral("omega"));
        regexBar->setRegex(false);
        regexBar->setPreserveCase(true);
        regexController->replaceAll();
        check(regexEditor.text() == QStringLiteral("Omega OMEGA omega\n"),
              QStringLiteral("Preserve Case adapts the replacement to the matched case"));
        check(regexBar->statusText() == QStringLiteral("Replaced 3 occurrence(s)"),
              QStringLiteral("Replace All reports the count with Preserve Case"));

        resetText(QStringLiteral("alpha 123\n"));
        regexEditor.revealPosition(0);
        regexBar->setFindText(QStringLiteral("(\\w+) (\\d+)"));
        regexBar->setReplacementText(QStringLiteral("$2 $1"));
        regexBar->setRegex(true);
        regexBar->setPreserveCase(false);
        regexController->replaceAll();
        check(regexEditor.text() == QStringLiteral("123 alpha\n"),
              QStringLiteral("a regex replacement expands capture groups"));

        resetText(QStringLiteral("foobar\n"));
        regexEditor.revealPosition(0);
        regexBar->setFindText(QStringLiteral("(foo)(?=bar)"));
        regexBar->setReplacementText(QStringLiteral("$1-baz"));
        regexController->replaceAll();
        check(regexEditor.text() == QStringLiteral("foo-bazbar\n"),
              QStringLiteral("capture expansion sees line context for lookahead"));

        resetText(QStringLiteral("one\ntwo"));
        regexEditor.revealPosition(0);
        regexBar->setFindText(QStringLiteral("^"));
        regexBar->setReplacementText(QStringLiteral("#"));
        regexBar->setRegex(true);
        regexController->updateMatches();
        check(regexController->matchCount() == 2, QStringLiteral("zero-length regex matches are collected"));
        regexController->replaceAll();
        check(regexEditor.text() == QStringLiteral("#one\n#two"),
              QStringLiteral("zero-length regex matches are replaced without looping"));

        resetText(QStringLiteral("alpha\n"));
        regexEditor.revealPosition(0);
        regexBar->setFindText(QStringLiteral("("));
        regexController->updateMatches();
        check(regexController->matchCount() == 0 &&
                  regexBar->statusText() == QStringLiteral("Invalid regular expression"),
              QStringLiteral("an invalid regex is reported instead of silently matching nothing"));

        const QStringList toolbarButtons { QStringLiteral("showReplaceButton"), QStringLiteral("caseButton"),
                                           QStringLiteral("wordsButton"),       QStringLiteral("regexButton"),
                                           QStringLiteral("previousButton"),    QStringLiteral("nextButton"),
                                           QStringLiteral("closeButton"),       QStringLiteral("preserveCaseButton"),
                                           QStringLiteral("replaceButton"),     QStringLiteral("replaceAllButton") };
        bool allTabFocus = true;
        for (const QString& name : toolbarButtons)
        {
            const auto* button = regexBar->findChild<QToolButton*>(name);
            allTabFocus = allTabFocus && button && button->focusPolicy() == Qt::TabFocus;
        }
        check(allTabFocus, QStringLiteral("find toolbar buttons do not take focus on a mouse click"));
    }

    // --- Session restore ------------------------------------------------------------------
    SuTextEditor restored;
    restored.restoreExtraState(state);
    check(restored.filePath() == path, QStringLiteral("restoring the session reopens the file"));
    check(restored.text() == QStringLiteral("alpha beta\nsecond alpha\nthird\n"),
          QStringLiteral("a restored document loads from disk"));
    QVariantMap restoredState;
    restored.saveExtraState(restoredState);
    check(restoredState.value(QStringLiteral("cursor")).toInt() == 5,
          QStringLiteral("the session restores the cursor"));

    // --- An accepted close must not auto-approve a later, separate close attempt ----------
    {
        SuTextEditor closeEditor;
        closeEditor.openPath(path);
        QTextCursor closeCursor { closeEditor.document() };
        closeCursor.movePosition(QTextCursor::End);
        closeCursor.insertText(QStringLiteral("dirty\n"));

        int prompts = 0;
        const auto answerDiscard = [&]()
        {
            QTimer::singleShot(0, &app, [&]()
            {
                auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!box)
                {
                    return;
                }
                ++prompts;
                if (auto* discard = box->button(QMessageBox::Discard))
                {
                    discard->click();
                }
                else
                {
                    box->reject();
                }
            });
        };

        bool firstAllowed = false;
        answerDiscard();
        closeEditor.canClose([&](bool allowed)
        {
            firstAllowed = allowed;
        });
        QCoreApplication::processEvents();
        bool secondAllowed = false;
        answerDiscard();
        closeEditor.canClose([&](bool allowed)
        {
            secondAllowed = allowed;
        });
        check(firstAllowed && secondAllowed && prompts == 2,
              QStringLiteral("a discarded close still prompts on the next close attempt"));
    }

    // --- Read-only files ------------------------------------------------------------------
    const QString binaryPath = directory.path() + QStringLiteral("/binary.dat");
    check(writeFile(binaryPath, QByteArray { "\x80\x81\x82", 3 }), QStringLiteral("the binary fixture is written"));
    SuTextEditor binaryEditor;
    binaryEditor.openPath(binaryPath);
    error.clear();
    check(!binaryEditor.saveDocument(&error), QStringLiteral("a read-only editor refuses to save"));
    check(!error.isEmpty(), QStringLiteral("the refusal carries a reason"));

    // --- Encoding actions, detection and status display -----------------------------------
    const QString encodingPath = directory.path() + QStringLiteral("/encoding.txt");
    check(writeFile(encodingPath, QStringLiteral("中文").toUtf8()), QStringLiteral("the encoding fixture is written"));
    SuTextEditor encodingEditor;
    encodingEditor.openPath(encodingPath);
    check(encodingEditor.textEncoding() == QStringLiteral("UTF-8") && !encodingEditor.isReadOnly(),
          QStringLiteral("a valid UTF-8 file opens with the UTF-8 encoding"));
    auto* formatLabel = encodingEditor.statusBarWidget() ?
                            encodingEditor.statusBarWidget()->findChild<QLabel*>(QStringLiteral("editorFormatLabel")) :
                            nullptr;
    check(formatLabel && formatLabel->text().startsWith(QStringLiteral("UTF-8")),
          QStringLiteral("the status bar shows the document encoding"));
    {
        QMenu* menu = encodingEditor.createContextMenu();
        auto* encodingMenu = menu ? menu->findChild<QMenu*>(QStringLiteral("encodingMenu")) : nullptr;
        check(encodingMenu && encodingMenu->findChild<QMenu*>(QStringLiteral("reopenEncodingMenu")) &&
                  encodingMenu->findChild<QMenu*>(QStringLiteral("saveEncodingMenu")) &&
                  encodingMenu->findChild<QMenu*>(QStringLiteral("convertEncodingMenu")),
              QStringLiteral("the editor context menu offers encoding actions"));
        delete menu;
    }
    check(encodingEditor.convertToEncoding(QStringLiteral("UTF-16LE")) &&
              encodingEditor.textEncoding() == QStringLiteral("UTF-16LE") && encodingEditor.isModified(),
          QStringLiteral("convertToEncoding changes the encoding and marks the buffer modified"));

    const QString gbkPath = directory.path() + QStringLiteral("/legacy.txt");
    check(writeFile(gbkPath, QByteArray::fromHex("d6d0cec4")), QStringLiteral("the legacy fixture is written"));
    SuTextEditor legacyEditor;
    legacyEditor.openPath(gbkPath);
    check(legacyEditor.isReadOnly(), QStringLiteral("a legacy file is read-only until an encoding is chosen"));
    check(legacyEditor.reopenWithEncoding(QStringLiteral("GBK")) &&
              legacyEditor.text() == QString::fromUtf8("中文") && !legacyEditor.isReadOnly(),
          QStringLiteral("reopenWithEncoding decodes the file and makes it editable"));
    check(legacyEditor.textEncoding() == QStringLiteral("GBK"), QStringLiteral("the chosen encoding is reported"));

    return failures == 0 ? 0 : 1;
}
