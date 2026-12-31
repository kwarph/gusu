// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTextEditor.h"

#include "SuDocument.h"
#include "SuDocumentSyntax.h"
#include "SuTextEncoding.h"
#include "SuBreakpointManager.h"
#include "SuServices.h"
#include "SuDebugService.h"
#include "SuEditorProblems.h"
#include "SuFoldingController.h"
#include "SuColorScheme.h"
#include "SuEditorSettings.h"
#include "SuEditorThemeManager.h"
#include "SuFindBar.h"
#include "SuFindController.h"
#include "SuEditorActionIds.h"
#include "SuNavigateActionIds.h"
#include "SuEditorTopics.h"
#include "SuSearchTypes.h"
#include "SuTextSearch.h"
#include "SuOutlineProxyModel.h"
#include "SuPlainTextViewer.h"
#include "SuSelectionKeys.h"
#include "SuSyntaxSelection.h"
#include "SuVimHost.h"
#include "SuVimMode.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwTabFolder.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>
#include <QcwWindowActionIds.h>
#include <QcwShortcutRegistry.h>

#include <QApplication>
#include <QAbstractButton>
#include <QAction>
#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QContextMenuEvent>
#include <QFrame>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSettings>
#include <QMap>
#include <QMouseEvent>
#include <QMenu>
#include <QInputDialog>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QMessageBox>
#include <QKeyEvent>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QStringList>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <functional>

QT_BEGIN_NAMESPACE

namespace
{

/// The viewer decoration owner for "all occurrences of the word under the cursor".
constexpr QLatin1String kOccurrencesOwner { "occurrences" };
/// Decorations for the hits of the current Search Results session, published by the panel.
constexpr QLatin1String kSearchResultsOwner { "search/results" };
constexpr int kMaxSearchMatchDecorations = 2000;
/// The viewer decoration owner for the matching bracket / quote under the caret.
constexpr QLatin1String kPairMatchOwner { "pairMatch" };
constexpr int kPairScanLimit = 100000;
constexpr int kMaxOccurrences = 1000;
constexpr int kOccurrenceBackgroundAlpha = 110;
/// The lexical scan walks the whole document on every caret move. Above this size the file is
/// large enough that instant occurrences are not worth a visible pause; semantic occurrences
/// still work where a language service supplies them.
constexpr int kLexicalOccurrenceScanCharacterLimit = 512 * 1024;
/// The matched text is only a hint in the ruler tooltip, so keep it short.
constexpr int kMaxOverviewToolTipText = 40;

QString displayNameOf(const QString& path)
{
    const QFileInfo info { path };
    return info.fileName().isEmpty() ? path : info.fileName();
}

} // namespace

class SuTextEditorPrivate : public SuVimHost
{
    Q_DECLARE_TR_FUNCTIONS(SuTextEditor)
public:
    explicit SuTextEditorPrivate(SuTextEditor* owner);
    ~SuTextEditorPrivate();

    void createActions();
    void setupCommandHandlers();
    void updateTitle();
    void updateTabDirty(bool dirty);
    void updateStatus();
    void setZoomPercent(int percent);
    void updateZoomButton();
    void updateFileDecorationLabel();
    void updateActionStates();
    void applySettings();
    void applyEditorTheme();
    QString indentUnit() const;
    void showContextMenu(const QPoint& globalPosition);
    void publishEvent(QLatin1String topic);
    void publishSelection();
    void publishActivation();
    void clearSelection();
    void clearActivation();
    void expandSelection();
    void shrinkSelection();
    bool selectPairAt(const QPoint& viewportPosition);
    void applySelection(const QTextCursor& cursor);
    void clearSelectionStack();
    void handleExternalChange();
    bool saveToCurrentPath();
    bool saveToNewPath();

    QcwTabFolder* folderContaining() const;

    /// Offers Save As for a buffer whose file was deleted or renamed away on disk.
    void promptSaveAsOnClose(const std::function<void(bool)>& callback);
    /// Allows the next canClose() asks in the current close sequence without prompting again.
    void approveClose();

    bool handleEditorKeyPress(QKeyEvent* event);

    // SuVimHost
    QTextDocument* vimDocument() const override;
    QTextCursor vimCursor() const override;
    QWidget* vimInputWidget() const override;
    void vimToggleFold() override;
    void vimFoldAll() override;
    void vimUnfoldAll() override;
    void vimIndentSelection(bool outdent) override;
    void vimSetBlockSelection(int anchorLine, int anchorColumn, int activeLine, int activeColumn) override;
    void vimClearBlockSelection() override;
    void vimScrollHalfPage(bool down) override;
    void vimScrollPage(bool down) override;
    void vimScrollLine(bool down) override;
    void vimScrollCursor(int where) override;
    bool vimEditFile(const QString& path, bool force, QString* error) override;
    bool vimSaveAs(const QString& path, QString* error) override;
    int vimViewportLine(int where) const override;
    int vimUndoSteps() const override;
    void vimSetCursor(const QTextCursor& cursor) override;
    bool vimReadOnly() const override;
    void vimOpenLine(bool above) override;
    void vimStateChanged() override;
    void vimUndo() override;
    void vimRedo() override;
    bool vimSave(QString* error) override;
    bool vimReload(bool force, QString* error) override;
    void vimRequestClose() override;
    void vimShowCommandLine(QChar prefix) override;
    void vimHideCommandLine() override;
    void vimMessage(const QString& text) override;
    bool vimSearch(const QString& pattern, bool forward, bool wholeWords) override;
    void vimClearSearch() override;

    void updateVimLabel();
    void updateVimCursor();
    void submitVimCommandLine();
    void cancelVimCommandLine();
    void deleteCurrentLine();
    void duplicateCurrentLine();
    void moveCurrentLine(int direction);
    void toggleSelectedLines(const QString& token);
    void toggleSelectedLineEnds(const QString& token);
    void addBlockComment(const QString& start, const QString& end);
    void removeBlockComment(const QString& start, const QString& end);
    void indentSelectedLines(bool outdent);
    void insertAutoIndentedNewline();
    bool autoClosePair(QKeyEvent* event);
    void goToLine();
    void foldAtCursor();
    void unfoldAtCursor();
    void ensureCursorVisibleAfterFold();
    void updateFoldActions();
    void publishNavigationStart();
    void publishNavigation();
    void publishCurrentLocation(QLatin1String topic);
    void navigateProblem(bool forward);
    void updateProblemsStatus();
    void updateBreakpointMarks();
    void syncBreakpointAnchors();
    void updateBreakpointLinesFromAnchors();
    void refreshBreakpointAnchors();
    void applyDebugExecutionLine();
    int debugExecutionLine { 0 };
    void scheduleOccurrenceUpdate();
    void applySearchMatches(const QVariantMap& payload);
    void refreshSearchMatchColors();
    void updateOccurrences();
    void updatePairMatch();
    void applyOccurrenceDecorations(const QList<SuDocumentHighlight>& highlights);
    void publishOccurrenceOverview(const QList<SuTextDecoration>& decorations);
    QString occurrenceWord() const;

public:
    SuTextEditor* owner;
    SuDocument* document { nullptr };
    SuTextViewer* viewer { nullptr };
    SuFindBar* findBar { nullptr };
    SuFindController* findController { nullptr };

    QWidget* statusWidget { nullptr };
    QLabel* vimLabel { nullptr };
    QWidget* vimCommandLine { nullptr };
    QLabel* vimCommandPrefix { nullptr };
    QLineEdit* vimCommandLineEdit { nullptr };
    QStringList vimExHistory;
    QStringList vimSearchHistory;
    int vimHistoryIndex { 0 };
    bool vimHistoryIsSearch { false };
    bool vimHistoryLoaded { false };
    void loadVimHistory();
    void addVimHistory(QChar prefix, const QString& text);
    void navigateVimHistory(int delta);
    void completeVimPath();
    QLabel* vimMessageLabel { nullptr };
    QTimer* vimMessageTimer { nullptr };
    QLabel* positionLabel { nullptr };
    QLabel* formatLabel { nullptr };
    QLabel* stateLabel { nullptr };
    QLabel* fileDecorationLabel { nullptr };
    QLabel* problemsLabel { nullptr };
    QToolButton* zoomButton { nullptr };

    QAction* saveAction { nullptr };
    QAction* saveAsAction { nullptr };
    QAction* undoAction { nullptr };
    QAction* toggleCommentAction { nullptr };
    QAction* toggleEndOfLineCommentAction { nullptr };
    QAction* addBlockCommentAction { nullptr };
    QAction* removeBlockCommentAction { nullptr };
    QAction* foldAllAction { nullptr };
    QAction* unfoldAllAction { nullptr };
    QAction* foldCommentsAction { nullptr };
    QAction* unfoldCommentsAction { nullptr };
    QAction* redoAction { nullptr };
    QAction* cutAction { nullptr };
    QAction* copyAction { nullptr };
    QAction* pasteAction { nullptr };
    QAction* deleteAction { nullptr };
    QAction* selectAllAction { nullptr };
    QAction* expandSelectionAction { nullptr };
    QAction* shrinkSelectionAction { nullptr };
    QAction* findAction { nullptr };
    QAction* replaceAction { nullptr };
    QAction* findNextAction { nullptr };
    QAction* findPreviousAction { nullptr };
    QAction* nextProblemAction { nullptr };
    QAction* previousProblemAction { nullptr };
    QAction* zoomInAction { nullptr };
    QAction* zoomOutAction { nullptr };
    QAction* zoomResetAction { nullptr };
    SuEditorProblems* problems { nullptr };
    QTimer* occurrenceTimer { nullptr };
    SuTextEditor::SuOccurrenceMode occurrenceMode { SuTextEditor::SuOccurrenceMode::Lexical };
    QList<SuDocumentHighlight> semanticOccurrences;
    QMap<QString, SuEditorDecoration> fileDecorations;
    QString snapshotTitle;
    QHash<QString, QcwCommandHandler*> commandHandlers;
    QPointer<SuOutlineProxyModel> outlineModel;
    SuEditorSettings settings;
    int zoomPercent { 100 };
    std::unique_ptr<SuVimMode> vim;
    QList<QTextCursor> selectionStack;
    bool applyingSelection { false };
    bool applyingTheme { false };
    /// The document's tree-sitter session, installed by a language plugin in documentOpened().
    /// It is destroyed before the document in ~SuTextEditorPrivate().
    std::unique_ptr<SuDocumentSyntax> syntax;
    /// The fold ranges of that session; destroyed before the session.
    std::unique_ptr<SuFoldingController> folding;
    /// One cursor per breakpoint of this file. QTextCursor positions follow edits, which is what
    /// keeps a breakpoint on its source line when lines are inserted or removed above it.
    QHash<QString, QTextCursor> breakpointAnchors;
    bool refreshingBreakpointAnchors { false };
    bool documentReloading { false };

    SuViewerState pendingViewState;
    QMetaObject::Connection currentViewConnection;
    bool hasPendingViewState { false };
    bool externalPromptActive { false };
    bool reloadPending { false };
    int reloadAnchor { 0 };
    int reloadPosition { 0 };
    SuViewerState reloadViewState;
    /// Bumped by every reload capture and by every explicit reveal, so a view-state restore
    /// queued for the layout pass cannot scroll back over a reveal that came after it.
    quint64 reloadViewGeneration { 0 };
    bool closeApproved { false };
};

QMenu* SuTextEditor::createContextMenu()
{
    auto* menu = new QMenu { this };
    populateContextMenu(menu);
    emit contextMenuAboutToShow(menu, filePath());
    return menu;
}

void SuTextEditor::populateContextMenu(QMenu* menu)
{
    if (!menu)
    {
        return;
    }

    menu->addAction(impl->saveAction);
    menu->addAction(impl->saveAsAction);

    auto* encodingMenu = menu->addMenu(tr("Encoding"));
    encodingMenu->setObjectName(QStringLiteral("encodingMenu"));
    encodingMenu->setEnabled(!isSnapshot());
    const auto addEncodingMenu = [encodingMenu,
                                  this](const QString& title, const QString& objectName,
                                        const std::function<bool(const QString&, QString*)>& action) -> QMenu*
    {
        auto* submenu = encodingMenu->addMenu(title);
        submenu->setObjectName(objectName);
        for (const QString& encoding : SuTextEncoding::availableEncodings())
        {
            QAction* choice = submenu->addAction(SuTextEncoding::displayName(encoding));
            choice->setObjectName(objectName + QLatin1Char('_') + encoding);
            QObject::connect(choice, &QAction::triggered, this, [this, encoding, action, title]()
            {
                QString error;
                if (!action(encoding, &error) && !error.isEmpty())
                {
                    QMessageBox::warning(this, title, error);
                }
            });
        }
        return submenu;
    };
    QMenu* reopenMenu = addEncodingMenu(tr("Reopen with Encoding"), QStringLiteral("reopenEncodingMenu"),
                                        [this](const QString& encoding, QString* error)
    {
        return reopenWithEncoding(encoding, error);
    });
    reopenMenu->setEnabled(!isSnapshot() && !filePath().isEmpty());
    QMenu* saveEncodingMenu = addEncodingMenu(tr("Save with Encoding"), QStringLiteral("saveEncodingMenu"),
                                              [this](const QString& encoding, QString* error)
    {
        return saveWithEncoding(encoding, error);
    });
    saveEncodingMenu->setEnabled(!isSnapshot() && !isReadOnly() && !filePath().isEmpty());
    QMenu* convertMenu = addEncodingMenu(tr("Convert to Encoding"), QStringLiteral("convertEncodingMenu"),
                                         [this](const QString& encoding, QString* error)
    {
        return convertToEncoding(encoding, error);
    });
    convertMenu->setEnabled(!isSnapshot() && !isReadOnly());

    menu->addSeparator();
    menu->addAction(impl->undoAction);
    menu->addAction(impl->redoAction);
    menu->addSeparator();
    menu->addAction(impl->cutAction);
    menu->addAction(impl->copyAction);
    menu->addAction(impl->pasteAction);
    menu->addAction(impl->deleteAction);
    menu->addSeparator();
    menu->addAction(impl->selectAllAction);
    menu->addAction(impl->expandSelectionAction);
    menu->addAction(impl->shrinkSelectionAction);
    menu->addSeparator();
    if (supportsLineComments())
    {
        menu->addAction(impl->toggleCommentAction);
        menu->addAction(impl->toggleEndOfLineCommentAction);
    }
    if (supportsBlockComments())
    {
        menu->addAction(impl->addBlockCommentAction);
        menu->addAction(impl->removeBlockCommentAction);
    }
    if (impl->folding)
    {
        menu->addSeparator();
        menu->addAction(impl->foldAllAction);
        menu->addAction(impl->unfoldAllAction);
        if (supportsLineComments() || supportsBlockComments())
        {
            menu->addAction(impl->foldCommentsAction);
            menu->addAction(impl->unfoldCommentsAction);
        }
    }
    menu->addSeparator();
    menu->addAction(impl->findAction);
    menu->addAction(impl->replaceAction);
    menu->addAction(impl->findNextAction);
    menu->addAction(impl->findPreviousAction);
    menu->addSeparator();
    menu->addAction(impl->nextProblemAction);
    menu->addAction(impl->previousProblemAction);
}

void SuTextEditorPrivate::publishEvent(QLatin1String topic)
{
    QVariantMap payload;
    if (!document->path().isEmpty())
    {
        payload.insert(QString(SuEditorTopics::PathKey), document->path());
    }

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString(topic), payload);
    }
}

void SuTextEditorPrivate::publishSelection()
{
    QcwWindow* window = owner->owningWindow();
    QcwTopicService* topics = window ? window->topicService() : nullptr;
    if (!topics || window->currentView() != owner)
    {
        return;
    }

    const QString path = document ? document->path() : QString {};
    if (path.isEmpty() || !document->document())
    {
        topics->publish(QString(SuSelectionKeys::SelectionTopic), {});
        return;
    }

    const QTextCursor cursor = viewer->textCursor();
    QVariantMap payload;
    payload.insert(QString(SuSelectionKeys::Kind), QString(SuSelectionKeys::TextKind));
    payload.insert(QString(SuSelectionKeys::Path), path);
    payload.insert(QString(SuSelectionKeys::Position), cursor.position());
    payload.insert(QString(SuSelectionKeys::Anchor), cursor.anchor());
    payload.insert(QString(SuSelectionKeys::Revision), document->document()->revision());
    topics->publish(QString(SuSelectionKeys::SelectionTopic), payload);
}

void SuTextEditorPrivate::publishActivation()
{
    QcwWindow* window = owner->owningWindow();
    QcwTopicService* topics = window ? window->topicService() : nullptr;
    if (!topics || window->currentView() != owner)
    {
        return;
    }

    QVariantMap payload;
    const QString path = document ? document->path() : QString {};
    if (!path.isEmpty())
    {
        payload.insert(QString(SuSelectionKeys::Path), path);
    }
    topics->publish(QString(SuSelectionKeys::CurrentEditorTopic), payload);
}

void SuTextEditorPrivate::clearActivation()
{
    QcwWindow* window = owner->owningWindow();
    QcwTopicService* topics = window ? window->topicService() : nullptr;
    if (!topics || window->currentView() == owner)
    {
        return;
    }

    // Another editor (text or a non-text editor such as the image viewer) publishes its own
    // activation and must win; only a non-editor view leaves the topic without a subject.
    if (qobject_cast<SuEditor*>(window->currentView()))
    {
        return;
    }

    topics->publish(QString(SuSelectionKeys::CurrentEditorTopic), {});
}

void SuTextEditorPrivate::clearSelection()
{
    QcwWindow* window = owner->owningWindow();
    QcwTopicService* topics = window ? window->topicService() : nullptr;
    if (!topics)
    {
        return;
    }

    if (window->currentView() != owner && window->currentView())
    {
        return;
    }

    topics->publish(QString(SuSelectionKeys::SelectionTopic), {});
}

void SuTextEditorPrivate::clearSelectionStack()
{
    selectionStack.clear();
}

void SuTextEditorPrivate::applySelection(const QTextCursor& cursor)
{
    if (!viewer)
    {
        return;
    }

    // The cursor/selection signals must not clear the stack this call is building.
    applyingSelection = true;
    viewer->setTextCursor(cursor);
    viewer->inputWidget()->setFocus(Qt::OtherFocusReason);
    applyingSelection = false;
}

void SuTextEditorPrivate::expandSelection()
{
    if (!viewer || !document || !document->document())
    {
        return;
    }

    const QTextCursor current = viewer->textCursor();
    const int start = current.selectionStart();
    const int end = current.selectionEnd();

    if (start == end)
    {
        QTextCursor word = current;
        word.select(QTextCursor::WordUnderCursor);
        if (word.hasSelection() && word.selectionEnd() > word.selectionStart() &&
            !word.selectedText().trimmed().isEmpty())
        {
            selectionStack.append(current);
            applySelection(word);
            return;
        }

        QTextCursor line = current;
        line.select(QTextCursor::LineUnderCursor);
        if (line.hasSelection() && (line.selectionStart() != start || line.selectionEnd() != end))
        {
            selectionStack.append(current);
            applySelection(line);
            return;
        }
    }

    if (syntax && syntax->isAvailable() && syntax->tree())
    {
        if (auto range = suExpandedSelection(*syntax->tree(), start, end))
        {
            if (range->start != start || range->end != end)
            {
                QTextCursor next(document->document());
                next.setPosition(range->start);
                next.setPosition(range->end, QTextCursor::KeepAnchor);
                selectionStack.append(current);
                applySelection(next);
                return;
            }
        }
    }

    // No syntax (large file, missing grammar) or the tree already gives the same range:
    // use the plain line -> block -> document ladder.
    const auto expandTo = [&](QTextCursor next)
    {
        if (next.selectionStart() == start && next.selectionEnd() == end)
        {
            return false;
        }
        selectionStack.append(current);
        applySelection(next);
        return true;
    };

    QTextCursor line = current;
    line.select(QTextCursor::LineUnderCursor);
    if (expandTo(line))
    {
        return;
    }

    QTextCursor block = current;
    block.select(QTextCursor::BlockUnderCursor);
    if (expandTo(block))
    {
        return;
    }

    QTextCursor all = current;
    all.select(QTextCursor::Document);
    expandTo(all);
}

void SuTextEditorPrivate::shrinkSelection()
{
    if (!viewer || selectionStack.isEmpty())
    {
        return;
    }

    const QTextCursor previous = selectionStack.takeLast();
    applySelection(previous);
}

bool SuTextEditorPrivate::selectPairAt(const QPoint& viewportPosition)
{
    if (!viewer || !syntax || !syntax->isAvailable() || !syntax->tree() || !document || !document->document())
    {
        return false;
    }

    QTextDocument* textDocument = document->document();
    const int position = viewer->positionAt(viewportPosition);
    if (position < 0)
    {
        return false;
    }

    const auto isDelimiter = [textDocument](int candidate)
    {
        if (candidate < 0 || candidate >= textDocument->characterCount())
        {
            return false;
        }
        const QChar character = textDocument->characterAt(candidate);
        return character == QLatin1Char { '{' } || character == QLatin1Char { '}' } ||
               character == QLatin1Char { '[' } || character == QLatin1Char { ']' } ||
               character == QLatin1Char { '(' } || character == QLatin1Char { ')' } ||
               character == QLatin1Char { '"' } || character == QLatin1Char { '\'' } ||
               character == QLatin1Char { '`' };
    };

    // A click on the right half of a character maps to the position after it; check that
    // position first, then the character just before it.
    int delimiter = -1;
    if (isDelimiter(position))
    {
        delimiter = position;
    }
    else if (isDelimiter(position - 1))
    {
        delimiter = position - 1;
    }
    if (delimiter < 0)
    {
        return false;
    }

    const auto range = suPairContentSelection(*syntax->tree(), delimiter);
    if (!range || range->end <= range->start)
    {
        return false;
    }

    QTextCursor cursor { textDocument };
    cursor.setPosition(range->start);
    cursor.setPosition(range->end, QTextCursor::KeepAnchor);
    selectionStack.clear();
    applySelection(cursor);
    return true;
}

