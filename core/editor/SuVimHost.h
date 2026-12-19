// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QChar>
#include <QString>
#include <QTextBlock>
#include <QTextCursor>

QT_BEGIN_NAMESPACE

class QKeyEvent;
class QTextDocument;
class QWidget;

/**
 * @interface SuVimHost
 * @brief What the Vim mode needs from the editor it drives.
 *
 * @details The mode is a plain state machine over the document: it asks the host for the current
 * cursor/document, writes the cursor back, edits through QTextCursor, and delegates the things
 * that depend on the editor's own policies to the host: opening an auto-indented line, undo/redo,
 * save/reload/close, the find bar, the bottom command line and the status label. Keeping the
 * interface explicit keeps SuVimMode independent of SuTextEditor internals.
 */
class SuVimHost
{
public:
    virtual ~SuVimHost() = default;

    /// The document the mode drives; nullptr when the host has no document yet.
    virtual QTextDocument* vimDocument() const = 0;

    /// The editor's current cursor, selection included.
    virtual QTextCursor vimCursor() const = 0;

    /// The widget that receives typing; used to replay the last change for `.`.
    virtual QWidget* vimInputWidget() const = 0;

    virtual void vimToggleFold() = 0;
    virtual void vimFoldAll() = 0;
    virtual void vimUnfoldAll() = 0;
    virtual void vimIndentSelection(bool outdent) = 0;
    virtual void vimSetBlockSelection(int anchorLine, int anchorColumn, int activeLine, int activeColumn) = 0;
    virtual void vimClearBlockSelection() = 0;
    virtual void vimScrollHalfPage(bool down) = 0;
    virtual void vimScrollPage(bool down) = 0;
    virtual void vimScrollLine(bool down) = 0;

    /// 0 = top, 1 = center, 2 = bottom.
    virtual void vimScrollCursor(int where) = 0;
    virtual bool vimEditFile(const QString& path, bool force, QString* error) = 0;
    virtual bool vimSaveAs(const QString& path, QString* error) = 0;

    /// 0 = top visible line, 1 = middle, 2 = bottom.
    virtual int vimViewportLine(int where) const = 0;
    virtual int vimUndoSteps() const = 0;

    /// Writes @p cursor back to the editor (scrolls it into view).
    virtual void vimSetCursor(const QTextCursor& cursor) = 0;

    /// True when edits must be rejected (read-only document or snapshot).
    virtual bool vimReadOnly() const = 0;

    /// Opens an auto-indented line above/below the cursor and leaves the caret on it.
    virtual void vimOpenLine(bool above) = 0;

    /// The mode or pending state changed; the host refreshes its status label.
    virtual void vimStateChanged() = 0;

    virtual void vimUndo() = 0;
    virtual void vimRedo() = 0;

    /// Saves the current file; on failure sets @p error and returns false.
    virtual bool vimSave(QString* error) = 0;

    /// Reloads from disk; a modified buffer is refused unless @p force is set.
    virtual bool vimReload(bool force, QString* error) = 0;

    /// Asks the window to close this editor through the normal tab-close flow.
    virtual void vimRequestClose() = 0;

    /// Shows the bottom command line with @p prefix (`:`, `/` or `?`) and focuses its field.
    virtual void vimShowCommandLine(QChar prefix) = 0;
    virtual void vimHideCommandLine() = 0;

    /// Shows a short message (for example a failed `:w`) in the command-line row.
    virtual void vimMessage(const QString& text) = 0;

    /// Runs a literal search; returns false when nothing matched.
    virtual bool vimSearch(const QString& pattern, bool forward, bool wholeWords) = 0;

    /// Drops the find matches/highlight without moving the cursor.
    virtual void vimClearSearch() = 0;
};

QT_END_NAMESPACE
