// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLspEditorSupport.h"

#include "SuCompletionPopup.h"
#include "SuDocument.h"
#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuEditorSettings.h"
#include "SuLanguageService.h"
#include "SuLspConversions.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuReferenceFilter.h"
#include "SuSearchResultsService.h"
#include "SuTextEncoding.h"
#include "SuTextSearch.h"
#include "SuServices.h"
#include "SuTextViewer.h"

#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwTopicService.h>

#include <QAction>
#include <QApplication>
#include <QCursor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPalette>
#include <QPointer>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolTip>
#include <QWidget>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{
// A full-text didChange on every keystroke becomes expensive for very large files; the same
// limit the old editor used keeps the document editable without a language server.
constexpr qint64 LanguageServerSizeLimitBytes { 2LL * 1024 * 1024 };

constexpr int MaximumDefinitionEntries { 10 };

// A non-activating popup or a window-activation change can deliver FocusOut before the focus
// (or the previous focus widget) is settled. Give it this long before closing the transient UI.
constexpr int FocusLossGraceMs { 120 };

// Auto completion waits for the typing to pause so one request serves several keystrokes.
// The language service flushes its own debounced didChange before the request, so the answer
// still describes the text under the cursor.
constexpr int AutoCompletionDelayMs { 150 };

// A completion item may defer additionalTextEdits (an auto-import `use`) to
// completionItem/resolve. Wait this long for that answer before applying the plain item, so a
// stuck server cannot swallow the accept; resolved servers answer in milliseconds.
constexpr int CompletionResolveTimeoutMs { 700 };

// The result panel shows one source line per hit. Reading it is cheap for the handful of files
// a references answer touches, but the limits keep a pathological answer from stalling the GUI
// thread or growing the model without bound.
constexpr int SearchPreviewLineLimit { 4096 };
constexpr int SearchPreviewFileLimit { 512 };
constexpr qint64 SearchPreviewReadBudgetBytes { 4LL * 1024 * 1024 };

/// The path the result panel shows: `<projectName>/<relative path>` inside a project, the
/// absolute path otherwise. The project manager owns the rule; Find in Files uses it too.
QString displayPathFor(const QString& path)
{
    return projectManager->displayPathFor(path);
}

/// The lines of @p path up to @p maxLine, from the open editor's buffer when there is one (so
/// unsaved text is shown), otherwise from disk. Empty when the file cannot be read.
QStringList readSourceLines(const QString& path, int maxLine)
{
    if (path.isEmpty() || maxLine < 0)
    {
        return {};
    }

    QStringList lines;
    auto* editorService = SuServices::get<SuEditorService>();
    if (auto* editor = editorService ? editorService->editorForFile(path) : nullptr)
    {
        lines = editor->text().split(QLatin1Char { '\n' }, Qt::KeepEmptyParts);
    }
    else
    {
        QFile file { path };
        if (!file.open(QIODevice::ReadOnly))
        {
            return {};
        }

        const SuTextEncoding::Decoded decoded = SuTextEncoding::decode(file.read(SearchPreviewReadBudgetBytes + 4),
                                                                       SuTextEncoding::defaultForPath(path), false);
        lines = decoded.text.split(QLatin1Char { '\n' }, Qt::KeepEmptyParts);
        for (QString& line : lines)
        {
            if (line.endsWith(QLatin1Char { '\r' }))
            {
                line.chop(1);
            }
        }
        if (lines.size() > maxLine + 1)
        {
            lines = lines.mid(0, maxLine + 1);
        }
    }

    for (QString& line : lines)
    {
        if (line.size() > SearchPreviewLineLimit)
        {
            line = line.left(SearchPreviewLineLimit) + QChar { 0x2026 };
        }
    }

    return lines;
}

/// True when @p path still names a place the user can be taken to: a file on disk or an open
/// editor buffer. The language server's index can lag behind a rename or a delete and answer
/// with the old path; such a location has no line to read and would only resurrect a vanished
/// file in the results panel, so references drop it before building the result.
bool hasLiveFile(const QString& path)
{
    if (path.isEmpty())
    {
        return false;
    }

    if (QFileInfo::exists(path))
    {
        return true;
    }

    auto* editorService = SuServices::get<SuEditorService>();
    return editorService && editorService->editorForFile(path) != nullptr;
}

QString hoverHtml(const SuHover& hover)
{
    if (!hover.markdown)
    {
        return Qt::convertFromPlainText(hover.text);
    }

    QTextDocument document;
    document.setMarkdown(hover.text);
    return document.toHtml();
}

/// The identifier under @p position, as UTF-16 document offsets. Returns false when the
/// position is not inside an identifier (so Ctrl+hover over punctuation or whitespace has no
/// hyperlink affordance).
bool identifierRangeAt(QTextDocument* textDocument, int position, int* start, int* end)
{
    if (!textDocument || !start || !end)
    {
        return false;
    }

    const int count = textDocument->characterCount();
    const auto isWordAt = [textDocument, count](int offset)
    {
        return offset >= 0 && offset < count && SuTextSearch::isWordCharacter(textDocument->characterAt(offset));
    };

    int anchor = position;
    if (!isWordAt(anchor) && isWordAt(anchor - 1))
    {
        --anchor;
    }
    if (!isWordAt(anchor))
    {
        return false;
    }

    int begin = anchor;
    while (isWordAt(begin - 1))
    {
        --begin;
    }
    int finish = anchor + 1;
    while (isWordAt(finish))
    {
        ++finish;
    }

    QTextCursor wordCursor { textDocument };
    wordCursor.setPosition(begin);
    wordCursor.setPosition(finish, QTextCursor::KeepAnchor);
    if (!SuTextSearch::isIdentifier(wordCursor.selectedText()))
    {
        return false;
    }

    *start = begin;
    *end = finish;
    return true;
}

/// The identifier around @p position, or the caret itself when the position is not inside a
/// word. Hover is anchored to this range so moving inside one symbol keeps the same answer.
void hoverRangeAt(QTextDocument* textDocument, int position, int* start, int* end)
{
    *start = position;
    *end = position;
    identifierRangeAt(textDocument, position, start, end);
}

QString definitionLabel(const SuLocation& location)
{
    return QStringLiteral("%1:%2:%3")
        .arg(QFileInfo { location.path }.fileName())
        .arg(location.range.start.line + 1)
        .arg(location.range.start.character + 1);
}

int cursorPositionFor(const SuLocation& location, QTextDocument* document)
{
    if (!document)
    {
        return 0;
    }

    const QTextBlock block = document->findBlockByNumber(qMax(0, location.range.start.line));
    if (!block.isValid())
    {
        return 0;
    }

    const int character = qMax(0, location.range.start.character);
    return block.position() + qMin(character, qMax(0, block.length() - 1));
}

/// The character offset of @p position in @p document, or -1 for a position outside the text.
int documentOffsetFor(QTextDocument* document, const SuTextPosition& position)
{
    if (!document)
    {
        return -1;
    }

    const QTextBlock block = document->findBlockByNumber(qMax(0, position.line));
    if (!block.isValid())
    {
        return -1;
    }

    return block.position() + qBound(0, position.character, qMax(0, block.length() - 1));
}

int offsetFor(const QString& text, const SuTextPosition& position)
{
    const QStringList lines = text.split(QLatin1Char { '\n' }, Qt::KeepEmptyParts);
    if (position.line < 0 || position.line >= lines.size())
    {
        return -1;
    }

    int offset = 0;
    for (int line = 0; line < position.line; ++line)
    {
        offset += lines.at(line).size() + 1;
    }
    return offset + qBound(0, position.character, lines.at(position.line).size());
}

/// Reads the first argument list in @p text. Returns false when @p text carries no complete
/// `(...)` pair, which tells a bare name apart from `foo()` and `foo(int a)`; on success @p empty
/// says whether nothing but whitespace sits between the parentheses. Completion acceptance uses
/// this to keep the caret between the inserted parentheses only when the callable really takes
/// arguments (whose signature is stripped) or when no field gives parenthesis evidence.
bool argumentListIn(const QString& text, bool* empty)
{
    const int openParen = text.indexOf(QLatin1Char { '(' });
    if (openParen < 0)
    {
        return false;
    }

    const int closeParen = text.indexOf(QLatin1Char { ')' }, openParen + 1);
    if (closeParen < 0)
    {
        return false;
    }

    *empty = text.mid(openParen + 1, closeParen - openParen - 1).trimmed().isEmpty();
    return true;
}

QList<SuTextEdit> withExpectedText(const QList<SuTextEdit>& edits, const QString& text)
{
    QList<SuTextEdit> result;
    result.reserve(edits.size());
    for (const SuTextEdit& edit : edits)
    {
        const int start = offsetFor(text, edit.range.start);
        const int end = offsetFor(text, edit.range.end);
        if (start < 0 || end < start)
        {
            continue;
        }
        SuTextEdit value = edit;
        value.expected = text.mid(start, end - start);
        result.append(value);
    }
    return result;
}

} // namespace

class SuLspEditorSupportPrivate
{
    Q_DECLARE_TR_FUNCTIONS(SuLspEditorSupport)
public:
    explicit SuLspEditorSupportPrivate(SuLspEditorSupport* owner, SuDocument* document, SuTextViewer* viewer);

    void handleContentsChanged();
    void handleTextChanged();
    void handleEdit(bool textChangeKnown);
    void startSync();
    void stopSync();
    bool canSync() const;
    QString text() const;

    void installFilters();
    void removeFilters();
    void cancelRequests();
    void invalidateAnswers();
    void handleRequestFailed(quint64 token);

    void requestHoverAt(int position, const QPoint& globalPosition);
    void handleHoverReady(quint64 token, const SuHover& hover);
    void updateDefinitionHover(const QPoint& viewportPosition, bool controlPressed);
    void clearDefinitionHover();
    void goToDefinitionAt(int position);
    void handleDefinitionReady(quint64 token, const QList<SuLocation>& locations);
    void navigateTo(const SuLocation& location);

    void
    findReferencesAt(int position, SuSearchTransform transform = SuSearchTransform::None, const QString& subject = {});
    void handleReferencesReady(quint64 token, const QList<SuLocation>& locations);
    bool requestFormatting(bool selection);
    void handleFormattingReady(quint64 token, const QList<SuTextEdit>& edits);
    void requestCodeActions();
    void handleCodeActionsReady(quint64 token, const QList<SuCodeAction>& actions);
    bool applyWorkspaceEdit(const SuWorkspaceEdit& edit);
    bool applyFormattingEdits(const QList<SuTextEdit>& edits);
    void postNotification(QcwNotification::Level level, const QString& title, const QString& text);

