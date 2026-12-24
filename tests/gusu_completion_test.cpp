// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Completion in the language support: local prefix filtering, focusless popup, Enter acceptance
// with a single undo, Escape, and the automatic member/word triggers.

#include "SuCompletionPopup.h"
#include "SuDocument.h"
#include "SuEditorSettings.h"
#include "SuLanguageService.h"
#include "SuLspEditorSupport.h"
#include "SuPlainTextViewer.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonObject>
#include <QKeyEvent>
#include <QSyntaxHighlighter>
#include <QTemporaryDir>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>
#include <QThread>
#include <QWidget>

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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

bool waitFor(const std::function<bool()>& condition, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(5);
    }
    return condition();
}

void sendKey(QWidget* input, int key, const QString& text)
{
    QKeyEvent event { QEvent::KeyPress, key, Qt::NoModifier, text };
    QApplication::sendEvent(input, &event);
    QCoreApplication::processEvents();
}

SuCompletionItem makeItem(const QString& label)
{
    SuCompletionItem item;
    item.label = label;
    item.filterText = label;
    item.insertText = label;
    return item;
}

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
    void ensureDocumentOpen(const QString&, const QString&, int) override
    {
    }
    void didChange(const QString&, const QString&, int) override
    {
    }
    void didSave(const QString&) override
    {
    }
    void didClose(const QString&) override
    {
    }
    quint64 requestHover(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestDefinition(const QString&, const SuTextPosition&) override
    {
        return 0;
    }
    quint64 requestDocumentSymbols(const QString&) override
    {
        return 0;
    }
    quint64 requestCompletion(const QString& path, const SuTextPosition&) override
    {
        ++completionRequests;
        lastPath = path;
        completionToken = nextToken++;
        return completionToken;
    }
    quint64 requestReferences(const QString&, const SuTextPosition&, bool) override
    {
        return 0;
    }
    quint64 requestCompletionResolve(const QString& path, const SuCompletionItem& item) override
    {
        if (resolveUnavailable)
        {
            return 0;
        }
        ++resolveRequests;
        lastResolvePath = path;
        lastResolveItem = item;
        resolveToken = nextToken++;
        return resolveToken;
    }
    quint64 requestRename(const QString&, const SuTextPosition&, const QString&) override
    {
        return 0;
    }
    quint64 requestFormatting(const QString&) override
    {
        return 0;
    }
    quint64 requestRangeFormatting(const QString&, const SuRange&) override
    {
        return 0;
    }

    quint64 requestCodeActions(const QString&, const SuRange&) override
    {
        return 0;
    }

    int completionRequests { 0 };
    int resolveRequests { 0 };
    quint64 nextToken { 1 };
    quint64 completionToken { 0 };
    quint64 resolveToken { 0 };
    QString lastPath;
    QString lastResolvePath;
    SuCompletionItem lastResolveItem;
    bool resolveUnavailable { false };
};

