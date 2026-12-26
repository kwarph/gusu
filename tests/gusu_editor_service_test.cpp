// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The editor service against the real generic editor plugin: open, activate, track, tabs.

#include "TestPluginPaths.h"
#include "SuEditorService.h"
#include "SuEditorViewTypes.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QAbstractButton>
#include <QcwPluginLoader.h>
#include <QcwPluginManager.h>
#include <QcwTabFolder.h>
#include <QcwView.h>
#include <QcwViewCreator.h>
#include <QcwWindow.h>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>
#include <QTimer>

#include <functional>
#include <memory>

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

/// The application's window provides the shared folder via SuWindow; a plain QcwWindow does not.
class TestWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 2000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return condition();
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-editor-service-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    check(loadGusuTestPlugin(pluginDirectory + QStringLiteral("/gsgenericeditor")),
          QStringLiteral("the generic editor plugin loads"));

    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    QString error;
    check(SuServices::startEager(&error), QStringLiteral("the editor service starts"));

    auto* service = SuServices::get<SuEditorService>();
    check(service != nullptr, QStringLiteral("the editor service is reachable"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/opened.txt");
    check(writeFile(path, QByteArray { "hello\n" }), QStringLiteral("the fixture is written"));

    auto window = std::make_unique<TestWindow>();
    window->setId(QStringLiteral("editor-service-test"));
    window->setupUi();

    QStringList openedPaths;
    QObject::connect(service, &SuEditorService::fileOpened, &app, [&openedPaths](const QString& opened)
    {
        openedPaths.append(opened);
    });

    SuEditor* editor = service->openFile(window.get(), path);
    check(editor != nullptr, QStringLiteral("openFile creates an editor"));
    check(editor && editor->filePath() == path, QStringLiteral("the editor shows the requested file"));

    auto* textEditor = qobject_cast<SuTextEditor*>(editor);
    check(textEditor != nullptr, QStringLiteral("the generic plugin produces a text editor"));

    QcwTabFolder* folder = window->sharedFolder();
    check(folder != nullptr, QStringLiteral("the window has a shared folder"));
    check(folder && folder->count() == 1, QStringLiteral("exactly one tab is open"));

    check(openedPaths.size() == 1 && openedPaths.constFirst() == path,
          QStringLiteral("opening a file emits fileOpened for recent-files tracking"));

    SuEditor* again = service->openFile(window.get(), path);
    check(again == editor, QStringLiteral("opening the same file again returns the same editor"));
    check(openedPaths.size() == 2 && openedPaths.constLast() == path,
          QStringLiteral("re-activating an open file emits fileOpened again"));
    check(folder && folder->count() == 1, QStringLiteral("opening the same file again does not add a tab"));
    check(service->editorForFile(path) == editor, QStringLiteral("editorForFile finds the open editor"));
    check(service->filePathOf(editor) == path, QStringLiteral("filePathOf reports the path"));

    const auto under = service->editorsUnder(directory.path());
    check(under.size() == 1 && under.first() == editor, QStringLiteral("editorsUnder finds the editor"));

    {
        const QString missing = directory.path() + QStringLiteral("/libc.so.6__lldb_unnamed_symbol_27700");
        check(service->openFile(window.get(), missing) == nullptr,
              QStringLiteral("openFile refuses a path that is not a file"));
        check(folder && folder->count() == 1,
              QStringLiteral("the refused path does not add a tab"));
        auto* genericCreator =
            pluginManager->getPluginT<QcwViewCreator>(QString(SuEditorViewTypes::GenericEditor));
        QcwView* restored =
            genericCreator ? genericCreator->create(nullptr, true, QList<QVariant> { missing }) : nullptr;
        check(genericCreator && restored == nullptr,
              QStringLiteral("session restore refuses a tab for a missing file"));
        if (restored)
        {
            restored->deleteLater();
        }
    }

    // --- Read-only historical snapshot ---------------------------------------------------
    const QString revision = QStringLiteral("0123456789abcdef0123456789abcdef01234567");
    SuEditor* snapshot = service->openSnapshot(window.get(), path, revision, QStringLiteral("0123456"),
                                               QStringLiteral("snapshot\n"), QStringLiteral("Historical version"));
    check(snapshot != nullptr, QStringLiteral("openSnapshot creates an editor"));
    check(snapshot && snapshot->isSnapshot() && snapshot->isReadOnly(),
          QStringLiteral("the snapshot editor is read-only"));
    check(snapshot && snapshot->text() == QStringLiteral("snapshot\n"),
          QStringLiteral("the snapshot editor holds the supplied text"));
    check(snapshot && snapshot->filePath().contains(QStringLiteral(".gusu-history-%1").arg(revision)),
          QStringLiteral("the snapshot editor uses a pseudo history path"));
    check(snapshot && snapshot->windowTitle() == QStringLiteral("0123456/opened.txt"),
          QStringLiteral("the snapshot tab is titled <short-sha>/<file>; got: %1")
              .arg(snapshot ? snapshot->windowTitle() : QString()));
    check(service->openSnapshot(window.get(), path, revision, QStringLiteral("0123456"), QStringLiteral("snapshot\n"),
                                QStringLiteral("Historical version")) == snapshot,
          QStringLiteral("opening the same snapshot again reuses the tab"));
    check(openedPaths.size() == 2 && !openedPaths.contains(snapshot ? snapshot->filePath() : QString {}),
          QStringLiteral("a snapshot never emits fileOpened for recent files"));
    check(folder && folder->count() == 2, QStringLiteral("the snapshot is a second tab"));

    // Search results navigate through openFileRange: the editor selects the match, so a
    // double-click gives the reader the hit itself rather than a bare caret.
    SuEditor* ranged = service->openFileRange(window.get(), path, 1, 2, 1, 5);
    check(ranged == editor, QStringLiteral("openFileRange reuses the open editor"));
    auto* rangeViewer = textEditor ? textEditor->findChild<SuTextViewer*>() : nullptr;
    check(rangeViewer && rangeViewer->textCursor().selectionStart() == 1 &&
              rangeViewer->textCursor().selectionEnd() == 4,
          QStringLiteral("openFileRange selects the one-based range in the editor"));

    SuEditor* plain = service->openFileAt(window.get(), path, 2, 1);
    check(plain == editor && rangeViewer && !rangeViewer->textCursor().hasSelection(),
          QStringLiteral("openFileAt clears a previous range selection"));

    // A search result is a snapshot: the line can move right after the search. The recorded
    // columns 2..5 would then select "Yhe"; the hit text "hel" now sits at offsets 2..5, and
    // openFileRange re-anchors on that text instead of trusting the stale columns.
    if (textEditor && rangeViewer)
    {
        QTextCursor shift { textEditor->document() };
        shift.setPosition(0);
        shift.insertText(QStringLiteral("XY"));
        SuEditor* reanchored = service->openFileRange(window.get(), path, 1, 2, 1, 5, QStringLiteral("hel"));
        check(reanchored == editor && rangeViewer->textCursor().selectionStart() == 2 &&
                  rangeViewer->textCursor().selectionEnd() == 5,
              QStringLiteral("openFileRange re-anchors a stale range on the hit text"));
        textEditor->document()->undo();
        check(textEditor->text() == QStringLiteral("hello\n"), QStringLiteral("the shift is undone"));
    }

    // The tab follows the document's dirty state.
    QTextCursor cursor { textEditor ? textEditor->document() : nullptr };
    cursor.movePosition(QTextCursor::End);
    cursor.insertText(QStringLiteral("edit\n"));
    check(editor->isModified(), QStringLiteral("editing marks the document modified"));
    check(folder && folder->isTabDirty(0), QStringLiteral("the tab is marked dirty"));

    // --- Session restore ------------------------------------------------------------------
    // The unsaved edit above is deliberately not restored: a restored document loads clean.
    editor->revealPosition(2);
    const QString statePath = directory.path() + QStringLiteral("/window.xml");
    check(window->saveStateToFile(statePath), QStringLiteral("the window state is saved"));

    window.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    auto restoredWindow = std::make_unique<TestWindow>();
    restoredWindow->setId(QStringLiteral("editor-service-test"));
    check(restoredWindow->restoreStateFromFile(statePath), QStringLiteral("the window state is restored"));

    QcwTabFolder* restoredFolder = restoredWindow->sharedFolder();
    check(restoredFolder && restoredFolder->count() == 1, QStringLiteral("the editor tab is restored"));
    auto* restoredEditor = restoredFolder ? qobject_cast<SuTextEditor*>(restoredFolder->tabPane(0)) : nullptr;
    check(restoredEditor != nullptr, QStringLiteral("the restored tab is a text editor"));
    check(restoredEditor && restoredEditor->filePath() == path,
          QStringLiteral("the restored editor has its path from creatingArguments"));
    check(restoredEditor && restoredEditor->text() == QStringLiteral("hello\n"),
          QStringLiteral("the restored editor loads the file from disk"));
    check(restoredEditor && !restoredEditor->isModified(),
          QStringLiteral("the restored editor is clean even though the tab was dirty"));
    check(restoredEditor && service->editorForFile(path) == restoredEditor,
          QStringLiteral("a restored editor is tracked by the service"));

    restoredWindow.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    check(service->editorForFile(path) == nullptr, QStringLiteral("a destroyed editor is no longer tracked"));
    check(service->editorsUnder(directory.path()).isEmpty(), QStringLiteral("editorsUnder is empty after the close"));

    // --- Deferred restored tabs -----------------------------------------------------------
    // Only the current tab of the restored shared folder is built at startup; opening the
    // hidden file activates that pending tab instead of creating a duplicate.
    const QString secondPath = directory.path() + QStringLiteral("/second.txt");
    check(writeFile(secondPath, QByteArray { "second\n" }), QStringLiteral("the second fixture is written"));
    const QString deferredStatePath = directory.path() + QStringLiteral("/window-deferred.xml");
    {
        auto pendingWindow = std::make_unique<TestWindow>();
        pendingWindow->setId(QStringLiteral("editor-service-deferred-test"));
        pendingWindow->setupUi();
        check(service->openFile(pendingWindow.get(), path) != nullptr,
              QStringLiteral("the first deferred fixture opens"));
        check(service->openFile(pendingWindow.get(), secondPath) != nullptr,
              QStringLiteral("the second deferred fixture opens"));
        QcwTabFolder* pendingFolder = pendingWindow->sharedFolder();
        check(pendingFolder && pendingFolder->count() == 2,
              QStringLiteral("two editor tabs are open before saving"));
        pendingFolder->setCurrentIndex(0);
        check(pendingWindow->saveStateToFile(deferredStatePath),
              QStringLiteral("the two-tab window state is saved"));
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    auto deferredWindow = std::make_unique<TestWindow>();
    deferredWindow->setId(QStringLiteral("editor-service-deferred-test"));
    check(deferredWindow->restoreStateFromFile(deferredStatePath),
          QStringLiteral("the two-tab window state is restored"));
    QcwTabFolder* deferredFolder = deferredWindow->sharedFolder();
    check(deferredFolder && deferredFolder->count() == 2, QStringLiteral("both tabs are restored"));
    auto* restoredFirst = deferredFolder ? qobject_cast<SuTextEditor*>(deferredFolder->tabPane(0)) : nullptr;
    check(restoredFirst && restoredFirst->filePath() == path,
          QStringLiteral("the current tab is materialized during restore"));
    auto* pendingSecond = deferredFolder ? qobject_cast<QcwView*>(deferredFolder->tabPane(1)) : nullptr;
    check(pendingSecond && deferredWindow->isViewDeferred(pendingSecond),
          QStringLiteral("the hidden tab stays a deferred placeholder"));
    check(service->editorForFile(secondPath) == nullptr,
          QStringLiteral("a deferred tab is not yet a live editor"));

    openedPaths.clear();
    SuEditor* reopened = service->openFile(deferredWindow.get(), secondPath);
    check(reopened != nullptr && reopened->filePath() == secondPath,
          QStringLiteral("openFile materializes the hidden deferred tab"));
    check(deferredFolder && deferredFolder->count() == 2,
          QStringLiteral("materializing the deferred tab does not create a duplicate"));
    auto* liveSecond = deferredFolder ? qobject_cast<SuTextEditor*>(deferredFolder->tabPane(1)) : nullptr;
    check(liveSecond == reopened && reopened && !deferredWindow->isViewDeferred(liveSecond),
          QStringLiteral("the deferred tab became the live editor in place"));
    check(liveSecond && liveSecond->text() == QStringLiteral("second\n"),
          QStringLiteral("the materialized editor loads its file"));
    check(service->editorForFile(secondPath) == reopened,
          QStringLiteral("the materialized editor is tracked by the service"));
    check(openedPaths.size() == 1 && openedPaths.constFirst() == secondPath,
          QStringLiteral("opening a deferred file emits fileOpened once"));

    deferredWindow.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    check(service->editorForFile(path) == nullptr && service->editorForFile(secondPath) == nullptr,
          QStringLiteral("closing the deferred window drops its editors"));

    // A hidden restored tab follows a rename and is dropped when its file is removed.
    const QString pendingMoveFrom = directory.path() + QStringLiteral("/pending-move.txt");
    const QString pendingMoveTo = directory.path() + QStringLiteral("/pending-moved.txt");
    const QString pendingHidden = directory.path() + QStringLiteral("/pending-hidden.txt");
    check(writeFile(pendingMoveFrom, QByteArray { "move\n" }) && writeFile(pendingHidden, QByteArray { "hide\n" }),
          QStringLiteral("the pending move/removal fixtures are written"));
    const QString pendingMoveState = directory.path() + QStringLiteral("/window-pending-move.xml");
    {
        auto pendingWindow = std::make_unique<TestWindow>();
        pendingWindow->setId(QStringLiteral("editor-service-pending-move-test"));
        pendingWindow->setupUi();
        check(service->openFile(pendingWindow.get(), path) != nullptr &&
                  service->openFile(pendingWindow.get(), pendingMoveFrom) != nullptr,
              QStringLiteral("the pending move/removal window opens its files"));
        pendingWindow->sharedFolder()->setCurrentIndex(0);
        check(pendingWindow->saveStateToFile(pendingMoveState),
              QStringLiteral("the pending move/removal state is saved"));
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    auto pendingMoveWindow = std::make_unique<TestWindow>();
    pendingMoveWindow->setId(QStringLiteral("editor-service-pending-move-test"));
    check(pendingMoveWindow->restoreStateFromFile(pendingMoveState),
          QStringLiteral("the pending move/removal state is restored"));
    QcwTabFolder* pendingMoveFolder = pendingMoveWindow->sharedFolder();
    check(pendingMoveFolder && pendingMoveFolder->count() == 2 &&
              pendingMoveWindow->isViewDeferred(qobject_cast<QcwView*>(pendingMoveFolder->tabPane(1))),
          QStringLiteral("the hidden tab starts as a deferred restored view"));
    check(QFile::rename(pendingMoveFrom, pendingMoveTo), QStringLiteral("the pending file is renamed on disk"));
    service->remapPaths(pendingMoveFrom, pendingMoveTo);
    SuEditor* movedEditor = service->editorForFile(pendingMoveTo);
    check(movedEditor != nullptr && movedEditor->filePath() == pendingMoveTo,
          QStringLiteral("a deferred tab follows a file rename"));
    check(pendingMoveFolder && pendingMoveFolder->count() == 2 &&
              qobject_cast<SuTextEditor*>(pendingMoveFolder->tabPane(1)) == movedEditor,
          QStringLiteral("the renamed deferred tab is materialized in place"));
    pendingMoveWindow.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    check(service->editorForFile(pendingMoveTo) == nullptr,
          QStringLiteral("closing the renamed window drops its editor"));

    const QString pendingRemoveState = directory.path() + QStringLiteral("/window-pending-remove.xml");
    {
        auto pendingWindow = std::make_unique<TestWindow>();
        pendingWindow->setId(QStringLiteral("editor-service-pending-remove-test"));
        pendingWindow->setupUi();
        check(service->openFile(pendingWindow.get(), path) != nullptr &&
                  service->openFile(pendingWindow.get(), pendingHidden) != nullptr,
              QStringLiteral("the pending removal window opens its files"));
        pendingWindow->sharedFolder()->setCurrentIndex(0);
        check(pendingWindow->saveStateToFile(pendingRemoveState),
              QStringLiteral("the pending removal state is saved"));
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    auto pendingRemoveWindow = std::make_unique<TestWindow>();
    pendingRemoveWindow->setId(QStringLiteral("editor-service-pending-remove-test"));
    check(pendingRemoveWindow->restoreStateFromFile(pendingRemoveState),
          QStringLiteral("the pending removal state is restored"));
    QcwTabFolder* pendingRemoveFolder = pendingRemoveWindow->sharedFolder();
    check(pendingRemoveFolder && pendingRemoveFolder->count() == 2 &&
              pendingRemoveWindow->isViewDeferred(qobject_cast<QcwView*>(pendingRemoveFolder->tabPane(1))),
          QStringLiteral("the removable hidden tab starts deferred"));
    bool removalAllowed = false;
    service->prepareRemoval({ pendingHidden }, [&removalAllowed](bool allowed)
    {
        removalAllowed = allowed;
    });
    check(removalAllowed, QStringLiteral("removing a pending tab's clean file is allowed"));
    service->pathsRemoved({ pendingHidden });
    check(pendingRemoveFolder && pendingRemoveFolder->count() == 1,
          QStringLiteral("removing the file drops its pending restored tab"));
    pendingRemoveWindow.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // --- Rename and removal through the service -------------------------------------------
    const QString renameFrom = directory.path() + QStringLiteral("/rename-me.txt");
    const QString renameTo = directory.path() + QStringLiteral("/renamed-as.txt");
    check(writeFile(renameFrom, QByteArray { "rename\n" }), QStringLiteral("the rename fixture is written"));

    auto renameWindow = std::make_unique<TestWindow>();
    renameWindow->setId(QStringLiteral("editor-rename-test"));
    renameWindow->setupUi();
    SuEditor* renameEditor = service->openFile(renameWindow.get(), renameFrom);
    check(renameEditor != nullptr, QStringLiteral("the rename fixture opens"));

    check(QFile::rename(renameFrom, renameTo), QStringLiteral("the file is renamed on disk"));
    service->remapPaths(renameFrom, renameTo);
    check(renameEditor && renameEditor->filePath() == renameTo,
          QStringLiteral("the open editor follows the renamed file"));
    check(renameWindow->sharedFolder()->tabText(0) == QStringLiteral("renamed-as.txt"),
          QStringLiteral("the tab title follows the new name"));

    service->pathsRemoved({ renameTo });
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    check(renameWindow->sharedFolder()->count() == 0, QStringLiteral("a removed file closes its tab"));
    check(service->editorForFile(renameTo) == nullptr, QStringLiteral("the removed editor is no longer tracked"));

    renameWindow.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // --- Two files with the same basename, Save All and tab tooltips ----------------------
    const QString firstDir = directory.path() + QStringLiteral("/a");
    const QString secondDir = directory.path() + QStringLiteral("/b");
    check(QDir { directory.path() }.mkpath(QStringLiteral("a")) &&
              QDir { directory.path() }.mkpath(QStringLiteral("b")),
          QStringLiteral("the same-name directories are created"));
    const QString firstSameName = firstDir + QStringLiteral("/CMakeLists.txt");
    const QString secondSameName = secondDir + QStringLiteral("/CMakeLists.txt");
    check(writeFile(firstSameName, QByteArray { "project(a)\n" }), QStringLiteral("the first file is written"));
    check(writeFile(secondSameName, QByteArray { "project(b)\n" }), QStringLiteral("the second file is written"));

    auto titleWindow = std::make_unique<TestWindow>();
    titleWindow->setId(QStringLiteral("editor-title-test"));
    titleWindow->setupUi();

    SuEditor* firstEditor = service->openFile(titleWindow.get(), firstSameName);
    SuEditor* secondEditor = service->openFile(titleWindow.get(), secondSameName);
    check(firstEditor && secondEditor, QStringLiteral("both same-name files open"));
    check(firstEditor && firstEditor->windowTitle() == QStringLiteral("a/CMakeLists.txt"),
          QStringLiteral("the first tab adds its directory"));
    check(secondEditor && secondEditor->windowTitle() == QStringLiteral("b/CMakeLists.txt"),
          QStringLiteral("the second tab adds its directory"));

    QcwTabFolder* titleFolder = titleWindow->sharedFolder();
    const int firstIndex = firstEditor ? titleFolder->indexOf(firstEditor) : -1;
    check(firstIndex >= 0 && titleFolder->tabToolTip(firstIndex) == firstSameName,
          QStringLiteral("the tab tooltip carries the full path"));
    check(firstEditor && firstEditor->toolTip().isEmpty(),
          QStringLiteral("the editor pane itself has no path tooltip"));

    // Save All writes every modified editor.
    auto* firstText = qobject_cast<SuTextEditor*>(firstEditor);
    check(firstText != nullptr, QStringLiteral("the same-name editor is a text editor"));
    if (firstText)
    {
        QTextCursor cursor { firstText->document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("# saved\n"));
        QStringList failures;
        check(service->saveAll(&failures) && failures.isEmpty(),
              QStringLiteral("saveAll saves the modified editor: %1").arg(failures.join(QStringLiteral(", "))));
        QFile saved { firstSameName };
        check(saved.open(QIODevice::ReadOnly) && saved.readAll().contains("# saved"),
              QStringLiteral("saveAll wrote the modified editor's file"));
    }

    titleWindow.reset();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

    // --- A reveal into a file that is not open yet keeps the target in view -----------------
    // The first load of a file runs through aboutToReload() with an empty document, and the
    // deferred view-state restore that follows used to scroll back to the top after the reveal:
    // Go to Definition and a search-result double-click opened the file at line 1 instead of at
    // the target line. The window has to be shown, because the centering needs a laid-out
    // viewport - which is exactly why the restore is deferred in the first place.
    {
        auto revealWindow = std::make_unique<TestWindow>();
        revealWindow->setId(QStringLiteral("editor-reveal-test"));
        revealWindow->setupUi();
        revealWindow->resize(1000, 700);
        revealWindow->show();
        QCoreApplication::processEvents();

        QString longText;
        for (int line = 1; line <= 600; ++line)
        {
            longText += QStringLiteral("line %1\n").arg(line);
        }
        const QString caretPath = directory.path() + QStringLiteral("/reveal-caret.txt");
        const QString rangePath = directory.path() + QStringLiteral("/reveal-range.txt");
        check(writeFile(caretPath, longText.toUtf8()) && writeFile(rangePath, longText.toUtf8()),
              QStringLiteral("the long reveal fixtures are written"));

        // cursorRect() is in viewport coordinates, so containment there means "the reader sees
        // the caret"; the bug left it thousands of pixels below the viewport.
        const auto caretInView = [](SuEditor* target)
        {
            auto* viewer = target ? target->findChild<SuTextViewer*>() : nullptr;
            auto* viewport = viewer ? viewer->viewportWidget() : nullptr;
            return viewport && viewport->rect().contains(viewer->cursorRect().center());
        };

        SuEditor* caretEditor = service->openFileAt(revealWindow.get(), caretPath, 500, 1, true);
        QCoreApplication::processEvents(); // the deferred restore used to fire here
        auto* caretViewer = caretEditor ? caretEditor->findChild<SuTextViewer*>() : nullptr;
        check(caretViewer && caretViewer->textCursor().blockNumber() == 499,
              QStringLiteral("openFileAt into an unopened file puts the caret on the target line"));
        check(caretInView(caretEditor),
              QStringLiteral("openFileAt into an unopened file keeps the target line in view"));

        SuEditor* rangeEditor = service->openFileRange(revealWindow.get(), rangePath, 550, 3, 550, 8);
        QCoreApplication::processEvents();
        auto* rangeViewer = rangeEditor ? rangeEditor->findChild<SuTextViewer*>() : nullptr;
        check(rangeViewer && rangeViewer->textCursor().hasSelection(),
              QStringLiteral("openFileRange into an unopened file still selects the hit"));
        check(caretInView(rangeEditor),
              QStringLiteral("openFileRange into an unopened file keeps the target line in view"));

        // The same navigation in an editor that is already open was never affected; keep it
        // covered so a later change to the deferral cannot start scrolling open editors away.
        SuEditor* again = service->openFileAt(revealWindow.get(), caretPath, 200, 1, true);
        QCoreApplication::processEvents();
        check(again == caretEditor, QStringLiteral("the second reveal reuses the open editor"));
        check(caretInView(caretEditor),
              QStringLiteral("a reveal into an open editor keeps the target line in view"));

        revealWindow.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    // --- Another file in an existing tab, and a reload of the shown one (IDE-011) ----------
    // `:e {other-file}` runs through SuTextEditor::openPath() -> SuDocument::load(), which
    // reports the switch through the same aboutToReload()/reloaded() pair a reload uses. The
    // captured position belongs to the file the tab no longer shows, so the new file has to
    // start at its first line; and because the restore runs one layout pass later, the viewer
    // has to restore the position in the scrollbar's own units instead of mixing blocks and
    // pixels (which sent the view to the end of the file).
    {
        auto switchWindow = std::make_unique<TestWindow>();
        switchWindow->setId(QStringLiteral("editor-switch-test"));
        switchWindow->setupUi();
        switchWindow->resize(1000, 700);
        switchWindow->show();
        QCoreApplication::processEvents();

        QString longText;
        for (int line = 1; line <= 600; ++line)
        {
            longText += QStringLiteral("line %1\n").arg(line);
        }
        const QString firstPath = directory.path() + QStringLiteral("/switch-a.txt");
        const QString secondPath = directory.path() + QStringLiteral("/switch-b.txt");
        check(writeFile(firstPath, longText.toUtf8()) && writeFile(secondPath, longText.toUtf8()),
              QStringLiteral("the switch fixtures are written"));

        SuEditor* switchEditor = service->openFileAt(switchWindow.get(), firstPath, 500, 1, true);
        QCoreApplication::processEvents();
        auto* switchViewer = switchEditor ? switchEditor->findChild<SuTextViewer*>() : nullptr;
        check(switchViewer && switchViewer->viewState().firstBlock > 0,
              QStringLiteral("the first file is scrolled to the revealed line"));

        // `:e second.txt`: a different file starts at its first line, whatever the previous file
        // was showing.
        switchEditor->openPath(secondPath);
        QCoreApplication::processEvents();
        check(switchEditor->filePath() == secondPath,
              QStringLiteral("openPath switches the tab to the other file"));
        check(switchViewer && switchViewer->viewState().firstBlock == 0,
              QStringLiteral("a file opened into the tab starts at its first line"));
        check(switchViewer && switchViewer->textCursor().blockNumber() == 0,
              QStringLiteral("the caret starts at the top of the file that was opened"));

        // A reload of the path the tab already shows keeps the reader's place, both when the
        // text on disk changed and when `:e` re-reads an unchanged file.
        service->openFileAt(switchWindow.get(), secondPath, 300, 1, true);
        QCoreApplication::processEvents();
        const int centeredBlock = switchViewer ? switchViewer->viewState().firstBlock : -1;
        check(centeredBlock > 0, QStringLiteral("the second file is scrolled to the revealed line"));

        check(writeFile(secondPath, (QStringLiteral("inserted a\ninserted b\n") + longText).toUtf8()),
              QStringLiteral("the file changes on disk"));
        switchEditor->reloadDocument();
        check(switchViewer &&
                  waitFor([&]() { return switchViewer->viewState().firstBlock == centeredBlock; }),
              QStringLiteral("a reload keeps the view at the captured block, not at the end of the file"));

        switchEditor->openPath(secondPath);
        QCoreApplication::processEvents();
        check(switchViewer && switchViewer->viewState().firstBlock == centeredBlock,
              QStringLiteral("re-reading the shown path keeps the view position"));

        // Word wrap makes the scrollbar count laid-out lines instead of blocks, so a restore that
        // used block numbers would land short. The long leading line makes the two counts differ.
        if (switchViewer)
        {
            const QString longLine = QStringLiteral("wrapped ") + QString(2000, QLatin1Char { 'x' });
            switchViewer->setWordWrap(true);
            check(writeFile(secondPath, (longLine + QLatin1Char { '\n' } + longText).toUtf8()),
                  QStringLiteral("the wrapped file is written"));
            service->openFileAt(switchWindow.get(), secondPath, 300, 1, true);
            QCoreApplication::processEvents();
            const int wrappedBlock = switchViewer->viewState().firstBlock;
            check(wrappedBlock > 0, QStringLiteral("the wrapped editor is scrolled to the revealed line"));

            check(writeFile(secondPath, (QStringLiteral("changed\n") + longLine + QLatin1Char { '\n' } + longText).toUtf8()),
                  QStringLiteral("the wrapped file changes on disk"));
            switchEditor->reloadDocument();
            check(waitFor([&]() { return switchViewer->viewState().firstBlock == wrappedBlock; }),
                  QStringLiteral("a wrapped reload keeps the view as well"));
            switchViewer->setWordWrap(false);
        }

        switchWindow.reset();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }

    // --- Removing a dirty file asks for Discard/Cancel, never Save ---------------------------
    {
        const QString removalPath = directory.path() + QStringLiteral("/remove-dirty.txt");
        check(writeFile(removalPath, QByteArray { "keep\n" }),
              QStringLiteral("the removal fixture is written"));
        auto removalWindow = std::make_unique<TestWindow>();
        removalWindow->setId(QStringLiteral("editor-removal-test"));
        removalWindow->setupUi();
        SuEditor* removalEditor = service->openFile(removalWindow.get(), removalPath);
        auto* removalText = qobject_cast<SuTextEditor*>(removalEditor);
        check(removalEditor && removalText, QStringLiteral("the removal fixture opens in an editor"));
        if (removalText)
        {
            QTextCursor cursor { removalText->document() };
            cursor.movePosition(QTextCursor::End);
            cursor.insertText(QStringLiteral("unsaved\n"));
        }

        bool promptOpened = false;
        bool sawSave = true;
        bool sawDiscard = false;
        bool removalAllowed = false;
        QTimer::singleShot(0, &app, [&]()
        {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box)
            {
                return;
            }
            promptOpened = true;
            sawSave = box->button(QMessageBox::Save) != nullptr;
            sawDiscard = box->button(QMessageBox::Discard) != nullptr;
            if (auto* discard = box->button(QMessageBox::Discard))
            {
                discard->click();
            }
            else
            {
                box->reject();
            }
        });
        if (removalEditor)
        {
            service->prepareRemoval({ removalPath }, [&](bool allowed)
            {
                removalAllowed = allowed;
            });
        }
        check(promptOpened && !sawSave && sawDiscard && removalAllowed,
              QStringLiteral("a dirty removal prompts Discard/Cancel and never offers Save"));
        QFile onDisk { removalPath };
        check(onDisk.open(QIODevice::ReadOnly) && onDisk.readAll() == QByteArray { "keep\n" },
              QStringLiteral("a discarded removal prompt leaves the file on disk unchanged"));
        check(removalText && removalText->isModified(),
              QStringLiteral("the discarded buffer stays modified until pathsRemoved closes it"));
        service->pathsRemoved({ removalPath });
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        removalWindow.reset();
    }

    // --- Navigation from a detached editor ------------------------------------------------
    // A detached tab lives in a top-level floating QcwTabFolder, not in a QcwWindow. Opening a
    // definition from that editor (Go to Definition, openFileAt with the editor as origin) has
    // to add the target tab to the floating folder. Before the fix the origin lookup found no
    // QcwWindow and silently deleted the new editor, so the header never appeared.
    const QString detachedSource = directory.path() + QStringLiteral("/detached-source.cpp");
    const QString detachedHeader = directory.path() + QStringLiteral("/detached-header.h");
    check(writeFile(detachedSource, QByteArray { "void f();\n\nvoid g()\n{\n    f();\n}\n" }),
          QStringLiteral("the detached source fixture is written"));
    check(writeFile(detachedHeader, QByteArray { "// header\n#pragma once\n\nvoid f();\n" }),
          QStringLiteral("the detached header fixture is written"));

    auto* floating = new QcwTabFolder;
    floating->setFloating(true);
    floating->show();
    SuEditor* detachedSourceEditor = service->openFile(floating, detachedSource);
    check(detachedSourceEditor != nullptr, QStringLiteral("an editor opens in the floating folder"));
    check(floating->count() == 1, QStringLiteral("the floating folder holds the detached editor"));

    SuEditor* detachedHeaderEditor = service->openFileAt(detachedSourceEditor, detachedHeader, 4, 1, true);
    check(detachedHeaderEditor != nullptr, QStringLiteral("openFileAt from a detached editor creates the target"));
    check(floating->count() == 2, QStringLiteral("the target tab lands in the floating folder"));
    check(detachedHeaderEditor && detachedHeaderEditor->filePath() == detachedHeader,
          QStringLiteral("the target tab shows the requested file"));
    auto* detachedHeaderText = qobject_cast<SuTextEditor*>(detachedHeaderEditor);
    auto* detachedHeaderViewer = detachedHeaderText ? detachedHeaderText->findChild<SuTextViewer*>() : nullptr;
    check(detachedHeaderViewer && detachedHeaderViewer->textCursor().blockNumber() == 3,
          QStringLiteral("the target cursor is at the requested line"));

    service->closeEditorsUnder({ detachedSource });
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    check(floating->count() == 1 && service->editorForFile(detachedSource) == nullptr,
          QStringLiteral("closing a detached editor removes its tab from the floating folder"));

    delete floating;
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    check(service->editorForFile(detachedHeader) == nullptr,
          QStringLiteral("closing the floating folder unregisters its editors"));

    SuServices::shutdown();
    return failures == 0 ? 0 : 1;
}