    void scheduleOccurrences();
    void requestOccurrences();
    void handleDocumentHighlightsReady(quint64 token, const QList<SuDocumentHighlight>& highlights);
    void clearOccurrences();
    QString occurrenceWord(int* start) const;

    void triggerCompletion();
    void requestCompletionAt(int position);
    void handleCompletionReady(quint64 token, const QList<SuCompletionItem>& items);
    void filterCompletion();
    void acceptCompletion();
    void applyCompletion(const SuCompletionItem& item, int prefixStart, int cursorEnd);
    void handleCompletionResolved(quint64 token, const SuCompletionItem& item);
    void finishCompletionAccept(const SuCompletionItem& item);
    void cancelCompletionAccept();
    void hideCompletion();
    void hideCompletionAfterFocusLoss();
    bool handleCompletionKey(QKeyEvent* event);
    int completionPrefixStart() const;
    QString completionPrefix() const;
    void scheduleAutoCompletion();
    void performAutoCompletion();
    bool isMemberAccessBefore(int prefixStart) const;
    bool isAutoCompletionContext(int prefixStart, const QString& prefix) const;

public:
    SuLspEditorSupport* owner;
    SuDocument* document { nullptr };
    QPointer<SuTextViewer> viewer;
    QPointer<SuLanguageService> service;
    QString path;
    QString contextPath;
    QString lastText; ///< Only used to ignore format-only repaints in documents without a layout.
    int version { 0 };
    bool syncing { false };
    /// Counts actual text edits (contentsChange with a non-zero delta), not format changes.
    /// QSyntaxHighlighter repaints increment QTextDocument::revision(), so revision cannot answer
    /// "is this answer still for the same text?" in an editor that has a highlighter.
    int textGeneration { 0 };

    quint64 hoverToken { 0 };
    QString hoverPath;
    int hoverGeneration { -1 };
    int hoverRangeStart { -1 };
    int hoverRangeEnd { -1 };
    int hoverShownRangeStart { -1 };
    int hoverShownRangeEnd { -1 };
    QPoint hoverGlobalPosition;

    // Hover content is cached per symbol range, path and text generation. Re-entering the same
    // symbol can show it again without a server round trip, so small pointer moves never rebuild
    // the tooltip.
    QString hoverCachePath;
    int hoverCacheGeneration { -1 };
    int hoverCacheStart { -1 };
    int hoverCacheEnd { -1 };
    QString hoverCacheHtml;

    quint64 definitionToken { 0 };
    QString definitionPath;

    // Ctrl+hover affordance: the identifier under the mouse is underlined like a hyperlink
    // while Ctrl is held, and the viewport cursor becomes a pointing hand. Both are transient
    // and restored as soon as Ctrl, the mouse, the editor focus or the document changes.
    bool definitionHoverActive { false };
    QCursor definitionHoverCursor;
    int definitionHoverStart { -1 };
    int definitionHoverEnd { -1 };

    quint64 referencesToken { 0 };
    QString referencesPath;
    QString referencesSymbol;
    SuSearchOptions referencesOptions;
    quint64 formattingToken { 0 };
    QString formattingPath;
    int formattingGeneration { -1 };
    quint64 codeActionsToken { 0 };
    QString codeActionsPath;

    QTimer* occurrencesTimer { nullptr };
    quint64 occurrencesToken { 0 };
    QString occurrencesPath;
    QString occurrencesWord;
    int occurrencesStart { -1 };
    int occurrencesGeneration { -1 };

    QPointer<SuCompletionPopup> completionPopup;
    QList<SuCompletionItem> completionItems;
    QList<SuCompletionItem> completionFiltered;
    quint64 completionToken { 0 };
    quint64 completionEpoch { 0 };
    QString completionPath;
    int completionPrefixStartPosition { -1 };
    // Last filtered state, so the text and cursor signals of one keystroke do not rebuild the
    // same rows twice.
    QString completionFilterPrefix;
    int completionFilterPosition { -1 };
    int completionFilterStart { -1 };
    QPoint completionGlobalPosition;

    // Accepting an item first asks the server to resolve it so deferred additionalTextEdits
    // (auto-import) land together with the insertion. The popup is already hidden; the plain
    // item is applied when the answer fails or arrives too late.
    struct PendingCompletionAccept
    {
        bool active { false };
        quint64 token { 0 };
        SuCompletionItem item;
        int prefixStart { -1 };
        int cursorEnd { -1 };
        int generation { -1 };
    };
    PendingCompletionAccept pendingCompletionAccept;
    QTimer* completionResolveTimer { nullptr };

    SuEditorSettings settings;
    QTimer* autoCompletionTimer { nullptr };
    int autoCompletionGeneration { -1 };
    /// Set by a printable KeyPress and consumed by the matching text edit; programmatic edits,
    /// paste and undo/redo therefore never open the popup on their own.
    bool typingKeyPending { false };
};

SuLspEditorSupportPrivate::SuLspEditorSupportPrivate(SuLspEditorSupport* owner,
                                                     SuDocument* document,
                                                     SuTextViewer* viewer) :
    owner { owner }, document { document }, viewer { viewer }
{
    occurrencesTimer = new QTimer { owner };
    occurrencesTimer->setSingleShot(true);
    occurrencesTimer->setInterval(150);
    QObject::connect(occurrencesTimer, &QTimer::timeout, owner, [this]()
    {
        requestOccurrences();
    });

    autoCompletionTimer = new QTimer { owner };
    autoCompletionTimer->setSingleShot(true);
    QObject::connect(autoCompletionTimer, &QTimer::timeout, owner, [this]()
    {
        performAutoCompletion();
    });

    completionResolveTimer = new QTimer { owner };
    completionResolveTimer->setSingleShot(true);
    completionResolveTimer->setInterval(CompletionResolveTimeoutMs);
    QObject::connect(completionResolveTimer, &QTimer::timeout, owner, [this]()
    {
        if (pendingCompletionAccept.active)
        {
            finishCompletionAccept(pendingCompletionAccept.item);
        }
    });

    settings = SuEditorSettings::load();
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString { SuEditorSettings::ChangedTopic }, owner, [this](const QVariantMap&)
        {
            settings = SuEditorSettings::load();
            if (!settings.autoCompletion)
            {
                autoCompletionTimer->stop();
                hideCompletion();
            }
        });
    }
}

void SuLspEditorSupportPrivate::scheduleOccurrences()
{
    if (!viewer || !document || !syncing || !service)
    {
        clearOccurrences();
        return;
    }

    if (occurrencesTimer)
    {
        occurrencesTimer->start();
    }
}

QString SuLspEditorSupportPrivate::occurrenceWord(int* start) const
{
    if (start)
    {
        *start = -1;
    }
    if (!viewer || !document || !document->document())
    {
        return {};
    }

    QTextDocument* textDocument = document->document();
    const QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection())
    {
        const QString selected = cursor.selectedText();
        if (!SuTextSearch::isIdentifier(selected))
        {
            return {};
        }
        if (start)
        {
            *start = cursor.selectionStart();
        }
        return selected;
    }

    const int count = textDocument->characterCount();
    const auto isWordAt = [textDocument, count](int position)
    {
        return position >= 0 && position < count && SuTextSearch::isWordCharacter(textDocument->characterAt(position));
    };

    int anchor = cursor.position();
    if (!isWordAt(anchor) && isWordAt(anchor - 1))
    {
        --anchor;
    }
    if (!isWordAt(anchor))
    {
        return {};
    }

    int begin = anchor;
    while (isWordAt(begin - 1))
    {
        --begin;
    }
    int end = anchor + 1;
    while (isWordAt(end))
    {
        ++end;
    }

    QTextCursor wordCursor { textDocument };
    wordCursor.setPosition(begin);
    wordCursor.setPosition(end, QTextCursor::KeepAnchor);
    const QString word = wordCursor.selectedText();
    if (!SuTextSearch::isIdentifier(word))
    {
        return {};
    }
    if (start)
    {
        *start = begin;
    }
    return word;
}

void SuLspEditorSupportPrivate::requestOccurrences()
{
    if (!viewer || !document || !document->document() || !syncing || !service)
    {
        clearOccurrences();
        return;
    }

    int start = -1;
    const QString word = occurrenceWord(&start);
    if (word.isEmpty() || start < 0)
    {
        clearOccurrences();
        return;
    }

    const QString currentPath = document->path();
    if (currentPath.isEmpty() || currentPath != path)
    {
        clearOccurrences();
        return;
    }

    const int generation = textGeneration;
    if (currentPath == occurrencesPath && word == occurrencesWord && start == occurrencesStart &&
        generation == occurrencesGeneration)
    {
        // The same symbol is already resolved or being resolved; moving inside it is free.
        return;
    }

    // The previous symbol's ranges are wrong for the new context; clear them before the new
    // answer arrives instead of leaving them on screen.
    clearOccurrences();
    occurrencesToken =
        service->requestDocumentHighlights(currentPath, SuLspConversions::textPosition(document->document(), start));
    if (!occurrencesToken)
    {
        return;
    }

    occurrencesPath = currentPath;
    occurrencesWord = word;
    occurrencesStart = start;
    occurrencesGeneration = generation;
}

void SuLspEditorSupportPrivate::handleDocumentHighlightsReady(quint64 token,
                                                              const QList<SuDocumentHighlight>& highlights)
{
    if (token == 0 || token != occurrencesToken || !document || !viewer)
    {
        return;
    }

    occurrencesToken = 0;
    if (!syncing || document->path() != occurrencesPath || textGeneration != occurrencesGeneration)
    {
        return;
    }

    emit owner->occurrencesReady(highlights);
}

void SuLspEditorSupportPrivate::clearOccurrences()
{
    if (occurrencesTimer)
    {
        occurrencesTimer->stop();
    }
    occurrencesToken = 0;
    occurrencesPath.clear();
    occurrencesWord.clear();
    occurrencesStart = -1;
    occurrencesGeneration = -1;
    if (viewer)
    {
        emit owner->occurrencesReady({});
    }
}

