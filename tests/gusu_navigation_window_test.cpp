// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The window's position-based navigation history: Back/Forward restore the recorded caret
// (even in an editor that is still open), a navigation inside one file is its own location,
// and replaying a history entry never adds another entry.

#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuNavigationHistory.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuWindow.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QTemporaryDir>
#include <QTextStream>

#include <QcwTabFolder.h>
#include <QcwWorkbench.h>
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

QStringList fileNames(const QList<SuNavigationEntry>& entries)
{
    QStringList result;
    for (const SuNavigationEntry& entry : entries)
    {
        result.append(QFileInfo { entry.path }.fileName());
    }
    return result;
}

class TestWindow : public SuWindow
{
public:
    using SuWindow::fillHistoryMenu;
    using SuWindow::navigationHistory;
};

class TestWorkbench : public QcwWorkbench
{
public:
    QcwWindow* createWindow() override
    {
        window = new TestWindow;
        return window;
    }

    TestWindow* window { nullptr };
};

} // namespace

int main(int argc, char** argv)
{
    QTemporaryDir dataHome;
    qputenv("XDG_DATA_HOME", dataHome.path().toUtf8());
    QApplication app { argc, argv };

    TestWorkbench workbench;
    if (!workbench.initialize(QStringLiteral("gusu-navigation-window-test"), QStringLiteral("Navigation Window Test"),
                              QStringLiteral("gusu.org"), QStringLiteral("gusu"), QStringLiteral("1.0.0"), true, false))
    {
        QTextStream { stderr } << "FAIL: workbench initialize\n";
        return 1;
    }
    // initialize() resets the service table; register the editor service before start(), which
    // starts the eager services and creates the window.
    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());

    check(workbench.start(), QStringLiteral("the workbench starts"));
    auto* editorService = SuServices::ensure<SuEditorService>();
    check(editorService != nullptr, QStringLiteral("the editor service is ready"));

    TestWindow* window = workbench.window;
    check(window != nullptr, QStringLiteral("a window is open"));
    if (!window)
    {
        return 1;
    }

    QAction* expandSelection = window->commandAction(QString(SuEditorActionIds::ExpandSelection));
    QAction* shrinkSelection = window->commandAction(QString(SuEditorActionIds::ShrinkSelection));
    check(expandSelection && expandSelection->shortcut() == QKeySequence { QStringLiteral("Shift+Alt+Right") },
          QStringLiteral("Expand Selection is a window command bound to Shift+Alt+Right"));
    check(shrinkSelection && shrinkSelection->shortcut() == QKeySequence { QStringLiteral("Shift+Alt+Left") },
          QStringLiteral("Shrink Selection is a window command bound to Shift+Alt+Left"));

    // The history wires itself from postSetupUi on the next event-loop turn.
    QCoreApplication::processEvents();
    auto* history = window->navigationHistory();
    check(history != nullptr, QStringLiteral("the window owns a navigation history"));
    if (!history)
    {
        return 1;
    }

    QTemporaryDir directory;
    const auto addEditor = [&](const QString& name)
    {
        const QString path = directory.path() + QLatin1Char { '/' } + name;
        QFile file { path };
        if (!file.open(QIODevice::WriteOnly))
        {
            return static_cast<SuTextEditor*>(nullptr);
        }
        file.write("int value;\n");
        file.close();

        auto* editor = new SuTextEditor;
        editor->openPath(path);
        if (editorService)
        {
            editorService->trackEditor(editor);
        }
        window->sharedFolder()->addTab(editor, editor->windowTitle());
        QCoreApplication::processEvents();
        return editor;
    };

    SuTextEditor* a = addEditor(QStringLiteral("a.cpp"));
    SuTextEditor* b = addEditor(QStringLiteral("b.cpp"));
    SuTextEditor* c = addEditor(QStringLiteral("c.cpp"));
    check(a && b && c, QStringLiteral("three editors are open"));
    check(history->visitedEntries().size() == 3, QStringLiteral("three navigation locations are recorded"));
    check(history->currentEntry().path.endsWith(QStringLiteral("/c.cpp")),
          QStringLiteral("the last opened file is current"));

    // The Back and Forward pulldowns must list opposite directions, not the same trail.
    check(fileNames(history->backwardEntries()) == QStringList({ QStringLiteral("b.cpp"), QStringLiteral("a.cpp") }),
          QStringLiteral("the Back trail lists the older files nearest first"));
    check(history->forwardEntries().isEmpty(), QStringLiteral("the Forward trail is empty at the newest location"));
    QMenu backTrail;
    window->fillHistoryMenu(&backTrail, history->backwardEntries(), false);
    QMenu forwardTrail;
    window->fillHistoryMenu(&forwardTrail, history->forwardEntries(), true);
    check(backTrail.actions().size() == 2, QStringLiteral("the Back menu lists the two older locations"));
    check(forwardTrail.actions().size() == 1 && !forwardTrail.actions().constFirst()->isEnabled(),
          QStringLiteral("the Forward menu is empty at the newest location"));

    // Adjacent locations in one file collapse into one item with the reference IDE "(N locations)"
    // annotation; the menu label keeps the project-qualified path.
    const QList<SuNavigationEntry> adjacent {
        SuNavigationEntry { c->filePath(), 1, 3 },
        SuNavigationEntry { c->filePath(), 1, 1 },
        SuNavigationEntry { b->filePath(), 1, 1 },
    };
    QMenu collapsedTrail;
    window->fillHistoryMenu(&collapsedTrail, adjacent, false);
    check(collapsedTrail.actions().size() == 2,
          QStringLiteral("adjacent locations in one file collapse into one menu item"));
    check(collapsedTrail.actions().constFirst()->text().contains(QStringLiteral("(2 locations)")) &&
              collapsedTrail.actions().constFirst()->text().contains(QStringLiteral("c.cpp")),
          QStringLiteral("the collapsed item names the file and the location count"));
    check(collapsedTrail.actions().at(1)->text().contains(QStringLiteral("b.cpp")),
          QStringLiteral("the next item is the other file"));

    QAction* backAction = window->commandAction(QStringLiteral("gusu/Navigate/back"));
    QAction* forwardAction = window->commandAction(QStringLiteral("gusu/Navigate/forward"));
    check(backAction && backAction->isEnabled(), QStringLiteral("the Back action is enabled with history behind it"));
    check(forwardAction && !forwardAction->isEnabled(),
          QStringLiteral("the Forward action starts disabled at the newest location"));

    // Run the real commands: Back must activate B and still leave Forward able to return to C.
    check(window->executeCommand(QStringLiteral("gusu/Navigate/back")), QStringLiteral("the Back command executes"));
    QCoreApplication::processEvents();
    check(forwardAction && forwardAction->isEnabled(), QStringLiteral("the Forward action is enabled after Back"));
    check(qobject_cast<SuEditor*>(window->currentView()) == b,
          QStringLiteral("Back activates the previous file's tab"));
    check(history->currentEntry().path.endsWith(QStringLiteral("/b.cpp")),
          QStringLiteral("Back returns the previous location"));
    check(fileNames(history->backwardEntries()) == QStringList({ QStringLiteral("a.cpp") }),
          QStringLiteral("after Back the Back trail holds only the older file"));
    check(fileNames(history->forwardEntries()) == QStringList({ QStringLiteral("c.cpp") }),
          QStringLiteral("after Back the Forward trail holds the file Back left"));
    QMenu backAfterBack;
    window->fillHistoryMenu(&backAfterBack, history->backwardEntries(), false);
    QMenu forwardAfterBack;
    window->fillHistoryMenu(&forwardAfterBack, history->forwardEntries(), true);
    check(backAfterBack.actions().constFirst()->text().contains(QStringLiteral("a.cpp")) &&
              forwardAfterBack.actions().constFirst()->text().contains(QStringLiteral("c.cpp")),
          QStringLiteral("the Back and Forward menus list the opposite directions"));

    check(window->executeCommand(QStringLiteral("gusu/Navigate/forward")),
          QStringLiteral("the Forward command executes"));
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == c,
          QStringLiteral("Forward activates the newer file's tab"));
    check(backAction && backAction->isEnabled(), QStringLiteral("Back stays available after Forward"));

    // A navigation inside one file is its own location. B is current again; revealPosition()
    // publishes the takeoff and the arrival, exactly like Go to Definition does.
    check(window->executeCommand(QStringLiteral("gusu/Navigate/back")), QStringLiteral("Back reaches B"));
    QCoreApplication::processEvents();
    b->revealPosition(b->positionAt(1, 5));
    QCoreApplication::processEvents();
    check(history->currentEntry().path.endsWith(QStringLiteral("/b.cpp")) && history->currentEntry().line == 1 &&
              history->currentEntry().column == 5,
          QStringLiteral("a same-file navigation becomes the current location"));
    check(b->currentColumn() == 4, QStringLiteral("the editor moved to the recorded column"));
    check(history->visitedEntries().size() == 3,
          QStringLiteral("the same file may appear several times without duplicating a location"));
    check(!forwardAction->isEnabled(), QStringLiteral("a new navigation after Back drops the forward locations"));

    // Back returns to the takeoff position, not only to the file.
    check(window->executeCommand(QStringLiteral("gusu/Navigate/back")), QStringLiteral("Back returns to the takeoff"));
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == b && b->currentColumn() == 0,
          QStringLiteral("Back restores the caret inside the still-open file"));
    check(window->executeCommand(QStringLiteral("gusu/Navigate/back")), QStringLiteral("Back reaches A"));
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == a, QStringLiteral("Back crosses to the older file"));

    // Forward walks the same positions again.
    check(window->executeCommand(QStringLiteral("gusu/Navigate/forward")),
          QStringLiteral("Forward returns to B's takeoff"));
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == b && b->currentColumn() == 0,
          QStringLiteral("Forward restores B's takeoff caret"));
    check(window->executeCommand(QStringLiteral("gusu/Navigate/forward")),
          QStringLiteral("Forward reaches the navigation target"));
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == b && b->currentColumn() == 4,
          QStringLiteral("Forward restores the navigation target caret"));

    // Leaving A updates A's active entry to its caret; Back from B then returns to that caret.
    check(window->executeCommand(QStringLiteral("gusu/Navigate/back")), QStringLiteral("Back returns to B's takeoff"));
    check(window->executeCommand(QStringLiteral("gusu/Navigate/back")), QStringLiteral("Back reaches A again"));
    QCoreApplication::processEvents();
    a->revealPosition(a->positionAt(1, 4));
    QCoreApplication::processEvents();
    check(a->currentColumn() == 3, QStringLiteral("A's caret moved to column 4"));

    window->revealView(b);
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == b, QStringLiteral("switching to B records its location"));
    const int entriesBeforeReplay = history->visitedEntries().size();

    check(window->executeCommand(QStringLiteral("gusu/Navigate/back")),
          QStringLiteral("Back returns to the still-open A"));
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == a && a->currentColumn() == 3,
          QStringLiteral("Back restores the open file's exact caret"));

    check(window->executeCommand(QStringLiteral("gusu/Navigate/forward")), QStringLiteral("Forward returns to B"));
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == b, QStringLiteral("Forward returns to the newer file"));
    check(history->visitedEntries().size() == entriesBeforeReplay,
          QStringLiteral("replaying a history entry does not add another entry"));
    check(history->canGoBack() && !history->canGoForward(),
          QStringLiteral("the history cursors reflect the replayed entries"));

    // A cross-file navigation that activates and reveals in the same turn replaces the target
    // editor's provisional activation entry, so Back returns to the source file instead of
    // stopping on the target file's initial line (the reference IDE's markEditor() workaround).
    window->revealView(a);
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == a, QStringLiteral("A is current again"));
    const int entriesBeforeCrossFile = history->visitedEntries().size();
    editorService->openFileAt(window, b->filePath(), 1, 2, true);
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == b && b->currentColumn() == 1,
          QStringLiteral("the cross-file navigation reached B's target caret"));
    check(history->currentEntry() == SuNavigationEntry { b->filePath(), 1, 2 },
          QStringLiteral("the navigation target is the current location"));
    check(history->visitedEntries().size() == entriesBeforeCrossFile + 1,
          QStringLiteral("the target editor's provisional activation is replaced, not kept"));
    check(window->executeCommand(QStringLiteral("gusu/Navigate/back")), QStringLiteral("Back leaves the target file"));
    QCoreApplication::processEvents();
    check(qobject_cast<SuEditor*>(window->currentView()) == a && a->currentColumn() == 3,
          QStringLiteral("Back returns to the source file instead of the target's line 1"));

    return failures == 0 ? 0 : 1;
}