void SuTextEditorPrivate::handleExternalChange()
{
    if (!document->isModified())
    {
        // A clean document reloaded itself; if the file was removed the text stays as it is and
        // a later save recreates it.
        updateStatus();
        updateActionStates();
        return;
    }

    if (externalPromptActive)
    {
        return;
    }

    const QString path = document->path();
    const bool missing = !QFileInfo::exists(path);

    externalPromptActive = true;
    auto* box = new QMessageBox {
        QMessageBox::Warning, tr("File Changed"),
        missing ? tr("%1 was removed from disk while it has unsaved changes.").arg(displayNameOf(path)) :
                  tr("%1 changed on disk while it has unsaved changes.").arg(displayNameOf(path)),
        QMessageBox::NoButton, owner
    };
    QAbstractButton* reloadButton = box->addButton(tr("&Reload"), QMessageBox::DestructiveRole);
    auto* keepButton = box->addButton(tr("&Keep My Changes"), QMessageBox::RejectRole);
    box->setDefaultButton(keepButton);
    box->setAttribute(Qt::WA_DeleteOnClose);

    QObject::connect(box, &QMessageBox::finished, owner, [this, box, reloadButton]()
    {
        externalPromptActive = false;
        if (box->clickedButton() != reloadButton)
        {
            return;
        }

        QString error;
        if (!document->reload(&error))
        {
            QMessageBox::warning(owner, tr("Reload File"), error);
        }

        viewer->setReadOnly(document->isReadOnly());
        updateStatus();
        updateActionStates();
    });
    box->open();
}

bool SuTextEditorPrivate::saveToCurrentPath()
{
    if (document->path().isEmpty())
    {
        return saveToNewPath();
    }

    QString error;
    if (!owner->saveDocument(&error))
    {
        QMessageBox::warning(owner, tr("Save File"), error);
        return false;
    }

    return true;
}

bool SuTextEditorPrivate::saveToNewPath()
{
    const QString path = QFileDialog::getSaveFileName(owner, tr("Save As"), document->path());
    if (path.isEmpty())
    {
        return false;
    }

    const QString oldPath = document->path();
    QString error;
    if (!document->saveAs(path, &error))
    {
        QMessageBox::warning(owner, tr("Save File"), error);
        return false;
    }

    owner->refreshTitle();
    updateStatus();
    updateActionStates();
    publishEvent(SuEditorTopics::Saved);
    publishEvent(SuEditorTopics::PathChanged);
    owner->saved();
    if (oldPath != document->path())
    {
        owner->documentPathChanged(oldPath, document->path());
    }
    owner->documentSaved(document->path());
    return true;
}

SuTextEditor::SuTextEditor(QWidget* parent) :
    SuEditor { parent }, impl { new SuTextEditorPrivate { this } }
{
    impl->viewer->inputWidget()->installEventFilter(this);
    impl->vimCommandLineEdit->installEventFilter(this);
    if (impl->viewer->viewportWidget())
    {
        impl->viewer->viewportWidget()->installEventFilter(this);
    }
    impl->applySettings();
    connect(impl->viewer, &SuTextViewer::foldMarkerClicked, this, [this](int blockNumber)
    {
        if (!impl->folding)
        {
            return;
        }
        impl->folding->toggleAt(blockNumber);
        impl->ensureCursorVisibleAfterFold();
    });
    // Find, a Problems jump or any other navigation can land in a hidden block; the cursor is
    // never allowed to sit out of sight, so the range around it unfolds.
    connect(impl->viewer, &SuTextViewer::cursorPositionChanged, this, [this]()
    {
        if (!impl->folding || !impl->viewer)
        {
            return;
        }
        const QTextBlock block = impl->viewer->textCursor().block();
        if (block.isValid() && !block.isVisible())
        {
            impl->folding->unfoldPosition(block.position());
        }
    });
    // Expand/Shrink keep a stack of previous selections. Any other selection change (mouse,
    // keyboard, Find, navigation, a double-click pair) starts a new chain; guard the editor's
    // own setTextCursor calls so they do not erase the stack they are building.
    connect(impl->viewer, &SuTextViewer::cursorPositionChanged, this, [this]()
    {
        if (!impl->applyingSelection)
        {
            impl->selectionStack.clear();
        }
    });
    connect(impl->viewer, &SuTextViewer::selectionChanged, this, [this]()
    {
        if (!impl->applyingSelection)
        {
            impl->selectionStack.clear();
        }
    });
    connect(impl->viewer, &SuTextViewer::textChanged, this, [this]()
    {
        impl->selectionStack.clear();
    });
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString { SuEditorSettings::ChangedTopic }, this, [this](const QVariantMap&)
        {
            impl->applySettings();
        });
        topics->subscribe(QString { SuEditorThemeManager::ChangedTopic }, this, [this](const QVariantMap&)
        {
            impl->applySettings();
        });
    }
}

SuTextEditor::~SuTextEditor()
{
    if (!impl)
    {
        return;
    }

    QObject::disconnect(impl->currentViewConnection);
    if (!impl->document->path().isEmpty() && QCoreApplication::instance())
    {
        impl->publishEvent(SuEditorTopics::Closed);
    }

    delete impl;
}

QTextDocument* SuTextEditor::document() const
{
    return impl->document->document();
}

void SuTextEditor::openPath(const QString& path)
{
    if (path.isEmpty())
    {
        return;
    }

    impl->selectionStack.clear();
    impl->breakpointAnchors.clear();
    impl->fileDecorations.clear();
    impl->snapshotTitle.clear();
    const QString previousPath = impl->document->path();
    impl->document->load(path);

    // A different file starts at its top. SuDocument::load() reports the switch through the same
    // aboutToReload()/reloaded() pair a reload uses, so the reload path captured the *previous*
    // file's caret and view and queued their restore for the layout pass; that position belongs
    // to a document this tab no longer shows, so the queued restore is dropped here (the caret
    // moves to the top below). Reloading the path the tab already shows keeps its capture, which
    // is what puts the reader back where they were when the file changed on disk.
    if (impl->document->path() != previousPath)
    {
        ++impl->reloadViewGeneration;
    }

    if (impl->vim)
    {
        impl->vim->reset();
        impl->vimHideCommandLine();
    }
    impl->viewer->setReadOnly(impl->document->isReadOnly());
    impl->syncBreakpointAnchors();

    QTextCursor cursor = impl->viewer->textCursor();
    cursor.movePosition(QTextCursor::Start);
    impl->viewer->setTextCursor(cursor);

    impl->updateTitle();
    impl->updateFileDecorationLabel();
    impl->updateStatus();
    impl->updateActionStates();
    impl->publishEvent(SuEditorTopics::Opened);
    impl->publishSelection();
    impl->publishActivation();
    impl->debugExecutionLine = 0;
    impl->viewer->clearDecorations(QStringLiteral("debugExecution"));
    impl->viewer->clearGutterMarks(QStringLiteral("debugExecution"));
    // The new document invalidates the old file's search/occurrence marks; the panel republishes
    // the search hits for the current editor after the tab switch.
    impl->viewer->clearOverviewMarks(QString(kSearchResultsOwner));
    impl->viewer->clearOverviewMarks(QString(kOccurrencesOwner));
    impl->updateBreakpointMarks();
    documentOpened(path);
}

void SuTextEditor::setSnapshotTitle(const QString& title)
{
    if (!impl)
    {
        return;
    }
    impl->snapshotTitle = title;
    impl->updateTitle();
}

bool SuTextEditor::openSnapshot(const QString& path, const QString& text, const QString& readOnlyReason)
{
    if (!impl || !impl->document || !impl->viewer || path.isEmpty())
    {
        return false;
    }

    impl->selectionStack.clear();
    impl->breakpointAnchors.clear();
    impl->fileDecorations.clear();
    impl->document->loadSnapshot(path, text, readOnlyReason);
    if (impl->vim)
    {
        impl->vim->reset();
        impl->vimHideCommandLine();
    }
    impl->viewer->setReadOnly(true);

    QTextCursor cursor = impl->viewer->textCursor();
    cursor.movePosition(QTextCursor::Start);
    impl->viewer->setTextCursor(cursor);

    impl->updateTitle();
    impl->updateFileDecorationLabel();
    impl->updateStatus();
    impl->updateActionStates();

    impl->debugExecutionLine = 0;
    impl->viewer->clearDecorations(QStringLiteral("debugExecution"));
    impl->viewer->clearGutterMarks(QStringLiteral("debugExecution"));
    impl->viewer->clearOverviewMarks(QString(kSearchResultsOwner));
    impl->viewer->clearOverviewMarks(QString(kOccurrencesOwner));
    impl->updateBreakpointMarks();

    // A snapshot is not a workspace file: do not publish the editor topics that drive Link with
    // Editor, recent files or the VCS decorations.
    documentSnapshotOpened(path);
    return true;
}

QString SuTextEditor::filePath() const
{
    return impl->document->path();
}

int SuTextEditor::currentBlock() const
{
    auto* viewer = textViewer();
    return viewer ? viewer->textCursor().blockNumber() : -1;
}

int SuTextEditor::currentColumn() const
{
    auto* viewer = textViewer();
    return viewer ? viewer->textCursor().positionInBlock() : -1;
}

int SuTextEditor::currentOffset() const
{
    auto* viewer = textViewer();
    return viewer ? viewer->textCursor().position() : -1;
}

bool SuTextEditor::saveDocument(QString* error)
{
    if (!impl->document->save(error))
    {
        return false;
    }

    impl->refreshBreakpointAnchors();
    impl->updateStatus();
    impl->updateActionStates();
    impl->publishEvent(SuEditorTopics::Saved);
    documentSaved(impl->document->path());
    emit saved();
    return true;
}

bool SuTextEditor::reloadDocument(QString* error)
{
    if (!impl->document)
    {
        return false;
    }
    if (impl->document->isSnapshot())
    {
        if (error)
        {
            *error = tr("A historical version cannot be reloaded.");
        }
        return false;
    }
    if (!impl->document->reload(error))
    {
        return false;
    }
    if (impl->vim)
    {
        impl->vim->reset();
        impl->vimHideCommandLine();
    }
    impl->refreshBreakpointAnchors();
    impl->updateStatus();
    impl->updateActionStates();
    return true;
}

QString SuTextEditor::textEncoding() const
{
    return impl && impl->document ? impl->document->encoding() : QString {};
}

bool SuTextEditor::reopenWithEncoding(const QString& encoding, QString* error)
{
    if (!impl || !impl->document)
    {
        return false;
    }
    if (impl->document->isSnapshot())
    {
        if (error)
        {
            *error = tr("A historical version cannot be reopened.");
        }
        return false;
    }
    if (impl->document->path().isEmpty())
    {
        if (error)
        {
            *error = tr("Save the file before changing its encoding.");
        }
        return false;
    }
    if (impl->document->isModified() &&
        QMessageBox::warning(
            this, tr("Reopen with Encoding"),
            tr("Discard unsaved changes and reopen %1 as %2?")
                .arg(QFileInfo { impl->document->path() }.fileName(), SuTextEncoding::displayName(encoding)),
            QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Discard)
    {
        return false;
    }
    if (!impl->document->reopenWithEncoding(encoding, error))
    {
        return false;
    }
    if (impl->vim)
    {
        impl->vim->reset();
        impl->vimHideCommandLine();
    }
    impl->refreshBreakpointAnchors();
    if (impl->viewer)
    {
        impl->viewer->setReadOnly(impl->document->isReadOnly());
    }
    impl->updateStatus();
    impl->updateActionStates();
    return true;
}

bool SuTextEditor::saveWithEncoding(const QString& encoding, QString* error)
{
    if (!impl || !impl->document)
    {
        return false;
    }
    if (impl->document->isSnapshot())
    {
        if (error)
        {
            *error = tr("A historical version cannot be saved.");
        }
        return false;
    }
    if (!impl->document->saveWithEncoding(encoding, error))
    {
        return false;
    }
    impl->refreshBreakpointAnchors();
    impl->updateStatus();
    impl->updateActionStates();
    impl->publishEvent(SuEditorTopics::Saved);
    documentSaved(impl->document->path());
    emit saved();
    return true;
}

bool SuTextEditor::convertToEncoding(const QString& encoding, QString* error)
{
    if (!impl || !impl->document)
    {
        return false;
    }
    if (impl->document->isSnapshot())
    {
        if (error)
        {
            *error = tr("A historical version cannot be changed.");
        }
        return false;
    }
    if (!impl->document->convertToEncoding(encoding, error))
    {
        return false;
    }
    impl->refreshBreakpointAnchors();
    impl->updateStatus();
    impl->updateActionStates();
    return true;
}

bool SuTextEditor::isModified() const
{
    return impl->document->isModified();
}

bool SuTextEditor::isReadOnly() const
{
    return impl->document && impl->document->isReadOnly();
}

bool SuTextEditor::isSnapshot() const
{
    return impl->document && impl->document->isSnapshot();
}

QString SuTextEditor::selectedText() const
{
    if (!impl->viewer)
    {
        return {};
    }
    QString text = impl->viewer->textCursor().selectedText();
    text.replace(QChar::ParagraphSeparator, QLatin1Char { '\n' });
    return text;
}

void SuTextEditor::expandSelection()
{
    if (impl)
    {
        impl->expandSelection();
    }
}

void SuTextEditor::shrinkSelection()
{
    if (impl)
    {
        impl->shrinkSelection();
    }
}

void SuTextEditor::focusEditor()
{
    if (impl && impl->viewer)
    {
        impl->viewer->inputWidget()->setFocus(Qt::OtherFocusReason);
    }
}

QString SuTextEditor::text() const
{
    return impl->document->document()->toPlainText();
}

void SuTextEditor::revealPosition(int position, bool center)
{
    // A reveal is the reader's position, so it outranks a view-state restore queued by a reload.
    ++impl->reloadViewGeneration;
    impl->publishNavigationStart();

    QTextCursor cursor = impl->viewer->textCursor();
    const int lastPosition = qMax(0, impl->document->document()->characterCount() - 1);
    const int target = qBound(0, position, lastPosition);
    if (impl->folding)
    {
        impl->folding->unfoldPosition(target);
    }
    cursor.setPosition(target);
    impl->viewer->setTextCursor(cursor);
    impl->viewer->setFocus(Qt::OtherFocusReason);
    if (center)
    {
        impl->viewer->centerCursor();
    }
    impl->publishNavigation();
}

void SuTextEditor::revealRange(int start, int end)
{
    const int lastPosition = qMax(0, impl->document->document()->characterCount() - 1);
    const int first = qBound(0, start, lastPosition);
    const int last = qBound(first, end, lastPosition);
    if (impl->folding)
    {
        impl->folding->unfoldPosition(first);
        impl->folding->unfoldPosition(last);
    }
    if (last <= first)
    {
        revealPosition(first);
        return;
    }

    ++impl->reloadViewGeneration;
    impl->publishNavigationStart();

    // Center on the start line first: with a selection the cursor sits at its end, and a
    // multi-line hit would otherwise center the last line instead of the revealed match.
    QTextCursor caret { impl->document->document() };
    caret.setPosition(first);
    impl->viewer->setTextCursor(caret);
    impl->viewer->centerCursor();

    QTextCursor selection { impl->document->document() };
    selection.setPosition(first);
    selection.setPosition(last, QTextCursor::KeepAnchor);
    impl->viewer->setTextCursor(selection);
    impl->viewer->setFocus(Qt::OtherFocusReason);
    impl->publishNavigation();
}

int SuTextEditor::positionAt(int line, int column) const
{
    const QTextBlock block = impl->document->document()->findBlockByNumber(qMax(0, line - 1));
    if (!block.isValid())
    {
        return 0;
    }

    const int offset = qMax(0, column - 1);
    return block.position() + qMin(offset, qMax(0, block.length() - 1));
}

int SuTextEditor::applyTextEdits(const QList<SuTextEdit>& edits)
{
    if (!impl || !impl->document)
    {
        return 0;
    }

    return impl->document->applyTextEdits(edits);
}

void SuTextEditor::refreshTitle()
{
    impl->updateTitle();
}

void SuTextEditor::setFileDecoration(const QString& owner, const SuEditorDecoration& decoration)
{
    if (!impl)
    {
        return;
    }

    if (decoration.badge.isEmpty() && decoration.toolTip.isEmpty() && !decoration.textColor.isValid())
    {
        clearFileDecoration(owner);
        return;
    }

    impl->fileDecorations.insert(owner, decoration);
    impl->updateTitle();
    impl->updateFileDecorationLabel();
}

void SuTextEditor::setLineChangeBars(const QString& owner, const QList<SuLineChangeBar>& bars)
{
    if (impl->viewer)
    {
        impl->viewer->setLineChangeBars(owner, bars);
    }
}

void SuTextEditor::setInlineAnnotations(const QString& owner, const QHash<int, SuInlineAnnotation>& annotations)
{
    if (impl->viewer)
    {
        impl->viewer->setInlineAnnotations(owner, annotations);
    }
}

void SuTextEditor::clearInlineAnnotations(const QString& owner)
{
    if (impl->viewer)
    {
        impl->viewer->clearInlineAnnotations(owner);
    }
}

QHash<int, SuInlineAnnotation> SuTextEditor::inlineAnnotations(const QString& owner) const
{
    return impl->viewer ? impl->viewer->inlineAnnotations(owner) : QHash<int, SuInlineAnnotation> {};
}

void SuTextEditor::clearLineChangeBars(const QString& owner)
{
    if (impl->viewer)
    {
        impl->viewer->clearLineChangeBars(owner);
    }
}

void SuTextEditor::clearFileDecoration(const QString& owner)
{
    if (!impl)
    {
        return;
    }

    if (impl->fileDecorations.remove(owner) > 0)
    {
        impl->updateTitle();
        impl->updateFileDecorationLabel();
    }
}

void SuTextEditor::fileMoved(const QString& newPath)
{
    const QString oldPath = impl->document->path();
    impl->document->setPath(newPath);
    impl->updateStatus();
    impl->updateActionStates();
    impl->publishEvent(SuEditorTopics::PathChanged);
    impl->publishSelection();
    if (oldPath != newPath)
    {
        documentPathChanged(oldPath, newPath);
    }
}

SuDocument* SuTextEditor::textDocument() const
{
    return impl->document;
}

SuTextViewer* SuTextEditor::textViewer() const
{
    return impl ? impl->viewer : nullptr;
}

SuOutlineProxyModel* SuTextEditor::outlineModel()
{
    if (!impl)
    {
        return nullptr;
    }

    if (!impl->outlineModel)
    {
        impl->outlineModel = createOutlineModel();
    }

    return impl->outlineModel.data();
}

SuOutlineProxyModel* SuTextEditor::createOutlineModel()
{
    return nullptr;
}

void SuTextEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
}

void SuTextEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
}

void SuTextEditor::documentSaved(const QString& path)
{
    Q_UNUSED(path)
}

void SuTextEditor::documentPathChanged(const QString& oldPath, const QString& newPath)
{
    Q_UNUSED(oldPath)
    Q_UNUSED(newPath)
}

SuFindBar* SuTextEditor::findBar() const
{
    return impl->findBar;
}

SuFindController* SuTextEditor::findController() const
{
    return impl->findController;
}

void SuTextEditor::showFind()
{
    if (impl && impl->findController)
    {
        impl->findController->showFind();
    }
}

void SuTextEditor::showReplace()
{
    if (impl && impl->findController)
    {
        impl->findController->showReplace();
    }
}

void SuTextEditor::findNext()
{
    if (impl && impl->findController)
    {
        impl->findController->findNext();
    }
}

void SuTextEditor::findPrevious()
{
    if (impl && impl->findController)
    {
        impl->findController->findPrevious();
    }
}

SuDocumentSyntax* SuTextEditor::documentSyntax() const
{
    return impl ? impl->syntax.get() : nullptr;
}

void SuTextEditor::setDocumentSyntax(std::unique_ptr<SuDocumentSyntax> syntax)
{
    impl->selectionStack.clear();
    impl->folding.reset();
    impl->syntax = std::move(syntax);

    if (!impl->viewer)
    {
        return;
    }
    if (!impl->syntax || (!impl->syntax->isAvailable() && !impl->syntax->isSizeCapped()))
    {
        impl->viewer->setFoldMarkers({});
        impl->updateFoldActions();
        return;
    }

    impl->folding = std::make_unique<SuFoldingController>(impl->document->document(), impl->syntax.get());
    connect(impl->folding.get(), &SuFoldingController::changed, this, [this]()
    {
        if (impl->viewer && impl->folding)
        {
            impl->viewer->setFoldMarkers(impl->folding->markers());
        }
        impl->updateFoldActions();
    });
    impl->viewer->setFoldMarkers(impl->folding->markers());
    impl->updateFoldActions();
}

SuFoldingController* SuTextEditor::foldingController() const
{
    return impl ? impl->folding.get() : nullptr;
}

SuEditorProblems* SuTextEditor::problemsProjection() const
{
    return impl ? impl->problems : nullptr;
}

QHash<QString, QcwCommandHandler*> SuTextEditor::commandHandlers() const
{
    return impl->commandHandlers;
}

QWidget* SuTextEditor::statusBarWidget() const
{
    return impl->statusWidget;
}