void SuLspEditorSupportPrivate::handleContentsChanged()
{
    if (!document)
    {
        return;
    }

    // Only layout-less documents use this path. A format-only repaint may reach here, so compare
    // with the last known text; every editor document has a layout and uses contentsChange
    // instead, which avoids this full-document copy.
    const QString current = text();
    if (current == lastText)
    {
        return;
    }
    lastText = current;
    handleEdit(false);
}

void SuLspEditorSupportPrivate::handleTextChanged()
{
    handleEdit(true);
}

void SuLspEditorSupportPrivate::handleEdit(bool textChangeKnown)
{
    if (!document)
    {
        return;
    }
    ++textGeneration;

    // An edit invalidates hover, definition and a pending references answer, but the completion
    // popup must stay open so typing can narrow it locally.
    const bool canceledFormatting = formattingToken != 0;
    invalidateAnswers();
    clearOccurrences();
    if (canceledFormatting)
    {
        emit owner->formattingFinished(false, false);
    }
    scheduleOccurrences();

    if (!syncing)
    {
        return;
    }

    if (document->path() != path || !canSync())
    {
        stopSync();
        return;
    }

    ++version;
    service->didChange(path, textChangeKnown ? text() : lastText, version);
    // The automatic request runs after the edit has advanced the text generation. The viewer
    // emits its textChanged while the same contentsChange is still being dispatched, before the
    // document's text generation is known here; scheduling from there captured the previous
    // generation and the request then discarded itself.
    scheduleAutoCompletion();
}

void SuLspEditorSupportPrivate::startSync()
{
    if (syncing || !service || !canSync())
    {
        return;
    }

    path = document->path();
    version = 1;
    syncing = true;
    const QString current = text();
    lastText = current;
    if (contextPath.isEmpty())
    {
        service->ensureDocumentOpen(path, current, version);
    }
    else
    {
        service->ensureDocumentOpenForContext(path, current, version, contextPath);
    }
    scheduleOccurrences();
}

void SuLspEditorSupportPrivate::stopSync()
{
    if (!syncing)
    {
        return;
    }
    const QString closedPath = path;
    lastText.clear();
    syncing = false;
    path.clear();
    version = 0;
    clearOccurrences();

    if (service && !closedPath.isEmpty())
    {
        service->didClose(closedPath);
    }
}

bool SuLspEditorSupportPrivate::canSync() const
{
    if (!service || !document)
    {
        return false;
    }

    const QString documentPath = document->path();
    if (documentPath.isEmpty() || document->isReadOnly())
    {
        return false;
    }

    const QFileInfo info { documentPath };
    return !info.exists() || info.size() <= LanguageServerSizeLimitBytes;
}

QString SuLspEditorSupportPrivate::text() const
{
    return document && document->document() ? document->document()->toPlainText() : QString {};
}

void SuLspEditorSupportPrivate::triggerCompletion()
{
    if (viewer)
    {
        requestCompletionAt(viewer->textCursor().position());
    }
}

int SuLspEditorSupportPrivate::completionPrefixStart() const
{
    if (!document || !document->document() || !viewer)
    {
        return -1;
    }

    const QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection())
    {
        return -1;
    }

    int start = cursor.position();
    while (start > 0)
    {
        const QChar character = document->document()->characterAt(start - 1);
        if (!character.isLetterOrNumber() && character != QLatin1Char { '_' })
        {
            break;
        }
        --start;
    }

    return start;
}

QString SuLspEditorSupportPrivate::completionPrefix() const
{
    if (!document || !document->document() || !viewer || completionPrefixStartPosition < 0)
    {
        return {};
    }

    const int position = viewer->textCursor().position();
    if (position < completionPrefixStartPosition)
    {
        return {};
    }

    return document->document()->toPlainText().mid(completionPrefixStartPosition,
                                                   position - completionPrefixStartPosition);
}

bool SuLspEditorSupportPrivate::isMemberAccessBefore(int prefixStart) const
{
    if (!document || !document->document() || prefixStart <= 0)
    {
        return false;
    }

    QTextDocument* textDocument = document->document();
    if (prefixStart > textDocument->characterCount())
    {
        return false;
    }

    // prefixStart points at the first prefix character, so the operator, if any, is just
    // before it: `object.` / `pointer->` / `scope::`.
    const QChar before = textDocument->characterAt(prefixStart - 1);
    if (before == QLatin1Char { '.' })
    {
        if (prefixStart >= 2)
        {
            const QChar previous = textDocument->characterAt(prefixStart - 2);
            // `...` is not member access, and `1.` / `1.5.` is a number literal.
            if (previous == QLatin1Char { '.' })
            {
                return false;
            }
            if (previous.isDigit())
            {
                int begin = prefixStart - 2;
                while (begin > 0)
                {
                    const QChar character = textDocument->characterAt(begin - 1);
                    if (!character.isLetterOrNumber() && character != QLatin1Char { '_' })
                    {
                        break;
                    }
                    --begin;
                }
                if (textDocument->characterAt(begin).isDigit())
                {
                    return false;
                }
            }
        }
        return true;
    }

    if (before == QLatin1Char { '>' })
    {
        return prefixStart >= 2 && textDocument->characterAt(prefixStart - 2) == QLatin1Char { '-' };
    }

    if (before == QLatin1Char { ':' })
    {
        return prefixStart >= 2 && textDocument->characterAt(prefixStart - 2) == QLatin1Char { ':' };
    }

    return false;
}

bool SuLspEditorSupportPrivate::isAutoCompletionContext(int prefixStart, const QString& prefix) const
{
    // Member/scope access opens the popup as soon as the last operator character is typed;
    // a plain word waits for the configured number of identifier characters. The identifier
    // check keeps numbers (`123`) and partial literals from opening the popup.
    return isMemberAccessBefore(prefixStart) ||
           (SuTextSearch::isIdentifier(prefix) && prefix.size() >= settings.completionMinChars);
}

void SuLspEditorSupportPrivate::scheduleAutoCompletion()
{
    if (!typingKeyPending)
    {
        return;
    }
    typingKeyPending = false;

    if (!autoCompletionTimer)
    {
        return;
    }
    if (!settings.autoCompletion || !service || !syncing || !viewer || !document || !document->document())
    {
        autoCompletionTimer->stop();
        return;
    }

    const QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection())
    {
        autoCompletionTimer->stop();
        return;
    }

    const int start = completionPrefixStart();
    if (start < 0 || cursor.position() < start)
    {
        autoCompletionTimer->stop();
        return;
    }

    const QString prefix = document->document()->toPlainText().mid(start, cursor.position() - start);
    if (!isAutoCompletionContext(start, prefix))
    {
        autoCompletionTimer->stop();
        return;
    }

    // A visible popup or a request in flight already covers this prefix; typing keeps
    // narrowing the list locally instead of asking the server on every keystroke.
    if (completionPrefixStartPosition == start &&
        (completionToken != 0 || (completionPopup && completionPopup->isVisible())))
    {
        autoCompletionTimer->stop();
        return;
    }

    const bool memberAccess = isMemberAccessBefore(start);
    autoCompletionGeneration = textGeneration;
    autoCompletionTimer->start(memberAccess && prefix.isEmpty() ? 0 : AutoCompletionDelayMs);
}

void SuLspEditorSupportPrivate::performAutoCompletion()
{
    if (!settings.autoCompletion || !service || !syncing || !viewer || !document || !document->document())
    {
        return;
    }

    // Any edit (including undo/redo and external changes) invalidates the scheduled request;
    // typing schedules a new one with the current text generation. Syntax-highlighter repaints
    // must not count: they bump QTextDocument::revision() without changing the text.
    if (textGeneration != autoCompletionGeneration)
    {
        return;
    }

    const QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection())
    {
        return;
    }

    const QString currentPath = document->path();
    if (currentPath.isEmpty() || currentPath != path)
    {
        return;
    }

    const int start = completionPrefixStart();
    if (start < 0 || cursor.position() < start)
    {
        return;
    }

    const QString prefix = document->document()->toPlainText().mid(start, cursor.position() - start);
    if (!isAutoCompletionContext(start, prefix))
    {
        return;
    }

    if (completionPrefixStartPosition == start &&
        (completionToken != 0 || (completionPopup && completionPopup->isVisible())))
    {
        return;
    }

    requestCompletionAt(cursor.position());
}

void SuLspEditorSupportPrivate::requestCompletionAt(int position)
{
    hideCompletion();
    ++completionEpoch;

    if (!syncing || !service || !viewer || !document || !document->document())
    {
        return;
    }

    const QString currentPath = document->path();
    if (currentPath.isEmpty() || currentPath != path)
    {
        return;
    }

    const int start = completionPrefixStart();
    if (start < 0)
    {
        return;
    }

    completionToken =
        service->requestCompletion(currentPath, SuLspConversions::textPosition(document->document(), position));
    if (!completionToken)
    {
        return;
    }

    completionPath = currentPath;
    completionPrefixStartPosition = start;
    completionGlobalPosition = viewer->viewportWidget()->mapToGlobal(viewer->cursorRect().bottomLeft());
}

