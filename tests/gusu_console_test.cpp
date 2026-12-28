// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The shared console: append-only output, clear/text, and the find bar driving the viewer.

#include "SuConsole.h"
#include "SuEditorSettings.h"
#include "SuToolBar.h"
#include "SuFindBar.h"
#include "SuFindController.h"
#include "SuPlainTextViewer.h"

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QTextCursor>
#include <QTextDocument>
#include <QMenu>
#include <QPlainTextEdit>
#include <QTextStream>
#include <QTranslator>
#include <QToolBar>
#include <QToolButton>

#include <functional>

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

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 2000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-console-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    // The constructor no longer builds the UI: the creator decides which shape the console
    // gets (the Build console owns Stop/Clear, the Run console leaves them to its host), so
    // setupUi() is what makes it usable.
    SuConsole console;
    check(console.viewer() == nullptr && console.topRightToolBar() == nullptr,
          QStringLiteral("a console has no UI before setupUi()"));
    console.setupUi();
    check(console.text().isEmpty(), QStringLiteral("a new console is empty"));

    // The top-right toolbar has Stop and Clear. Stop starts disabled because the generic
    // console has no process of its own; the producer enables it.
    QToolBar* consoleToolBar = console.topRightToolBar();
    QAction* stopAction = console.findChild<QAction*>(QStringLiteral("consoleStop"));
    QAction* clearAction = console.findChild<QAction*>(QStringLiteral("consoleClear"));
    QAction* wordWrapAction = console.findChild<QAction*>(QStringLiteral("consoleWordWrap"));
    check(consoleToolBar && stopAction && clearAction,
          QStringLiteral("the console exposes its Stop and Clear toolbar actions"));
    check(consoleToolBar && wordWrapAction && wordWrapAction->isCheckable() &&
              consoleToolBar->actions().contains(wordWrapAction),
          QStringLiteral("the console toolbar has a Word Wrap toggle"));
    check(consoleToolBar && consoleToolBar->iconSize() == QSize(SuToolBar::IconSize, SuToolBar::IconSize),
          QStringLiteral("the console toolbar uses the shared view icon size"));
    check(!console.isStopEnabled() && stopAction && !stopAction->isEnabled(),
          QStringLiteral("Stop is disabled until a producer offers a process"));
    check(clearAction && clearAction->isEnabled(), QStringLiteral("Clear is always available"));

    // The console injects its toolbar actions into the text surface's context menu.
    QMenu* textMenu = console.viewer() ? console.viewer()->createContextMenu() : nullptr;
    check(textMenu != nullptr, QStringLiteral("the console text surface builds a context menu"));
    if (textMenu)
    {
        check(textMenu->actions().contains(clearAction),
              QStringLiteral("the context menu carries the console Clear action"));
        check(textMenu->actions().contains(stopAction),
              QStringLiteral("the context menu carries the console Stop action"));
        check(!textMenu->actions().isEmpty() &&
                  textMenu->actions().first()->objectName() != QStringLiteral("consoleClear"),
              QStringLiteral("the console actions follow the standard text entries"));
        delete textMenu;
    }

    bool stopRequested = false;
    QObject::connect(&console, &SuConsole::stopRequested, &console, [&stopRequested]()
    {
        stopRequested = true;
    });
    console.setStopEnabled(true);
    check(console.isStopEnabled() && stopAction && stopAction->isEnabled(),
          QStringLiteral("a producer can enable Stop"));
    if (stopAction)
    {
        stopAction->trigger();
    }
    check(stopRequested, QStringLiteral("Stop emits its request"));
    console.setStopEnabled(false);

    console.append(QStringLiteral("toolbar clear\n"));
    if (clearAction)
    {
        clearAction->trigger();
    }
    check(console.text().isEmpty(), QStringLiteral("the toolbar Clear action empties the console"));

    // The run console builds without its own toolbar (SuRunConsoleHost calls setupUi(false) and
    // owns Stop/Clear itself); the output and the find strip still come from the shared console.
    SuConsole hostConsole;
    hostConsole.setupUi(false);
    check(hostConsole.topRightToolBar() == nullptr &&
              hostConsole.findChild<QAction*>(QStringLiteral("consoleStop")) == nullptr &&
              hostConsole.findChild<QAction*>(QStringLiteral("consoleClear")) == nullptr,
          QStringLiteral("setupUi(false) leaves Stop and Clear to the host"));
    hostConsole.append(QStringLiteral("host output\n"));
    check(hostConsole.text() == QStringLiteral("host output\n") && hostConsole.findBar() && hostConsole.viewer(),
          QStringLiteral("a toolbar-less console still appends and finds"));

    console.append(QStringLiteral("alpha\n"));
    console.append(QStringLiteral("beta alpha\n"));
    console.append(QStringLiteral("alphabet\n"));
    console.append(QStringLiteral("GAMMA\n"));
    check(console.text() == QStringLiteral("alpha\nbeta alpha\nalphabet\nGAMMA\n"),
          QStringLiteral("appending keeps the output in order"));

    console.clear();
    check(console.text().isEmpty(), QStringLiteral("clearing drops the output"));

    console.append(QStringLiteral("alpha\nbeta alpha\nalphabet\nGAMMA\n"));

    SuFindBar* bar = console.findBar();
    SuFindController* finder = console.findController();
    SuPlainTextViewer* viewer = console.viewer();
    check(bar != nullptr && finder != nullptr && viewer != nullptr,
          QStringLiteral("the console exposes its viewer and find bar"));
    if (!bar || !finder || !viewer)
    {
        return 1;
    }

    check(bar->isHidden(), QStringLiteral("the find bar starts hidden"));
    auto* replaceToggle = bar->findChild<QToolButton*>(QStringLiteral("showReplaceButton"));
    check(replaceToggle && replaceToggle->isHidden(),
          QStringLiteral("a read-only console never offers the replace row"));

    // A read-only console still moves the caret with Ctrl+Home/Ctrl+End. Qt routes those keys
    // through TextSelectableByKeyboard, which QPlainTextEdit::setReadOnly() drops by default;
    // SuPlainTextViewer restores it for read-only surfaces.
    QTextCursor endCursor { viewer->document() };
    endCursor.movePosition(QTextCursor::End);
    viewer->setTextCursor(endCursor);
    QKeyEvent homeEvent { QEvent::KeyPress, Qt::Key_Home, Qt::ControlModifier };
    QApplication::sendEvent(viewer->inputWidget(), &homeEvent);
    check(viewer->textCursor().position() == 0,
          QStringLiteral("Ctrl+Home moves the console caret to the document start"));
    QKeyEvent endEvent { QEvent::KeyPress, Qt::Key_End, Qt::ControlModifier };
    QApplication::sendEvent(viewer->inputWidget(), &endEvent);
    check(viewer->textCursor().position() == console.text().size(),
          QStringLiteral("Ctrl+End moves the console caret to the document end"));

    // Show with a selection seeds the pattern field.
    QTextCursor selection { viewer->document() };
    selection.setPosition(0);
    selection.setPosition(5, QTextCursor::KeepAnchor);
    viewer->setTextCursor(selection);
    console.showFind();
    check(!bar->isHidden(), QStringLiteral("showFind shows the find bar"));
    check(bar->findText() == QStringLiteral("alpha"), QStringLiteral("the selection seeds the find text"));

    bar->setFindText(QStringLiteral("alpha"));
    check(waitFor(
              [&]()
    {
        return finder->matchCount() == 3;
    }),
          QStringLiteral("every occurrence is matched (case-insensitive)"));
    check(bar->statusText() == QStringLiteral("3 matches"), QStringLiteral("the bar shows the match count"));

    // Next searches from the cursor: start at the very beginning, not where the seeded
    // selection ended.
    viewer->setTextCursor(QTextCursor { viewer->document() });
    finder->findNext();
    check(viewer->textCursor().selectedText() == QStringLiteral("alpha"),
          QStringLiteral("next selects the first match"));
    check(finder->currentMatchIndex() == 0, QStringLiteral("the first match is current"));
    finder->findNext();
    check(finder->currentMatchIndex() == 1, QStringLiteral("next advances"));
    finder->findNext();
    check(finder->currentMatchIndex() == 2, QStringLiteral("next reaches the last match"));
    finder->findNext();
    check(finder->currentMatchIndex() == 0, QStringLiteral("next wraps to the first match"));
    finder->findPrevious();
    check(finder->currentMatchIndex() == 2, QStringLiteral("previous wraps backwards"));

    bar->setWholeWords(true);
    check(waitFor(
              [&]()
    {
        return finder->matchCount() == 2;
    }),
          QStringLiteral("whole words skips the partial match inside alphabet"));
    check(bar->statusText() == QStringLiteral("2 matches"), QStringLiteral("the count follows the option"));

    bar->setFindText(QStringLiteral("ALPHA"));
    check(waitFor(
              [&]()
    {
        return finder->matchCount() == 2;
    }),
          QStringLiteral("the upper-case pattern matches case-insensitively"));
    bar->setCaseSensitive(true);
    check(waitFor(
              [&]()
    {
        return finder->matchCount() == 0;
    }),
          QStringLiteral("a case-sensitive pattern does not match the lowercase text"));
    check(bar->statusText() == QStringLiteral("No results"), QStringLiteral("no matches is reported"));

    bar->setFindText(QStringLiteral("GAMMA"));
    check(waitFor(
              [&]()
    {
        return finder->matchCount() == 1;
    }),
          QStringLiteral("the upper-case match is found"));
    finder->findNext();
    check(viewer->textCursor().selectedText() == QStringLiteral("GAMMA"),
          QStringLiteral("the upper-case match is selected"));

    finder->closeFindBar();
    check(bar->isHidden(), QStringLiteral("closing hides the find bar"));
    check(finder->matchCount() == 0, QStringLiteral("closing drops the matches"));
    check(console.text() == QStringLiteral("alpha\nbeta alpha\nalphabet\nGAMMA\n"),
          QStringLiteral("find does not change the console text"));

    // The console follows the editor font and tab width, including a change made while it is
    // open: output should align with the code it belongs to.
    SuEditorSettings surface = SuEditorSettings::load();
    QFont consoleFont;
    consoleFont.setFamily(QStringLiteral("Courier"));
    consoleFont.setPointSize(17);
    surface.font = consoleFont.toString();
    surface.tabWidth = 6;
    surface.wordWrap = true;
    SuEditorSettings::save(surface);
    SuEditorSettings::publishChanged();
    QCoreApplication::processEvents();
    check(viewer->font().family() == QStringLiteral("Courier") && viewer->font().pointSize() == 17,
          QStringLiteral("the console follows the editor font"));
    auto* consoleEdit = qobject_cast<QPlainTextEdit*>(viewer->inputWidget());
    check(consoleEdit &&
              qAbs(consoleEdit->tabStopDistance() -
                   QFontMetricsF { viewer->font() }.horizontalAdvance(QLatin1Char { ' ' }) * 6) < 0.5,
          QStringLiteral("the console follows the editor tab width"));
    check(viewer->wordWrap(), QStringLiteral("the console follows the editor word-wrap setting"));
    check(wordWrapAction && wordWrapAction->isChecked(),
          QStringLiteral("the console Word Wrap action follows the setting"));
    surface.wordWrap = false;
    SuEditorSettings::save(surface);
    SuEditorSettings::publishChanged();
    QCoreApplication::processEvents();
    check(!viewer->wordWrap(), QStringLiteral("the console turns word wrap off with the setting"));
    if (wordWrapAction)
    {
        wordWrapAction->trigger();
        QCoreApplication::processEvents();
        check(SuEditorSettings::load().wordWrap && viewer->wordWrap(),
              QStringLiteral("the console Word Wrap action toggles wrapping on"));
        wordWrapAction->trigger();
        QCoreApplication::processEvents();
        check(!SuEditorSettings::load().wordWrap && !viewer->wordWrap(),
              QStringLiteral("the console Word Wrap action toggles wrapping off"));
    }
    SuEditorSettings::save(SuEditorSettings::defaults());
    SuEditorSettings::publishChanged();

    // The console's Find actions are created once; a language switch must relabel them.
    QAction* findAction = console.findChild<QAction*>(QStringLiteral("consoleFind"));
    QAction* findNextAction = console.findChild<QAction*>(QStringLiteral("consoleFindNext"));
    QAction* findPreviousAction = console.findChild<QAction*>(QStringLiteral("consoleFindPrevious"));
    check(findAction && findNextAction && findPreviousAction,
          QStringLiteral("the console exposes Find, Find Next and Find Previous actions"));

    QTranslator chinese;
    const bool chineseLoaded = chinese.load(QStringLiteral("gusu_zh_CN"), QStringLiteral(GUSU_TRANSLATIONS_DIR));
    check(chineseLoaded, QStringLiteral("the Simplified Chinese catalog loads for the console"));
    if (chineseLoaded)
    {
        QCoreApplication::installTranslator(&chinese);
        QEvent languageChange { QEvent::LanguageChange };
        QCoreApplication::sendEvent(&console, &languageChange);
        QCoreApplication::processEvents();

        check(findAction && findAction->text() == QCoreApplication::translate("SuConsole", "&Find...") &&
                  QCoreApplication::translate("SuConsole", "&Find...") != QStringLiteral("&Find..."),
              QStringLiteral("the console Find action follows a language change"));
        check(findNextAction && findNextAction->text() == QCoreApplication::translate("SuConsole", "Find &Next") &&
                  findPreviousAction &&
                  findPreviousAction->text() == QCoreApplication::translate("SuConsole", "Find &Previous"),
              QStringLiteral("the console Find Next and Find Previous actions follow a language change"));

        QCoreApplication::removeTranslator(&chinese);
        QCoreApplication::sendEvent(&console, &languageChange);
        QCoreApplication::processEvents();
        check(findAction && findAction->text() == QStringLiteral("&Find..."),
              QStringLiteral("the console Find action returns to the source language"));
    }

    return failures == 0 ? 0 : 1;
}