void SuTextEditor::canClose(const std::function<void(bool)>& callback)
{
    // The window and its tab folder can both ask while one close is being decided. A second ask
    // that follows an accepted close belongs to the same close sequence; do not ask again.
    if (impl->closeApproved)
    {
        callback(true);
        return;
    }

    // A file that no longer exists on disk needs a decision even when the buffer is clean: the
    // text in the tab is all that is left of it, so closing would throw it away silently.
    if (impl->document->isMissingOnDisk())
    {
        impl->promptSaveAsOnClose(callback);
        return;
    }

    if (!impl->document->isModified() || impl->document->isReadOnly())
    {
        callback(true);
        return;
    }

    QMessageBox box { QMessageBox::Warning, tr("Unsaved Changes"),
                      tr("Save changes to %1 before closing?").arg(displayNameOf(impl->document->path())),
                      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this };
    box.setDefaultButton(QMessageBox::Save);

    const int result = box.exec();
    if (result == QMessageBox::Save)
    {
        QString error;
        if (saveDocument(&error))
        {
            impl->approveClose();
            callback(true);
        }
        else
        {
            QMessageBox::critical(this, tr("Save File"), error);
            callback(false);
        }
        return;
    }

    const bool allowed = result != QMessageBox::Cancel;
    if (allowed)
    {
        impl->approveClose();
    }
    callback(allowed);
}

void SuTextEditor::canRemove(const std::function<void(bool)>& callback)
{
    if (!impl->document || (!impl->document->isModified() && !impl->document->isMissingOnDisk()))
    {
        callback(true);
        return;
    }

    QMessageBox box { QMessageBox::Warning, tr("Delete File"),
                      tr("Delete %1? Its unsaved changes will be discarded.")
                          .arg(displayNameOf(impl->document->path())),
                      QMessageBox::Discard | QMessageBox::Cancel, this };
    box.setDefaultButton(QMessageBox::Cancel);
    callback(box.exec() == QMessageBox::Discard);
}

void SuTextEditor::saveExtraState(QVariantMap& state) const
{
    state.insert(QStringLiteral("stateVersion"), 1);
    state.insert(QStringLiteral("path"), impl->document->path());

    const QTextCursor cursor = impl->viewer->textCursor();
    state.insert(QStringLiteral("cursor"), cursor.position());
    state.insert(QStringLiteral("anchor"), cursor.anchor());

    const SuViewerState viewState = impl->viewer->viewState();
    state.insert(QStringLiteral("scrollFirstBlock"), viewState.firstBlock);
    state.insert(QStringLiteral("scrollBlockOffset"), viewState.blockOffset);
    state.insert(QStringLiteral("scrollHorizontal"), viewState.horizontalOffset);
}

void SuTextEditor::restoreExtraState(const QVariantMap& state)
{
    const QString path = state.value(QStringLiteral("path")).toString();
    if (path.isEmpty())
    {
        return;
    }

    if (path != impl->document->path())
    {
        openPath(path);
    }

    const int lastPosition = qMax(0, impl->document->document()->characterCount() - 1);
    const int anchor = qBound(0, state.value(QStringLiteral("anchor")).toInt(), lastPosition);
    const int position = qBound(0, state.value(QStringLiteral("cursor"), anchor).toInt(), lastPosition);

    QTextCursor cursor = impl->viewer->textCursor();
    cursor.setPosition(anchor);
    cursor.setPosition(position, QTextCursor::KeepAnchor);
    impl->viewer->setTextCursor(cursor);

    impl->pendingViewState.firstBlock = state.value(QStringLiteral("scrollFirstBlock"), -1).toInt();
    impl->pendingViewState.blockOffset = state.value(QStringLiteral("scrollBlockOffset")).toInt();
    impl->pendingViewState.horizontalOffset = state.value(QStringLiteral("scrollHorizontal")).toInt();
    impl->hasPendingViewState = impl->pendingViewState.firstBlock >= 0;
}

void SuTextEditor::hideEvent(QHideEvent* event)
{
    if (impl)
    {
        impl->clearSelection();
        impl->clearActivation();
        QObject::disconnect(impl->currentViewConnection);
    }
    QcwView::hideEvent(event);
}

namespace
{
QString leadingWhitespace(const QString& text)
{
    int end = 0;
    while (end < text.size() && (text.at(end) == QLatin1Char { ' ' } || text.at(end) == QLatin1Char { '\t' }))
    {
        ++end;
    }
    return text.left(end);
}

QTextBlock lastSelectedBlock(const QTextCursor& cursor)
{
    QTextBlock block = cursor.document()->findBlock(cursor.selectionEnd());
    if (cursor.hasSelection() && block.position() == cursor.selectionEnd() && block.previous().isValid())
    {
        block = block.previous();
    }
    return block;
}

enum class TextContext
{
    Code,
    BlockComment,
    LineComment,
    String
};

/// Lexical context at @p position, ignoring strings and line comments outside a block comment.
/// The syntax tree is not involved because the input helpers also run in the generic editor and
/// on files whose session is unavailable.
TextContext lexicalContextAt(const QString& text,
                             int position,
                             const QString& blockStart,
                             const QString& blockEnd,
                             int* stringStart = nullptr)
{
    const int limit = qBound(0, position, static_cast<int>(text.size()));
    int depth = 0;
    int index = 0;
    while (index < limit)
    {
        const QChar current = text.at(index);
        if (!blockStart.isEmpty() && index + blockStart.size() <= limit &&
            text.mid(index, blockStart.size()) == blockStart)
        {
            ++depth;
            index += blockStart.size();
            continue;
        }
        if (!blockEnd.isEmpty() && index + blockEnd.size() <= limit &&
            text.mid(index, blockEnd.size()) == blockEnd)
        {
            if (depth > 0)
            {
                --depth;
            }
            index += blockEnd.size();
            continue;
        }
        if (depth == 0 && index + 1 < limit && current == QLatin1Char { '/' } &&
            text.at(index + 1) == QLatin1Char { '/' })
        {
            const int newline = text.indexOf(QLatin1Char { '\n' }, index + 2);
            if (newline < 0 || newline >= limit)
            {
                return TextContext::LineComment;
            }
            index = newline + 1;
            continue;
        }
        if (depth == 0 && (current == QLatin1Char { '"' } || current == QLatin1Char { '\'' }))
        {
            const QChar quote = current;
            const int start = index;
            bool closed = false;
            ++index;
            while (index < limit)
            {
                if (text.at(index) == QLatin1Char { '\\' })
                {
                    index += 2;
                    continue;
                }
                if (text.at(index) == quote)
                {
                    ++index;
                    closed = true;
                    break;
                }
                ++index;
            }
            if (!closed)
            {
                if (stringStart)
                {
                    *stringStart = start;
                }
                return TextContext::String;
            }
            continue;
        }
        ++index;
    }
    return depth > 0 ? TextContext::BlockComment : TextContext::Code;
}

bool insideBlockComment(const QString& text, int position, const QString& blockStart, const QString& blockEnd)
{
    return lexicalContextAt(text, position, blockStart, blockEnd) == TextContext::BlockComment;
}
} // namespace

void SuTextEditor::changeEvent(QEvent* event)
{
    QcwView::changeEvent(event);

    if (impl && (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange))
    {
        // The editor theme may be pinned or follow the UI palette; a UI theme switch must
        // recompute it even though the viewer carries its own (possibly dark) palette.
        impl->applyEditorTheme();
        if (impl->occurrenceMode == SuOccurrenceMode::Semantic)
        {
            impl->applyOccurrenceDecorations(impl->semanticOccurrences);
        }
        else
        {
            impl->scheduleOccurrenceUpdate();
        }
    }
}

void SuTextEditor::retranslateUi()
{
    SuEditor::retranslateUi();

    if (!impl)
    {
        return;
    }

    const auto setActionText = [](QAction* action, const QString& text)
    {
        if (action)
        {
            action->setText(text);
        }
    };
    setActionText(impl->saveAction, tr("&Save"));
    setActionText(impl->saveAsAction, tr("Save &As..."));
    setActionText(impl->undoAction, tr("&Undo"));
    setActionText(impl->redoAction, tr("&Redo"));
    setActionText(impl->cutAction, tr("Cu&t"));
    setActionText(impl->copyAction, tr("&Copy"));
    setActionText(impl->pasteAction, tr("&Paste"));
    setActionText(impl->deleteAction, tr("&Delete"));
    setActionText(impl->toggleCommentAction, tr("Toggle Co&mment"));
    setActionText(impl->toggleEndOfLineCommentAction, tr("Toggle End-of-Line Comment"));
    setActionText(impl->addBlockCommentAction, tr("Add Block Co&mment"));
    setActionText(impl->removeBlockCommentAction, tr("Remove Block Co&mment"));
    setActionText(impl->foldAllAction, tr("Fold &All"));
    setActionText(impl->unfoldAllAction, tr("&Unfold All"));
    setActionText(impl->foldCommentsAction, tr("Fold All &Comments"));
    setActionText(impl->unfoldCommentsAction, tr("Unfold All C&omments"));
    setActionText(impl->selectAllAction, tr("Select &All"));
    setActionText(impl->zoomInAction, tr("Zoom &In"));
    setActionText(impl->zoomOutAction, tr("Zoom &Out"));
    setActionText(impl->zoomResetAction, tr("&Reset Zoom"));
    setActionText(impl->expandSelectionAction, tr("E&xpand Selection"));
    setActionText(impl->shrinkSelectionAction, tr("S&hrink Selection"));
    setActionText(impl->findAction, tr("&Find..."));
    setActionText(impl->replaceAction, tr("&Replace..."));
    setActionText(impl->findNextAction, tr("Find &Next"));
    setActionText(impl->findPreviousAction, tr("Find &Previous"));
    setActionText(impl->nextProblemAction, tr("&Next Problem"));
    setActionText(impl->previousProblemAction, tr("Previous &Problem"));

    impl->updateTitle();
    impl->updateStatus();
    impl->updateProblemsStatus();
    impl->updateFileDecorationLabel();
    impl->updateVimLabel();
    impl->updateZoomButton();
    impl->updateBreakpointMarks();
    impl->applyDebugExecutionLine();
}