void SuLspEditorSupportPrivate::handleCompletionReady(quint64 token, const QList<SuCompletionItem>& items)
{
    if (token == 0 || token != completionToken || !document)
    {
        return;
    }

    completionToken = 0;
    if (items.isEmpty() || document->path() != completionPath)
    {
        hideCompletion();
        return;
    }

    // Function-like completions insert a callable skeleton only: the name (including any
    // qualification or template arguments the server supplied) plus empty parentheses. The
    // server's argument list and a trailing semicolon are deliberately dropped: the snippet's
    // parameter types are rarely what the call site needs, and a semicolon is wrong when the
    // call is an expression such as `if (foo())` or `return foo()`. The popup's detail column
    // still shows the full signature. The caret goes between the parentheses when there is an
    // argument to type and after them when the callable takes none; see below.
    // Kinds follow LSP: 2 Method, 3 Function, 4 Constructor.
    QList<SuCompletionItem> normalized = items;
    for (SuCompletionItem& item : normalized)
    {
        if (item.kind != 2 && item.kind != 3 && item.kind != 4)
        {
            continue;
        }

        QString name = item.insertText;
        const int argumentList = name.indexOf(QLatin1Char { '(' });
        if (argumentList >= 0)
        {
            name.truncate(argumentList);
        }
        name = name.trimmed();
        while (name.endsWith(QLatin1Char { ';' }))
        {
            name.chop(1);
            name = name.trimmed();
        }
        if (name.isEmpty())
        {
            name = item.label.trimmed();
            const int labelArguments = name.indexOf(QLatin1Char { '(' });
            if (labelArguments >= 0)
            {
                name.truncate(labelArguments);
            }
        }

        // A callable that takes no parameters has nothing to type between the parentheses, so the
        // caret goes after `()`; when arguments were stripped (or when no field carries
        // parenthesis evidence at all, as for a bare name) the caret stays between the inserted
        // parentheses for the argument the user is about to type. The original insertText is the
        // best evidence; the label/detail signature is the fallback.
        bool emptyArgumentList = false;
        for (const QString& source : { item.insertText, item.label, item.detail })
        {
            if (argumentListIn(source, &emptyArgumentList))
            {
                break;
            }
        }

        item.insertText = name + QStringLiteral("()");
        item.cursorOffset = emptyArgumentList ? item.insertText.size() : item.insertText.size() - 1;
    }

    completionItems = normalized;
    // New rows must reach the popup even when the prefix and cursor did not move.
    completionFilterPrefix.clear();
    filterCompletion();
}

void SuLspEditorSupportPrivate::filterCompletion()
{
    if (!completionPopup || !viewer || !document || !document->document())
    {
        return;
    }

    const QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection() || completionPrefixStartPosition < 0 || cursor.position() < completionPrefixStartPosition)
    {
        hideCompletion();
        return;
    }

    const QString prefix = completionPrefix();
    for (const QChar character : prefix)
    {
        if (!character.isLetterOrNumber() && character != QLatin1Char { '_' })
        {
            hideCompletion();
            return;
        }
    }

    completionFiltered.clear();
    QList<QPair<QString, QString>> rows;
    for (const SuCompletionItem& item : completionItems)
    {
        const QString matchText = item.filterText.isEmpty() ? item.label : item.filterText;
        if (!prefix.isEmpty() && !matchText.startsWith(prefix, Qt::CaseInsensitive))
        {
            continue;
        }

        completionFiltered.append(item);
        rows.append({ item.label, item.detail });
        if (completionFiltered.size() >= 200)
        {
            break;
        }
    }

    if (completionFiltered.isEmpty())
    {
        hideCompletion();
        return;
    }

    if (completionPopup->isVisible() && completionFilterStart == completionPrefixStartPosition &&
        completionFilterPosition == cursor.position() && completionFilterPrefix == prefix)
    {
        return;
    }

    completionGlobalPosition = viewer->viewportWidget()->mapToGlobal(viewer->cursorRect().bottomLeft());
    completionPopup->setItems(rows);
    completionPopup->showAt(completionGlobalPosition, 0);
    completionFilterStart = completionPrefixStartPosition;
    completionFilterPosition = cursor.position();
    completionFilterPrefix = prefix;
}

void SuLspEditorSupportPrivate::acceptCompletion()
{
    if (!completionPopup || !viewer || !document || !document->document())
    {
        hideCompletion();
        return;
    }

    const int row = completionPopup->currentRow();
    if (row < 0 || row >= completionFiltered.size())
    {
        hideCompletion();
        return;
    }

    const SuCompletionItem item = completionFiltered.at(row);
    const int prefixStart = completionPrefixStartPosition;
    const int cursorEnd = viewer->textCursor().position();
    if (prefixStart < 0 || cursorEnd < prefixStart)
    {
        hideCompletion();
        return;
    }

    hideCompletion();

    // Some servers defer additionalTextEdits (an auto-import `use`) to completionItem/resolve.
    // Ask for the resolved item before touching the document; a service without resolve support
    // returns 0 and the chosen item is applied immediately.
    if (service && !item.payload.isEmpty())
    {
        const quint64 token = service->requestCompletionResolve(path, item);
        if (token != 0)
        {
            pendingCompletionAccept.active = true;
            pendingCompletionAccept.token = token;
            pendingCompletionAccept.item = item;
            pendingCompletionAccept.prefixStart = prefixStart;
            pendingCompletionAccept.cursorEnd = cursorEnd;
            pendingCompletionAccept.generation = textGeneration;
            completionResolveTimer->start();
            return;
        }
    }

    applyCompletion(item, prefixStart, cursorEnd);
}

void SuLspEditorSupportPrivate::handleCompletionResolved(quint64 token, const SuCompletionItem& item)
{
    if (!pendingCompletionAccept.active || token != pendingCompletionAccept.token)
    {
        return;
    }

    // Keep the item the user selected (its insertion text may already be normalized to a
    // callable skeleton) and take only what resolve adds: the accompanying edits.
    SuCompletionItem resolved = pendingCompletionAccept.item;
    if (!item.additionalTextEdits.isEmpty())
    {
        resolved.additionalTextEdits = item.additionalTextEdits;
    }
    finishCompletionAccept(resolved);
}

void SuLspEditorSupportPrivate::finishCompletionAccept(const SuCompletionItem& item)
{
    if (!pendingCompletionAccept.active)
    {
        return;
    }

    // The caller may pass pendingCompletionAccept.item itself; keep a copy before the state is
    // cleared below.
    const SuCompletionItem completion = item;
    pendingCompletionAccept.active = false;
    pendingCompletionAccept.token = 0;
    if (completionResolveTimer)
    {
        completionResolveTimer->stop();
    }

    const int prefixStart = pendingCompletionAccept.prefixStart;
    const int cursorEnd = pendingCompletionAccept.cursorEnd;
    const int generation = pendingCompletionAccept.generation;
    pendingCompletionAccept.prefixStart = -1;
    pendingCompletionAccept.cursorEnd = -1;
    pendingCompletionAccept.generation = -1;
    pendingCompletionAccept.item = {};

    // Typing, undo or a document reload while resolve was in flight invalidates the positions
    // captured at accept time; dropping the accept is safer than inserting at a stale offset.
    if (!document || !document->document() || textGeneration != generation)
    {
        return;
    }
    applyCompletion(completion, prefixStart, cursorEnd);
}

void SuLspEditorSupportPrivate::cancelCompletionAccept()
{
    pendingCompletionAccept.active = false;
    pendingCompletionAccept.token = 0;
    pendingCompletionAccept.prefixStart = -1;
    pendingCompletionAccept.cursorEnd = -1;
    pendingCompletionAccept.generation = -1;
    pendingCompletionAccept.item = {};
    if (completionResolveTimer)
    {
        completionResolveTimer->stop();
    }
}

void SuLspEditorSupportPrivate::applyCompletion(const SuCompletionItem& item, int prefixStart, int cursorEnd)
{
    if (!viewer || !document || !document->document())
    {
        return;
    }

    QTextDocument* textDocument = document->document();
    const int documentEnd = textDocument->characterCount() - 1;
    if (prefixStart < 0 || cursorEnd < prefixStart || prefixStart > documentEnd)
    {
        return;
    }

    // The text after the caret may already continue the completion: `#include <QFr|>` already
    // has the `>`, and `mFo|Edit` already has the `Edit`. Read at most the completion's own
    // length and keep the longest suffix of the completion that is also a prefix of that text.
    // Only the missing head is inserted and the caret moves over the characters that were
    // already there, so the tail is not duplicated, nothing is deleted, and the edit remains one
    // undo step.
    QString following;
    if (cursorEnd < documentEnd)
    {
        QTextCursor lookahead { textDocument };
        lookahead.setPosition(cursorEnd);
        lookahead.setPosition(qMin(documentEnd, cursorEnd + item.insertText.size()), QTextCursor::KeepAnchor);
        following = lookahead.selectedText();
    }

    int overlap = 0;
    for (int length = qMin(item.insertText.size(), following.size()); length > 0; --length)
    {
        if (item.insertText.endsWith(following.left(length)))
        {
            overlap = length;
            break;
        }
    }

    const QString insertion = item.insertText.left(item.insertText.size() - overlap);

    // Without an overlap the item's own caret hint wins (it may point inside the inserted text,
    // as with a callable's parentheses). With an overlap the caret follows the pre-existing tail
    // instead, because that tail is not part of the inserted text.
    int caretOffset = insertion.size() + overlap;
    if (overlap == 0 && item.cursorOffset >= 0)
    {
        caretOffset = qBound(0, item.cursorOffset, item.insertText.size());
    }

    // Additional edits were computed against the pre-insertion text and usually sit above the
    // completion (the `use` statement of an auto-import). Their length delta moves the caret.
    QList<SuTextEdit> edits = item.additionalTextEdits;
    int shift = 0;
    for (const SuTextEdit& edit : std::as_const(edits))
    {
        const int start = documentOffsetFor(textDocument, edit.range.start);
        const int end = documentOffsetFor(textDocument, edit.range.end);
        if (start >= 0 && end >= start && end <= prefixStart)
        {
            shift += edit.replacement.size() - (end - start);
        }
    }

    SuTextEdit insertionEdit;
    insertionEdit.range.start = SuLspConversions::textPosition(textDocument, prefixStart);
    insertionEdit.range.end = SuLspConversions::textPosition(textDocument, cursorEnd);
    insertionEdit.replacement = insertion;
    edits.append(insertionEdit);

    // One edit block: the insertion and the auto-import land as a single undo step. The unchecked
    // form is right here because the edits describe the text the completion was computed for.
    if (document->applyTextEdits(edits, false) == 0)
    {
        return;
    }

    QTextCursor caret { textDocument };
    caret.setPosition(qBound(0, prefixStart + shift + caretOffset, textDocument->characterCount() - 1));
    viewer->setTextCursor(caret);
}

void SuLspEditorSupportPrivate::hideCompletion()
{
    cancelCompletionAccept();
    ++completionEpoch;
    if (autoCompletionTimer)
    {
        autoCompletionTimer->stop();
    }
    autoCompletionGeneration = -1;
    completionToken = 0;
    completionPath.clear();
    completionItems.clear();
    completionFiltered.clear();
    completionPrefixStartPosition = -1;
    completionFilterPrefix.clear();
    completionFilterPosition = -1;
    completionFilterStart = -1;
    if (completionPopup)
    {
        completionPopup->hide();
    }
}