/// A real editor always has a syntax highlighter. QSyntaxHighlighter repaints bump the
/// document revision without changing its text, so automatic completion must not key its
/// "same text" guard on that revision.
class RevisionBumpingHighlighter : public QSyntaxHighlighter
{
public:
    explicit RevisionBumpingHighlighter(QTextDocument* document) :
        QSyntaxHighlighter { document }
    {
    }

protected:
    void highlightBlock(const QString& text) override
    {
        if (text.isEmpty())
        {
            return;
        }
        QTextCharFormat format;
        format.setForeground(Qt::red);
        setFormat(0, text.size(), format);
    }
};
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-completion-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString path = directory.path() + QStringLiteral("/a.cpp");
    check(writeFile(path, QByteArray { "al\n" }), QStringLiteral("the fixture is written"));

    QWidget host;
    host.resize(640, 480);
    host.show();

    SuDocument document;
    check(document.load(path), QStringLiteral("the document loads"));

    SuPlainTextViewer viewer { &host };
    viewer.resize(600, 400);
    viewer.setDocument(document.document());
    viewer.show();
    RevisionBumpingHighlighter syntaxHighlighter { document.document() };

    FakeLanguageService service;
    SuLspEditorSupport support { &document, &viewer, &host };
    support.setLanguageService(&service);
    support.documentOpened();

    QTextCursor cursor { document.document() };
    cursor.setPosition(2);
    viewer.setTextCursor(cursor);

    support.triggerCompletion();
    check(service.completionRequests == 1, QStringLiteral("triggering completion asks the service"));
    check(service.lastPath == path, QStringLiteral("the completion request carries the path"));

    SuCompletionItem alpha;
    alpha.label = QStringLiteral("alpha");
    alpha.filterText = QStringLiteral("alpha");
    alpha.insertText = QStringLiteral("alpha");
    alpha.detail = QStringLiteral("int");

    SuCompletionItem beta;
    beta.label = QStringLiteral("beta");
    beta.filterText = QStringLiteral("beta");
    beta.insertText = QStringLiteral("beta");

    emit service.completionReady(service.completionToken, { alpha, beta });
    QCoreApplication::processEvents();

    auto* popup = host.findChild<SuCompletionPopup*>();
    check(popup != nullptr, QStringLiteral("the support creates a popup"));
    check(support.isCompletionVisible(), QStringLiteral("the popup is visible after the answer"));
    check(popup && popup->count() == 1, QStringLiteral("local prefix filtering keeps only alpha"));
    check(popup && popup->currentRow() == 0, QStringLiteral("the first item is current"));

    // Moving the mouse toward the popup leaves the editor viewport first; that must not close
    // the list, otherwise its rows could never be clicked.
    QEvent leave { QEvent::Leave };
    QApplication::sendEvent(viewer.viewportWidget(), &leave);
    check(support.isCompletionVisible(), QStringLiteral("leaving the viewport keeps the completion list"));

    QKeyEvent typeP { QEvent::KeyPress, Qt::Key_P, Qt::NoModifier, QStringLiteral("p") };
    QApplication::sendEvent(viewer.inputWidget(), &typeP);
    QCoreApplication::processEvents();
    check(support.isCompletionVisible() && popup && popup->count() == 1,
          QStringLiteral("typing narrows the list without closing the popup"));

    QKeyEvent backspace { QEvent::KeyPress, Qt::Key_Backspace, Qt::NoModifier };
    QApplication::sendEvent(viewer.inputWidget(), &backspace);
    QCoreApplication::processEvents();
    check(support.isCompletionVisible() && popup && popup->count() == 1,
          QStringLiteral("the popup survives the edited prefix"));

    QKeyEvent accept { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier };
    QApplication::sendEvent(viewer.inputWidget(), &accept);
    QCoreApplication::processEvents();
    check(document.document()->toPlainText().startsWith(QStringLiteral("alpha")),
          QStringLiteral("Enter inserts the selected item"));
    check(!support.isCompletionVisible(), QStringLiteral("accepting hides the popup"));

    viewer.undo();
    check(document.document()->toPlainText() == QStringLiteral("al\n"),
          QStringLiteral("the insertion is a single undo step"));

    cursor = viewer.textCursor();
    cursor.setPosition(2);
    viewer.setTextCursor(cursor);
    support.triggerCompletion();
    emit service.completionReady(service.completionToken, { alpha });
    QCoreApplication::processEvents();
    check(support.isCompletionVisible(), QStringLiteral("a second invocation shows the popup"));

    QKeyEvent escape { QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier };
    QApplication::sendEvent(viewer.inputWidget(), &escape);
    QCoreApplication::processEvents();
    check(!support.isCompletionVisible(), QStringLiteral("Escape hides the popup"));

    // Auto-import: the accepted item is resolved first, and the resolve answer's additional
    // edits (the `use` statement) are applied together with the insertion in one undo step.
    const auto resetForImport = [&]()
    {
        QTextCursor edit { document.document() };
        edit.select(QTextCursor::Document);
        edit.insertText(QStringLiteral("HashM\n"));
        edit.setPosition(5);
        viewer.setTextCursor(edit);
        QCoreApplication::processEvents();
    };
    resetForImport();

    SuCompletionItem imported;
    imported.label = QStringLiteral("HashMap");
    imported.filterText = QStringLiteral("HashMap");
    imported.insertText = QStringLiteral("HashMap");
    imported.payload = QJsonObject { { QStringLiteral("label"), QStringLiteral("HashMap") },
                                     { QStringLiteral("data"), QJsonObject {} } };

    support.triggerCompletion();
    emit service.completionReady(service.completionToken, { imported });
    QCoreApplication::processEvents();
    check(support.isCompletionVisible(), QStringLiteral("the auto-import candidate is visible"));

    QKeyEvent acceptImport { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier };
    QApplication::sendEvent(viewer.inputWidget(), &acceptImport);
    QCoreApplication::processEvents();
    check(service.resolveRequests == 1, QStringLiteral("accepting an item asks the service to resolve it"));
    check(service.lastResolvePath == path, QStringLiteral("the resolve request carries the path"));
    check(document.document()->toPlainText() == QStringLiteral("HashM\n"),
          QStringLiteral("the insertion waits for the resolve answer"));
    check(!support.isCompletionVisible(), QStringLiteral("the popup hides while the item resolves"));

    SuCompletionItem resolvedImport = imported;
    SuTextEdit useEdit;
    useEdit.range.start = SuTextPosition { 0, 0 };
    useEdit.range.end = SuTextPosition { 0, 0 };
    useEdit.replacement = QStringLiteral("use std::collections::HashMap;\n\n");
    resolvedImport.additionalTextEdits = { useEdit };
    emit service.completionResolved(service.resolveToken, resolvedImport);
    QCoreApplication::processEvents();

    const QString importedText = QStringLiteral("use std::collections::HashMap;\n\nHashMap\n");
    check(document.document()->toPlainText() == importedText,
          QStringLiteral("the additional use edit and the insertion are both applied: %1")
              .arg(document.document()->toPlainText()));
    check(viewer.textCursor().position() == importedText.indexOf(QStringLiteral("HashMap\n")) + 7,
          QStringLiteral("the caret follows the insertion after an auto-import"));

    viewer.undo();
    check(document.document()->toPlainText() == QStringLiteral("HashM\n"),
          QStringLiteral("the auto-import and the insertion are one undo step"));

    // A service without resolve support (or a failed resolve) still applies the chosen item.
    resetForImport();
    service.resolveUnavailable = true;
    support.triggerCompletion();
    emit service.completionReady(service.completionToken, { imported });
    QCoreApplication::processEvents();
    QApplication::sendEvent(viewer.inputWidget(), &acceptImport);
    QCoreApplication::processEvents();
    check(document.document()->toPlainText() == QStringLiteral("HashMap\n"),
          QStringLiteral("an item is applied when the service cannot resolve it"));
    viewer.undo();

    resetForImport();
    service.resolveUnavailable = false;
    support.triggerCompletion();
    emit service.completionReady(service.completionToken, { imported });
    QCoreApplication::processEvents();
    QApplication::sendEvent(viewer.inputWidget(), &acceptImport);
    QCoreApplication::processEvents();
    check(service.resolveRequests == 2, QStringLiteral("the second accept asks for a resolve"));
    emit service.requestFailed(service.resolveToken, QStringLiteral("resolve failed"));
    QCoreApplication::processEvents();
    check(document.document()->toPlainText() == QStringLiteral("HashMap\n"),
          QStringLiteral("a failed resolve falls back to the plain insertion"));
    viewer.undo();

    // A word completion opens after the configured number of identifier characters, without
    // Ctrl+Space. The programmatic text replacement itself must not trigger anything.
    service.completionRequests = 0;
    cursor = viewer.textCursor();
    cursor.select(QTextCursor::Document);
    cursor.insertText(QStringLiteral("int \n"));
    cursor.setPosition(4);
    viewer.setTextCursor(cursor);
    QCoreApplication::processEvents();
    check(service.completionRequests == 0, QStringLiteral("a programmatic edit does not open completion"));

    sendKey(viewer.inputWidget(), Qt::Key_I, QStringLiteral("i"));
    sendKey(viewer.inputWidget(), Qt::Key_N, QStringLiteral("n"));
    check(service.completionRequests == 0, QStringLiteral("two characters are below the word threshold"));
    sendKey(viewer.inputWidget(), Qt::Key_T, QStringLiteral("t"));
    check(waitFor(
              [&]()
    {
        return service.completionRequests == 1;
    }),
          QStringLiteral("the third identifier character asks for completion"));
    emit service.completionReady(service.completionToken, {});
    QCoreApplication::processEvents();

    // Member access fires on the operator itself, not after a character threshold.
    service.completionRequests = 0;
    cursor.select(QTextCursor::Document);
    cursor.insertText(QStringLiteral("ptr"));
    cursor.setPosition(3);
    viewer.setTextCursor(cursor);
    QCoreApplication::processEvents();

    sendKey(viewer.inputWidget(), Qt::Key_Minus, QStringLiteral("-"));
    check(service.completionRequests == 0, QStringLiteral("the first half of -> does not ask for members"));
    sendKey(viewer.inputWidget(), Qt::Key_Greater, QStringLiteral(">"));
    check(waitFor(
              [&]()
    {
        return service.completionRequests == 1;
    }),
          QStringLiteral("typing -> asks for member completion"));

    const SuCompletionItem sizeItem = makeItem(QStringLiteral("size"));
    const SuCompletionItem atItem = makeItem(QStringLiteral("at"));
    emit service.completionReady(service.completionToken, { sizeItem, atItem });
    QCoreApplication::processEvents();
    check(support.isCompletionVisible() && popup && popup->count() == 2,
          QStringLiteral("the member answer opens the popup"));

    service.completionRequests = 0;
    sendKey(viewer.inputWidget(), Qt::Key_A, QStringLiteral("a"));
    check(support.isCompletionVisible() && popup && popup->count() == 1,
          QStringLiteral("typing after -> narrows members locally"));
    check(service.completionRequests == 0, QStringLiteral("local member filtering does not ask again"));
    sendKey(viewer.inputWidget(), Qt::Key_Escape, QString());
    check(!support.isCompletionVisible(), QStringLiteral("Escape closes the member popup"));

    // A dot is surrounded by more cases than a compiler accepts; only member access opens.
    service.completionRequests = 0;
    cursor.select(QTextCursor::Document);
    cursor.insertText(QStringLiteral("1"));
    cursor.setPosition(1);
    viewer.setTextCursor(cursor);
    QCoreApplication::processEvents();
    sendKey(viewer.inputWidget(), Qt::Key_Period, QStringLiteral("."));
    QThread::msleep(250);
    QCoreApplication::processEvents();
    check(service.completionRequests == 0, QStringLiteral("a decimal point is not member access"));

    // Scope resolution behaves like member access.
    service.completionRequests = 0;
    cursor.select(QTextCursor::Document);
    cursor.insertText(QStringLiteral("std"));
    cursor.setPosition(3);
    viewer.setTextCursor(cursor);
    QCoreApplication::processEvents();
    sendKey(viewer.inputWidget(), Qt::Key_Colon, QStringLiteral(":"));
    check(service.completionRequests == 0, QStringLiteral("a single colon does not ask for scope members"));
    sendKey(viewer.inputWidget(), Qt::Key_Colon, QStringLiteral(":"));
    check(waitFor(
              [&]()
    {
        return service.completionRequests == 1;
    }),
          QStringLiteral("typing :: asks for scope completion"));
    emit service.completionReady(service.completionToken, {});
    QCoreApplication::processEvents();

    // With the switch off, neither path requests anything.
    SuEditorSettings disabled = SuEditorSettings::defaults();
    disabled.autoCompletion = false;
    SuEditorSettings::save(disabled);

    SuDocument quietDocument;
    check(quietDocument.load(path), QStringLiteral("the quiet document loads"));
    SuPlainTextViewer quietViewer { &host };
    quietViewer.resize(600, 400);
    quietViewer.setDocument(quietDocument.document());
    quietViewer.show();

    FakeLanguageService quietService;
    SuLspEditorSupport quietSupport { &quietDocument, &quietViewer, &host };
    quietSupport.setLanguageService(&quietService);
    quietSupport.documentOpened();

    QTextCursor quietCursor { quietDocument.document() };
    quietCursor.select(QTextCursor::Document);
    quietCursor.insertText(QStringLiteral("int "));
    quietCursor.setPosition(4);
    quietViewer.setTextCursor(quietCursor);
    sendKey(quietViewer.inputWidget(), Qt::Key_I, QStringLiteral("i"));
    sendKey(quietViewer.inputWidget(), Qt::Key_N, QStringLiteral("n"));
    sendKey(quietViewer.inputWidget(), Qt::Key_T, QStringLiteral("t"));
    QThread::msleep(250);
    QCoreApplication::processEvents();
    check(quietService.completionRequests == 0,
          QStringLiteral("the auto-completion switch turns the word trigger off"));
    sendKey(quietViewer.inputWidget(), Qt::Key_Period, QStringLiteral("."));
    QThread::msleep(100);
    QCoreApplication::processEvents();
    check(quietService.completionRequests == 0,
          QStringLiteral("the auto-completion switch turns the member trigger off"));
    SuEditorSettings::save(SuEditorSettings::defaults());

    // A function item inserts a callable skeleton: empty parentheses, the caret between them,
    // no server argument list and no trailing semicolon.
    cursor.select(QTextCursor::Document);
    cursor.insertText(QStringLiteral("void f() {}\nint "));
    cursor.setPosition(document.document()->characterCount() - 1);
    viewer.setTextCursor(cursor);
    viewer.inputWidget()->setFocus(Qt::OtherFocusReason);
    QCoreApplication::processEvents();
    service.completionRequests = 0;
    support.triggerCompletion();

    SuCompletionItem call;
    call.label = QStringLiteral("call");
    call.filterText = QStringLiteral("call");
    call.insertText = QStringLiteral("call(int a)");
    call.kind = 3;
    emit service.completionReady(service.completionToken, { call });
    check(support.isCompletionVisible(), QStringLiteral("the function list is visible before accepting"));
    QCoreApplication::processEvents();
    check(support.isCompletionVisible(), QStringLiteral("the function list survives the event loop"));
    QKeyEvent acceptCall { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier };
    QApplication::sendEvent(viewer.inputWidget(), &acceptCall);
    QCoreApplication::processEvents();
    check(document.document()->toPlainText().endsWith(QStringLiteral("call()")),
          QStringLiteral("a function completion inserts an empty call, not its parameters: %1")
              .arg(document.document()->toPlainText().right(16)));
    check(viewer.textCursor().position() == document.document()->toPlainText().lastIndexOf(QLatin1Char { '(' }) + 1,
          QStringLiteral("the caret sits between the inserted parentheses: caret=%1 text=%2")
              .arg(viewer.textCursor().position())
              .arg(document.document()->toPlainText()));

    cursor = viewer.textCursor();
    cursor.setPosition(document.document()->characterCount() - 1);
    viewer.setTextCursor(cursor);
    support.triggerCompletion();
    SuCompletionItem empty;
    empty.label = QStringLiteral("empty");
    empty.filterText = QStringLiteral("empty");
    empty.insertText = QStringLiteral("empty");
    empty.kind = 3;
    emit service.completionReady(service.completionToken, { empty });
    QCoreApplication::processEvents();
    QKeyEvent acceptEmpty { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier };
    QApplication::sendEvent(viewer.inputWidget(), &acceptEmpty);
    QCoreApplication::processEvents();
    check(document.document()->toPlainText().endsWith(QStringLiteral("empty()")),
          QStringLiteral("a bare function completion gets an empty argument list"));
    // A bare name carries no parenthesis evidence in insertText, label or detail, so the answer
    // cannot prove the callable takes no arguments; the caret keeps the old inside behavior.
    check(viewer.textCursor().position() == document.document()->toPlainText().lastIndexOf(QLatin1Char { ')' }),
          QStringLiteral("a bare function name keeps the caret between the parentheses: caret=%1 close=%2")
              .arg(viewer.textCursor().position())
              .arg(document.document()->toPlainText().lastIndexOf(QLatin1Char { ')' })));

    // Accepting compares the completion with the text after the caret: a tail the buffer already
    // has is not inserted twice and the caret moves over it.
    auto acceptItem = [&](const QString& text, int caret, const SuCompletionItem& item)
    {
        cursor.select(QTextCursor::Document);
        cursor.insertText(text);
        cursor.setPosition(caret);
        viewer.setTextCursor(cursor);
        support.triggerCompletion();
        emit service.completionReady(service.completionToken, { item });
        QCoreApplication::processEvents();
        check(support.isCompletionVisible(),
              QStringLiteral("the completion list is visible before accepting into '%1'").arg(text));
        QKeyEvent enter { QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier };
        QApplication::sendEvent(viewer.inputWidget(), &enter);
        QCoreApplication::processEvents();
    };

    SuCompletionItem includeHeader;
    includeHeader.label = QStringLiteral("QFrame>");
    includeHeader.filterText = QStringLiteral("QFrame");
    includeHeader.insertText = QStringLiteral("QFrame>");
    includeHeader.kind = 9; // LSP Module: not a callable, so the item has no caret hint
    acceptItem(QStringLiteral("#include <QFr>"), 13, includeHeader);
    check(document.document()->toPlainText() == QStringLiteral("#include <QFrame>"),
          QStringLiteral("the closing '>' is not duplicated: %1").arg(document.document()->toPlainText()));
    check(viewer.textCursor().position() == document.document()->toPlainText().size(),
          QStringLiteral("the caret moves past the pre-existing '>': caret=%1").arg(viewer.textCursor().position()));

    SuCompletionItem fontEdit;
    fontEdit.label = QStringLiteral("mFontEdit");
    fontEdit.filterText = QStringLiteral("mFontEdit");
    fontEdit.insertText = QStringLiteral("mFontEdit");
    acceptItem(QStringLiteral("mFoEdit"), 3, fontEdit);
    check(
        document.document()->toPlainText() == QStringLiteral("mFontEdit"),
        QStringLiteral("the following identifier tail is not duplicated: %1").arg(document.document()->toPlainText()));
    check(viewer.textCursor().position() == document.document()->toPlainText().size(),
          QStringLiteral("the caret moves over the pre-existing tail: caret=%1").arg(viewer.textCursor().position()));

    // A callable that really takes no parameters leaves the caret after the closing paren; the
    // original insertText proves the empty parameter list.
    SuCompletionItem noArgs;
    noArgs.label = QStringLiteral("noArgs()");
    noArgs.filterText = QStringLiteral("noArgs");
    noArgs.insertText = QStringLiteral("noArgs()");
    noArgs.kind = 3;
    acceptItem(QStringLiteral("noAr"), 4, noArgs);
    check(
        document.document()->toPlainText() == QStringLiteral("noArgs()"),
        QStringLiteral("a no-argument callable inserts its call skeleton: %1").arg(document.document()->toPlainText()));
    check(viewer.textCursor().position() == document.document()->toPlainText().size(),
          QStringLiteral("a no-argument callable leaves the caret after the closing paren: caret=%1 text=%2")
              .arg(viewer.textCursor().position())
              .arg(document.document()->toPlainText()));

    return failures == 0 ? 0 : 1;
}