bool SuTextEditor::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonDblClick && impl->viewer && watched == impl->viewer->viewportWidget())
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton && mouse->modifiers() == Qt::NoModifier &&
            impl->selectPairAt(mouse->position().toPoint()))
        {
            return true;
        }
    }

    if (event->type() == QEvent::Wheel && impl->viewer && watched == impl->viewer->viewportWidget())
    {
        auto* wheel = static_cast<QWheelEvent*>(event);
        if (wheel->modifiers().testFlag(Qt::ControlModifier))
        {
            int delta = wheel->angleDelta().y();
            if (delta == 0)
            {
                delta = wheel->pixelDelta().y();
            }
            if (delta != 0)
            {
                impl->setZoomPercent(impl->zoomPercent +
                                     (delta > 0 ? SuEditorSettings::ZoomStepPercent :
                                                  -SuEditorSettings::ZoomStepPercent));
                wheel->accept();
                return true;
            }
        }
    }

    if (event->type() == QEvent::ContextMenu)
    {
        auto* context = static_cast<QContextMenuEvent*>(event);
        if (watched == impl->viewer->inputWidget() || watched == impl->viewer->viewportWidget())
        {
            if (watched == impl->viewer->viewportWidget() && context->reason() == QContextMenuEvent::Mouse)
            {
                const int position = impl->viewer->positionAt(context->pos());
                QTextCursor cursor = impl->viewer->textCursor();
                if (position >= 0 &&
                    (cursor.hasSelection() ? position < cursor.selectionStart() || position > cursor.selectionEnd() :
                                             true))
                {
                    cursor.setPosition(position);
                    impl->viewer->setTextCursor(cursor);
                }
            }
            impl->showContextMenu(context->globalPos());
            return true;
        }
    }

    if (impl->vimCommandLineEdit && watched == impl->vimCommandLineEdit && event->type() == QEvent::KeyPress)
    {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Escape)
        {
            impl->cancelVimCommandLine();
            return true;
        }
        if (key->key() == Qt::Key_Up || key->key() == Qt::Key_Down)
        {
            impl->navigateVimHistory(key->key() == Qt::Key_Up ? -1 : 1);
            return true;
        }
        if (key->key() == Qt::Key_Tab)
        {
            impl->completeVimPath();
            return true;
        }
    }
    if (impl->vimCommandLineEdit && watched == impl->vimCommandLineEdit && event->type() == QEvent::FocusOut)
    {
        // Clicking the text while the :/ prompt is open must not leave the mode stuck in
        // COMMAND while typing reaches the document. Defer the check so the Return path (which
        // hides the row first) is not mistaken for a cancel.
        QTimer::singleShot(0, this, [this]()
        {
            if (impl->vimCommandLine && impl->vimCommandLine->isVisible() && impl->vim &&
                impl->vim->mode() == SuVimMode::Mode::CommandLine)
            {
                impl->cancelVimCommandLine();
            }
        });
    }

    if (impl->viewer && watched == impl->viewer->inputWidget() && event->type() == QEvent::KeyPress)
    {
        if (impl->handleEditorKeyPress(static_cast<QKeyEvent*>(event)))
        {
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

bool SuTextEditor::openCounterpart()
{
    return false;
}

void SuTextEditor::showEvent(QShowEvent* event)
{
    QcwView::showEvent(event);

    if (impl)
    {
        impl->scheduleOccurrenceUpdate();
        QObject::disconnect(impl->currentViewConnection);
        if (QcwWindow* window = owningWindow())
        {
            impl->currentViewConnection =
                QObject::connect(window, &QcwWindow::currentViewChanged, this, [this](QcwView* view)
            {
                if (!impl)
                {
                    return;
                }

                if (view == this)
                {
                    impl->publishSelection();
                    impl->publishActivation();
                }
                else
                {
                    impl->clearSelection();
                    impl->clearActivation();
                }
            });
        }
    }

    // The view is shown before the window finishes making it current, so the selection
    // payload is published once the window's current view is this editor.
    QTimer::singleShot(0, this, [this]()
    {
        if (impl)
        {
            impl->publishSelection();
            impl->publishActivation();
        }
    });

    // The editor is built before it is put in a tab folder, so the first title refresh cannot
    // see the tab (and cannot tell tab tooltips). Re-run it once the tab is shown; also refresh
    // the siblings so two editors with the same basename both show their directory.
    impl->updateTitle();
    if (QcwWindow* window = owningWindow())
    {
        const auto editors = window->findChildren<SuEditor*>();
        for (auto* editor : editors)
        {
            if (editor != this)
            {
                editor->refreshTitle();
            }
        }
    }

    if (!impl->hasPendingViewState)
    {
        return;
    }

    impl->hasPendingViewState = false;
    const SuViewerState state = impl->pendingViewState;

    // A restored tab is first shown before its layout has run, and a scrollbar set to a value
    // with no range yet is ignored; applying the position after the first layout pass survives.
    QTimer::singleShot(0, this, [this, state]()
    {
        impl->viewer->restoreViewState(state);
    });
}

// -----------------------------------------------------------------------------

SuTextEditorPrivate::SuTextEditorPrivate(SuTextEditor* owner) :
    owner { owner }, document { new SuDocument { owner } }, viewer { new SuPlainTextViewer { owner } }
{
    auto* layout = new QVBoxLayout { owner };
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    findBar = new SuFindBar { owner };
    findBar->hide();
    layout->addWidget(findBar, 0);
    layout->addWidget(viewer, 1);

    vimCommandLine = new QWidget { owner };
    vimCommandLine->setObjectName(QStringLiteral("vimCommandLine"));
    auto* vimCommandLayout = new QVBoxLayout { vimCommandLine };
    vimCommandLayout->setContentsMargins(0, 0, 0, 0);
    vimCommandLayout->setSpacing(0);
    auto* vimSeparator = new QFrame { vimCommandLine };
    vimSeparator->setObjectName(QStringLiteral("vimCommandSeparator"));
    vimSeparator->setFrameShape(QFrame::HLine);
    vimSeparator->setFrameShadow(QFrame::Sunken);
    vimCommandLayout->addWidget(vimSeparator);

    auto* vimRow = new QHBoxLayout;
    vimRow->setContentsMargins(6, 0, 0, 0);
    vimRow->setSpacing(6);
    vimCommandPrefix = new QLabel { QStringLiteral(":"), vimCommandLine };
    vimCommandPrefix->setObjectName(QStringLiteral("vimCommandLinePrefix"));
    vimCommandLineEdit = new QLineEdit { vimCommandLine };
    vimCommandLineEdit->setObjectName(QStringLiteral("vimCommandLineEdit"));
    vimCommandLineEdit->setFrame(false);
    vimCommandLineEdit->setTextMargins(2, 2, 2, 2);
    vimMessageLabel = new QLabel { vimCommandLine };
    vimMessageLabel->setObjectName(QStringLiteral("vimMessageLabel"));
    vimMessageLabel->hide();
    vimRow->addWidget(vimCommandPrefix);
    vimRow->addWidget(vimCommandLineEdit, 1);
    vimRow->addWidget(vimMessageLabel);
    vimCommandLayout->addLayout(vimRow);
    vimCommandLine->hide();
    layout->addWidget(vimCommandLine, 0);

    QObject::connect(vimCommandLineEdit, &QLineEdit::returnPressed, owner, [this]()
    {
        submitVimCommandLine();
    });

    findController = new SuFindController { viewer, findBar, owner };

    viewer->setDocument(document->document());
    viewer->setCurrentLineHighlighted(true);
    viewer->setLineNumbersVisible(true);

    // The Search Results panel publishes the hits of the current editor's file; the editor only
    // paints them. subscribeWindowTopic() follows the view's attach/move/teardown for us.
    owner->subscribeWindowTopic(QString(SuSearchTopics::Matches), [this](const QVariantMap& payload)
    {
        applySearchMatches(payload);
    });

    // Occurrences are recomputed after the current event finishes: a double click and a cursor
    // move arrive together, and an edit moves every later offset. The timer coalesces them.
    occurrenceTimer = new QTimer { owner };
    occurrenceTimer->setSingleShot(true);
    occurrenceTimer->setInterval(0);
    QObject::connect(occurrenceTimer, &QTimer::timeout, owner, [this]()
    {
        updateOccurrences();
    });

    // The window reparents the status widget while this view is current, so it starts hidden and
    // parented here.
    statusWidget = new QWidget { owner };
    statusWidget->hide();
    auto* statusLayout = new QHBoxLayout { statusWidget };
    statusLayout->setContentsMargins(6, 0, 6, 0);
    statusLayout->setSpacing(12);
    vimLabel = new QLabel { statusWidget };
    vimLabel->setObjectName(QStringLiteral("editorVimLabel"));
    QFont vimLabelFont = vimLabel->font();
    vimLabelFont.setBold(true);
    vimLabel->setFont(vimLabelFont);
    vimLabel->hide();
    positionLabel = new QLabel { statusWidget };
    formatLabel = new QLabel { statusWidget };
    formatLabel->setObjectName(QStringLiteral("editorFormatLabel"));
    stateLabel = new QLabel { statusWidget };
    fileDecorationLabel = new QLabel { statusWidget };
    fileDecorationLabel->setObjectName(QStringLiteral("editorFileDecorationLabel"));
    fileDecorationLabel->hide();
    problemsLabel = new QLabel { statusWidget };
    problemsLabel->setObjectName(QStringLiteral("editorProblemsLabel"));
    problemsLabel->hide();
    zoomButton = new QToolButton { statusWidget };
    zoomButton->setObjectName(QStringLiteral("editorZoomButton"));
    zoomButton->setAutoRaise(true);
    zoomButton->setFocusPolicy(Qt::NoFocus);
    zoomButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    zoomButton->setCursor(Qt::PointingHandCursor);
    QObject::connect(zoomButton, &QToolButton::clicked, owner, [this]()
    {
        setZoomPercent(100);
    });
    statusLayout->addWidget(vimLabel);
    statusLayout->addWidget(positionLabel);
    statusLayout->addWidget(formatLabel);
    statusLayout->addWidget(stateLabel);
    statusLayout->addWidget(fileDecorationLabel);
    statusLayout->addWidget(problemsLabel);
    statusLayout->addWidget(zoomButton);
    statusLayout->addStretch(1);

    createActions();

    // The projection reads the process Problems store and owns the viewer's "problems"
    // decorations, gutter marks and tooltip handler. It follows the document path itself.
    problems = new SuEditorProblems { document, viewer, nullptr, owner };
    QObject::connect(problems, &SuEditorProblems::problemsChanged, owner, [this]()
    {
        updateProblemsStatus();
        updateActionStates();
        updateBreakpointMarks();
    });
    if (auto* debug = SuServices::get<SuDebugService>())
    {
        QObject::connect(debug->breakpoints(), &SuBreakpointManager::changed, owner, [this]()
        {
            syncBreakpointAnchors();
            updateBreakpointMarks();
        });
    }

    // Breakpoints are anchored with QTextCursor positions, so they follow insertions and
    // removals above the line. A full document replacement invalidates those cursors; the
    // reload pair clears them first and rebuilds them from the stored lines afterwards.
    QObject::connect(document->document(), &QTextDocument::contentsChanged, owner, [this]()
    {
        updateBreakpointLinesFromAnchors();
    });
    QObject::connect(document->document(), &QTextDocument::blockCountChanged, owner, [this](int)
    {
        syncBreakpointAnchors();
    });
    QObject::connect(document, &SuDocument::aboutToReload, owner, [this]()
    {
        documentReloading = true;
        breakpointAnchors.clear();
    });
    QObject::connect(document, &SuDocument::reloaded, owner, [this]()
    {
        documentReloading = false;
        syncBreakpointAnchors();
        updateBreakpointMarks();
    });
    QObject::connect(viewer, &SuTextViewer::gutterMarkClicked, owner, [this, owner](int blockNumber)
    {
        int start = 0;
        int end = 0;
        if (problems && problems->problemAtBlock(blockNumber, &start, &end))
        {
            if (end > start)
            {
                owner->revealRange(start, end);
            }
            else
            {
                owner->revealPosition(start);
            }
            return;
        }
        if (auto* debug = SuServices::get<SuDebugService>())
        {
            const QString path = owner->filePath();
            const QTextBlock block = document->document()->findBlockByNumber(blockNumber);
            if (!path.isEmpty() && block.isValid())
            {
                debug->breakpoints()->toggleBreakpoint(path, blockNumber + 1, block.text().trimmed());
            }
        }
    });

    QObject::connect(viewer, &SuTextViewer::textChanged, owner, [this]()
    {
        if (debugExecutionLine > 0)
        {
            applyDebugExecutionLine();
        }
    });

    // An overview-ruler click is a navigation gesture like a gutter click: reveal the line and
    // center it, unfolding a collapsed region on the way.
    QObject::connect(viewer, &SuTextViewer::overviewMarkClicked, owner, [this, owner](int blockNumber, int position)
    {
        if (!document || !document->document())
        {
            return;
        }
        if (position >= 0)
        {
            owner->revealPosition(position, true);
            return;
        }
        const QTextBlock block = document->document()->findBlockByNumber(blockNumber);
        if (block.isValid())
        {
            owner->revealPosition(block.position(), true);
        }
    });

    // The ruler bakes the palette colors into its marks, so a theme switch has to republish
    // them. Problems does the same from its own projection; search and occurrences live here.
    // Search decorations are recolored in place: their positions have followed the document's
    // edits, while the payload still holds the snapshot's line/column ranges.
    QObject::connect(viewer, &SuTextViewer::paletteChanged, owner, [this]()
    {
        if (occurrenceMode == SuTextEditor::SuOccurrenceMode::Semantic)
        {
            applyOccurrenceDecorations(semanticOccurrences);
        }
        else
        {
            updateOccurrences();
        }
        refreshSearchMatchColors();
    });
    QObject::connect(viewer, &SuTextViewer::cursorPositionChanged, owner, [this]()
    {
        updateStatus();
        updateActionStates();
        publishSelection();
        scheduleOccurrenceUpdate();
        updatePairMatch();
    });
    QObject::connect(viewer, &SuTextViewer::selectionChanged, owner, [this]()
    {
        updateActionStates();
        publishSelection();
        scheduleOccurrenceUpdate();
        updatePairMatch();
    });
    QObject::connect(viewer, &SuTextViewer::textChanged, owner, [this]()
    {
        updateActionStates();
        publishSelection();
        scheduleOccurrenceUpdate();
        updatePairMatch();
        emit this->owner->textChanged();
    });
    QObject::connect(viewer, &SuTextViewer::contextMenuAboutToShow, owner, [this, owner](QMenu* menu)
    {
        emit owner->contextMenuAboutToShow(menu, owner->filePath());
    });
    QObject::connect(viewer, &SuTextViewer::modificationChanged, owner, [this](bool dirty)
    {
        if (dirty)
        {
            closeApproved = false;
        }
        updateTabDirty(dirty);
        updateStatus();
        updateActionStates();
    });
    QObject::connect(viewer, &SuTextViewer::undoAvailable, owner, [this](bool)
    {
        updateActionStates();
    });
    QObject::connect(viewer, &SuTextViewer::redoAvailable, owner, [this](bool)
    {
        updateActionStates();
    });

    QObject::connect(document, &SuDocument::pathChanged, owner, [this](const QString&)
    {
        // A decoration describes the old path. The VCS adapter re-applies it after the
        // PathChanged topic; clearing here also covers Save As, which does not call fileMoved().
        fileDecorations.clear();
        updateTitle();
        updateFileDecorationLabel();
        publishSelection();
        publishActivation();
        updateBreakpointMarks();
    });
    QObject::connect(document, &SuDocument::readOnlyChanged, owner, [this](bool)
    {
        viewer->setReadOnly(document->isReadOnly());
        updateStatus();
        updateActionStates();
    });
    QObject::connect(document, &SuDocument::externalChangeDetected, owner, [this]()
    {
        handleExternalChange();
    });
    // A reload replaces the text. Remember where the caret and the view were, so an external
    // change (or the Reload button) does not throw the reader back to the start of the file.
    QObject::connect(document, &SuDocument::aboutToReload, owner, [this]()
    {
        if (!viewer)
        {
            return;
        }

        // The first load of a file runs through this same signal with an empty document, and
        // there is no reader position to keep yet. Capturing one anyway handed the reader the
        // top of the file after the layout pass, undoing the reveal that had just opened it:
        // Go to Definition and a search result landed at line 1 instead of at the target.
        ++reloadViewGeneration;
        reloadPending = !document->document()->isEmpty();
        if (!reloadPending)
        {
            return;
        }

        const QTextCursor cursor = viewer->textCursor();
        reloadAnchor = cursor.anchor();
        reloadPosition = cursor.position();
        reloadViewState = viewer->viewState();
    });
    QObject::connect(document, &SuDocument::reloaded, owner, [this]()
    {
        if (!reloadPending || !viewer)
        {
            return;
        }
        reloadPending = false;
        const int last = qMax(0, document->document()->characterCount() - 1);
        QTextCursor cursor { document->document() };
        cursor.setPosition(qBound(0, reloadAnchor, last));
        cursor.setPosition(qBound(0, reloadPosition, last), QTextCursor::KeepAnchor);
        viewer->setTextCursor(cursor);
        const SuViewerState state = reloadViewState;
        const quint64 generation = reloadViewGeneration;
        // The replaced text re-runs the layout; the scroll needs the first layout pass.
        QTimer::singleShot(0, this->owner, [this, state, generation]()
        {
            // A reveal after the reload moved the view on purpose (a navigation opened this
            // file at a line), so the position this reload captured is no longer what the
            // reader asked for and the layout pass must not scroll back to it.
            if (viewer && generation == reloadViewGeneration)
            {
                viewer->restoreViewState(state);
            }
        });
    });

    updateTitle();
    updateStatus();
    updateActionStates();
    updateZoomButton();
}

void SuTextEditor::setOccurrenceMode(SuOccurrenceMode mode)
{
    if (impl->occurrenceMode == mode)
    {
        return;
    }

    impl->occurrenceMode = mode;
    if (impl->occurrenceTimer)
    {
        impl->occurrenceTimer->stop();
    }
    impl->semanticOccurrences.clear();
    if (impl->viewer)
    {
        impl->viewer->clearDecorations(QString(kOccurrencesOwner));
        impl->viewer->clearOverviewMarks(QString(kOccurrencesOwner));
    }

    if (mode == SuOccurrenceMode::Lexical)
    {
        impl->scheduleOccurrenceUpdate();
    }
}

SuTextEditor::SuOccurrenceMode SuTextEditor::occurrenceMode() const
{
    return impl->occurrenceMode;
}

void SuTextEditor::setSemanticOccurrences(const QList<SuDocumentHighlight>& highlights)
{
    if (impl->occurrenceMode != SuOccurrenceMode::Semantic)
    {
        return;
    }

    impl->semanticOccurrences = highlights;
    impl->applyOccurrenceDecorations(highlights);
}

int SuTextEditor::zoomPercent() const
{
    return impl ? impl->zoomPercent : 100;
}

void SuTextEditor::zoomIn()
{
    if (impl)
    {
        impl->setZoomPercent(impl->zoomPercent + SuEditorSettings::ZoomStepPercent);
    }
}

void SuTextEditor::zoomOut()
{
    if (impl)
    {
        impl->setZoomPercent(impl->zoomPercent - SuEditorSettings::ZoomStepPercent);
    }
}

void SuTextEditor::resetZoom()
{
    if (impl)
    {
        impl->setZoomPercent(100);
    }
}

void SuTextEditorPrivate::applyOccurrenceDecorations(const QList<SuDocumentHighlight>& highlights)
{
    if (!viewer)
    {
        return;
    }

    if (highlights.isEmpty())
    {
        viewer->clearDecorations(QString(kOccurrencesOwner));
        viewer->clearOverviewMarks(QString(kOccurrencesOwner));
        return;
    }

    // Same neutral grey as the lexical path; a write occurrence is stronger so read and write
    // sites remain distinguishable without borrowing the Search Results blue.
    QColor readBackground = SuColorScheme::color(SuColorRole::Occurrence);
    readBackground.setAlpha(kOccurrenceBackgroundAlpha);
    QColor writeBackground = SuColorScheme::color(SuColorRole::Occurrence);
    writeBackground.setAlpha(170);

    QList<SuTextDecoration> decorations;
    for (const SuDocumentHighlight& highlight : highlights)
    {
        const int start = owner->positionAt(highlight.range.start.line + 1, highlight.range.start.character + 1);
        const int end = owner->positionAt(highlight.range.end.line + 1, highlight.range.end.character + 1);
        if (end <= start)
        {
            continue;
        }

        SuTextDecoration decoration;
        decoration.start = start;
        decoration.length = end - start;
        decoration.background = highlight.kind == SuDocumentHighlightKind::Write ? writeBackground : readBackground;
        decorations.append(decoration);
    }
    viewer->setDecorations(QString(kOccurrencesOwner), decorations);
    publishOccurrenceOverview(decorations);
}

void SuTextEditorPrivate::publishOccurrenceOverview(const QList<SuTextDecoration>& decorations)
{
    if (!viewer)
    {
        return;
    }

    if (decorations.isEmpty())
    {
        viewer->clearOverviewMarks(QString(kOccurrencesOwner));
        return;
    }

    QTextDocument* textDocument = document ? document->document() : nullptr;
    if (!textDocument)
    {
        viewer->clearOverviewMarks(QString(kOccurrencesOwner));
        return;
    }

    QHash<int, int> occurrencesByBlock;
    QHash<int, int> firstOccurrence;
    for (const SuTextDecoration& decoration : decorations)
    {
        const QTextBlock block = textDocument->findBlock(decoration.start);
        if (block.isValid())
        {
            ++occurrencesByBlock[block.blockNumber()];
            const auto first = firstOccurrence.constFind(block.blockNumber());
            if (first == firstOccurrence.constEnd() || decoration.start < first.value())
            {
                firstOccurrence.insert(block.blockNumber(), decoration.start);
            }
        }
    }

    const QColor color = SuColorScheme::color(SuColorRole::Occurrence);
    // The lexical path always has a word under the caret, the semantic path may not; both
    // arrive here, so the tooltip falls back to the count when no symbol is available.
    const QString word = occurrenceWord();
    QList<SuOverviewMark> marks;
    marks.reserve(occurrencesByBlock.size());
    for (auto it = occurrencesByBlock.cbegin(); it != occurrencesByBlock.cend(); ++it)
    {
        SuOverviewMark mark;
        mark.block = it.key();
        mark.kind = SuOverviewKind::Occurrence;
        mark.color = color;
        mark.position = firstOccurrence.value(it.key(), -1);
        if (word.isEmpty())
        {
            mark.toolTip =
                it.value() == 1 ? SuTextEditor::tr("1 occurrence") : SuTextEditor::tr("%1 occurrences").arg(it.value());
        }
        else
        {
            mark.toolTip = it.value() == 1 ?
                               SuTextEditor::tr("1 occurrence of %1").arg(word.toHtmlEscaped()) :
                               SuTextEditor::tr("%1 occurrences of %2").arg(it.value()).arg(word.toHtmlEscaped());
        }
        // An explicit span makes the tooltip unambiguously rich text: the viewer then leaves it
        // alone instead of escaping it or treating '<' in the symbol as markup.
        mark.toolTip = QStringLiteral("<span>%1</span>").arg(mark.toolTip);
        marks.append(mark);
    }
    viewer->setOverviewMarks(QString(kOccurrencesOwner), marks);
}

void SuTextEditorPrivate::applySearchMatches(const QVariantMap& payload)
{
    if (!viewer || !document)
    {
        return;
    }

    // Only the file the panel is pointing at is marked; switching to another editor clears the
    // marks of the previous one, because the next payload names the new file.
    const QString path = payload.value(QString(SuSearchTopics::Path)).toString();
    if (path.isEmpty() || path != document->path())
    {
        viewer->clearDecorations(QString(kSearchResultsOwner));
        viewer->clearOverviewMarks(QString(kSearchResultsOwner));
        return;
    }

    QColor background = SuColorScheme::color(SuColorRole::SearchMatch);
    background.setAlpha(70);

    QList<SuTextDecoration> decorations;
    QHash<int, int> hitsByBlock;
    QHash<int, int> firstHit;
    // The keyword is a hint in the ruler tooltip, not an exact record: a block shows the text of
    // its first hit, so a regex search can name a different match per line. The plain text is
    // copied once, and only when a hit actually lands in a block.
    QHash<int, QString> firstHitText;
    QString plainText;
    bool plainTextLoaded = false;
    const QVariantList ranges = payload.value(QString(SuSearchTopics::Ranges)).toList();
    for (const QVariant& value : ranges)
    {
        const QVariantList range = value.toList();
        if (range.size() != 4 || decorations.size() >= kMaxSearchMatchDecorations)
        {
            continue;
        }

        const int start = owner->positionAt(range.at(0).toInt(), range.at(1).toInt());
        const int end = owner->positionAt(range.at(2).toInt(), range.at(3).toInt());
        if (end <= start)
        {
            continue;
        }

        SuTextDecoration decoration;
        decoration.start = start;
        decoration.length = end - start;
        decoration.background = background;
        decorations.append(decoration);

        if (QTextDocument* textDocument = document->document())
        {
            const QTextBlock block = textDocument->findBlock(start);
            if (block.isValid())
            {
                ++hitsByBlock[block.blockNumber()];
                const auto first = firstHit.constFind(block.blockNumber());
                if (first == firstHit.constEnd() || start < first.value())
                {
                    firstHit.insert(block.blockNumber(), start);
                    if (!plainTextLoaded)
                    {
                        plainText = textDocument->toPlainText();
                        plainTextLoaded = true;
                    }
                    QString matched = plainText.mid(start, end - start).simplified();
                    if (matched.size() > kMaxOverviewToolTipText)
                    {
                        matched = matched.left(kMaxOverviewToolTipText - 1) + QChar(0x2026);
                    }
                    firstHitText.insert(block.blockNumber(), matched);
                }
            }
        }
    }

    if (decorations.isEmpty())
    {
        viewer->clearDecorations(QString(kSearchResultsOwner));
        viewer->clearOverviewMarks(QString(kSearchResultsOwner));
        return;
    }
    viewer->setDecorations(QString(kSearchResultsOwner), decorations);

    const QColor markColor = SuColorScheme::color(SuColorRole::SearchMatch);
    QList<SuOverviewMark> marks;
    marks.reserve(hitsByBlock.size());
    for (auto it = hitsByBlock.cbegin(); it != hitsByBlock.cend(); ++it)
    {
        SuOverviewMark mark;
        mark.block = it.key();
        mark.kind = SuOverviewKind::Search;
        mark.color = markColor;
        mark.position = firstHit.value(it.key(), -1);
        const QString hitText = firstHitText.value(it.key());
        if (hitText.isEmpty())
        {
            mark.toolTip =
                it.value() == 1 ? SuTextEditor::tr("1 search hit") : SuTextEditor::tr("%1 search hits").arg(it.value());
        }
        else
        {
            mark.toolTip = it.value() == 1 ?
                               SuTextEditor::tr("1 search hit: %1").arg(hitText.toHtmlEscaped()) :
                               SuTextEditor::tr("%1 search hits: %2").arg(it.value()).arg(hitText.toHtmlEscaped());
        }
        // The span keeps the tooltip rich text even when the keyword contains '<' or '&'; the
        // viewer's heuristic then never escapes the line, nor interprets source as markup.
        mark.toolTip = QStringLiteral("<span>%1</span>").arg(mark.toolTip);
        marks.append(mark);
    }
    viewer->setOverviewMarks(QString(kSearchResultsOwner), marks);
}

void SuTextEditorPrivate::refreshSearchMatchColors()
{
    if (!viewer)
    {
        return;
    }

    QColor background = SuColorScheme::color(SuColorRole::SearchMatch);
    background.setAlpha(70);
    QList<SuTextDecoration> decorations = viewer->decorations(QString(kSearchResultsOwner));
    bool decorationsChanged = false;
    for (SuTextDecoration& decoration : decorations)
    {
        if (decoration.background != background)
        {
            decoration.background = background;
            decorationsChanged = true;
        }
    }
    if (decorationsChanged)
    {
        viewer->setDecorations(QString(kSearchResultsOwner), decorations);
    }

    const QColor markColor = SuColorScheme::color(SuColorRole::SearchMatch);
    QList<SuOverviewMark> marks = viewer->overviewMarks(QString(kSearchResultsOwner));
    bool marksChanged = false;
    for (SuOverviewMark& mark : marks)
    {
        if (mark.color != markColor)
        {
            mark.color = markColor;
            marksChanged = true;
        }
    }
    if (marksChanged)
    {
        viewer->setOverviewMarks(QString(kSearchResultsOwner), marks);
    }
}

void SuTextEditorPrivate::scheduleOccurrenceUpdate()
{
    if (occurrenceTimer)
    {
        occurrenceTimer->start();
    }
}

QString SuTextEditorPrivate::occurrenceWord() const
{
    if (!viewer || !document)
    {
        return {};
    }

    QTextDocument* textDocument = document->document();
    if (!textDocument)
    {
        return {};
    }

    const QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection())
    {
        const QString selected = cursor.selectedText();
        return SuTextSearch::isIdentifier(selected) ? selected : QString();
    }

    // The caret may sit before the word, inside it or after it. At the end, the character
    // before it is the word; anywhere else the character at the position is.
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

    int start = anchor;
    while (isWordAt(start - 1))
    {
        --start;
    }
    int end = anchor + 1;
    while (isWordAt(end))
    {
        ++end;
    }

    QTextCursor wordCursor { textDocument };
    wordCursor.setPosition(start);
    wordCursor.setPosition(end, QTextCursor::KeepAnchor);
    const QString word = wordCursor.selectedText();
    return SuTextSearch::isIdentifier(word) ? word : QString();
}

void SuTextEditorPrivate::updatePairMatch()
{
    if (!viewer || !document || !document->document())
    {
        return;
    }

    QTextDocument* textDocument = document->document();
    const QTextCursor caret = viewer->textCursor();
    if (caret.hasSelection())
    {
        viewer->clearDecorations(QString(kPairMatchOwner));
        return;
    }

    const auto characterAt = [textDocument](int position)
    {
        if (position < 0 || position >= textDocument->characterCount())
        {
            return QChar {};
        }
        return textDocument->characterAt(position);
    };
    const auto isBracket = [](QChar character)
    {
        return character == QLatin1Char { '(' } || character == QLatin1Char { ')' } ||
               character == QLatin1Char { '[' } || character == QLatin1Char { ']' } ||
               character == QLatin1Char { '{' } || character == QLatin1Char { '}' } ||
               character == QLatin1Char { '"' } || character == QLatin1Char { '\'' };
    };

    // "Before or after a symbol": prefer the character at the caret (caret just before it), then
    // the one it just passed.
    const int caretPosition = caret.position();
    int candidate = -1;
    if (isBracket(characterAt(caretPosition)))
    {
        candidate = caretPosition;
    }
    else if (isBracket(characterAt(caretPosition - 1)))
    {
        candidate = caretPosition - 1;
    }
    if (candidate < 0)
    {
        viewer->clearDecorations(QString(kPairMatchOwner));
        return;
    }

    const QChar symbol = characterAt(candidate);
    int match = -1;
    if (symbol == QLatin1Char { '"' } || symbol == QLatin1Char { '\'' })
    {
        // Strings and character literals are line scoped in this editor: find the same
        // unescaped quote on the same block, next one first and then the previous one.
        const QTextBlock block = textDocument->findBlock(candidate);
        if (block.isValid())
        {
            const QString text = block.text();
            const int column = candidate - block.position();
            for (int index = column + 1; index < text.size() && match < 0; ++index)
            {
                if (text.at(index) == symbol)
                {
                    int backslashes = 0;
                    for (int before = index - 1; before >= 0 && text.at(before) == QLatin1Char { '\\' }; --before)
                    {
                        ++backslashes;
                    }
                    if (backslashes % 2 == 0)
                    {
                        match = block.position() + index;
                    }
                }
            }
            for (int index = column - 1; index >= 0 && match < 0; --index)
            {
                if (text.at(index) == symbol)
                {
                    int backslashes = 0;
                    for (int before = index - 1; before >= 0 && text.at(before) == QLatin1Char { '\\' }; --before)
                    {
                        ++backslashes;
                    }
                    if (backslashes % 2 == 0)
                    {
                        match = block.position() + index;
                    }
                }
            }
        }
    }
    else
    {
        QChar open = symbol;
        QChar close = symbol;
        if (symbol == QLatin1Char { '(' })
        {
            close = QLatin1Char { ')' };
        }
        else if (symbol == QLatin1Char { '[' })
        {
            close = QLatin1Char { ']' };
        }
        else if (symbol == QLatin1Char { '{' })
        {
            close = QLatin1Char { '}' };
        }
        else if (symbol == QLatin1Char { ')' })
        {
            open = QLatin1Char { '(' };
        }
        else if (symbol == QLatin1Char { ']' })
        {
            open = QLatin1Char { '[' };
        }
        else if (symbol == QLatin1Char { '}' })
        {
            open = QLatin1Char { '{' };
        }

        // Scanning starts on the bracket itself, so the first close seen takes the depth below
        // zero and the matching open brings it back to zero.
        const bool forward = symbol == open;
        int depth = 0;
        const int step = forward ? 1 : -1;
        const int limit = forward ? qMin(textDocument->characterCount(), candidate + kPairScanLimit) :
                                    qMax(0, candidate - kPairScanLimit);
        for (int index = candidate; forward ? index < limit : index >= limit; index += step)
        {
            const QChar character = textDocument->characterAt(index);
            if (character == open)
            {
                ++depth;
            }
            else if (character == close)
            {
                --depth;
            }
            else
            {
                continue;
            }
            if (index != candidate && depth == 0)
            {
                match = index;
                break;
            }
        }
    }

    // The palette highlight is the selection wash, and alpha 90 of it was almost invisible on
    // both themes. Keep the theme's hue but pull the fill away from the background, and raise
    // the alpha: two characters need a solid marker, not a full selection.
    const bool darkTheme = viewer->palette().color(QPalette::Base).lightness() < 128;
    QColor background = viewer->palette().color(QPalette::Highlight);
    if (match >= 0)
    {
        background = darkTheme ? background.lighter(150) : background.darker(150);
        background.setAlpha(128);
    }
    else
    {
        // An unmatched bracket is a warning rather than a selection: use the shared error color.
        background = SuColorScheme::color(SuColorRole::ProblemError);
        background.setAlpha(darkTheme ? 200 : 160);
    }

    SuTextDecoration bracket;
    bracket.start = candidate;
    bracket.length = 1;
    bracket.background = background;
    if (match >= 0)
    {
        // The filled cell uses the theme's selection foreground, which keeps the character
        // readable on the stronger fill (notably the light-on-blue dark theme).
        bracket.foreground = viewer->palette().color(QPalette::HighlightedText);
    }
    QList<SuTextDecoration> decorations { bracket };
    if (match >= 0)
    {
        SuTextDecoration partner = bracket;
        partner.start = match;
        decorations.append(partner);
    }
    viewer->setDecorations(QString(kPairMatchOwner), decorations);
}

void SuTextEditorPrivate::updateOccurrences()
{
    if (occurrenceMode == SuTextEditor::SuOccurrenceMode::Semantic)
    {
        return;
    }

    if (!viewer || !document)
    {
        return;
    }

    QTextDocument* textDocument = document->document();
    if (!textDocument)
    {
        return;
    }
    if (textDocument->characterCount() > kLexicalOccurrenceScanCharacterLimit)
    {
        viewer->clearDecorations(QString(kOccurrencesOwner));
        viewer->clearOverviewMarks(QString(kOccurrencesOwner));
        return;
    }

    const QString word = occurrenceWord();
    if (word.isEmpty())
    {
        viewer->clearDecorations(QString(kOccurrencesOwner));
        viewer->clearOverviewMarks(QString(kOccurrencesOwner));
        return;
    }

    // Search matches and the occurrences of the selected symbol are two different things:
    // Search Results paints a match with QPalette::Highlight, while the instant occurrences use
    // the neutral Mid colour. Keep them distinguishable when both are visible.
    QColor background = SuColorScheme::color(SuColorRole::Occurrence);
    background.setAlpha(kOccurrenceBackgroundAlpha);

    QList<SuTextDecoration> decorations;
    const int count = textDocument->characterCount();
    QTextCursor match = textDocument->find(word, 0, QTextDocument::FindCaseSensitively);
    while (!match.isNull() && decorations.size() < kMaxOccurrences)
    {
        const int start = match.selectionStart();
        const int end = match.selectionEnd();
        const bool leftWord = start > 0 && SuTextSearch::isWordCharacter(textDocument->characterAt(start - 1));
        const bool rightWord = end < count && SuTextSearch::isWordCharacter(textDocument->characterAt(end));
        if (!leftWord && !rightWord)
        {
            SuTextDecoration decoration;
            decoration.start = start;
            decoration.length = end - start;
            decoration.background = background;
            decorations.append(decoration);
        }
        match = textDocument->find(word, end, QTextDocument::FindCaseSensitively);
    }

    viewer->setDecorations(QString(kOccurrencesOwner), decorations);
    publishOccurrenceOverview(decorations);
}

SuTextEditorPrivate::~SuTextEditorPrivate()
{
    if (occurrenceTimer)
    {
        occurrenceTimer->stop();
        delete occurrenceTimer;
        occurrenceTimer = nullptr;
    }
    // The Outline model may read the document and reach back into the editor; it goes first. The viewer
    // holds a borrowed document, so it must go before the document does; deleting the document
    // here also takes it out of the view's children, which is what keeps the QWidget base
    // destructor from tearing them down in the wrong order.
    delete outlineModel.data();
    outlineModel = nullptr;
    // The projection reads the document/viewer and owns a viewer tooltip handler; it must go
    // before both.
    delete problems;
    problems = nullptr;
    delete findController;
    findController = nullptr;
    delete findBar;
    findBar = nullptr;
    if (viewer && viewer->inputWidget())
    {
        viewer->inputWidget()->removeEventFilter(owner);
    }
    if (viewer && viewer->viewportWidget())
    {
        viewer->viewportWidget()->removeEventFilter(owner);
    }
    delete viewer;
    viewer = nullptr;
    // The folding controller and the syntax session watch the document; they must go first,
    // because QSyntaxHighlighter emits contentsChange while the document tears its children down.
    folding.reset();
    syntax.reset();
    delete document;
    document = nullptr;
}

QcwTabFolder* SuTextEditorPrivate::folderContaining() const
{
    QcwWindow* window = owner->owningWindow();
    if (!window)
    {
        return nullptr;
    }

    const auto folders = window->findChildren<QcwTabFolder*>();
    for (auto* folder : folders)
    {
        if (folder->indexOf(owner) >= 0)
        {
            return folder;
        }
    }

    return nullptr;
}

void SuTextEditorPrivate::createActions()
{
    saveAction = new QAction { tr("&Save"), owner };
    saveAction->setShortcut(QKeySequence { QKeySequence::Save });
    QObject::connect(saveAction, &QAction::triggered, owner, [this]()
    {
        saveToCurrentPath();
    });

    saveAsAction = new QAction { tr("Save &As..."), owner };
    if (shortcutRegistry->hasOverride(QcwWindowActionIds::ActionSaveAs, QStringLiteral("window")))
    {
        auto bindings = shortcutRegistry->bindings(QcwWindowActionIds::ActionSaveAs, QStringLiteral("window"));
        if (!bindings.empty())
        {
            saveAsAction->setShortcut(bindings.front());
        }
    }
    else
    {
        saveAsAction->setShortcut(QKeySequence { QKeySequence::SaveAs });
    }
    QObject::connect(saveAsAction, &QAction::triggered, owner, [this]()
    {
        saveToNewPath();
    });

    undoAction = new QAction { tr("&Undo"), owner };
    undoAction->setShortcut(QKeySequence { QKeySequence::Undo });
    QObject::connect(undoAction, &QAction::triggered, viewer, &SuTextViewer::undo);

    redoAction = new QAction { tr("&Redo"), owner };
    redoAction->setShortcut(QKeySequence { QKeySequence::Redo });
    QObject::connect(redoAction, &QAction::triggered, viewer, &SuTextViewer::redo);

    cutAction = new QAction { tr("Cu&t"), owner };
    cutAction->setShortcut(QKeySequence { QKeySequence::Cut });
    QObject::connect(cutAction, &QAction::triggered, viewer, &SuTextViewer::cut);

    copyAction = new QAction { tr("&Copy"), owner };
    copyAction->setShortcut(QKeySequence { QKeySequence::Copy });
    QObject::connect(copyAction, &QAction::triggered, viewer, &SuTextViewer::copy);

    pasteAction = new QAction { tr("&Paste"), owner };
    pasteAction->setShortcut(QKeySequence { QKeySequence::Paste });
    QObject::connect(pasteAction, &QAction::triggered, viewer, &SuTextViewer::paste);

    deleteAction = new QAction { tr("&Delete"), owner };
    deleteAction->setShortcut(QKeySequence { QKeySequence::Delete });
    QObject::connect(deleteAction, &QAction::triggered, viewer, &SuTextViewer::deleteSelection);

    toggleCommentAction = new QAction { tr("Toggle Co&mment"), owner };
    QObject::connect(toggleCommentAction, &QAction::triggered, owner, &SuTextEditor::toggleLineComment);
    toggleEndOfLineCommentAction = new QAction { tr("Toggle End-of-Line Comment"), owner };
    QObject::connect(toggleEndOfLineCommentAction, &QAction::triggered, owner, &SuTextEditor::toggleEndOfLineComment);
    addBlockCommentAction = new QAction { tr("Add Block Co&mment"), owner };
    QObject::connect(addBlockCommentAction, &QAction::triggered, owner, &SuTextEditor::addBlockComment);
    removeBlockCommentAction = new QAction { tr("Remove Block Co&mment"), owner };
    QObject::connect(removeBlockCommentAction, &QAction::triggered, owner, &SuTextEditor::removeBlockComment);

    // Folding actions are editor-local (each editor has its own fold state); the Edit menu
    // commands in SuWindow route to these through command handlers.
    foldAllAction = new QAction { tr("Fold &All"), owner };
    foldAllAction->setObjectName(QStringLiteral("foldAllAction"));
    foldAllAction->setEnabled(false);
    QObject::connect(foldAllAction, &QAction::triggered, owner, [this]()
    {
        if (folding)
        {
            folding->foldAll();
            ensureCursorVisibleAfterFold();
        }
    });
    owner->addAction(foldAllAction);

    unfoldAllAction = new QAction { tr("&Unfold All"), owner };
    unfoldAllAction->setObjectName(QStringLiteral("unfoldAllAction"));
    unfoldAllAction->setEnabled(false);
    QObject::connect(unfoldAllAction, &QAction::triggered, owner, [this]()
    {
        if (folding)
        {
            folding->unfoldAll();
        }
    });
    owner->addAction(unfoldAllAction);

    foldCommentsAction = new QAction { tr("Fold All &Comments"), owner };
    foldCommentsAction->setObjectName(QStringLiteral("foldCommentsAction"));
    foldCommentsAction->setEnabled(false);
    QObject::connect(foldCommentsAction, &QAction::triggered, owner, [this]()
    {
        if (folding)
        {
            folding->foldComments();
            ensureCursorVisibleAfterFold();
        }
    });
    owner->addAction(foldCommentsAction);

    unfoldCommentsAction = new QAction { tr("Unfold All C&omments"), owner };
    unfoldCommentsAction->setObjectName(QStringLiteral("unfoldCommentsAction"));
    unfoldCommentsAction->setEnabled(false);
    QObject::connect(unfoldCommentsAction, &QAction::triggered, owner, [this]()
    {
        if (folding)
        {
            folding->unfoldComments();
        }
    });
    owner->addAction(unfoldCommentsAction);

    selectAllAction = new QAction { tr("Select &All"), owner };
    selectAllAction->setShortcut(QKeySequence { QKeySequence::SelectAll });
    QObject::connect(selectAllAction, &QAction::triggered, viewer, &SuTextViewer::selectAll);

    // Zoom is per editor. The shortcuts are editor-local so they do not change the font of a
    // console or diff pane that happens to be the current view.
    zoomInAction = new QAction { tr("Zoom &In"), owner };
    zoomInAction->setObjectName(QStringLiteral("editorZoomInAction"));
    zoomInAction->setShortcuts({ QKeySequence { Qt::CTRL | Qt::Key_Plus },
                                 QKeySequence { Qt::CTRL | Qt::Key_Equal } });
    zoomInAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(zoomInAction, &QAction::triggered, owner, &SuTextEditor::zoomIn);
    owner->addAction(zoomInAction);

    zoomOutAction = new QAction { tr("Zoom &Out"), owner };
    zoomOutAction->setObjectName(QStringLiteral("editorZoomOutAction"));
    zoomOutAction->setShortcut(QKeySequence { Qt::CTRL | Qt::Key_Minus });
    zoomOutAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(zoomOutAction, &QAction::triggered, owner, &SuTextEditor::zoomOut);
    owner->addAction(zoomOutAction);

    zoomResetAction = new QAction { tr("&Reset Zoom"), owner };
    zoomResetAction->setObjectName(QStringLiteral("editorZoomResetAction"));
    zoomResetAction->setShortcut(QKeySequence { Qt::CTRL | Qt::Key_0 });
    zoomResetAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(zoomResetAction, &QAction::triggered, owner, &SuTextEditor::resetZoom);
    owner->addAction(zoomResetAction);

    expandSelectionAction = new QAction { tr("E&xpand Selection"), owner };
    QObject::connect(expandSelectionAction, &QAction::triggered, owner, &SuTextEditor::expandSelection);
    shrinkSelectionAction = new QAction { tr("S&hrink Selection"), owner };
    QObject::connect(shrinkSelectionAction, &QAction::triggered, owner, &SuTextEditor::shrinkSelection);

    findAction = new QAction { tr("&Find..."), owner };
    findAction->setShortcut(QKeySequence::Find);
    findAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(findAction, &QAction::triggered, owner, [this]()
    {
        owner->showFind();
    });
    owner->addAction(findAction);

    replaceAction = new QAction { tr("&Replace..."), owner };
    replaceAction->setShortcut(QKeySequence::Replace);
    replaceAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(replaceAction, &QAction::triggered, owner, [this]()
    {
        owner->showReplace();
    });
    owner->addAction(replaceAction);

    findNextAction = new QAction { tr("Find &Next"), owner };
    findNextAction->setShortcut(QKeySequence::FindNext);
    findNextAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(findNextAction, &QAction::triggered, owner, [this]()
    {
        owner->findNext();
    });
    owner->addAction(findNextAction);

    findPreviousAction = new QAction { tr("Find &Previous"), owner };
    findPreviousAction->setShortcut(QKeySequence::FindPrevious);
    findPreviousAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(findPreviousAction, &QAction::triggered, owner, [this]()
    {
        owner->findPrevious();
    });
    owner->addAction(findPreviousAction);

    // The window commands carry F8/Shift+F8; these actions are the context-menu entries and the
    // handlers' enabled source. They deliberately have no shortcut of their own.
    nextProblemAction = new QAction { tr("&Next Problem"), owner };
    QObject::connect(nextProblemAction, &QAction::triggered, owner, [this]()
    {
        navigateProblem(true);
    });
    nextProblemAction->setEnabled(false);
    owner->addAction(nextProblemAction);

    previousProblemAction = new QAction { tr("Previous &Problem"), owner };
    QObject::connect(previousProblemAction, &QAction::triggered, owner, [this]()
    {
        navigateProblem(false);
    });
    previousProblemAction->setEnabled(false);
    owner->addAction(previousProblemAction);

    setupCommandHandlers();
    updateFoldActions();
}

void SuTextEditorPrivate::setupCommandHandlers()
{
    // The window's command QActions carry the menu entries and shortcuts; these handlers are
    // what make them run this editor's own actions while it is the current view.
    const auto addHandler = [this](const QString& commandId, QAction* action)
    {
        auto* handler = new QcwLambdaCommandHandler { owner };
        handler->onExecute([action](const QVariantMap&)
        {
            action->trigger();
        });
        handler->onEnabled([action]()
        {
            return action->isEnabled();
        });
        commandHandlers.insert(commandId, handler);
    };

    addHandler(QcwWindowActionIds::ActionSave, saveAction);
    addHandler(QcwWindowActionIds::ActionSaveAs, saveAsAction);
    addHandler(QcwWindowActionIds::ActionUndo, undoAction);
    addHandler(QcwWindowActionIds::ActionRedo, redoAction);
    addHandler(QcwWindowActionIds::ActionCut, cutAction);
    addHandler(QcwWindowActionIds::ActionCopy, copyAction);
    addHandler(QcwWindowActionIds::ActionPaste, pasteAction);
    addHandler(QcwWindowActionIds::ActionDelete, deleteAction);
    addHandler(QcwWindowActionIds::ActionSelectAll, selectAllAction);
    addHandler(SuEditorActionIds::ExpandSelection, expandSelectionAction);
    addHandler(SuEditorActionIds::ShrinkSelection, shrinkSelectionAction);
    addHandler(SuEditorActionIds::NextProblem, nextProblemAction);
    addHandler(SuEditorActionIds::PreviousProblem, previousProblemAction);
    addHandler(SuEditorActionIds::FoldAll, foldAllAction);
    addHandler(SuEditorActionIds::UnfoldAll, unfoldAllAction);
    addHandler(SuEditorActionIds::FoldComments, foldCommentsAction);
    addHandler(SuEditorActionIds::UnfoldComments, unfoldCommentsAction);

    // Navigate menu commands: the editor owns the dialog and the counterpart lookup, the window
    // contributes the menu entries and the shortcuts.
    auto* goToLineHandler = new QcwLambdaCommandHandler { owner };
    goToLineHandler->onExecute([this](const QVariantMap&)
    {
        goToLine();
    });
    goToLineHandler->onEnabled([this]()
    {
        return document && viewer;
    });
    commandHandlers.insert(QString(SuNavigateActionIds::GoToLine), goToLineHandler);

    auto* counterpartHandler = new QcwLambdaCommandHandler { owner };
    counterpartHandler->onExecute([this](const QVariantMap&)
    {
        owner->openCounterpart();
    });
    counterpartHandler->onEnabled([this]()
    {
        return owner->canOpenCounterpart();
    });
    commandHandlers.insert(QString(SuNavigateActionIds::SwitchHeaderSource), counterpartHandler);
}

void SuTextEditorPrivate::updateTitle()
{
    const QString path = document->path();
    const QString fileName = path.isEmpty() ? tr("Untitled") : displayNameOf(path);
    QString title = fileName;

    // Two editors with the same basename become indistinguishable in the tab bar, so both add
    // the directory that separates their files. A historical snapshot is exempt: it shares the
    // basename deliberately, and its commit badge distinguishes it.
    if (QcwWindow* window = owner->owningWindow(); window && !path.isEmpty() && !document->isSnapshot())
    {
        const auto editors = window->findChildren<SuEditor*>();
        for (auto* other : editors)
        {
            if (other == owner || other->filePath().isEmpty() || other->filePath() == path)
            {
                continue;
            }

            if (displayNameOf(other->filePath()) == fileName)
            {
                title = QFileInfo { path }.dir().dirName() + QLatin1Char { '/' } + fileName;
                break;
            }
        }
    }

    QStringList badges;
    QStringList decorationTips;
    QColor tabTextColor;
    for (auto it = fileDecorations.cbegin(); it != fileDecorations.cend(); ++it)
    {
        if (!it->badge.isEmpty())
        {
            badges.append(it->badge);
        }
        if (!it->toolTip.isEmpty())
        {
            decorationTips.append(it->toolTip);
        }
        if (!tabTextColor.isValid() && it->textColor.isValid())
        {
            tabTextColor = it->textColor;
        }
    }

    // A snapshot title already carries the revision ("<short-sha>/<file>"); appending the
    // history badge again would duplicate it. The status-bar decoration label still shows the
    // badge, because it is built separately from fileDecorations.
    QString displayTitle = snapshotTitle.isEmpty() ? title : snapshotTitle;
    if (snapshotTitle.isEmpty() && !badges.isEmpty())
    {
        displayTitle += QLatin1Char(' ') + badges.join(QLatin1Char(' '));
    }

    owner->setWindowTitle(displayTitle);

    if (QcwTabFolder* folder = folderContaining())
    {
        const int index = folder->indexOf(owner);
        if (index >= 0)
        {
            QString toolTip = path;
            if (!decorationTips.isEmpty())
            {
                toolTip += QLatin1Char('\n') + decorationTips.join(QLatin1Char('\n'));
            }
            folder->setTabText(index, displayTitle);
            folder->setTabTextColor(index, tabTextColor);
            folder->setTabToolTip(index, toolTip);
        }
    }
}

void SuTextEditorPrivate::updateFileDecorationLabel()
{
    if (!fileDecorationLabel)
    {
        return;
    }

    QStringList badges;
    QStringList toolTips;
    for (auto it = fileDecorations.cbegin(); it != fileDecorations.cend(); ++it)
    {
        if (!it->badge.isEmpty())
        {
            badges.append(it->badge);
        }
        if (!it->toolTip.isEmpty())
        {
            toolTips.append(it->toolTip);
        }
    }

    if (badges.isEmpty() && toolTips.isEmpty())
    {
        fileDecorationLabel->clear();
        fileDecorationLabel->setToolTip({});
        fileDecorationLabel->hide();
        return;
    }

    fileDecorationLabel->setText(badges.join(QLatin1Char(' ')));
    fileDecorationLabel->setToolTip(toolTips.join(QLatin1Char('\n')));
    fileDecorationLabel->show();
}

void SuTextEditorPrivate::updateTabDirty(bool dirty)
{
    if (QcwTabFolder* folder = folderContaining())
    {
        const int index = folder->indexOf(owner);
        if (index >= 0)
        {
            folder->setTabDirty(index, dirty);
        }
    }
}

void SuTextEditorPrivate::updateStatus()
{
    const QTextCursor cursor = viewer->textCursor();
    const QTextBlock block = cursor.block();
    positionLabel->setText(tr("Ln %1, Col %2").arg(block.blockNumber() + 1).arg(cursor.positionInBlock() + 1));

    formatLabel->setText(tr("%1 %2").arg(document->encodingDisplayName(),
                                         document->newline() == SuDocument::Newline::CrLf ? tr("CRLF") : tr("LF")));

    stateLabel->setText(document->isReadOnly() ? tr("Read-Only") :
                                                 (document->isModified() ? tr("Modified") : QString {}));
    stateLabel->setToolTip(document->isReadOnly() ? document->readOnlyReason() : QString {});
}

void SuTextEditorPrivate::setZoomPercent(int percent)
{
    const int next = qBound(SuEditorSettings::MinZoomPercent, percent, SuEditorSettings::MaxZoomPercent);
    if (next == zoomPercent)
    {
        return;
    }

    zoomPercent = next;
    if (viewer)
    {
        settings.applyTo(viewer, zoomPercent);
    }
    updateZoomButton();
}

void SuTextEditorPrivate::updateZoomButton()
{
    if (!zoomButton)
    {
        return;
    }
    zoomButton->setText(QStringLiteral("%1%").arg(zoomPercent));
    zoomButton->setToolTip(tr("Zoom %1%. Click to reset to 100%.").arg(zoomPercent));
    zoomButton->setAccessibleName(tr("Editor zoom"));
    zoomButton->setAccessibleDescription(tr("Click to reset zoom to 100 percent."));
}

void SuTextEditorPrivate::updateProblemsStatus()
{
    if (!problemsLabel)
    {
        return;
    }
    if (!problems)
    {
        problemsLabel->hide();
        return;
    }

    const QPair<int, int> fileCounts = problems->counts();
    const int errors = fileCounts.first;
    const int warnings = fileCounts.second;
    if (errors == 0 && warnings == 0)
    {
        problemsLabel->clear();
        problemsLabel->setToolTip({});
        problemsLabel->hide();
        return;
    }

    QStringList parts;
    if (errors > 0)
    {
        parts << (errors == 1 ? tr("1 error") : tr("%1 errors").arg(errors));
    }
    if (warnings > 0)
    {
        parts << (warnings == 1 ? tr("1 warning") : tr("%1 warnings").arg(warnings));
    }

    QString text = parts.join(QStringLiteral(", "));
    const int stale = problems->staleCount();
    if (stale > 0)
    {
        text += tr(" (%1 out of date)").arg(stale);
    }
    problemsLabel->setText(text);

    const int infos = problems->infoCount();
    const int notes = problems->noteCount();
    const QHash<QString, int> sources = problems->sourceCounts();

    QStringList toolTip;
    toolTip << tr("This file: %1 error(s), %2 warning(s), %3 info, %4 note")
                   .arg(errors)
                   .arg(warnings)
                   .arg(infos)
                   .arg(notes);
    if (!sources.isEmpty())
    {
        QStringList bySource;
        for (auto it = sources.cbegin(); it != sources.cend(); ++it)
        {
            bySource << QStringLiteral("%1 %2").arg(it.key(), QString::number(it.value()));
        }
        toolTip << tr("Sources: %1").arg(bySource.join(QStringLiteral(", ")));
    }
    if (stale > 0)
    {
        toolTip << tr("%1 diagnostic(s) are out of date because the buffer changed.").arg(stale);
    }
    if (problems->unmappedCount() > 0)
    {
        toolTip << tr("%1 diagnostic(s) point outside the current text.").arg(problems->unmappedCount());
    }
    if (problems->hiddenCount() > 0)
    {
        toolTip
            << tr("%1 diagnostic(s) are not drawn because the file has too many.").arg(problems->hiddenCount());
    }
    toolTip << tr("F8 / Shift+F8: next / previous problem");
    problemsLabel->setToolTip(toolTip.join(QLatin1Char('\n')));
    problemsLabel->show();
}

void SuTextEditorPrivate::navigateProblem(bool forward)
{
    if (!problems || !viewer || !owner)
    {
        return;
    }

    int start = 0;
    int end = 0;
    if (!problems->nextProblem(viewer->textCursor().position(), forward, &start, &end))
    {
        return;
    }

    if (end > start)
    {
        owner->revealRange(start, end);
    }
    else
    {
        owner->revealPosition(start);
    }
}

void SuTextEditorPrivate::updateActionStates()
{
    const bool hasDocument = document->document() != nullptr;
    const bool readOnly = document->isReadOnly();
    const bool hasSelection = viewer->hasSelection();

    saveAction->setEnabled(hasDocument && !readOnly && !document->path().isEmpty());
    saveAsAction->setEnabled(hasDocument && !readOnly);
    undoAction->setEnabled(hasDocument && !readOnly && viewer->isUndoAvailable());
    redoAction->setEnabled(hasDocument && !readOnly && viewer->isRedoAvailable());
    cutAction->setEnabled(hasDocument && !readOnly && hasSelection);
    copyAction->setEnabled(hasDocument && hasSelection);
    pasteAction->setEnabled(hasDocument && !readOnly && viewer->canPaste());
    deleteAction->setEnabled(hasDocument && !readOnly && hasSelection);
    selectAllAction->setEnabled(hasDocument);

    const bool hasProblems = problems && problems->hasProblems();
    if (nextProblemAction)
    {
        nextProblemAction->setEnabled(hasProblems);
    }
    if (previousProblemAction)
    {
        previousProblemAction->setEnabled(hasProblems);
    }
    if (addBlockCommentAction)
    {
        addBlockCommentAction->setEnabled(hasDocument && !readOnly && owner->supportsBlockComments());
    }
    if (removeBlockCommentAction)
    {
        removeBlockCommentAction->setEnabled(hasDocument && !readOnly && owner->supportsBlockComments());
    }
}

void SuTextEditorPrivate::applyEditorTheme()
{
    if (!viewer || applyingTheme)
    {
        return;
    }

    // Never derive the theme from viewer->palette(): setEditorTheme() writes the previous
    // theme's dark colors into it, so a later "Follow the UI theme" would keep choosing dark.
    // The UI palette is the policy input.
    applyingTheme = true;
    const QPalette uiPalette = qApp ? qApp->palette() : viewer->palette();
    const SuEditorTheme theme = SuEditorTheme::fromPalette(uiPalette);
    if (viewer->palette().color(QPalette::Base) != theme.background() ||
        viewer->palette().color(QPalette::Text) != theme.foreground())
    {
        viewer->setEditorTheme(theme);
    }
    applyingTheme = false;
}

void SuTextEditorPrivate::applySettings()
{
    settings = SuEditorSettings::load();
    if (!viewer)
    {
        return;
    }

    settings.applyTo(viewer, zoomPercent);
    applyEditorTheme();
    viewer->setWordWrap(settings.wordWrap);
    viewer->setWhitespaceVisible(settings.showWhitespace);
    viewer->setLineNumbersVisible(settings.lineNumbers);
    viewer->setOverviewRulerVisible(settings.overviewRuler);
    if (problems)
    {
        problems->applyDisplaySettings();
    }
    // Vim mode is a per-editor state machine; the setting creates or drops it, and the mode
    // reads the cursor/document from this editor through SuVimHost.
    if (settings.vim && !vim)
    {
        vim = std::make_unique<SuVimMode>(this);
    }
    else if (!settings.vim && vim)
    {
        vim.reset();
        vimHideCommandLine();
        viewer->clearDecorations(QStringLiteral("vimBlock"));
    }
    updateVimLabel();
    updateVimCursor();
    // The pair-match fill is baked into a decoration, so a theme or palette switch has to
    // recolor it even when the caret has not moved.
    updatePairMatch();
}

QTextDocument* SuTextEditorPrivate::vimDocument() const
{
    return document ? document->document() : nullptr;
}

QTextCursor SuTextEditorPrivate::vimCursor() const
{
    return viewer ? viewer->textCursor() : QTextCursor {};
}

QWidget* SuTextEditorPrivate::vimInputWidget() const
{
    return viewer ? viewer->inputWidget() : nullptr;
}

void SuTextEditorPrivate::vimToggleFold()
{
    if (!folding || !viewer)
    {
        return;
    }
    const int block = viewer->textCursor().blockNumber();
    if (!folding->toggleAt(block) && !folding->unfoldAt(block))
    {
        folding->foldAt(block);
    }
}

void SuTextEditorPrivate::vimFoldAll()
{
    if (folding)
    {
        folding->foldAll();
    }
}

void SuTextEditorPrivate::vimUnfoldAll()
{
    if (folding)
    {
        folding->unfoldAll();
    }
}

void SuTextEditorPrivate::vimIndentSelection(bool outdent)
{
    indentSelectedLines(outdent);
}

int SuTextEditorPrivate::vimViewportLine(int where) const
{
    if (!viewer)
    {
        return -1;
    }
    auto* edit = qobject_cast<QPlainTextEdit*>(viewer->inputWidget());
    if (!edit)
    {
        return -1;
    }
    const int height = edit->viewport()->height();
    int y = 0;
    if (where == 1)
    {
        y = height / 2;
    }
    else if (where == 2)
    {
        y = qMax(0, height - 1);
    }
    return edit->cursorForPosition(QPoint(0, y)).blockNumber();
}

bool SuTextEditorPrivate::vimSaveAs(const QString& path, QString* error)
{
    if (!document)
    {
        return false;
    }
    QString target = path;
    if (target.startsWith(QLatin1String { "~/" }))
    {
        target = QDir::home().absoluteFilePath(target.mid(2));
    }
    QFileInfo info { target };
    if (info.isRelative())
    {
        QString base = QFileInfo(document->path()).absolutePath();
        if (base.isEmpty())
        {
            base = QDir::currentPath();
        }
        target = QDir(base).absoluteFilePath(target);
        info = QFileInfo { target };
    }
    if (info.absolutePath().isEmpty() || !QDir(info.absolutePath()).exists())
    {
        if (error)
        {
            *error = QStringLiteral("E212: Can't open file for writing");
        }
        return false;
    }

    const QString oldPath = document->path();
    if (!document->saveAs(info.absoluteFilePath(), error))
    {
        return false;
    }
    owner->refreshTitle();
    updateStatus();
    updateActionStates();
    publishEvent(SuEditorTopics::Saved);
    publishEvent(SuEditorTopics::PathChanged);
    owner->saved();
    if (oldPath != document->path())
    {
        owner->documentPathChanged(oldPath, document->path());
    }
    owner->documentSaved(document->path());
    return true;
}

int SuTextEditorPrivate::vimUndoSteps() const
{
    return viewer && viewer->document() ? viewer->document()->availableUndoSteps() : 0;
}

bool SuTextEditorPrivate::vimEditFile(const QString& path, bool force, QString* error)
{
    if (!document || !viewer)
    {
        return false;
    }
    if (document->isModified() && !force)
    {
        if (error)
        {
            *error = QStringLiteral("E37: No write since last change (add ! to override)");
        }
        return false;
    }

    QString target = path;
    if (target.startsWith(QLatin1String { "~/" }))
    {
        target = QDir::home().absoluteFilePath(target.mid(2));
    }
    QFileInfo info { target };
    if (info.isRelative())
    {
        QString base = QFileInfo(document->path()).absolutePath();
        if (base.isEmpty())
        {
            base = QDir::currentPath();
        }
        target = QDir(base).absoluteFilePath(target);
        info = QFileInfo { target };
    }
    if (!info.exists() || !info.isFile())
    {
        if (error)
        {
            *error = QStringLiteral("E484: Can't open file %1").arg(path);
        }
        return false;
    }
    owner->openPath(info.absoluteFilePath());
    return true;
}

void SuTextEditorPrivate::vimSetBlockSelection(int anchorLine, int anchorColumn, int activeLine, int activeColumn)
{
    if (!viewer)
    {
        return;
    }
    QTextDocument* textDocument = document->document();
    if (!textDocument)
    {
        return;
    }
    const int firstLine = qMin(anchorLine, activeLine);
    const int lastLine = qMax(anchorLine, activeLine);
    const int firstColumn = qMin(anchorColumn, activeColumn);
    const int lastColumn = qMax(anchorColumn, activeColumn);
    QColor color = viewer->palette().color(QPalette::Highlight);
    color.setAlpha(70);

    QList<SuTextDecoration> decorations;
    for (int line = firstLine; line <= lastLine; ++line)
    {
        const QTextBlock block = textDocument->findBlockByNumber(line);
        if (!block.isValid())
        {
            break;
        }
        const int length = block.text().size();
        const int start = qMin(firstColumn, length);
        const int end = qMin(lastColumn + 1, length);
        if (end > start)
        {
            SuTextDecoration decoration;
            decoration.start = block.position() + start;
            decoration.length = end - start;
            decoration.background = color;
            decorations.append(decoration);
        }
    }
    viewer->setDecorations(QStringLiteral("vimBlock"), decorations);
}

void SuTextEditorPrivate::vimClearBlockSelection()
{
    if (viewer)
    {
        viewer->clearDecorations(QStringLiteral("vimBlock"));
    }
}

void SuTextEditorPrivate::vimScrollHalfPage(bool down)
{
    if (!viewer)
    {
        return;
    }
    auto* edit = qobject_cast<QPlainTextEdit*>(viewer->inputWidget());
    if (!edit)
    {
        return;
    }
    const int lineHeight = qMax(1, edit->fontMetrics().lineSpacing());
    const int lines = qMax(1, edit->viewport()->height() / (2 * lineHeight));
    QTextCursor cursor = edit->textCursor();
    cursor.movePosition(down ? QTextCursor::Down : QTextCursor::Up, QTextCursor::MoveAnchor, lines);
    edit->setTextCursor(cursor);
    edit->ensureCursorVisible();
}

void SuTextEditorPrivate::vimScrollPage(bool down)
{
    if (!viewer)
    {
        return;
    }
    auto* edit = qobject_cast<QPlainTextEdit*>(viewer->inputWidget());
    if (!edit)
    {
        return;
    }
    const int lineHeight = qMax(1, edit->fontMetrics().lineSpacing());
    const int lines = qMax(1, edit->viewport()->height() / lineHeight - 1);
    QTextCursor cursor = edit->textCursor();
    cursor.movePosition(down ? QTextCursor::Down : QTextCursor::Up, QTextCursor::MoveAnchor, lines);
    edit->setTextCursor(cursor);
    edit->ensureCursorVisible();
}

void SuTextEditorPrivate::vimScrollLine(bool down)
{
    if (!viewer)
    {
        return;
    }
    auto* edit = qobject_cast<QPlainTextEdit*>(viewer->inputWidget());
    if (!edit)
    {
        return;
    }
    QScrollBar* bar = edit->verticalScrollBar();
    bar->setValue(bar->value() + (down ? 1 : -1) * bar->singleStep());
}

void SuTextEditorPrivate::vimScrollCursor(int where)
{
    if (!viewer)
    {
        return;
    }
    auto* edit = qobject_cast<QPlainTextEdit*>(viewer->inputWidget());
    if (!edit)
    {
        return;
    }
    const QRect caret = edit->cursorRect();
    const int viewportHeight = edit->viewport()->height();
    int offset = 0;
    if (where == 0)
    {
        offset = caret.top();
    }
    else if (where == 1)
    {
        offset = caret.center().y() - viewportHeight / 2;
    }
    else
    {
        offset = caret.bottom() - viewportHeight + 1;
    }
    QScrollBar* bar = edit->verticalScrollBar();
    bar->setValue(bar->value() + offset);
}

void SuTextEditorPrivate::vimSetCursor(const QTextCursor& cursor)
{
    if (viewer)
    {
        viewer->setTextCursor(cursor);
    }
}

bool SuTextEditorPrivate::vimReadOnly() const
{
    return !document || document->isReadOnly();
}

void SuTextEditorPrivate::vimOpenLine(bool above)
{
    if (!viewer)
    {
        return;
    }

    QTextCursor cursor = viewer->textCursor();
    if (!above)
    {
        cursor.movePosition(QTextCursor::EndOfBlock);
        viewer->setTextCursor(cursor);
        insertAutoIndentedNewline();
        return;
    }

    // Inserting a paragraph separator at a block's start would move the block's text into the
    // new paragraph and leave the caret inside the old line. Open above by inserting after the
    // previous block's text instead; for the first line, split first and then indent the new
    // empty block that stays in front.
    const QTextBlock block = cursor.block();
    const QString leading = leadingWhitespace(block.text());
    if (block.previous().isValid())
    {
        const QTextBlock previous = block.previous();
        cursor.setPosition(previous.position() + previous.text().size());
        cursor.insertText(QStringLiteral("\n") + leading);
        viewer->setTextCursor(cursor);
        return;
    }

    cursor.setPosition(block.position());
    cursor.insertText(QStringLiteral("\n"));
    QTextBlock opened = viewer->document()->findBlockByNumber(0);
    QTextCursor openedCursor { opened };
    openedCursor.movePosition(QTextCursor::EndOfBlock);
    openedCursor.insertText(leading);
    viewer->setTextCursor(openedCursor);
}

void SuTextEditorPrivate::vimStateChanged()
{
    updateVimLabel();
    updateVimCursor();
}

void SuTextEditorPrivate::updateVimCursor()
{
    if (!viewer)
    {
        return;
    }

    // Vim draws a block over the character in its command modes and a thin bar while text is
    // being inserted. Replace and CommandLine keep the bar: Vim does not give them a distinct
    // shape here, and the command line owns the focus anyway.
    SuTextViewer::SuCursorStyle style = SuTextViewer::SuCursorStyle::Line;
    if (vim)
    {
        switch (vim->mode())
        {
        case SuVimMode::Mode::Normal:
        case SuVimMode::Mode::Visual:
        case SuVimMode::Mode::VisualLine:
        case SuVimMode::Mode::VisualBlock:
        case SuVimMode::Mode::OperatorPending:
            style = SuTextViewer::SuCursorStyle::Block;
            break;
        case SuVimMode::Mode::Insert:
        case SuVimMode::Mode::Replace:
        case SuVimMode::Mode::CommandLine:
            break;
        }
    }
    viewer->setCursorStyle(style);
}

void SuTextEditorPrivate::updateVimLabel()
{
    if (!vimLabel)
    {
        return;
    }
    if (!vim)
    {
        vimLabel->clear();
        vimLabel->hide();
        return;
    }

    vimLabel->setText(vim->modeLabel());
    vimLabel->setToolTip(tr("Vim mode: %1").arg(vim->modeLabel()));
    vimLabel->show();
}

void SuTextEditorPrivate::vimUndo()
{
    if (viewer)
    {
        viewer->undo();
    }
}

void SuTextEditorPrivate::vimRedo()
{
    if (viewer)
    {
        viewer->redo();
    }
}

bool SuTextEditorPrivate::vimSave(QString* error)
{
    return owner->saveDocument(error);
}

bool SuTextEditorPrivate::vimReload(bool force, QString* error)
{
    if (!force && owner->isModified())
    {
        if (error)
        {
            *error = tr("E37: No write since last change (add ! to override)");
        }
        return false;
    }
    return owner->reloadDocument(error);
}

void SuTextEditorPrivate::vimRequestClose()
{
    QcwTabFolder* folder = folderContaining();
    if (!folder)
    {
        vimMessage(tr("E37: This editor is not in a tab"));
        return;
    }
    const int index = folder->indexOf(owner);
    if (index >= 0)
    {
        QMetaObject::invokeMethod(folder, "tabCloseRequested", Qt::DirectConnection, Q_ARG(int, index));
    }
}

void SuTextEditorPrivate::vimShowCommandLine(QChar prefix)
{
    if (!vimCommandLine)
    {
        return;
    }
    if (vimMessageTimer)
    {
        vimMessageTimer->stop();
    }
    vimMessageLabel->clear();
    vimMessageLabel->hide();
    vimCommandPrefix->setText(QString(prefix));
    vimCommandPrefix->show();
    loadVimHistory();
    vimHistoryIsSearch = prefix != QLatin1Char { ':' };
    vimHistoryIndex = vimHistoryIsSearch ? vimSearchHistory.size() : vimExHistory.size();
    vimCommandLineEdit->clear();
    vimCommandLineEdit->show();
    vimCommandLine->show();
    vimCommandLineEdit->setFocus(Qt::OtherFocusReason);
}

void SuTextEditorPrivate::loadVimHistory()
{
    if (vimHistoryLoaded)
    {
        return;
    }
    vimHistoryLoaded = true;
    QSettings settings;
    vimExHistory = settings.value(QStringLiteral("gusu/vim/exHistory")).toStringList();
    vimSearchHistory = settings.value(QStringLiteral("gusu/vim/searchHistory")).toStringList();
    while (vimExHistory.size() > 50)
    {
        vimExHistory.removeFirst();
    }
    while (vimSearchHistory.size() > 50)
    {
        vimSearchHistory.removeFirst();
    }
}

void SuTextEditorPrivate::addVimHistory(QChar prefix, const QString& text)
{
    QStringList& history = prefix == QLatin1Char { ':' } ? vimExHistory : vimSearchHistory;
    if (!history.isEmpty() && history.last() == text)
    {
        return;
    }
    history.append(text);
    while (history.size() > 50)
    {
        history.removeFirst();
    }
    QSettings settings;
    settings.setValue(prefix == QLatin1Char { ':' } ? QStringLiteral("gusu/vim/exHistory") :
                                                      QStringLiteral("gusu/vim/searchHistory"),
                      history);
}

void SuTextEditorPrivate::completeVimPath()
{
    if (!vimCommandLineEdit || !document)
    {
        return;
    }
    const QString text = vimCommandLineEdit->text();
    const int space = text.indexOf(QLatin1Char { ' ' });
    if (space <= 0)
    {
        return;
    }
    const QString command = text.left(space);
    if (command != QStringLiteral("e") && command != QStringLiteral("edit") && command != QStringLiteral("saveas") &&
        command != QStringLiteral("sav") && command != QStringLiteral("w"))
    {
        return;
    }
    const QString argument = text.mid(space + 1);
    const int slash = argument.lastIndexOf(QLatin1Char { '/' });
    const QString basePrefix = slash >= 0 ? argument.left(slash + 1) : QString();
    const QString prefix = slash >= 0 ? argument.mid(slash + 1) : argument;

    QString basePath;
    if (basePrefix.startsWith(QLatin1String { "~/" }))
    {
        basePath = QDir::home().absoluteFilePath(basePrefix.mid(2));
    }
    else if (basePrefix.startsWith(QLatin1Char { '/' }))
    {
        basePath = basePrefix;
    }
    else
    {
        QString directory = QFileInfo(document->path()).absolutePath();
        if (directory.isEmpty())
        {
            directory = QDir::currentPath();
        }
        basePath = QDir(directory).absoluteFilePath(basePrefix);
    }

    QDir dir { basePath };
    if (!dir.exists())
    {
        return;
    }
    const QFileInfoList entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot, QDir::Name);
    QStringList names;
    for (const QFileInfo& entry : entries)
    {
        if (entry.fileName().startsWith(prefix))
        {
            names.append(entry.fileName() + (entry.isDir() ? QStringLiteral("/") : QString()));
        }
    }
    if (names.isEmpty())
    {
        return;
    }
    QString completion = names.first();
    for (const QString& name : names)
    {
        int common = 0;
        while (common < completion.size() && common < name.size() && completion.at(common) == name.at(common))
        {
            ++common;
        }
        completion.truncate(common);
    }
    if (names.size() == 1)
    {
        completion = names.first();
    }
    if (completion.isEmpty())
    {
        return;
    }
    vimCommandLineEdit->setText(command + QLatin1Char { ' ' } + basePrefix + completion);
    vimCommandLineEdit->setCursorPosition(vimCommandLineEdit->text().size());
}