void SuLspEditorSupportPrivate::hideCompletionAfterFocusLoss()
{
    if (!completionPopup || !completionPopup->isVisible() || !viewer)
    {
        return;
    }

    // Focus can leave the input for a moment while the popup is being shown (a window-
    // activation change, for example) or while the window itself is deactivated. Decide on the
    // next event-loop turn: keep the popup when focus came back to the editor or the window is
    // no longer active, and close it only when another widget of the window really took over.
    // The epoch keeps this deferred decision from closing a list opened after the event.
    const quint64 epoch = completionEpoch;
    QTimer::singleShot(FocusLossGraceMs, owner, [this, epoch]()
    {
        if (epoch != completionEpoch || !document || !viewer || !completionPopup || !completionPopup->isVisible())
        {
            return;
        }

        QWidget* input = viewer->inputWidget();
        if (!input)
        {
            hideCompletion();
            return;
        }

        QWidget* focus = QApplication::focusWidget();
        if (!focus)
        {
            // A non-activating popup can leave the focus unset for a turn on some platforms.
            // Treat that as transient: a click, Esc, a scroll or a real focus change still
            // closes the list, while hiding here made the first popup flash and vanish.
            return;
        }
        if (focus == input || completionPopup->isAncestorOf(focus))
        {
            return;
        }
        if (!input->window()->isActiveWindow())
        {
            return;
        }
        hideCompletion();
    });
}

bool SuLspEditorSupportPrivate::handleCompletionKey(QKeyEvent* event)
{
    if (!completionPopup || !completionPopup->isVisible())
    {
        return false;
    }

    if (event->modifiers().testFlag(Qt::ControlModifier) || event->modifiers().testFlag(Qt::AltModifier))
    {
        return false;
    }

    switch (event->key())
    {
    case Qt::Key_Down:
        completionPopup->moveSelection(1);
        return true;
    case Qt::Key_Up:
        completionPopup->moveSelection(-1);
        return true;
    case Qt::Key_PageDown:
        completionPopup->moveSelection(8);
        return true;
    case Qt::Key_PageUp:
        completionPopup->moveSelection(-8);
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Tab:
        acceptCompletion();
        return true;
    case Qt::Key_Escape:
        hideCompletion();
        return true;
    default:
        return false;
    }
}

void SuLspEditorSupportPrivate::installFilters()
{
    if (!viewer || !viewer->inputWidget() || !viewer->viewportWidget())
    {
        return;
    }

    viewer->inputWidget()->installEventFilter(owner);
    viewer->viewportWidget()->installEventFilter(owner);
    // Ctrl+hover has to see pointer moves while no button is pressed. QPlainTextEdit leaves
    // viewport mouse tracking off by default, so the hyperlink affordance would never update.
    viewer->viewportWidget()->setMouseTracking(true);

    // Tooltips are arbitrated by the viewer: the Problems projection registers at a higher
    // priority, so a diagnostic takes the hint before a hover is even requested.
    viewer->addToolTipHandler(QStringLiteral("hover"), 0,
                              [this](const QPoint& viewportPosition, const QPoint& globalPosition)
    {
        requestHoverAt(viewer->positionAt(viewportPosition), globalPosition);
        return true;
    });
}

void SuLspEditorSupportPrivate::removeFilters()
{
    if (!viewer)
    {
        return;
    }

    clearDefinitionHover();
    viewer->removeToolTipHandler(QStringLiteral("hover"));
    if (QWidget* input = viewer->inputWidget())
    {
        input->removeEventFilter(owner);
    }
    if (QWidget* viewport = viewer->viewportWidget())
    {
        viewport->removeEventFilter(owner);
    }
}

void SuLspEditorSupportPrivate::invalidateAnswers()
{
    hoverToken = 0;
    hoverGeneration = -1;
    hoverPath.clear();
    definitionToken = 0;
    definitionPath.clear();
    referencesToken = 0;
    referencesPath.clear();
    referencesSymbol.clear();
    referencesOptions = {};
    formattingToken = 0;
    formattingPath.clear();
    formattingGeneration = -1;
    codeActionsToken = 0;
    codeActionsPath.clear();
    occurrencesToken = 0;
    occurrencesPath.clear();
    occurrencesWord.clear();
    occurrencesStart = -1;
    occurrencesGeneration = -1;
    QToolTip::hideText();
    hoverRangeStart = -1;
    hoverRangeEnd = -1;
    hoverShownRangeStart = -1;
    hoverShownRangeEnd = -1;
    hoverCachePath.clear();
    hoverCacheGeneration = -1;
    hoverCacheStart = -1;
    hoverCacheEnd = -1;
    hoverCacheHtml.clear();
    clearDefinitionHover();
}

void SuLspEditorSupportPrivate::cancelRequests()
{
    const bool canceledFormatting = formattingToken != 0;
    invalidateAnswers();
    clearOccurrences();
    hideCompletion();
    if (canceledFormatting)
    {
        emit owner->formattingFinished(false, false);
    }
}

void SuLspEditorSupportPrivate::handleRequestFailed(quint64 token)
{
    if (token == 0)
    {
        return;
    }

    // requestFailed is broadcast by the shared language service to every editor support.
    // Only the operation that owns this token may be invalidated; another editor's failure
    // must not cancel this editor's formatting, references or completion.
    if (pendingCompletionAccept.active && token == pendingCompletionAccept.token)
    {
        // The resolve failed; applying the plain item still gives the user the word they chose.
        finishCompletionAccept(pendingCompletionAccept.item);
        return;
    }
    if (hoverToken == token)
    {
        hoverToken = 0;
        hoverGeneration = -1;
        hoverPath.clear();
        return;
    }
    if (definitionToken == token)
    {
        definitionToken = 0;
        definitionPath.clear();
        return;
    }
    if (referencesToken == token)
    {
        referencesToken = 0;
        referencesPath.clear();
        referencesSymbol.clear();
        referencesOptions = {};
        return;
    }
    if (formattingToken == token)
    {
        formattingToken = 0;
        formattingPath.clear();
        formattingGeneration = -1;
        emit owner->formattingFinished(false, false);
        return;
    }
    if (codeActionsToken == token)
    {
        codeActionsToken = 0;
        codeActionsPath.clear();
        return;
    }
    if (occurrencesToken == token)
    {
        clearOccurrences();
        return;
    }
    if (completionToken == token)
    {
        hideCompletion();
        return;
    }
}

void SuLspEditorSupportPrivate::postNotification(QcwNotification::Level level,
                                                 const QString& title,
                                                 const QString& text)
{
    QcwNotification notification;
    notification.level = level;
    notification.title = title;
    notification.text = text;
    notificationManager->post(notification);
}

void SuLspEditorSupportPrivate::requestHoverAt(int position, const QPoint& globalPosition)
{
    if (!syncing || !service || !viewer || !document || !document->document())
    {
        return;
    }

    const QString currentPath = document->path();
    if (currentPath.isEmpty() || currentPath != path)
    {
        return;
    }

    // QToolTip::showText() is called without a tip rect, so QTipLabel only hides on a real
    // leave/focus change, not on a mouse move. Anchor hover to the identifier range: comparing
    // the exact character was what hid and re-requested the tooltip while the pointer moved
    // inside one symbol.
    int rangeStart = position;
    int rangeEnd = position;
    hoverRangeAt(document->document(), position, &rangeStart, &rangeEnd);
    const int generation = textGeneration;
    const auto sameRange = [rangeStart, rangeEnd](int shownStart, int shownEnd)
    {
        return rangeStart == shownStart && rangeEnd == shownEnd;
    };

    // Qt sends ToolTip again when the pointer settles after a small move. A request for the
    // same symbol range is already in flight, so keep it instead of replacing the answer.
    if (hoverToken != 0 && currentPath == hoverPath && sameRange(hoverRangeStart, hoverRangeEnd))
    {
        return;
    }

    // The same symbol was hovered before and the text is unchanged: show the cached tooltip
    // immediately instead of asking the server again. This is what makes moving inside one
    // symbol feel stable.
    if (currentPath == hoverCachePath && generation == hoverCacheGeneration && sameRange(hoverCacheStart, hoverCacheEnd) &&
        !hoverCacheHtml.isEmpty())
    {
        if (QToolTip::isVisible() && sameRange(hoverShownRangeStart, hoverShownRangeEnd))
        {
            return;
        }

        hoverToken = 0;
        hoverGeneration = -1;
        QToolTip::showText(globalPosition, hoverCacheHtml, viewer->viewportWidget());
        hoverShownRangeStart = rangeStart;
        hoverShownRangeEnd = rangeEnd;
        return;
    }

    if (QToolTip::isVisible() && sameRange(hoverShownRangeStart, hoverShownRangeEnd))
    {
        return;
    }

    if (!sameRange(hoverShownRangeStart, hoverShownRangeEnd))
    {
        QToolTip::hideText();
    }

    hoverToken = service->requestHover(currentPath, SuLspConversions::textPosition(document->document(), position));
    if (!hoverToken)
    {
        return;
    }

    hoverPath = currentPath;
    hoverGeneration = generation;
    hoverRangeStart = rangeStart;
    hoverRangeEnd = rangeEnd;
    hoverGlobalPosition = globalPosition;
}

void SuLspEditorSupportPrivate::handleHoverReady(quint64 token, const SuHover& hover)
{
    if (token == 0 || token != hoverToken || !viewer || !document || !document->document())
    {
        return;
    }

    hoverToken = 0;
    if (hover.text.isEmpty() || document->path() != hoverPath || textGeneration != hoverGeneration)
    {
        hoverShownRangeStart = -1;
        hoverShownRangeEnd = -1;
        return;
    }

    const QString html = hoverHtml(hover);
    hoverCachePath = hoverPath;
    hoverCacheGeneration = hoverGeneration;
    hoverCacheStart = hoverRangeStart;
    hoverCacheEnd = hoverRangeEnd;
    hoverCacheHtml = html;
    QToolTip::showText(hoverGlobalPosition, html, viewer->viewportWidget());
    hoverShownRangeStart = hoverRangeStart;
    hoverShownRangeEnd = hoverRangeEnd;
}

