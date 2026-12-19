// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuLspEditorSupport: full-text synchronization driven by the editor's document lifecycle.

#include "SuDocument.h"
#include "SuLanguageService.h"
#include "SuLspEditorSupport.h"
#include "SuReferenceFilter.h"
#include "SuPlainTextViewer.h"
#include "SuSearchResultsService.h"
#include "SuServices.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QThread>
#include <QAction>
#include <QMenu>
#include <QMouseEvent>
#include <QTimer>
#include <QHelpEvent>
#include <QFile>
#include <QSyntaxHighlighter>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>
#include <QTemporaryDir>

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

bool waitFor(const std::function<bool()>& predicate, int timeoutMs = 2000)
{
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return predicate();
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

/// Reformatting the document (a theme switch rehighlights it) must not look like an edit.
class FormatOnlyHighlighter : public QSyntaxHighlighter
{
public:
    explicit FormatOnlyHighlighter(QTextDocument* document) :
        QSyntaxHighlighter { document }
    {
    }

protected:
    void highlightBlock(const QString&) override
    {
    }
};

class FakeLanguageService : public SuLanguageService
{
public:
    QString serviceName() const override
    {
        return QStringLiteral("fake");
    }
    bool isAvailable() const override
    {
        return true;
    }
    QString statusText() const override
    {
        return {};
    }
    void ensureDocumentOpen(const QString& path, const QString& text, int version) override
    {
        ++openCount;
        lastPath = path;
        lastText = text;
        lastVersion = version;
    }
    void ensureDocumentOpenForContext(const QString& path,
                                      const QString& text,
                                      int version,
                                      const QString& contextPath) override
    {
        ++openCount;
        ++contextOpenCount;
        lastPath = path;
        lastText = text;
        lastVersion = version;
        lastContextPath = contextPath;
    }
    void didChange(const QString& path, const QString& text, int version) override
    {
        ++changeCount;
        lastPath = path;
        lastText = text;
        lastVersion = version;
    }
    void didSave(const QString& path) override
    {
        ++saveCount;
        lastPath = path;
    }
    void didClose(const QString& path) override
    {
        ++closeCount;
        lastPath = path;
    }
    quint64 requestHover(const QString&, const SuTextPosition&) override
    {
        ++hoverRequests;
        hoverToken = nextToken++;
        return hoverToken;
    }
    quint64 requestDefinition(const QString&, const SuTextPosition&) override
    {
        ++definitionRequests;
        definitionToken = nextToken++;
        return definitionToken;
    }
    quint64 requestDocumentSymbols(const QString&) override
    {
        return 0;
    }
    quint64 requestCompletion(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestReferences(const QString& path, const SuTextPosition&, bool includeDeclaration) override
    {
        ++referencesRequests;
        referencesIncludeDeclaration = includeDeclaration;
        lastReferencesPath = path;
        referencesToken = nextToken++;
        return referencesToken;
    }

    quint64 requestDocumentHighlights(const QString& path, const SuTextPosition& position) override
    {
        ++documentHighlightRequests;
        lastDocumentHighlightPath = path;
        lastDocumentHighlightPosition = position;
        documentHighlightToken = nextToken++;
        return documentHighlightToken;
    }

    quint64 requestRename(const QString& path, const SuTextPosition&, const QString& newName) override
    {
        ++renameRequests;
        lastRenamePath = path;
        lastRename = newName;
        renameToken = nextToken++;
        return renameToken;
    }
    quint64 requestFormatting(const QString& path) override
    {
        ++formattingRequests;
        lastFormattingPath = path;
        formattingToken = nextToken++;
        return formattingToken;
    }
    quint64 requestRangeFormatting(const QString& path, const SuRange&) override
    {
        ++rangeFormattingRequests;
        lastFormattingPath = path;
        formattingToken = nextToken++;
        return formattingToken;
    }
    quint64 requestCodeActions(const QString& path, const SuRange&) override
    {
        ++codeActionRequests;
        lastCodeActionPath = path;
        codeActionToken = nextToken++;
        return codeActionToken;
    }

    int openCount { 0 };
    int contextOpenCount { 0 };
    int changeCount { 0 };
    int saveCount { 0 };
    int closeCount { 0 };
    QString lastPath;
    QString lastText;
    int lastVersion { 0 };
    QString lastContextPath;
    quint64 nextToken { 1 };
    quint64 hoverToken { 0 };
    quint64 definitionToken { 0 };
    int hoverRequests { 0 };
    int definitionRequests { 0 };
    quint64 referencesToken { 0 };
    int referencesRequests { 0 };
    bool referencesIncludeDeclaration { false };
    QString lastReferencesPath;
    int documentHighlightRequests { 0 };
    QString lastDocumentHighlightPath;
    SuTextPosition lastDocumentHighlightPosition;
    quint64 documentHighlightToken { 0 };
    quint64 renameToken { 0 };
    int renameRequests { 0 };
    QString lastRenamePath;
    QString lastRename;
    quint64 formattingToken { 0 };
    int formattingRequests { 0 };
    int rangeFormattingRequests { 0 };
    QString lastFormattingPath;
    int codeActionRequests { 0 };
    QString lastCodeActionPath;
    quint64 codeActionToken { 0 };
};

// The search results panel is registered in SuServices, so the support reaches it through the
// contract exactly as it does in the application.
class FakeSearchResultsService : public SuSearchResultsService
{
public:
    QString serviceName() const override
    {
        return QStringLiteral("fake-search-results");
    }

    void showSearchResults(QWidget* origin, const SuSearchResult& result) override
    {
        ++calls;
        lastOrigin = origin;
        lastResult = result;
    }

    SuSearchSession beginSearch(QWidget*, const QString&, const SuSearchOptions&, SuSearchCancelHandler) override
    {
        return 0;
    }

    void appendSearchMatches(SuSearchSession, const QList<SuSearchMatch>&) override
    {
    }

    void endSearch(SuSearchSession, const SuSearchEnd&) override
    {
    }

    void cancelSearch(QWidget*) override
    {
    }

    void clearResults(QWidget*) override
    {
    }

    SuSearchSessionState sessionState(const QString&) const override
    {
        return {};
    }

    int calls { 0 };
    QWidget* lastOrigin { nullptr };
    SuSearchResult lastResult;
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-lsp-editor-support-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    SuServices::resetForTesting();
    auto searchResults = std::make_unique<FakeSearchResultsService>();
    auto* fakeSearchResults = searchResults.get();
    SuServices::add<SuSearchResultsService>(std::move(searchResults));
    QString serviceError;
    check(SuServices::startEager(&serviceError), QStringLiteral("the search results service starts"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/a.cpp");
    check(writeFile(path, QByteArray { "int main() { return 0; }\n" }), QStringLiteral("the C++ fixture is written"));

    FakeLanguageService service;
    {
        SuDocument document;
        check(document.load(path), QStringLiteral("the document loads"));

        SuLspEditorSupport support { &document };
        check(!support.isSynchronizing(), QStringLiteral("a support without a service is inert"));

        support.setLanguageService(&service);
        support.setContextPath(path + QStringLiteral(".context"));
        support.documentOpened();
        check(service.openCount == 1, QStringLiteral("opening the document sends didOpen"));
        check(service.contextOpenCount == 1 && service.lastContextPath == path + QStringLiteral(".context"),
              QStringLiteral("a language context reaches the service with the document"));
        check(service.lastPath == path, QStringLiteral("didOpen carries the absolute path"));
        check(service.lastVersion == 1, QStringLiteral("the first document version is 1"));
        check(service.lastText.contains(QStringLiteral("int main")), QStringLiteral("didOpen carries the text"));
        check(support.isSynchronizing(), QStringLiteral("the document is synchronizing"));

        int directChanges = 0;
        QObject::connect(document.document(), &QTextDocument::contentsChange, &document, [&directChanges](int, int, int)
        {
            ++directChanges;
        });
        QTextCursor cursor { document.document() };
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QStringLiteral("// edit\n"));
        QTextStream { stdout } << "direct contentsChange=" << directChanges << '\n';
        QTextStream { stdout } << "edit probe: changes=" << service.changeCount << " version=" << service.lastVersion
                               << " tail=" << service.lastText.right(16) << '\n';
        check(service.changeCount == 1, QStringLiteral("editing sends didChange"));
        check(service.lastVersion == 2, QStringLiteral("the version increments per change"));

        support.documentSaved();
        check(service.saveCount == 1, QStringLiteral("saving sends didSave"));

        const QString newPath = directory.path() + QStringLiteral("/b.cpp");
        check(writeFile(newPath, QByteArray { "int b;\n" }), QStringLiteral("the moved fixture is written"));
        document.setPath(newPath);
        support.documentPathChanged(path, newPath);
        check(service.closeCount == 1, QStringLiteral("a path change closes the old document"));
        check(service.openCount == 2, QStringLiteral("a path change opens the new document"));
        check(service.lastPath == newPath && service.lastVersion == 1,
              QStringLiteral("the new path starts at version 1"));

        support.documentClosed();
        check(service.closeCount == 2, QStringLiteral("closing the document sends didClose"));
        check(!support.isSynchronizing(), QStringLiteral("the support is no longer synchronizing"));
    }

    check(service.closeCount == 2, QStringLiteral("destroying a closed support does not send a second didClose"));

    // Hover and definition need a viewer: they exercise the new presentation primitives and the
    // request token/path checks without involving a real window or server.
    FakeLanguageService requestService;
    {
        SuDocument document;
        check(document.load(path), QStringLiteral("the request fixture loads"));

        SuPlainTextViewer viewer;
        viewer.setDocument(document.document());
        viewer.resize(480, 320);
        viewer.show();
        QCoreApplication::processEvents();
        check(viewer.inputWidget() != nullptr && viewer.viewportWidget() != nullptr,
              QStringLiteral("the viewer exposes its input and viewport widgets"));
        check(viewer.cursorRect().isValid(), QStringLiteral("the viewer exposes a cursor rectangle"));

        SuLspEditorSupport support { &document, &viewer };
        support.setLanguageService(&requestService);
        support.documentOpened();

        const int changesBeforeRepaint = requestService.changeCount;
        FormatOnlyHighlighter formatOnly { document.document() };
        formatOnly.rehighlight();
        QCoreApplication::processEvents();
        check(requestService.changeCount == changesBeforeRepaint,
              QStringLiteral("a format-only rehighlight does not send didChange"));

        support.goToDefinitionAt(4);
        check(requestService.definitionRequests == 1, QStringLiteral("definition requests reach the service"));
        emit requestService.definitionReady(requestService.definitionToken,
                                            { SuLocation { path, { { 0, 0 }, { 0, 3 } } } });
        check(viewer.textCursor().position() == 0, QStringLiteral("a same-file definition reveals its location"));

        QTextCursor cursor { document.document() };
        cursor.setPosition(4);
        viewer.setTextCursor(cursor);
        const QRect rect = viewer.cursorRect();

        // Ctrl+hover turns the identifier under the pointer into a hyperlink: pointing-hand
        // cursor plus an underline decoration. Moving without Ctrl restores the cursor.
        const QCursor normalCursor = viewer.viewportWidget()->cursor();
        QMouseEvent hoverMove { QEvent::MouseMove,
                                QPointF { rect.center() },
                                QPointF { viewer.viewportWidget()->mapToGlobal(rect.center()) },
                                Qt::NoButton,
                                Qt::NoButton,
                                Qt::ControlModifier };
        QApplication::sendEvent(viewer.viewportWidget(), &hoverMove);
        check(viewer.viewportWidget()->cursor().shape() == Qt::PointingHandCursor,
              QStringLiteral("Ctrl+hover over an identifier shows the hyperlink cursor"));
        QMouseEvent plainMove { QEvent::MouseMove,
                                QPointF { rect.center() },
                                QPointF { viewer.viewportWidget()->mapToGlobal(rect.center()) },
                                Qt::NoButton,
                                Qt::NoButton,
                                Qt::NoModifier };
        QApplication::sendEvent(viewer.viewportWidget(), &plainMove);
        check(viewer.viewportWidget()->cursor().shape() == normalCursor.shape(),
              QStringLiteral("releasing Ctrl restores the normal text cursor"));

        // A higher-priority tooltip handler (the Problems projection registers at 100) consumes
        // the event, so the language hover is not even requested.
        bool diagnosticHandled = false;
        viewer.addToolTipHandler(QStringLiteral("diagnostic"), 100, [&diagnosticHandled](const QPoint&, const QPoint&)
        {
            diagnosticHandled = true;
            return true;
        });
        QHelpEvent blockedEvent { QEvent::ToolTip, rect.center(), viewer.viewportWidget()->mapToGlobal(rect.center()) };
        QApplication::sendEvent(viewer.viewportWidget(), &blockedEvent);
        check(diagnosticHandled && requestService.hoverRequests == 0,
              QStringLiteral("a higher-priority tooltip handler suppresses the hover request"));
        viewer.removeToolTipHandler(QStringLiteral("diagnostic"));

        QHelpEvent helpEvent { QEvent::ToolTip, rect.center(), viewer.viewportWidget()->mapToGlobal(rect.center()) };
        QApplication::sendEvent(viewer.viewportWidget(), &helpEvent);
        check(requestService.hoverRequests == 1, QStringLiteral("a tooltip event asks for hover"));
        // Qt can deliver another ToolTip event a few pixels later while the answer is in
        // flight; the same symbol range must keep the request instead of replacing it.
        QHelpEvent nearbyEvent { QEvent::ToolTip, rect.center() + QPoint(4, 0),
                                 viewer.viewportWidget()->mapToGlobal(rect.center() + QPoint(4, 0)) };
        QApplication::sendEvent(viewer.viewportWidget(), &nearbyEvent);
        check(requestService.hoverRequests == 1,
              QStringLiteral("a tooltip event inside the same symbol keeps one request"));
        emit requestService.hoverReady(requestService.hoverToken,
                                       SuHover { QStringLiteral("**int** main()"), true, { { 0, 0 }, { 0, 3 } } });

        // Moving inside the same symbol reuses the cached answer; only another symbol asks the
        // service again.
        QHelpEvent sameSymbolEvent { QEvent::ToolTip, rect.center() + QPoint(4, 0),
                                     viewer.viewportWidget()->mapToGlobal(rect.center() + QPoint(4, 0)) };
        QApplication::sendEvent(viewer.viewportWidget(), &sameSymbolEvent);
        check(requestService.hoverRequests == 1,
              QStringLiteral("moving inside the same symbol reuses the hover answer"));

        QTextCursor otherCursor { document.document() };
        otherCursor.setPosition(0);
        viewer.setTextCursor(otherCursor);
        const QRect otherRect = viewer.cursorRect();
        QHelpEvent otherSymbolEvent { QEvent::ToolTip, otherRect.center(),
                                      viewer.viewportWidget()->mapToGlobal(otherRect.center()) };
        QApplication::sendEvent(viewer.viewportWidget(), &otherSymbolEvent);
        check(requestService.hoverRequests == 2,
              QStringLiteral("hovering another symbol asks the service again"));

        // Find References: one request in flight, the cursor word as title, the answer handed to
        // the registered search results service with the editor as origin.
        QTextCursor wordCursor { document.document() };
        wordCursor.setPosition(4);
        viewer.setTextCursor(wordCursor);
        support.findReferences();
        support.findReferences();
        check(requestService.referencesRequests == 1,
              QStringLiteral("a second Find References while pending is ignored"));
        check(requestService.referencesIncludeDeclaration, QStringLiteral("Find References includes the declaration"));
        check(requestService.lastReferencesPath == path, QStringLiteral("references asks for the open document"));

        const quint64 referencesToken = requestService.referencesToken;
        const QString otherPath = directory.path() + QStringLiteral("/other.cpp");
        check(writeFile(otherPath, QByteArray { "int other;\n" }),
              QStringLiteral("the second references fixture is written"));
        // A path that no longer exists: clangd's index can still answer with it after a rename
        // or delete. It must never reach the panel as a residual record.
        const QString stalePath = directory.path() + QStringLiteral("/stale.cpp");
        emit requestService.referencesReady(
            referencesToken, { SuLocation { path, { { 0, 0 }, { 0, 3 } } },
                               SuLocation { otherPath, { { 0, 0 }, { 0, 3 } } },
                               SuLocation { stalePath, { { 1, 0 }, { 1, 4 } } } });
        check(fakeSearchResults->calls == 1, QStringLiteral("the references answer reaches the panel service"));
        check(fakeSearchResults->lastResult.title == QStringLiteral("Found references: main"),
              QStringLiteral("the result title uses the word under the cursor"));

        check(fakeSearchResults->lastResult.matches.size() == 2,
              QStringLiteral("every live location becomes a match and the vanished path is dropped"));
        check(fakeSearchResults->lastResult.matches.value(0).lineText == QStringLiteral("int main() { return 0; }"),
              QStringLiteral("a match in the open document carries its source line"));
        check(fakeSearchResults->lastResult.matches.value(0).displayPath == path,
              QStringLiteral("a file outside any project keeps its absolute display path"));
        check(fakeSearchResults->lastResult.matches.value(1).lineText == QStringLiteral("int other;"),
              QStringLiteral("an existing file outside the project keeps its line text"));
        check(fakeSearchResults->lastResult.matches.value(1).displayPath == otherPath,
              QStringLiteral("a second file keeps its absolute display path"));
        for (const SuSearchMatch& match : fakeSearchResults->lastResult.matches)
        {
            check(match.path != stalePath, QStringLiteral("a stale reference path is never shown"));
        }
        check(fakeSearchResults->lastOrigin == viewer.inputWidget(),
              QStringLiteral("the viewer's editor widget is the origin"));

        // A caret on the punctuation must still name the identifier, not "()".
        QTextCursor parenCursor { document.document() };
        parenCursor.setPosition(8); // the opening parenthesis after main
        viewer.setTextCursor(parenCursor);
        support.findReferences();
        emit requestService.referencesReady(requestService.referencesToken,
                                            { SuLocation { path, { { 0, 4 }, { 0, 8 } } } });
        check(fakeSearchResults->lastResult.title == QStringLiteral("Found references: main"),
              QStringLiteral("a caret on punctuation falls back to the identifier for the title"));
        // Keep the call count baseline used by the stale-answer checks at the end of this block.
        fakeSearchResults->calls = 1;

        // A generated source is not a reference: a location under an open project's build output
        // is dropped, and the title says how many were hidden instead of losing them silently.
        {
            const QString buildDirectory = directory.path() + QStringLiteral("/build/debug");
            check(QDir().mkpath(buildDirectory), QStringLiteral("the build output fixture is created"));
            const QString mocPath = buildDirectory + QStringLiteral("/moc_widget.cpp");
            check(writeFile(mocPath, QByteArray { "// generated\n" }),
                  QStringLiteral("the moc fixture is written"));

            SuReferenceFilter::setBuildOutputDirectoriesForTesting({ buildDirectory });
            viewer.setTextCursor(wordCursor);
            support.findReferences();
            emit requestService.referencesReady(requestService.referencesToken,
                                                { SuLocation { path, { { 0, 0 }, { 0, 3 } } },
                                                  SuLocation { mocPath, { { 0, 0 }, { 1, 0 } } } });
            check(fakeSearchResults->lastResult.matches.size() == 1 &&
                      fakeSearchResults->lastResult.matches.first().path == path,
                  QStringLiteral("a reference inside the build output is not shown"));
            check(fakeSearchResults->lastResult.title ==
                      QStringLiteral("Found references: main (1 in build output hidden)"),
                  QStringLiteral("the title reports what was hidden"));

            // The rule itself: the directory and everything below it, but not a sibling whose
            // name merely starts with the same characters.
            int hidden = 0;
            const QList<SuLocation> kept = SuReferenceFilter::outsideDirectories(
                { SuLocation { QStringLiteral("/tmp/build"), {} },
                  SuLocation { QStringLiteral("/tmp/build/moc_a.cpp"), {} },
                  SuLocation { QStringLiteral("/tmp/build2/moc_b.cpp"), {} },
                  SuLocation { QStringLiteral("/tmp/src/main.cpp"), {} } },
                { QStringLiteral("/tmp/build/") }, &hidden);
            check(kept.size() == 2 && hidden == 2,
                  QStringLiteral("only paths at or below the build directory are hidden"));
            check(kept.size() == 2 && kept.first().path == QStringLiteral("/tmp/build2/moc_b.cpp") &&
                      kept.last().path == QStringLiteral("/tmp/src/main.cpp"),
                  QStringLiteral("a sibling with a longer name stays, and so does the source tree"));

            SuReferenceFilter::setBuildOutputDirectoriesForTesting({});
        }

        // Rename is Find References with a rewrite intent: the panel receives the references
        // and a Rename row, and no rename request goes to the language server.
        QTextCursor renameCursor { document.document() };
        renameCursor.setPosition(4);
        viewer.setTextCursor(renameCursor);
        const int renameReferencesBefore = requestService.referencesRequests;
        const int renamePanelCallsBefore = fakeSearchResults->calls;
        support.renameSymbol();
        check(requestService.referencesRequests == renameReferencesBefore + 1,
              QStringLiteral("rename asks the service for references"));
        check(requestService.renameRequests == 0,
              QStringLiteral("rename does not send a language-server rename request"));
        emit requestService.referencesReady(requestService.referencesToken,
                                            { SuLocation { path, { { 0, 4 }, { 0, 8 } } } });
        check(fakeSearchResults->calls == renamePanelCallsBefore + 1,
              QStringLiteral("the rename references reach the panel"));
        check(fakeSearchResults->lastResult.options.transform == SuSearchTransform::Rename,
              QStringLiteral("the panel is told to show a rename field"));
        check(fakeSearchResults->lastResult.options.subject == QStringLiteral("main"),
              QStringLiteral("the rename field starts with the current symbol"));
        check(!fakeSearchResults->lastResult.options.valuePattern.isEmpty(),
              QStringLiteral("the rename field carries an identifier pattern"));

        int formattingFinished = 0;
        bool formattingApplied = false;
        bool formattingChanged = false;
        QObject::connect(&support, &SuLspEditorSupport::formattingFinished, &support, [&](bool applied, bool changed)
        {
            ++formattingFinished;
            formattingApplied = applied;
            formattingChanged = changed;
        });
        check(support.formatDocument(), QStringLiteral("formatting starts a request"));
        check(requestService.formattingRequests == 1, QStringLiteral("format requests reach the service"));
        check(!support.formatDocument(), QStringLiteral("a second format request is refused while one is in flight"));
        emit requestService.formattingReady(
            requestService.formattingToken,
            { SuTextEdit { { { 0, 0 }, { 0, 0 } }, QString {}, QStringLiteral("// formatted\n") } });
        check(document.document()->toPlainText().startsWith(QStringLiteral("// formatted\nint main()")),
              QStringLiteral("formatting inserts edits at the requested position"));
        check(formattingFinished == 1 && formattingApplied && formattingChanged,
              QStringLiteral("formatting reports a changed result"));

        // A real formatting answer replaces ranges that span paragraph separators. The expected
        // text uses '\n'; the document's selected text reports U+2029, so this also guards the
        // normalization that keeps a multi-line answer from being applied as a partial set.
        check(support.formatDocument(), QStringLiteral("formatting starts a second request"));
        emit requestService.formattingReady(
            requestService.formattingToken,
            { SuTextEdit { { { 0, 0 }, { 1, 0 } }, QString {}, QStringLiteral("/* formatted */\n") } });
        check(document.document()->toPlainText().startsWith(QStringLiteral("/* formatted */\nint main()")),
              QStringLiteral("formatting applies a multi-line edit without corrupting the document"));
        check(formattingFinished == 2 && formattingApplied,
              QStringLiteral("the multi-line formatting answer reports success"));

        // A failure from another editor sharing the same language service must not cancel this
        // editor's in-flight formatting request.
        check(support.formatDocument(), QStringLiteral("formatting starts a third request"));
        emit requestService.requestFailed(quint64 { 0xdeadbeef }, QStringLiteral("other editor"));
        emit requestService.formattingReady(
            requestService.formattingToken,
            { SuTextEdit { { { 0, 0 }, { 0, 0 } }, QString {}, QStringLiteral("// foreign failure\n") } });
        check(formattingFinished == 3 && formattingApplied &&
                  document.document()->toPlainText().startsWith(QStringLiteral("// foreign failure\n")),
              QStringLiteral("a foreign request failure leaves this editor's formatting in flight"));

        bool codeActionTriggered = false;
        QTimer::singleShot(50, [&]()
        {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if (!menu)
            {
                for (QWidget* widget : QApplication::topLevelWidgets())
                {
                    if (auto* candidate = qobject_cast<QMenu*>(widget))
                    {
                        menu = candidate;
                        break;
                    }
                }
            }
            if (!menu)
            {
                return;
            }
            for (QAction* action : menu->actions())
            {
                if (action->text() == QStringLiteral("Insert marker"))
                {
                    codeActionTriggered = true;
                    action->trigger();
                    menu->close();
                    return;
                }
            }
            menu->close();
        });
        support.showCodeActions();
        check(requestService.codeActionRequests == 1, QStringLiteral("code-action requests reach the service"));
        emit requestService.codeActionsReady(
            requestService.codeActionToken,
            { SuCodeAction {
                QStringLiteral("Insert marker"),
                QStringLiteral("quickfix"),
                true,
                { SuFileEdit {
                    document.path(),
                    { SuTextEdit { { { 0, 0 }, { 0, 0 } }, QString {}, QStringLiteral("// marker\n") } } } } } });
        check(codeActionTriggered, QStringLiteral("the code-action menu offers the server action"));
        check(document.document()->toPlainText().startsWith(QStringLiteral("// marker\n")),
              QStringLiteral("choosing a code action applies its workspace edit"));

        // A stale answer after the document closes is dropped.
        const int panelCallsBeforeStale = fakeSearchResults->calls;
        support.documentClosed();
        emit requestService.referencesReady(referencesToken, { SuLocation { path, { { 1, 1 }, { 1, 2 } } } });
        check(fakeSearchResults->calls == panelCallsBeforeStale,
              QStringLiteral("a stale references answer is dropped"));
        emit requestService.requestFailed(referencesToken, QStringLiteral("late"));
        check(fakeSearchResults->calls == panelCallsBeforeStale,
              QStringLiteral("a failed references request changes no panel"));
    }

    // Semantic occurrences: the support asks for a file-local documentHighlight after the
    // debounce, hands the ranges to the editor, clears when the caret leaves the word and
    // ignores a stale answer.
    FakeLanguageService occurrenceService;
    {
        const QString occurrencePath = directory.path() + QStringLiteral("/occurrences.cpp");
        check(writeFile(occurrencePath, QByteArray { "int mDocument = 0;\n"
                                                     "void f() { mDocument++; int x = mDocument; }\n" }),
              QStringLiteral("the occurrence fixture is written"));

        SuDocument document;
        check(document.load(occurrencePath), QStringLiteral("the occurrence document loads"));
        SuPlainTextViewer viewer;
        viewer.setDocument(document.document());
        viewer.resize(480, 320);
        viewer.show();
        QCoreApplication::processEvents();

        SuLspEditorSupport support { &document, &viewer };
        QList<SuDocumentHighlight> occurrences;
        int occurrenceEvents = 0;
        QObject::connect(&support, &SuLspEditorSupport::occurrencesReady, &app,
                         [&](const QList<SuDocumentHighlight>& value)
        {
            occurrences = value;
            ++occurrenceEvents;
        });

        support.setLanguageService(&occurrenceService);
        support.documentOpened();

        QTextCursor cursor { document.document() };
        cursor.setPosition(7); // inside the first mDocument
        viewer.setTextCursor(cursor);
        check(waitFor(
                  [&]()
        {
            return occurrenceService.documentHighlightRequests == 1;
        }),
              QStringLiteral("the support requests document highlights"));

        const int firstToken = static_cast<int>(occurrenceService.documentHighlightToken);
        check(occurrenceService.lastDocumentHighlightPath == occurrencePath,
              QStringLiteral("the highlight request targets the open document"));
        check(occurrenceService.lastDocumentHighlightPosition.line == 0 &&
                  occurrenceService.lastDocumentHighlightPosition.character == 4,
              QStringLiteral("the highlight request uses the identifier start"));

        const int eventsBeforeAnswer = occurrenceEvents;
        emit occurrenceService.documentHighlightsReady(
            firstToken, { SuDocumentHighlight { { { 0, 4 }, { 0, 13 } }, SuDocumentHighlightKind::Read },
                          SuDocumentHighlight { { { 1, 11 }, { 1, 20 } }, SuDocumentHighlightKind::Read },
                          SuDocumentHighlight { { { 1, 32 }, { 1, 41 } }, SuDocumentHighlightKind::Write } });
        check(occurrenceEvents == eventsBeforeAnswer + 1, QStringLiteral("the highlight answer reaches the editor"));
        check(occurrences.size() == 3, QStringLiteral("every semantic occurrence is forwarded"));
        check(occurrences.value(2).kind == SuDocumentHighlightKind::Write,
              QStringLiteral("the write kind survives the handoff"));

        // Selecting the same identifier reuses the answer instead of asking again.
        QTextCursor selected { document.document() };
        selected.setPosition(4);
        selected.setPosition(13, QTextCursor::KeepAnchor);
        viewer.setTextCursor(selected);
        waitFor([]()
        {
            return false;
        }, 300);
        check(occurrenceService.documentHighlightRequests == 1,
              QStringLiteral("selecting the same identifier does not ask again"));
        check(occurrences.size() == 3, QStringLiteral("the selected symbol keeps its ranges"));

        // Leaving the word clears without asking the server.
        const int requestsBeforeClear = occurrenceService.documentHighlightRequests;
        const int eventsBeforeClear = occurrenceEvents;
        QTextCursor newline { document.document() };
        newline.setPosition(18); // the newline after the first statement
        viewer.setTextCursor(newline);
        check(waitFor(
                  [&]()
        {
            return occurrences.isEmpty() && occurrenceEvents > eventsBeforeClear;
        }),
              QStringLiteral("leaving the word clears the occurrences"));
        check(occurrenceService.documentHighlightRequests == requestsBeforeClear,
              QStringLiteral("a caret outside a word does not ask the server"));

        // A stale answer is ignored.
        const int eventsBeforeStale = occurrenceEvents;
        emit occurrenceService.documentHighlightsReady(
            firstToken, { SuDocumentHighlight { { { 0, 0 }, { 0, 3 } }, SuDocumentHighlightKind::Text } });
        check(occurrenceEvents == eventsBeforeStale, QStringLiteral("a stale highlight answer is ignored"));
    }

    FakeLanguageService destructorService;
    {
        SuDocument document;
        check(document.load(path), QStringLiteral("the destructor fixture loads"));
        SuLspEditorSupport support { &document };
        support.setLanguageService(&destructorService);
        support.documentOpened();
        check(destructorService.openCount == 1, QStringLiteral("the destructor fixture opened"));
    }
    check(destructorService.closeCount == 1, QStringLiteral("destroying the support closes the document"));

    // Application shutdown destroys services before the windows and tabs are torn down. A
    // support that outlives its service must become inert instead of dereferencing it.
    auto* disappearingService = new FakeLanguageService;
    {
        SuDocument document;
        check(document.load(path), QStringLiteral("the disappearing-service fixture loads"));
        SuLspEditorSupport support { &document };
        support.setLanguageService(disappearingService);
        support.documentOpened();
        check(disappearingService->openCount == 1, QStringLiteral("the disappearing-service fixture opened"));

        delete disappearingService;
        disappearingService = nullptr;

        support.documentSaved();
        support.documentClosed();
        check(!support.isSynchronizing(), QStringLiteral("a support can close after its service was destroyed"));
    }

    const QString binaryPath = directory.path() + QStringLiteral("/binary.cpp");
    check(writeFile(binaryPath, QByteArray::fromHex("fffe00")), QStringLiteral("the binary fixture is written"));
    FakeLanguageService binaryService;
    {
        SuDocument document;
        check(document.load(binaryPath), QStringLiteral("the binary file loads read-only"));
        check(document.isReadOnly(), QStringLiteral("the binary document is read-only"));
        SuLspEditorSupport support { &document };
        support.setLanguageService(&binaryService);
        support.documentOpened();
        check(binaryService.openCount == 0, QStringLiteral("a read-only document is not synchronized"));
    }

    return failures == 0 ? 0 : 1;
}