void SuTextEditorPrivate::navigateVimHistory(int delta)
{
    if (!vimCommandLineEdit)
    {
        return;
    }
    QStringList& history = vimHistoryIsSearch ? vimSearchHistory : vimExHistory;
    if (history.isEmpty())
    {
        return;
    }
    if (delta < 0)
    {
        vimHistoryIndex = qMax(0, vimHistoryIndex - 1);
    }
    else
    {
        vimHistoryIndex = qMin(history.size(), vimHistoryIndex + 1);
    }
    if (vimHistoryIndex >= history.size())
    {
        vimCommandLineEdit->clear();
        return;
    }
    vimCommandLineEdit->setText(history.at(vimHistoryIndex));
    vimCommandLineEdit->setCursorPosition(vimCommandLineEdit->text().size());
}

void SuTextEditorPrivate::vimHideCommandLine()
{
    if (vimCommandLine)
    {
        vimCommandLine->hide();
    }
    if (vimCommandLineEdit)
    {
        vimCommandLineEdit->clear();
    }
    if (vimMessageLabel)
    {
        vimMessageLabel->hide();
    }
    if (vimMessageTimer)
    {
        vimMessageTimer->stop();
    }
    if (viewer)
    {
        viewer->inputWidget()->setFocus(Qt::OtherFocusReason);
    }
}