bool SuLspEditorSupportPrivate::applyWorkspaceEdit(const SuWorkspaceEdit& edit)
{
    auto* editorService = SuServices::get<SuEditorService>();
    for (const SuFileEdit& file : edit)
    {
        if (file.path.isEmpty() || file.edits.isEmpty())
        {
            continue;
        }

        QList<SuTextEdit> edits;
        if (document && file.path == document->path() && document->document())
        {
            edits = withExpectedText(file.edits, document->document()->toPlainText());
            if (edits.size() != file.edits.size() || document->applyTextEdits(edits) != edits.size())
            {
                return false;
            }
            continue;
        }

        if (auto* editor = editorService ? editorService->editorForFile(file.path) : nullptr)
        {
            edits = withExpectedText(file.edits, editor->text());
            if (edits.size() != file.edits.size() || editor->applyTextEdits(edits) != edits.size())
            {
                return false;
            }
            continue;
        }

        SuDocument diskDocument;
        if (!diskDocument.load(file.path))
        {
            return false;
        }
        edits = withExpectedText(file.edits, diskDocument.document()->toPlainText());
        if (edits.size() != file.edits.size() || diskDocument.applyTextEdits(edits) != edits.size())
        {
            return false;
        }
        if (!diskDocument.save())
        {
            return false;
        }
    }
    return true;
}

bool SuLspEditorSupportPrivate::requestFormatting(bool selection)
{
    if (!syncing || !service || !document || !document->document() || formattingToken != 0)
    {
        return false;
    }

    const QString currentPath = document->path();
    if (currentPath.isEmpty() || currentPath != path)
    {
        return false;
    }

    quint64 token = 0;
    if (selection && viewer)
    {
        const QTextCursor cursor = viewer->textCursor();
        if (cursor.hasSelection())
        {
            const SuRange range { SuLspConversions::textPosition(document->document(), cursor.selectionStart()),
                                  SuLspConversions::textPosition(document->document(), cursor.selectionEnd()) };
            token = service->requestRangeFormatting(currentPath, range);
        }
    }
    if (!token)
    {
        token = service->requestFormatting(currentPath);
    }
    if (!token)
    {
        postNotification(QcwNotification::Level::Information, tr("Format"),
                         tr("The language server is not ready yet."));
        return false;
    }

    formattingToken = token;
    formattingPath = currentPath;
    formattingGeneration = textGeneration;
    return true;
}

void SuLspEditorSupportPrivate::handleFormattingReady(quint64 token, const QList<SuTextEdit>& edits)
{
    if (token == 0 || token != formattingToken || !document || !document->document())
    {
        return;
    }

    const QString resultPath = formattingPath;
    formattingToken = 0;
    formattingPath.clear();
    if (document->path() != resultPath)
    {
        emit owner->formattingFinished(false, false);
        return;
    }

    if (textGeneration != formattingGeneration)
    {
        postNotification(QcwNotification::Level::Warning, tr("Format"),
                         tr("The file changed while the formatting request was in flight."));
        emit owner->formattingFinished(false, false);
        return;
    }

    const QList<SuTextEdit> expected = withExpectedText(edits, document->document()->toPlainText());
    // The request was flushed and the text generation did not change, so the ranges belong to
    // this text. SuDocument::applyTextEdits() is all-or-nothing for expected-text edits: when an
    // answer does not fit, nothing is written. Retrying with the expected-text check disabled
    // used to apply the answer on top of a partially applied one and corrupted the document.
    const int applied = expected.size() == edits.size() ? document->applyTextEdits(expected) : 0;
    if (applied != edits.size())
    {
        postNotification(QcwNotification::Level::Warning, tr("Format"),
                         tr("The formatting edit could not be applied (%1 edits, %2 matched, %3 applied). "
                            "The file may have changed while the request was in flight.")
                             .arg(edits.size())
                             .arg(expected.size())
                             .arg(applied));
        emit owner->formattingFinished(false, false);
        return;
    }
    if (viewer)
    {
        viewer->setFocus(Qt::OtherFocusReason);
    }
    emit owner->formattingFinished(true, !edits.isEmpty());
}

void SuLspEditorSupportPrivate::requestCodeActions()
{
    if (!syncing || !service || !document || !document->document() || codeActionsToken != 0)
    {
        return;
    }

    const QString currentPath = document->path();
    if (currentPath.isEmpty() || currentPath != path)
    {
        return;
    }

    QTextCursor cursor = viewer ? viewer->textCursor() : QTextCursor { document->document() };
    if (!cursor.hasSelection())
    {
        cursor.clearSelection();
    }

    const SuRange range { SuLspConversions::textPosition(document->document(), cursor.selectionStart()),
                          SuLspConversions::textPosition(document->document(), cursor.selectionEnd()) };
    const quint64 token = service->requestCodeActions(currentPath, range);
    if (!token)
    {
        postNotification(QcwNotification::Level::Information, tr("Code Actions"),
                         tr("The language server is not ready yet."));
        return;
    }

    codeActionsToken = token;
    codeActionsPath = currentPath;
}

void SuLspEditorSupportPrivate::handleCodeActionsReady(quint64 token, const QList<SuCodeAction>& actions)
{
    if (token == 0 || token != codeActionsToken)
    {
        return;
    }

    const QString resultPath = codeActionsPath;
    codeActionsToken = 0;
    codeActionsPath.clear();
    if (!document || document->path() != resultPath)
    {
        return;
    }

    QList<SuCodeAction> applicable;
    for (const SuCodeAction& action : actions)
    {
        if (!action.edit.isEmpty())
        {
            applicable.append(action);
        }
    }
    if (applicable.isEmpty())
    {
        postNotification(QcwNotification::Level::Information, tr("Code Actions"),
                         tr("No code actions are available here (%1 returned, %2 with edits).")
                             .arg(actions.size())
                             .arg(applicable.size()));
        return;
    }

    QMenu menu { viewer ? viewer->inputWidget() : nullptr };
    for (const SuCodeAction& action : applicable)
    {
        QAction* entry = menu.addAction(action.title);
        QFont font = entry->font();
        font.setBold(action.preferred);
        entry->setFont(font);
        QObject::connect(entry, &QAction::triggered, owner, [this, action]()
        {
            if (!applyWorkspaceEdit(action.edit))
            {
                postNotification(QcwNotification::Level::Warning, tr("Code Actions"),
                                 tr("The code action could not be applied; the file changed."));
                return;
            }
            if (viewer)
            {
                viewer->setFocus(Qt::OtherFocusReason);
            }
        });
    }

    QPoint position = QCursor::pos();
    if (viewer)
    {
        position = viewer->viewportWidget()->mapToGlobal(viewer->cursorRect().bottomLeft());
    }
    menu.exec(position);
}

void SuLspEditorSupportPrivate::findReferencesAt(int position, SuSearchTransform transform, const QString& subject)
{
    if (!syncing || !service || !document || !document->document() || referencesToken != 0)
    {
        return;
    }

    const QString currentPath = document->path();
    if (currentPath.isEmpty() || currentPath != path)
    {
        return;
    }

    // The title should name the symbol the request is about, not the punctuation under the
    // caret: invoking Find References with the caret on "(" / ")" / "*" used to yield titles
    // like "Found references: ()" or "Found references: *". Step left over punctuation until a
    // word with an identifier character is found.
    QString symbol;
    if (QTextDocument* textDocument = document->document())
    {
        QTextCursor wordCursor { textDocument };
        wordCursor.setPosition(qBound(0, position, qMax(0, textDocument->characterCount() - 1)));
        for (int attempt = 0; attempt < 6; ++attempt)
        {
            QTextCursor word = wordCursor;
            word.select(QTextCursor::WordUnderCursor);
            const QString candidate = word.selectedText().trimmed();
            const bool hasIdentifier = std::any_of(candidate.cbegin(), candidate.cend(), [](QChar character)
            {
                return character.isLetterOrNumber() || character == QLatin1Char { '_' };
            });
            if (hasIdentifier)
            {
                symbol = candidate;
                break;
            }

            if (wordCursor.position() <= 0)
            {
                break;
            }
            if (textDocument->characterAt(wordCursor.position() - 1).isSpace())
            {
                break;
            }
            wordCursor.setPosition(wordCursor.position() - 1);
        }
    }

    const quint64 token =
        service->requestReferences(currentPath, SuLspConversions::textPosition(document->document(), position), true);
    if (!token)
    {
        postNotification(QcwNotification::Level::Information, tr("Find References"),
                         tr("The language server is not ready yet."));
        return;
    }

    referencesToken = token;
    referencesPath = currentPath;
    referencesSymbol = symbol;
    referencesOptions = {};
    referencesOptions.transform = transform;
    referencesOptions.subject = subject;
    referencesOptions.valuePattern =
        transform == SuSearchTransform::Rename ? QStringLiteral("[A-Za-z_][A-Za-z0-9_]*") : QString();
}