void SuTextEditorPrivate::vimMessage(const QString& text)
{
    if (!vimCommandLine || !vimMessageLabel || !vimCommandLineEdit)
    {
        return;
    }
    vimCommandPrefix->hide();
    vimCommandLineEdit->hide();
    vimMessageLabel->setText(text);
    vimMessageLabel->show();
    vimCommandLine->show();
    if (!vimMessageTimer)
    {
        vimMessageTimer = new QTimer { owner };
        vimMessageTimer->setSingleShot(true);
        vimMessageTimer->setInterval(3000);
        QObject::connect(vimMessageTimer, &QTimer::timeout, owner, [this]()
        {
            if (!vim || vim->mode() != SuVimMode::Mode::CommandLine)
            {
                vimHideCommandLine();
            }
        });
    }
    vimMessageTimer->start();
}

void SuTextEditorPrivate::submitVimCommandLine()
{
    if (!vim || !vimCommandLineEdit || !vimCommandPrefix)
    {
        return;
    }
    const QString prefixText = vimCommandPrefix->text();
    const QChar prefix = prefixText.isEmpty() ? QLatin1Char { ':' } : prefixText.at(0);
    const QString command = vimCommandLineEdit->text();
    if (!command.isEmpty())
    {
        addVimHistory(prefix, command);
    }
    vimHideCommandLine();
    vim->submitCommandLine(prefix, command);
}

void SuTextEditorPrivate::cancelVimCommandLine()
{
    vimHideCommandLine();
    if (vim)
    {
        vim->cancelCommandLine();
    }
}

bool SuTextEditorPrivate::vimSearch(const QString& pattern, bool forward, bool wholeWords)
{
    if (!findBar || !findController || pattern.isEmpty())
    {
        return false;
    }
    findBar->setFindText(pattern);
    findBar->setRegex(false);
    findBar->setCaseSensitive(false);
    findBar->setWholeWords(wholeWords);
    findController->updateMatches();
    if (findController->matchCount() == 0)
    {
        findController->closeFindBar();
        return false;
    }
    if (forward)
    {
        findController->findNext();
    }
    else
    {
        // A selected match leaves the caret at its end; collapse to the start so "previous"
        // (and N after ?) does not select the same match again.
        QTextCursor cursor = viewer->textCursor();
        if (cursor.hasSelection())
        {
            cursor.setPosition(cursor.selectionStart());
            viewer->setTextCursor(cursor);
        }
        findController->findPrevious();
    }
    return true;
}

void SuTextEditorPrivate::vimClearSearch()
{
    if (!findController || !viewer)
    {
        return;
    }
    findController->closeFindBar();
    QTextCursor cursor = viewer->textCursor();
    cursor.clearSelection();
    viewer->setTextCursor(cursor);
}

QString SuTextEditorPrivate::indentUnit() const
{
    if (owner->forceTabIndentation() || !settings.insertSpaces)
    {
        return QStringLiteral("\t");
    }
    return QString(settings.tabWidth, QLatin1Char { ' ' });
}

void SuTextEditorPrivate::showContextMenu(const QPoint& globalPosition)
{
    QMenu* menu = owner->createContextMenu();
    if (!menu)
    {
        return;
    }
    if (!menu->isEmpty())
    {
        menu->exec(globalPosition);
    }
    delete menu;
}

void SuTextEditorPrivate::approveClose()
{
    closeApproved = true;
    QTimer::singleShot(0, owner, [this]()
    {
        closeApproved = false;
    });
}

void SuTextEditorPrivate::promptSaveAsOnClose(const std::function<void(bool)>& callback)
{
    const QString path = document->path();
    QMessageBox box { QMessageBox::Warning, tr("File Deleted"),
                      tr("%1 no longer exists on disk. Save its contents to another file before closing?")
                          .arg(displayNameOf(path)),
                      QMessageBox::NoButton, owner };
    QAbstractButton* saveAsButton = nullptr;
    if (!document->isReadOnly())
    {
        saveAsButton = box.addButton(tr("Save As..."), QMessageBox::AcceptRole);
    }
    QAbstractButton* discardButton = box.addButton(tr("Close Without Saving"), QMessageBox::DestructiveRole);
    box.addButton(QMessageBox::Cancel);
    if (auto* saveAsPush = qobject_cast<QPushButton*>(saveAsButton))
    {
        box.setDefaultButton(saveAsPush);
    }

    box.exec();
    if (box.clickedButton() != saveAsButton)
    {
        const bool allowed = box.clickedButton() == discardButton;
        if (allowed)
        {
            approveClose();
        }
        callback(allowed);
        return;
    }

    const QString target = QFileDialog::getSaveFileName(owner, tr("Save As"), document->path());
    if (target.isEmpty())
    {
        callback(false);
        return;
    }

    QString error;
    if (!document->saveAs(target, &error))
    {
        QMessageBox::critical(owner, tr("Save File"), error);
        callback(false);
        return;
    }

    updateTitle();
    updateStatus();
    updateActionStates();
    publishEvent(SuEditorTopics::Saved);
    publishEvent(SuEditorTopics::PathChanged);
    owner->saved();
    if (path != document->path())
    {
        owner->documentPathChanged(path, document->path());
    }
    owner->documentSaved(document->path());
    approveClose();
    callback(true);
}

bool SuTextEditorPrivate::handleEditorKeyPress(QKeyEvent* event)
{
    if (!document || !viewer)
    {
        return false;
    }

    if (vim && vim->handleKey(event))
    {
        return true;
    }

    const Qt::KeyboardModifiers modifiers = event->modifiers();
    if (modifiers.testFlag(Qt::ControlModifier) && event->key() == Qt::Key_Tab)
    {
        return owner->openCounterpart();
    }
    if (modifiers.testFlag(Qt::ControlModifier) && modifiers.testFlag(Qt::ShiftModifier))
    {
        if (event->key() == Qt::Key_BracketLeft)
        {
            foldAtCursor();
            return true;
        }
        if (event->key() == Qt::Key_BracketRight)
        {
            unfoldAtCursor();
            return true;
        }
    }
    if (document->isReadOnly())
    {
        return false;
    }
    if (modifiers.testFlag(Qt::ControlModifier) && event->key() == Qt::Key_D)
    {
        if (modifiers.testFlag(Qt::ShiftModifier))
        {
            duplicateCurrentLine();
        }
        else
        {
            deleteCurrentLine();
        }
        return true;
    }
    if (modifiers.testFlag(Qt::ControlModifier) && !modifiers.testFlag(Qt::ShiftModifier) &&
        event->key() == Qt::Key_Slash && owner->supportsLineComments())
    {
        owner->toggleLineComment();
        return true;
    }
    if (modifiers.testFlag(Qt::ControlModifier) && modifiers.testFlag(Qt::ShiftModifier))
    {
        if (event->key() == Qt::Key_Slash || event->key() == Qt::Key_Question)
        {
            owner->addBlockComment();
            return true;
        }
        if (event->key() == Qt::Key_Backslash || event->key() == Qt::Key_Bar)
        {
            owner->removeBlockComment();
            return true;
        }
    }
    if (modifiers.testFlag(Qt::AltModifier) && (event->key() == Qt::Key_Up || event->key() == Qt::Key_Down))
    {
        moveCurrentLine(event->key() == Qt::Key_Up ? -1 : 1);
        return true;
    }
    if (event->key() == Qt::Key_Home && modifiers == Qt::NoModifier && !viewer->textCursor().hasSelection())
    {
        // Home goes to the first non-whitespace character (what the user wants in almost every
        // case) and a second press goes to column 0, the usual toggle.
        QTextCursor cursor = viewer->textCursor();
        const QTextBlock block = cursor.block();
        const QString text = block.text();
        int firstNonWhitespace = 0;
        while (firstNonWhitespace < text.size() && text.at(firstNonWhitespace).isSpace())
        {
            ++firstNonWhitespace;
        }
        const int target = cursor.positionInBlock() == firstNonWhitespace ? 0 : firstNonWhitespace;
        cursor.setPosition(block.position() + target);
        viewer->setTextCursor(cursor);
        return true;
    }
    if (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)
    {
        indentSelectedLines(event->key() == Qt::Key_Backtab || modifiers.testFlag(Qt::ShiftModifier));
        return true;
    }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && !modifiers.testFlag(Qt::ControlModifier) &&
        !modifiers.testFlag(Qt::AltModifier))
    {
        insertAutoIndentedNewline();
        return true;
    }
    return autoClosePair(event);
}

void SuTextEditorPrivate::deleteCurrentLine()
{
    QTextCursor cursor = viewer->textCursor();
    QTextBlock first = document->document()->findBlock(cursor.selectionStart());
    QTextBlock last = lastSelectedBlock(cursor);
    if (!first.isValid() || !last.isValid())
    {
        return;
    }

    int start = first.position();
    int end = last.next().isValid() ? last.next().position() : last.position() + last.length() - 1;
    if (!last.next().isValid() && first.previous().isValid())
    {
        start = first.position() - 1;
    }
    QTextCursor edit { document->document() };
    edit.setPosition(start);
    edit.setPosition(end, QTextCursor::KeepAnchor);
    edit.removeSelectedText();
    edit.setPosition(qMin(start, document->document()->characterCount() - 1));
    viewer->setTextCursor(edit);
}

void SuTextEditorPrivate::duplicateCurrentLine()
{
    QTextCursor cursor = viewer->textCursor();
    QTextBlock first = document->document()->findBlock(cursor.selectionStart());
    QTextBlock last = lastSelectedBlock(cursor);
    if (!first.isValid() || !last.isValid())
    {
        return;
    }

    const int start = first.position();
    const int end = last.position() + last.length() - 1;
    QString text = document->document()->toPlainText().mid(start, end - start);
    if (last.next().isValid())
    {
        text += QLatin1Char { '\n' };
    }
    else
    {
        text.prepend(QLatin1Char { '\n' });
    }

    const int insertAt = last.next().isValid() ? last.next().position() : end;
    QTextCursor edit { document->document() };
    edit.beginEditBlock();
    edit.setPosition(insertAt);
    edit.insertText(text);
    edit.endEditBlock();
    viewer->setTextCursor(edit);
}

void SuTextEditorPrivate::moveCurrentLine(int direction)
{
    QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection())
    {
        return;
    }

    QTextBlock block = cursor.block();
    QTextBlock other = direction < 0 ? block.previous() : block.next();
    if (!block.isValid() || !other.isValid())
    {
        return;
    }

    const int start = qMin(block.position(), other.position());
    const int end = qMax(block.position() + block.length() - 1, other.position() + other.length() - 1);
    const QString firstText = direction < 0 ? block.text() : other.text();
    const QString secondText = direction < 0 ? other.text() : block.text();

    QTextCursor edit { document->document() };
    edit.beginEditBlock();
    edit.setPosition(start);
    edit.setPosition(end, QTextCursor::KeepAnchor);
    edit.insertText(firstText + QLatin1Char { '\n' } + secondText);
    edit.endEditBlock();
    viewer->setTextCursor(edit);
}

void SuTextEditor::toggleLineComment()
{
    toggleSelectedLines(QStringLiteral("//"));
}

void SuTextEditor::toggleEndOfLineComment()
{
    toggleSelectedLineEnds(QStringLiteral("//"));
}

void SuTextEditor::addBlockComment()
{
    impl->addBlockComment(blockCommentStart(), blockCommentEnd());
}

void SuTextEditor::removeBlockComment()
{
    impl->removeBlockComment(blockCommentStart(), blockCommentEnd());
}

void SuTextEditor::toggleSelectedLineEnds(const QString& token)
{
    impl->toggleSelectedLineEnds(token);
}

void SuTextEditor::toggleSelectedLines(const QString& token)
{
    impl->toggleSelectedLines(token);
}

void SuTextEditorPrivate::toggleSelectedLines(const QString& token)
{
    QTextCursor cursor = viewer->textCursor();
    QTextBlock first = document->document()->findBlock(cursor.selectionStart());
    QTextBlock last = lastSelectedBlock(cursor);
    if (!first.isValid() || !last.isValid())
    {
        return;
    }

    bool allCommented = true;
    bool anyContent = false;
    for (QTextBlock block = first; block.isValid(); block = block.next())
    {
        const QString trimmed = block.text().trimmed();
        if (!trimmed.isEmpty())
        {
            anyContent = true;
            if (!trimmed.startsWith(token))
            {
                allCommented = false;
            }
        }
        if (block == last)
        {
            break;
        }
    }
    if (!anyContent)
    {
        return;
    }

    QList<QTextBlock> blocks;
    for (QTextBlock block = first; block.isValid(); block = block.next())
    {
        blocks.append(block);
        if (block == last)
        {
            break;
        }
    }

    // Begin the group at the caret: Qt stores the group's cursor in the undo command, so a
    // cursor created at position 0 would make undo restore the caret at the start of the file.
    QTextCursor edit = cursor;
    edit.beginEditBlock();
    for (int index = blocks.size() - 1; index >= 0; --index)
    {
        const QTextBlock block = blocks.at(index);
        if (block.text().trimmed().isEmpty())
        {
            continue;
        }
        const QString whitespace = leadingWhitespace(block.text());
        QTextCursor line { block };
        line.setPosition(block.position() + whitespace.size());
        if (allCommented)
        {
            line.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, static_cast<int>(token.size()));
            line.removeSelectedText();
            if (line.document()->characterAt(line.position()) == QLatin1Char { ' ' })
            {
                line.deleteChar();
            }
        }
        else
        {
            line.insertText(token + QLatin1Char(' '));
        }
    }
    edit.endEditBlock();
    viewer->setTextCursor(cursor);
}

void SuTextEditorPrivate::toggleSelectedLineEnds(const QString& token)
{
    QTextCursor cursor = viewer->textCursor();
    QTextBlock first = document->document()->findBlock(cursor.selectionStart());
    QTextBlock last = lastSelectedBlock(cursor);
    if (!first.isValid() || !last.isValid())
    {
        return;
    }

    QList<QTextBlock> blocks;
    bool anyContent = false;
    bool allCommented = true;
    for (QTextBlock block = first; block.isValid(); block = block.next())
    {
        blocks.append(block);
        const QString trimmed = block.text().trimmed();
        // A blank line or a whole-line comment has no code to annotate.
        if (!trimmed.isEmpty() && !trimmed.startsWith(token))
        {
            anyContent = true;
            if (!trimmed.endsWith(QLatin1Char(' ') + token))
            {
                allCommented = false;
            }
        }
        if (block == last)
        {
            break;
        }
    }
    if (!anyContent)
    {
        return;
    }

    QTextCursor edit = cursor;
    edit.beginEditBlock();
    for (int index = blocks.size() - 1; index >= 0; --index)
    {
        const QTextBlock block = blocks.at(index);
        const QString text = block.text();
        const QString trimmed = text.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(token))
        {
            continue;
        }
        const int leading = leadingWhitespace(text).size();
        int end = text.size();
        while (end > leading && text.at(end - 1).isSpace())
        {
            --end;
        }
        const int contentEnd = block.position() + end;

        QTextCursor line { block };
        if (allCommented)
        {
            line.setPosition(contentEnd - token.size() - 1);
            line.setPosition(contentEnd, QTextCursor::KeepAnchor);
            line.removeSelectedText();
        }
        else
        {
            line.setPosition(contentEnd);
            line.insertText(QLatin1Char(' ') + token);
        }
    }
    edit.endEditBlock();
    viewer->setTextCursor(cursor);
}

void SuTextEditorPrivate::addBlockComment(const QString& start, const QString& end)
{
    if (!document || !viewer || document->isReadOnly() || !owner->supportsBlockComments())
    {
        return;
    }

    QTextCursor cursor = viewer->textCursor();
    QTextDocument* textDocument = document->document();
    const QString fullText = textDocument->toPlainText();
    const bool hadSelection = cursor.hasSelection();
    int rangeStart = cursor.selectionStart();
    int rangeEnd = cursor.selectionEnd();

    if (!hadSelection)
    {
        const QTextBlock block = cursor.block();
        if (!block.isValid())
        {
            return;
        }
        const QString line = block.text();
        const int contentStart = leadingWhitespace(line).size();
        int contentEnd = line.size();
        while (contentEnd > contentStart && line.at(contentEnd - 1).isSpace())
        {
            --contentEnd;
        }
        rangeStart = block.position() + contentStart;
        rangeEnd = block.position() + contentEnd;
    }

    if (rangeStart >= rangeEnd)
    {
        return;
    }
    if (fullText.mid(rangeStart, start.size()) == start &&
        fullText.mid(rangeEnd - end.size(), end.size()) == end)
    {
        return;
    }
    const int enclosingStart = fullText.lastIndexOf(start, rangeStart);
    if (enclosingStart >= 0)
    {
        const int enclosingEnd = fullText.indexOf(end, enclosingStart + start.size());
        if (enclosingEnd >= 0 && enclosingEnd + end.size() >= rangeEnd)
        {
            return;
        }
    }

    QTextCursor edit = cursor;
    edit.beginEditBlock();
    edit.setPosition(rangeEnd);
    edit.insertText(end);
    edit.setPosition(rangeStart);
    edit.insertText(start);
    edit.endEditBlock();

    QTextCursor result { textDocument };
    if (hadSelection)
    {
        result.setPosition(rangeStart + start.size());
        result.setPosition(rangeEnd + start.size(), QTextCursor::KeepAnchor);
    }
    else
    {
        const int offset = qBound(0, cursor.position() - rangeStart, rangeEnd - rangeStart);
        result.setPosition(qMin(rangeStart + start.size() + offset, textDocument->characterCount() - 1));
    }
    viewer->setTextCursor(result);
}

void SuTextEditorPrivate::removeBlockComment(const QString& start, const QString& end)
{
    if (!document || !viewer || document->isReadOnly() || !owner->supportsBlockComments())
    {
        return;
    }

    QTextCursor cursor = viewer->textCursor();
    QTextDocument* textDocument = document->document();
    const QString fullText = textDocument->toPlainText();
    const bool hadSelection = cursor.hasSelection();
    const int rangeStart = cursor.selectionStart();
    const int rangeEnd = cursor.selectionEnd();
    int commentStart = -1;
    int commentEnd = -1;

    if (hadSelection && rangeEnd - rangeStart >= start.size() + end.size() &&
        fullText.mid(rangeStart, start.size()) == start &&
        fullText.mid(rangeEnd - end.size(), end.size()) == end)
    {
        commentStart = rangeStart;
        commentEnd = rangeEnd - end.size();
    }
    else
    {
        commentStart = fullText.lastIndexOf(start, rangeStart);
        if (commentStart >= 0)
        {
            const int close = fullText.indexOf(end, commentStart + start.size());
            if (close >= 0 && close + end.size() >= rangeEnd)
            {
                commentEnd = close;
            }
        }
    }

    if (commentStart < 0 || commentEnd < commentStart)
    {
        return;
    }

    QTextCursor edit = cursor;
    edit.beginEditBlock();
    edit.setPosition(commentEnd);
    edit.setPosition(commentEnd + end.size(), QTextCursor::KeepAnchor);
    edit.removeSelectedText();
    edit.setPosition(commentStart);
    edit.setPosition(commentStart + start.size(), QTextCursor::KeepAnchor);
    edit.removeSelectedText();
    edit.endEditBlock();

    const auto mapped = [&](int position)
    {
        if (position > commentEnd + end.size())
        {
            position -= end.size();
        }
        if (position > commentStart + start.size())
        {
            position -= start.size();
        }
        return qBound(0, position, textDocument->characterCount() - 1);
    };

    QTextCursor result { textDocument };
    if (hadSelection)
    {
        result.setPosition(mapped(rangeStart));
        result.setPosition(mapped(rangeEnd), QTextCursor::KeepAnchor);
    }
    else
    {
        result.setPosition(mapped(rangeEnd));
    }
    viewer->setTextCursor(result);
}