void SuLspEditorSupportPrivate::handleReferencesReady(quint64 token, const QList<SuLocation>& locations)
{
    if (token == 0 || token != referencesToken || !document)
    {
        return;
    }

    const QString resultPath = referencesPath;
    QString symbol = referencesSymbol;
    const SuSearchOptions options = referencesOptions;
    referencesToken = 0;
    referencesPath.clear();
    referencesSymbol.clear();
    referencesOptions = {};
    if (!options.subject.isEmpty())
    {
        symbol = options.subject;
    }

    if (document->path() != resultPath)
    {
        return;
    }

    // The panel shows the match line and a project-qualified path; only the producer knows the
    // search scope, so the enrichment happens here in one pass over the answered locations. A
    // location the language server still remembers for a file that has since been renamed or
    // deleted is dropped first: it has no line to show and would otherwise leave a stale record
    // in the panel (seen after moving SuSearchResultsView.h, when the server index still listed
    // both the old and the new path).
    QList<SuLocation> liveLocations;
    liveLocations.reserve(locations.size());
    for (const SuLocation& location : locations)
    {
        if (hasLiveFile(location.path))
        {
            liveLocations.append(location);
        }
    }

    // The language server's index answers with generated sources too, and a Qt project has a
    // `moc_*.cpp` per class under its build directory. Those are not what a reader means by
    // "references" - and a rename must not rewrite them - so a location inside an open project's
    // build output is dropped, with the count reported in the title instead of a silent loss.
    int hiddenInBuildOutput = 0;
    liveLocations = SuReferenceFilter::outsideDirectories(liveLocations,
                                                          SuReferenceFilter::buildOutputDirectories(),
                                                          &hiddenInBuildOutput);

    QHash<QString, int> maxLineByPath;
    for (const SuLocation& location : liveLocations)
    {
        if (!location.path.isEmpty())
        {
            maxLineByPath[location.path] = qMax(maxLineByPath.value(location.path, -1), location.range.start.line);
        }
    }

    QHash<QString, QStringList> linesByPath;
    int loadedFiles = 0;
    for (auto it = maxLineByPath.constBegin(); it != maxLineByPath.constEnd(); ++it)
    {
        if (loadedFiles++ >= SearchPreviewFileLimit)
        {
            break;
        }
        linesByPath.insert(it.key(), readSourceLines(it.key(), it.value()));
    }

    SuSearchResult result;
    result.title = symbol.isEmpty() ? tr("Found references") : tr("Found references: %1").arg(symbol);
    if (hiddenInBuildOutput > 0)
    {
        result.title += tr(" (%n in build output hidden)", nullptr, hiddenInBuildOutput);
    }
    result.options = options;
    QHash<QString, QString> displayPaths;
    for (const SuLocation& location : liveLocations)
    {
        SuSearchMatch match;
        match.path = location.path;
        match.range = location.range;
        if (!location.path.isEmpty())
        {
            if (!displayPaths.contains(location.path))
            {
                displayPaths.insert(location.path, displayPathFor(location.path));
            }
            match.displayPath = displayPaths.value(location.path);

            const QStringList lines = linesByPath.value(location.path);
            if (location.range.start.line >= 0 && location.range.start.line < lines.size())
            {
                match.lineText = lines.at(location.range.start.line);
            }
        }
        result.matches.append(match);
    }

    auto* searchResults = SuServices::get<SuSearchResultsService>();
    if (!searchResults)
    {
        postNotification(QcwNotification::Level::Warning, tr("Find References"),
                         tr("The search results view is not available."));
        return;
    }

    QWidget* origin = qobject_cast<QWidget*>(owner->parent());
    if (!origin && viewer)
    {
        origin = viewer->inputWidget();
    }
    if (!origin)
    {
        return;
    }

    searchResults->showSearchResults(origin, result);
}

void SuLspEditorSupportPrivate::goToDefinitionAt(int position)
{
    if (!syncing || !service || !document || !document->document())
    {
        return;
    }

    const QString currentPath = document->path();
    if (currentPath.isEmpty() || currentPath != path)
    {
        return;
    }

    definitionToken =
        service->requestDefinition(currentPath, SuLspConversions::textPosition(document->document(), position));
    if (definitionToken)
    {
        definitionPath = currentPath;
    }
}

void SuLspEditorSupportPrivate::handleDefinitionReady(quint64 token, const QList<SuLocation>& locations)
{
    if (token == 0 || token != definitionToken || !document)
    {
        return;
    }

    definitionToken = 0;
    if (locations.isEmpty() || document->path() != definitionPath)
    {
        return;
    }

    if (locations.size() == 1)
    {
        navigateTo(locations.first());
        return;
    }

    QMenu menu { viewer ? viewer->inputWidget() : nullptr };
    int shown = 0;
    for (const SuLocation& location : locations)
    {
        if (shown >= MaximumDefinitionEntries)
        {
            break;
        }

        QAction* action = menu.addAction(definitionLabel(location));
        action->setToolTip(location.path);
        QObject::connect(action, &QAction::triggered, owner, [this, location]()
        {
            navigateTo(location);
        });
        ++shown;
    }

    menu.exec(QCursor::pos());
}

void SuLspEditorSupportPrivate::navigateTo(const SuLocation& location)
{
    if (!document || !document->document() || location.path.isEmpty())
    {
        return;
    }

    if (document->path() == location.path && viewer)
    {
        QTextCursor cursor { document->document() };
        cursor.setPosition(cursorPositionFor(location, document->document()));
        viewer->setTextCursor(cursor);
        viewer->centerCursor();
        viewer->setFocus(Qt::OtherFocusReason);
        return;
    }

    auto* editorService = SuServices::get<SuEditorService>();
    if (!editorService)
    {
        return;
    }

    QWidget* origin = qobject_cast<QWidget*>(owner->parent());
    if (!origin && viewer)
    {
        origin = viewer->inputWidget();
    }
    if (!origin)
    {
        return;
    }

    // The target inherits this document's language context: a definition in a system/Qt header
    // is then parsed with this project's compile flags, not a session rooted at the header.
    editorService->openFileAt(origin, location.path, location.range.start.line + 1, location.range.start.character + 1,
                              /*center=*/true, path);
}

void SuLspEditorSupportPrivate::updateDefinitionHover(const QPoint& viewportPosition, bool controlPressed)
{
    if (!viewer || !document || !document->document())
    {
        clearDefinitionHover();
        return;
    }

    int start = -1;
    int end = -1;
    if (!controlPressed || !service || !syncing ||
        !identifierRangeAt(document->document(), viewer->positionAt(viewportPosition), &start, &end))
    {
        clearDefinitionHover();
        return;
    }

    if (!definitionHoverActive || start != definitionHoverStart || end != definitionHoverEnd)
    {
        QColor link = viewer->palette().color(QPalette::Link);
        if (!link.isValid())
        {
            link = viewer->palette().color(QPalette::Highlight);
        }

        SuTextDecoration decoration;
        decoration.start = start;
        decoration.length = end - start;
        decoration.foreground = link;
        decoration.underline = SuUnderlineStyle::Single;
        decoration.underlineColor = link;
        viewer->setDecorations(QStringLiteral("lsp/definition-hover"), { decoration });
        definitionHoverStart = start;
        definitionHoverEnd = end;
    }

    if (!definitionHoverActive)
    {
        definitionHoverCursor = viewer->viewportWidget()->cursor();
        definitionHoverActive = true;
    }
    viewer->viewportWidget()->setCursor(Qt::PointingHandCursor);
}

void SuLspEditorSupportPrivate::clearDefinitionHover()
{
    if (!definitionHoverActive)
    {
        return;
    }

    definitionHoverActive = false;
    definitionHoverStart = -1;
    definitionHoverEnd = -1;
    if (!viewer)
    {
        return;
    }

    viewer->clearDecorations(QStringLiteral("lsp/definition-hover"));
    viewer->viewportWidget()->setCursor(definitionHoverCursor);
}

SuLspEditorSupport::SuLspEditorSupport(SuDocument* document, SuTextViewer* viewer, QObject* parent) :
    QObject { parent }, impl { new SuLspEditorSupportPrivate { this, document, viewer } }
{
    if (impl->document && impl->document->document())
    {
        QTextDocument* textDocument = impl->document->document();
        // With a layout (every editor has one), a format-only repaint emits contentsChanged but
        // no contentsChange. Listening to contentsChange ignores those repaints without copying
        // and comparing the whole document for every formatted block. A layout-less document
        // (tests, a document created before its viewer) only emits contentsChanged, so that
        // path keeps the old full-text comparison and ignores identical text.
        QObject::connect(textDocument, &QTextDocument::contentsChange, this, [this](int, int charsRemoved, int charsAdded)
        {
            if (charsRemoved > 0 || charsAdded > 0)
            {
                impl->handleTextChanged();
            }
        });
        QObject::connect(textDocument, &QTextDocument::contentsChanged, this, [this]()
        {
            QTextDocument* target = impl->document ? impl->document->document() : nullptr;
            if (target && !target->documentLayout())
            {
                impl->handleContentsChanged();
            }
        });
    }

    if (impl->document)
    {
        QObject::connect(impl->document, &SuDocument::readOnlyChanged, this, [this](bool readOnly)
        {
            if (readOnly)
            {
                impl->stopSync();
                impl->cancelRequests();
            }
        });
    }

    impl->installFilters();

    if (impl->viewer)
    {
        QWidget* popupParent = qobject_cast<QWidget*>(parent);
        if (!popupParent)
        {
            popupParent = impl->viewer->inputWidget();
        }
        impl->completionPopup = new SuCompletionPopup { popupParent };
        QObject::connect(impl->completionPopup, &SuCompletionPopup::itemClicked, this, [this](int)
        {
            impl->acceptCompletion();
        });
        QObject::connect(impl->viewer, &SuTextViewer::textChanged, this, [this]()
        {
            if (impl->completionPopup && impl->completionPopup->isVisible())
            {
                impl->filterCompletion();
            }
        });
        QObject::connect(impl->viewer, &SuTextViewer::cursorPositionChanged, this, [this]()
        {
            if (impl->completionPopup && impl->completionPopup->isVisible())
            {
                impl->filterCompletion();
            }
            impl->scheduleOccurrences();
        });
        QObject::connect(impl->viewer, &SuTextViewer::selectionChanged, this, [this]()
        {
            impl->scheduleOccurrences();
        });
        QObject::connect(impl->viewer, &SuTextViewer::textChanged, this, [this]()
        {
            impl->clearOccurrences();
            impl->scheduleOccurrences();
        });
    }
}

SuLspEditorSupport::~SuLspEditorSupport()
{
    if (impl)
    {
        if (impl->occurrencesTimer)
        {
            impl->occurrencesTimer->stop();
            delete impl->occurrencesTimer;
            impl->occurrencesTimer = nullptr;
        }
        if (impl->autoCompletionTimer)
        {
            impl->autoCompletionTimer->stop();
            delete impl->autoCompletionTimer;
            impl->autoCompletionTimer = nullptr;
        }
        impl->removeFilters();
        impl->cancelRequests();
        impl->stopSync();
        delete impl;
        impl = nullptr;
    }
}

void SuLspEditorSupport::setLanguageService(SuLanguageService* service)
{
    if (impl->service.data() == service)
    {
        return;
    }

    impl->cancelRequests();
    if (SuLanguageService* oldService = impl->service.data())
    {
        QObject::disconnect(oldService, nullptr, this, nullptr);
    }

    const bool wasSyncing = impl->syncing;
    impl->stopSync();
    impl->service = service;

    if (service)
    {
        QObject::connect(service, &SuLanguageService::hoverReady, this, [this](quint64 token, const SuHover& hover)
        {
            impl->handleHoverReady(token, hover);
        });
        QObject::connect(service, &SuLanguageService::definitionReady, this,
                         [this](quint64 token, const QList<SuLocation>& locations)
        {
            impl->handleDefinitionReady(token, locations);
        });
        QObject::connect(service, &SuLanguageService::completionReady, this,
                         [this](quint64 token, const QList<SuCompletionItem>& items)
        {
            impl->handleCompletionReady(token, items);
        });
        QObject::connect(service, &SuLanguageService::completionResolved, this,
                         [this](quint64 token, const SuCompletionItem& item)
        {
            impl->handleCompletionResolved(token, item);
        });
        QObject::connect(service, &SuLanguageService::referencesReady, this,
                         [this](quint64 token, const QList<SuLocation>& locations)
        {
            impl->handleReferencesReady(token, locations);
        });
        QObject::connect(service, &SuLanguageService::documentHighlightsReady, this,
                         [this](quint64 token, const QList<SuDocumentHighlight>& highlights)
        {
            impl->handleDocumentHighlightsReady(token, highlights);
        });
        QObject::connect(service, &SuLanguageService::formattingReady, this,
                         [this](quint64 token, const QList<SuTextEdit>& edits)
        {
            impl->handleFormattingReady(token, edits);
        });
        QObject::connect(service, &SuLanguageService::codeActionsReady, this,
                         [this](quint64 token, const QList<SuCodeAction>& actions)
        {
            impl->handleCodeActionsReady(token, actions);
        });
        QObject::connect(service, &SuLanguageService::requestFailed, this, [this](quint64 token, const QString&)
        {
            impl->handleRequestFailed(token);
        });
    }

    if (wasSyncing && service)
    {
        impl->startSync();
    }
}

SuLanguageService* SuLspEditorSupport::languageService() const
{
    return impl->service.data();
}

void SuLspEditorSupport::setContextPath(const QString& contextPath)
{
    impl->contextPath = contextPath;
}

void SuLspEditorSupport::documentOpened()
{
    impl->cancelRequests();
    impl->stopSync();
    impl->startSync();
}

void SuLspEditorSupport::documentSaved()
{
    if (impl->syncing && impl->service && impl->document && impl->document->path() == impl->path)
    {
        impl->service->didSave(impl->path);
    }
}

void SuLspEditorSupport::documentPathChanged(const QString& oldPath, const QString& newPath)
{
    Q_UNUSED(oldPath)

    impl->cancelRequests();
    if (impl->syncing)
    {
        impl->stopSync();
    }

    if (impl->document && impl->document->path() == newPath)
    {
        impl->startSync();
    }
}

void SuLspEditorSupport::documentClosed()
{
    impl->cancelRequests();
    impl->stopSync();
}

void SuLspEditorSupport::goToDefinition()
{
    if (impl->viewer)
    {
        impl->goToDefinitionAt(impl->viewer->textCursor().position());
    }
}

void SuLspEditorSupport::goToDefinitionAt(int position)
{
    impl->goToDefinitionAt(position);
}

void SuLspEditorSupport::triggerCompletion()
{
    impl->triggerCompletion();
}

void SuLspEditorSupport::findReferences()
{
    if (impl->viewer)
    {
        impl->findReferencesAt(impl->viewer->textCursor().position());
    }
}

void SuLspEditorSupport::findReferencesAt(int position)
{
    impl->findReferencesAt(position);
}

void SuLspEditorSupport::renameSymbol()
{
    if (!impl->viewer || !impl->document || !impl->document->document())
    {
        return;
    }

    // Rename starts where Find References does: the user reviews the exact references in the
    // panel, then types the new name into the panel's field. The language service never sees a
    // rename request, so the shown result is exactly what the operation edits.
    QTextCursor word = impl->viewer->textCursor();
    if (word.hasSelection())
    {
        const QString selected = word.selectedText().trimmed();
        if (!selected.isEmpty() && !selected.contains(QLatin1Char { ' ' }))
        {
            word.setPosition(word.selectionStart());
            word.setPosition(word.selectionEnd(), QTextCursor::KeepAnchor);
        }
        else
        {
            word.clearSelection();
        }
    }
    if (!word.hasSelection())
    {
        word.select(QTextCursor::WordUnderCursor);
    }

    const QString current = word.selectedText().trimmed();
    if (current.isEmpty())
    {
        impl->postNotification(QcwNotification::Level::Information, tr("Rename Symbol"),
                               tr("Place the cursor on a symbol first."));
        return;
    }

    impl->findReferencesAt(word.selectionStart(), SuSearchTransform::Rename, current);
}

bool SuLspEditorSupport::formatDocument()
{
    return impl->requestFormatting(false);
}

bool SuLspEditorSupport::formatSelection()
{
    return impl->requestFormatting(true);
}

void SuLspEditorSupport::showCodeActions()
{
    impl->requestCodeActions();
}

bool SuLspEditorSupport::isCompletionVisible() const
{
    return impl->completionPopup && impl->completionPopup->isVisible();
}

bool SuLspEditorSupport::isSynchronizing() const
{
    return impl->syncing;
}

QString SuLspEditorSupport::synchronizedPath() const
{
    return impl->path;
}

bool SuLspEditorSupport::eventFilter(QObject* watched, QEvent* event)
{
    if (!impl->viewer)
    {
        return QObject::eventFilter(watched, event);
    }

    if (watched == impl->viewer->viewportWidget())
    {
        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            impl->hideCompletion();
            if (mouse->button() == Qt::LeftButton && mouse->modifiers().testFlag(Qt::ControlModifier))
            {
                const int position = impl->viewer->positionAt(mouse->position().toPoint());
                QTextCursor cursor = impl->viewer->textCursor();
                cursor.setPosition(position);
                impl->viewer->setTextCursor(cursor);
                impl->goToDefinitionAt(position);
                return true;
            }
            break;
        }
        case QEvent::MouseMove:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            impl->updateDefinitionHover(mouse->position().toPoint(), mouse->modifiers().testFlag(Qt::ControlModifier));
            if (impl->hoverToken != 0 && impl->document && impl->document->document())
            {
                int rangeStart = -1;
                int rangeEnd = -1;
                hoverRangeAt(impl->document->document(), impl->viewer->positionAt(mouse->position().toPoint()),
                             &rangeStart, &rangeEnd);
                if (rangeStart != impl->hoverRangeStart || rangeEnd != impl->hoverRangeEnd)
                {
                    // The pointer left the symbol while its answer was pending. Moving inside
                    // the same symbol must not cancel: hand jitter used to drop the request and
                    // leave the tooltip missing until the user hovered the symbol again.
                    impl->hoverToken = 0;
                    impl->hoverGeneration = -1;
                    impl->hoverRangeStart = -1;
                    impl->hoverRangeEnd = -1;
                }
            }
            break;
        }
        case QEvent::Wheel:
            impl->clearDefinitionHover();
            impl->hoverToken = 0;
            impl->hoverGeneration = -1;
            impl->hoverRangeStart = -1;
            impl->hoverRangeEnd = -1;
            impl->hoverShownRangeStart = -1;
            impl->hoverShownRangeEnd = -1;
            impl->hideCompletion();
            break;
        case QEvent::Leave:
            // Leaving the viewport is not a reason to drop the list: moving the mouse onto the
            // popup to pick an item leaves the viewport first, and hiding here made a click
            // impossible. Esc, a click, a scroll or a real focus change still close it.
            impl->clearDefinitionHover();
            impl->hoverToken = 0;
            impl->hoverGeneration = -1;
            impl->hoverRangeStart = -1;
            impl->hoverRangeEnd = -1;
            impl->hoverShownRangeStart = -1;
            impl->hoverShownRangeEnd = -1;
            break;
        default:
            break;
        }
    }
    else if (watched == impl->viewer->inputWidget())
    {
        if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)
        {
            auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_Control)
            {
                if (event->type() == QEvent::KeyPress && impl->viewer->viewportWidget()->underMouse())
                {
                    // Use the pointer's current position: Ctrl may be pressed before the first
                    // mouse move ever reached the filter.
                    const QPoint local = impl->viewer->viewportWidget()->mapFromGlobal(QCursor::pos());
                    impl->updateDefinitionHover(local, true);
                }
                else if (event->type() == QEvent::KeyRelease)
                {
                    impl->clearDefinitionHover();
                }
            }
        }

        if (event->type() == QEvent::KeyPress)
        {
            auto* key = static_cast<QKeyEvent*>(event);
            impl->typingKeyPending = false;
            if (impl->handleCompletionKey(key))
            {
                return true;
            }
            if (key->key() == Qt::Key_Escape)
            {
                QToolTip::hideText();
                impl->hoverToken = 0;
                impl->hoverShownRangeStart = -1;
                impl->hoverShownRangeEnd = -1;
            }

            // A printable key press that the editor is about to insert may start an automatic
            // completion request. The flag is limited to that insertion (cleared on the next
            // event-loop turn) so paste, undo/redo and programmatic edits never trigger.
            const QString typed = key->text();
            if (!typed.isEmpty() && typed.at(0).isPrint() && !key->modifiers().testFlag(Qt::ControlModifier) &&
                !key->modifiers().testFlag(Qt::AltModifier) && !key->modifiers().testFlag(Qt::MetaModifier))
            {
                impl->typingKeyPending = true;
                QTimer::singleShot(0, this, [this]()
                {
                    impl->typingKeyPending = false;
                });
            }
        }
        else if (event->type() == QEvent::FocusOut)
        {
            impl->clearDefinitionHover();
            impl->hoverToken = 0;
            impl->hoverGeneration = -1;
            impl->hoverRangeStart = -1;
            impl->hoverRangeEnd = -1;
            // A non-activating popup or a window-activation change can send a transient
            // FocusOut. Decide on the next event-loop turn, and keep the tooltip when the
            // editor got the focus back in the meantime; hiding it here made hover flash.
            QTimer::singleShot(FocusLossGraceMs, this, [this]()
            {
                if (!impl->viewer || !impl->viewer->inputWidget())
                {
                    return;
                }
                QWidget* input = impl->viewer->inputWidget();
                QWidget* focus = QApplication::focusWidget();
                if (!focus || focus == input || !input->window()->isActiveWindow())
                {
                    return;
                }
                QToolTip::hideText();
                impl->hoverShownRangeStart = -1;
                impl->hoverShownRangeEnd = -1;
            });
            impl->hideCompletionAfterFocusLoss();
        }
    }

    return QObject::eventFilter(watched, event);
}

QT_END_NAMESPACE