void SuTextEditorPrivate::indentSelectedLines(bool outdent)
{
    QTextCursor cursor = viewer->textCursor();
    if (!cursor.hasSelection())
    {
        if (outdent)
        {
            QTextBlock block = cursor.block();
            const QString whitespace = leadingWhitespace(block.text());
            if (!whitespace.isEmpty())
            {
                QTextCursor edit { block };
                edit.setPosition(block.position());
                edit.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor,
                                  whitespace.startsWith(QLatin1Char { '\t' }) ?
                                      1 :
                                      qMin(settings.tabWidth, static_cast<int>(whitespace.size())));
                edit.removeSelectedText();
                viewer->setTextCursor(edit);
            }
        }
        else
        {
            cursor.insertText(indentUnit());
            viewer->setTextCursor(cursor);
        }
        return;
    }

    QTextBlock first = document->document()->findBlock(cursor.selectionStart());
    QTextBlock last = lastSelectedBlock(cursor);
    if (!first.isValid() || !last.isValid())
    {
        return;
    }

    QList<QTextBlock> blocks;
    for (QTextBlock block = first; block.isValid(); block = block.next())
    {
        blocks.append(block);
        if (block == last)
        {
            break;
        }
    }

    QTextCursor edit = cursor;
    edit.beginEditBlock();
    for (int index = blocks.size() - 1; index >= 0; --index)
    {
        const QTextBlock block = blocks.at(index);
        if (outdent)
        {
            const QString whitespace = leadingWhitespace(block.text());
            if (!whitespace.isEmpty())
            {
                QTextCursor line { block };
                line.setPosition(block.position());
                const int count = whitespace.startsWith(QLatin1Char { '\t' }) ?
                                      1 :
                                      qMin(settings.tabWidth, static_cast<int>(whitespace.size()));
                line.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, count);
                line.removeSelectedText();
            }
        }
        else
        {
            QTextCursor line { block };
            line.setPosition(block.position());
            line.insertText(indentUnit());
        }
    }
    edit.endEditBlock();
    viewer->setTextCursor(cursor);
}

void SuTextEditorPrivate::insertAutoIndentedNewline()
{
    QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection())
    {
        cursor.removeSelectedText();
    }

    QTextDocument* textDocument = document->document();
    const QString fullText = textDocument->toPlainText();
    const QString languageInsertion = owner->stringLineBreakInsertion(fullText, cursor.position());
    if (!languageInsertion.isEmpty())
    {
        cursor.insertText(languageInsertion);
        viewer->setTextCursor(cursor);
        return;
    }

    {
        const QString blockStart = owner->supportsBlockComments() ? owner->blockCommentStart() : QString {};
        const QString blockEnd = owner->supportsBlockComments() ? owner->blockCommentEnd() : QString {};
        int stringStart = -1;
        if (lexicalContextAt(fullText, cursor.position(), blockStart, blockEnd, &stringStart) ==
                TextContext::String &&
            stringStart >= 0 && stringStart < fullText.size() &&
            fullText.at(stringStart) == QLatin1Char('"'))
        {
            const QChar prefix = stringStart > 0 ? fullText.at(stringStart - 1) : QChar {};
            const bool rawString = prefix == QLatin1Char('r') || prefix == QLatin1Char('R') ||
                                   prefix == QLatin1Char('#');
            const SuTextEditor::StringLineBreakMode mode = owner->stringLineBreakMode();
            if (!rawString && mode != SuTextEditor::StringLineBreakMode::None)
            {
                const QTextBlock quoteBlock = textDocument->findBlock(stringStart);
                const int quoteColumn = stringStart - quoteBlock.position();
                if (mode == SuTextEditor::StringLineBreakMode::AdjacentLiterals)
                {
                    const QString indent(quoteColumn, QLatin1Char(' '));
                    cursor.insertText(QStringLiteral("\"\n") + indent + QStringLiteral("\""));
                }
                else
                {
                    const QString indent(quoteColumn + 1, QLatin1Char(' '));
                    cursor.insertText(QStringLiteral("\\\n") + indent);
                }
                viewer->setTextCursor(cursor);
                return;
            }
        }
    }

    if (owner->supportsBlockComments() && owner->blockCommentStart() == QStringLiteral("/*") &&
        insideBlockComment(document->document()->toPlainText(), cursor.position(),
                           owner->blockCommentStart(), owner->blockCommentEnd()))
    {
        const QTextBlock block = cursor.block();
        const QString line = block.text();
        int starColumn = line.indexOf(QLatin1Char('*'));
        for (QTextBlock previous = block.previous(); starColumn < 0 && previous.isValid();
             previous = previous.previous())
        {
            const int index = previous.text().indexOf(QLatin1Char('*'));
            if (index >= 0)
            {
                starColumn = index;
            }
        }
        if (starColumn < 0)
        {
            starColumn = leadingWhitespace(line).size() + 1;
        }
        const QString indent(starColumn, QLatin1Char(' '));
        if (line.mid(cursor.positionInBlock()).trimmed() == QStringLiteral("*/"))
        {
            const int insertAt = cursor.position();
            QTextCursor edit = cursor;
            edit.beginEditBlock();
            edit.setPosition(insertAt);
            edit.setPosition(block.position() + line.size(), QTextCursor::KeepAnchor);
            edit.removeSelectedText();
            const QString continuation = QStringLiteral("\n") + indent + QStringLiteral("* ");
            const QString closing = QStringLiteral("\n") + indent + QStringLiteral("*/");
            edit.insertText(continuation + closing);
            edit.setPosition(insertAt + continuation.size());
            edit.endEditBlock();
            viewer->setTextCursor(edit);
            return;
        }
        cursor.insertText(QStringLiteral("\n") + indent + QStringLiteral("* "));
        viewer->setTextCursor(cursor);
        return;
    }

    const QTextBlock block = cursor.block();
    const int column = cursor.positionInBlock();
    const QString text = block.text();
    const QString before = text.left(column);
    const QString after = text.mid(column);
    const QString leading = leadingWhitespace(text);
    const QString trimmedBefore = before.trimmed();
    const QString trimmedAfter = after.trimmed();
    const QString unit = indentUnit();

    // Enter between an auto-paired `{` and `}` splits the line into the opening line, an
    // indented empty line and the closing brace on its own line. Without this the closing
    // brace stayed on the cursor line, and the next Enter moved it to column 0.
    if (trimmedBefore.endsWith(QLatin1Char { '{' }) && trimmedAfter == QStringLiteral("}"))
    {
        const QString inner = leading + unit;
        const int insertAt = cursor.position();
        cursor.insertText(QStringLiteral("\n") + inner + QLatin1Char { '\n' } + leading);
        cursor.setPosition(insertAt + 1 + inner.size());
        viewer->setTextCursor(cursor);
        return;
    }

    QString indent = leading;
    if (trimmedBefore.endsWith(QLatin1Char { '{' }) || trimmedBefore.endsWith(QLatin1Char { ':' }))
    {
        indent += unit;
    }
    // The whitespace before the caret belongs to the line the caret leaves. When the caret is
    // already at that line's first non-whitespace character (the usual case right before a
    // closing brace) the brace's own indentation has to survive, so no level is removed.
    const bool atLineIndent = trimmedBefore.isEmpty();
    if (!atLineIndent && trimmedAfter.startsWith(QLatin1Char { '}' }) && indent.endsWith(unit))
    {
        indent.chop(unit.size());
    }

    cursor.insertText(QStringLiteral("\n") + indent);
    viewer->setTextCursor(cursor);
}

bool SuTextEditorPrivate::autoClosePair(QKeyEvent* event)
{
    if (event->modifiers().testFlag(Qt::ControlModifier) || event->modifiers().testFlag(Qt::AltModifier))
    {
        return false;
    }

    const QString text = event->text();
    if (text.size() != 1)
    {
        return false;
    }
    const QChar ch = text.at(0);
    if (ch == QLatin1Char { '*' } && owner->supportsBlockComments() &&
        owner->blockCommentStart() == QStringLiteral("/*"))
    {
        QTextCursor cursor = viewer->textCursor();
        if (!cursor.hasSelection())
        {
            const int position = cursor.position();
            QTextDocument* textDocument = cursor.document();
            const bool afterSlash = position > 0 && textDocument->characterAt(position - 1) == QLatin1Char { '/' };
            const bool afterLineCommentSlash = afterSlash && position > 1 &&
                                               textDocument->characterAt(position - 2) == QLatin1Char { '/' };
            if (afterSlash && !afterLineCommentSlash && textDocument->characterAt(position) != QLatin1Char { '*' } &&
                lexicalContextAt(textDocument->toPlainText(), position, owner->blockCommentStart(),
                                 owner->blockCommentEnd()) == TextContext::Code)
            {
                cursor.insertText(QStringLiteral("**/"));
                cursor.setPosition(position + 1);
                viewer->setTextCursor(cursor);
                return true;
            }
        }
    }
    if (ch == QLatin1Char { ')' } || ch == QLatin1Char { ']' } || ch == QLatin1Char { '}' } ||
        ch == QLatin1Char { '"' } || ch == QLatin1Char { '\'' })
    {
        QTextCursor cursor = viewer->textCursor();
        if (!cursor.hasSelection() && cursor.document()->characterAt(cursor.position()) == ch)
        {
            cursor.movePosition(QTextCursor::Right);
            viewer->setTextCursor(cursor);
            return true;
        }
        return false;
    }

    QChar close;
    if (ch == QLatin1Char { '(' })
    {
        close = QLatin1Char { ')' };
    }
    else if (ch == QLatin1Char { '[' })
    {
        close = QLatin1Char { ']' };
    }
    else if (ch == QLatin1Char { '{' })
    {
        close = QLatin1Char { '}' };
    }
    else if (ch == QLatin1Char { '"' } || ch == QLatin1Char { '\'' })
    {
        close = ch;
    }
    else
    {
        return false;
    }

    QTextCursor cursor = viewer->textCursor();
    if (cursor.hasSelection())
    {
        const QString selected = cursor.selectedText();
        const int start = cursor.selectionStart();
        cursor.insertText(QString { ch } + selected + QString { close });
        cursor.setPosition(start + 1);
        cursor.setPosition(start + 1 + selected.size(), QTextCursor::KeepAnchor);
        viewer->setTextCursor(cursor);
        return true;
    }

    if (ch == QLatin1Char { '"' } || ch == QLatin1Char { '\'' })
    {
        const QChar previous = cursor.position() > 0 ? cursor.document()->characterAt(cursor.position() - 1) : QChar {};
        const QChar next = cursor.document()->characterAt(cursor.position());
        if (next == close)
        {
            cursor.movePosition(QTextCursor::Right);
            viewer->setTextCursor(cursor);
            return true;
        }
        if (previous.isLetterOrNumber() || previous == QLatin1Char { '_' } || previous == QLatin1Char { '\\' })
        {
            return false;
        }
    }

    const int position = cursor.position();
    cursor.insertText(QString { ch } + QString { close });
    cursor.setPosition(position + 1);
    viewer->setTextCursor(cursor);
    return true;
}

void SuTextEditorPrivate::foldAtCursor()
{
    if (!folding)
    {
        return;
    }
    if (folding->foldAt(viewer->textCursor().blockNumber()))
    {
        ensureCursorVisibleAfterFold();
    }
}

void SuTextEditorPrivate::unfoldAtCursor()
{
    if (folding)
    {
        folding->unfoldAt(viewer->textCursor().blockNumber());
    }
}

void SuTextEditorPrivate::updateFoldActions()
{
    const bool bulk = folding && folding->supportsBulkOperations();
    if (foldAllAction)
    {
        foldAllAction->setEnabled(bulk && folding->isAvailable() && !folding->ranges().isEmpty());
    }
    if (unfoldAllAction)
    {
        unfoldAllAction->setEnabled(bulk && folding->hasCollapsed());
    }
    if (foldCommentsAction)
    {
        foldCommentsAction->setEnabled(bulk && folding->hasCommentRanges());
    }
    if (unfoldCommentsAction)
    {
        unfoldCommentsAction->setEnabled(bulk && folding->hasCollapsedComments());
    }
}

void SuTextEditorPrivate::ensureCursorVisibleAfterFold()
{
    if (!folding || !document || !viewer)
    {
        return;
    }

    const int blockNumber = viewer->textCursor().blockNumber();
    const QTextBlock current = document->document()->findBlockByNumber(blockNumber);
    if (!current.isValid() || current.isVisible())
    {
        return;
    }

    const SuFoldRange* range = folding->rangeAt(blockNumber);
    if (!range)
    {
        return;
    }
    const QTextBlock start = document->document()->findBlockByNumber(range->startBlock);
    if (!start.isValid())
    {
        return;
    }

    QTextCursor cursor { document->document() };
    cursor.setPosition(start.position() + qMax(0, start.length() - 1));
    viewer->setTextCursor(cursor);
    viewer->centerCursor();
}

void SuTextEditorPrivate::goToLine()
{
    bool ok = false;
    const int current = viewer->textCursor().blockNumber() + 1;
    const int line = QInputDialog::getInt(owner, tr("Go to Line"), tr("Line:"), current, 1,
                                          document->document()->blockCount(), 1, &ok);
    if (!ok)
    {
        return;
    }

    const QTextBlock block = document->document()->findBlockByNumber(line - 1);
    if (!block.isValid())
    {
        return;
    }
    publishNavigationStart();
    QTextCursor cursor { block };
    cursor.movePosition(QTextCursor::StartOfBlock);
    viewer->setTextCursor(cursor);
    viewer->centerCursor();
    publishNavigation();
}

void SuTextEditorPrivate::publishNavigationStart()
{
    publishCurrentLocation(SuSelectionKeys::NavigationStartTopic);
}

void SuTextEditorPrivate::publishNavigation()
{
    publishCurrentLocation(SuSelectionKeys::NavigationTopic);
}

void SuTextEditorPrivate::publishCurrentLocation(QLatin1String topic)
{
    // The window owns the history; the editor reports the location it is about to leave
    // (NavigationStartTopic) and the one it arrived at (NavigationTopic).
    QcwWindow* window = owner->owningWindow();
    QcwTopicService* topics = window ? window->topicService() : nullptr;
    if (!topics || window->currentView() != owner || !viewer || !document)
    {
        return;
    }

    const QString path = document->path();
    QTextCursor cursor = viewer->textCursor();
    if (path.isEmpty())
    {
        return;
    }

    // A range navigation (a search/Problems hit) selects the hit; the location the history
    // returns to is its start, not the caret at the end of the selection.
    if (cursor.hasSelection())
    {
        cursor.setPosition(cursor.selectionStart());
    }

    QVariantMap payload;
    payload.insert(QString(SuSelectionKeys::Path), path);
    payload.insert(QString(SuSelectionKeys::Line), cursor.blockNumber() + 1);
    payload.insert(QString(SuSelectionKeys::Column), cursor.positionInBlock() + 1);
    topics->publish(QString(topic), payload);
}

void SuTextEditor::setDebugExecutionLine(int line)
{
    if (!impl)
    {
        return;
    }
    impl->debugExecutionLine = qMax(0, line);
    impl->applyDebugExecutionLine();
}

void SuTextEditor::clearDebugExecutionLine()
{
    if (!impl)
    {
        return;
    }
    impl->debugExecutionLine = 0;
    impl->applyDebugExecutionLine();
}

void SuTextEditorPrivate::applyDebugExecutionLine()
{
    if (!viewer || !document)
    {
        return;
    }
    if (debugExecutionLine <= 0)
    {
        viewer->clearDecorations(QStringLiteral("debugExecution"));
        viewer->clearGutterMarks(QStringLiteral("debugExecution"));
        return;
    }

    const int blockNumber = debugExecutionLine - 1;
    const QTextBlock block = document->document()->findBlockByNumber(blockNumber);
    if (!block.isValid())
    {
        viewer->clearDecorations(QStringLiteral("debugExecution"));
        viewer->clearGutterMarks(QStringLiteral("debugExecution"));
        return;
    }

    SuTextDecoration decoration;
    decoration.start = block.position();
    decoration.length = 0;
    decoration.fullWidth = true;
    decoration.background = QColor { 255, 193, 7, 70 };
    viewer->setDecorations(QStringLiteral("debugExecution"), { decoration });

    SuGutterMark mark;
    mark.block = blockNumber;
    mark.color = QColor { 255, 152, 0 };
    mark.icon = QStringLiteral("debug-stackframe-active");
    mark.toolTip = SuTextEditor::tr("Current execution line");
    viewer->setDiagnosticsColumnVisible(true);
    viewer->setGutterMarks(QStringLiteral("debugExecution"), { mark });
}

void SuTextEditorPrivate::updateBreakpointMarks()
{
    if (!viewer || !document)
    {
        return;
    }
    auto* debug = SuServices::get<SuDebugService>();
    if (!debug)
    {
        return;
    }

    const QString path = document->path();
    if (path.isEmpty())
    {
        viewer->clearGutterMarks(QStringLiteral("breakpoints"));
        return;
    }

    QList<SuGutterMark> marks;
    const int blockCount = document->document()->blockCount();
    for (const SuBreakpoint& breakpoint : debug->breakpoints()->breakpointsForPath(path))
    {
        if (breakpoint.line <= 0 || breakpoint.line > blockCount)
        {
            continue;
        }
        SuGutterMark mark;
        mark.block = breakpoint.line - 1;
        // Same 16 px side as the Break Points table icon; the 12 px default read as a tiny dot.
        mark.size = 16;
        mark.color = breakpoint.enabled ? QColor { 211, 58, 58 } : QColor { 150, 150, 150 };
        mark.hollow = !breakpoint.enabled;
        QStringList details;
        if (!breakpoint.condition.isEmpty())
        {
            details.append(SuTextEditor::tr("condition: %1").arg(breakpoint.condition));
        }
        if (!breakpoint.hitCondition.isEmpty())
        {
            details.append(SuTextEditor::tr("hit count: %1").arg(breakpoint.hitCondition));
        }
        mark.icon =
            details.isEmpty() ? QStringLiteral("circle-filled") : QStringLiteral("debug-breakpoint-conditional");
        mark.toolTip = details.isEmpty() ? SuTextEditor::tr("Breakpoint at line %1").arg(breakpoint.line) :
                                           SuTextEditor::tr("Breakpoint at line %1: %2")
                                               .arg(breakpoint.line)
                                               .arg(details.join(QStringLiteral(", ")));
        marks.append(mark);
    }

    viewer->setDiagnosticsColumnVisible(true);
    viewer->setGutterMarks(QStringLiteral("breakpoints"), marks);
}

void SuTextEditorPrivate::syncBreakpointAnchors()
{
    if (documentReloading)
    {
        return;
    }
    if (!document || !document->document())
    {
        breakpointAnchors.clear();
        return;
    }

    QTextDocument* textDocument = document->document();
    auto* debug = SuServices::get<SuDebugService>();
    const QString path = document->path();

    QSet<QString> liveIds;
    if (debug && !path.isEmpty())
    {
        const int blockCount = textDocument->blockCount();
        for (const SuBreakpoint& breakpoint : debug->breakpoints()->breakpointsForPath(path))
        {
            liveIds.insert(breakpoint.id);
            if (breakpoint.line <= 0 || breakpoint.line > blockCount)
            {
                // Keep the persisted line but no anchor: an edited document may grow later.
                breakpointAnchors.remove(breakpoint.id);
                continue;
            }

            const int blockNumber = breakpoint.line - 1;
            auto it = breakpointAnchors.find(breakpoint.id);
            if (it == breakpointAnchors.end() || it->document() != textDocument)
            {
                QTextCursor cursor { textDocument };
                cursor.setPosition(textDocument->findBlockByNumber(blockNumber).position());
                breakpointAnchors.insert(breakpoint.id, cursor);
            }
            // An existing cursor is authoritative while the document is open: it moved with the
            // edit and updateBreakpointLinesFromAnchors() writes that line back to the store.
            // Resetting it from the stored line here would race the block-count/contents signals
            // and undo the shift.
        }
    }

    for (auto it = breakpointAnchors.begin(); it != breakpointAnchors.end();)
    {
        if (liveIds.contains(it.key()))
        {
            ++it;
        }
        else
        {
            it = breakpointAnchors.erase(it);
        }
    }
}

void SuTextEditorPrivate::updateBreakpointLinesFromAnchors()
{
    if (refreshingBreakpointAnchors || documentReloading || !document || !document->document())
    {
        return;
    }

    auto* debug = SuServices::get<SuDebugService>();
    const QString path = document->path();
    if (!debug || path.isEmpty())
    {
        return;
    }

    QTextDocument* textDocument = document->document();
    auto* manager = debug->breakpoints();
    const QList<SuBreakpoint> breakpoints = manager->breakpointsForPath(path);

    refreshingBreakpointAnchors = true;
    for (const SuBreakpoint& breakpoint : breakpoints)
    {
        auto it = breakpointAnchors.find(breakpoint.id);
        if (it == breakpointAnchors.end() || it->document() != textDocument)
        {
            continue;
        }

        const QTextBlock block = it->block();
        if (!block.isValid())
        {
            continue;
        }

        // A QTextCursor moves with edits. Its block is therefore the line the breakpoint still
        // belongs to after lines were inserted, removed, moved or undoed above it.
        const int line = block.blockNumber() + 1;
        if (line != breakpoint.line)
        {
            manager->setLine(breakpoint.id, line, block.text().trimmed());
        }
    }
    refreshingBreakpointAnchors = false;
}

void SuTextEditorPrivate::refreshBreakpointAnchors()
{
    if (!document || !document->document())
    {
        return;
    }

    auto* debug = SuServices::get<SuDebugService>();
    const QString path = document->path();
    if (!debug || path.isEmpty())
    {
        return;
    }

    QTextDocument* textDocument = document->document();
    auto* manager = debug->breakpoints();
    for (const SuBreakpoint& breakpoint : manager->breakpointsForPath(path))
    {
        if (breakpoint.line <= 0 || breakpoint.line > textDocument->blockCount())
        {
            continue;
        }
        manager->setAnchorText(breakpoint.id, textDocument->findBlockByNumber(breakpoint.line - 1).text().trimmed());
    }
}

QT_END_NAMESPACE
