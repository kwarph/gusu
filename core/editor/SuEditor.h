// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "QcwView.h"
#include "SuGlobal.h"
#include "SuTextTypes.h"

#include <QColor>
#include <QString>

#include <functional>

QT_BEGIN_NAMESPACE

class QMenu;
class SuOutlineProxyModel;
struct SuInlineAnnotation;
struct SuLineChangeBar;

/**
 * @struct SuEditorDecoration
 * @brief A short, owner-supplied file decoration shown on the editor tab and status bar.
 *
 * @details @c badge is a small text token such as "[M]"; @c toolTip explains it. The editor
 * composes decorations from independent owners, so VCS can decorate a file without the editor
 * knowing what VCS is. @c textColor optionally overrides the tab label color; when several
 * owners set one, the first valid color in owner-key order wins (a QMap iterates sorted), and
 * an invalid value leaves the theme's tab color. Color is an accent, not the only signal:
 * every owner should keep its badge and tooltip too.
 *
 * The struct is presentation-only and does not edit the document.
 */
struct GUSU_EXPORT SuEditorDecoration
{
    QString badge;
    QString toolTip;
    QColor textColor;
};

/**
 * @class SuEditor
 * @brief The base class of every editor view.
 *
 * @details Consumers — the editor service, Problem navigation and the outline host — depend on
 * this interface, never on a concrete editor. A language plugin subclasses SuTextEditor and
 * attaches its language services; it does not reimplement this part.
 */
class GUSU_EXPORT SuEditor : public QcwView
{
    Q_OBJECT
public:
    explicit SuEditor(QWidget* parent = nullptr);
    ~SuEditor() override;

    /// Loads @p path into this view, replacing what it showed; publishes the editor topics.
    virtual void openPath(const QString& path) = 0;

    /// The file shown, or an empty string for a view that holds no file yet.
    virtual QString filePath() const = 0;

    /**
     * @brief Shows @p text as an immutable snapshot under the pseudo path @p path.
     * @return true when the editor accepted the snapshot; the default is false.
     *
     * @details The History view uses it for "Open This Version": the editor must not read the
     * pseudo path, must mark the document read-only with @p readOnlyReason and must not
     * synchronize it to a language service. SuTextEditor implements it; an editor plugin with
     * a different document model can leave the default and the caller falls back.
     */
    virtual bool openSnapshot(const QString& path, const QString& text, const QString& readOnlyReason)
    {
        Q_UNUSED(path)
        Q_UNUSED(text)
        Q_UNUSED(readOnlyReason)
        return false;
    }

    /// Sets the tab title a snapshot editor shows instead of the pseudo-path basename.
    /// The default ignores it; SuTextEditor uses it for the "<short-sha>/<file>" label.
    virtual void setSnapshotTitle(const QString& title)
    {
        Q_UNUSED(title)
    }

    /// Gives keyboard focus to the actual text input. The default focuses the view widget;
    /// SuTextEditor focuses its viewer's input widget.
    virtual void focusEditor();

    /// The 0-based block (line) that holds the cursor, or -1 for an editor without a text
    /// viewer. Annotate uses it to resolve the commit of the line under the caret.
    virtual int currentBlock() const
    {
        return -1;
    }

    /// The 0-based column of the caret on currentBlock(), or -1 when the editor has no viewer.
    /// The navigation history records it so Back restores the caret, not just the line.
    virtual int currentColumn() const
    {
        return -1;
    }

    /// The 0-based QTextDocument character offset of the caret, or -1 without a viewer.
    /// Back/Forward only need line/column; the edit history uses the offset for the proximity
    /// merge that keeps nearby edits as one location.
    virtual int currentOffset() const
    {
        return -1;
    }

    /// Saves to the current path; never opens a dialog. The error is set when the document is
    /// read-only or the write fails.
    virtual bool saveDocument(QString* error = nullptr) = 0;

    /**
     * @brief Reads the file at filePath() again, discarding the current buffer.
     *
     * @details The branch-switch flow saves dirty editors first and then reloads the clean ones
     * so files changed by the checkout are not left stale in their tabs. A view without a file
     * document (or a read-only historical snapshot) returns false. The default is a no-op.
     */
    virtual bool reloadDocument(QString* error = nullptr)
    {
        Q_UNUSED(error)
        return false;
    }

    virtual bool isModified() const = 0;

    /**
     * @brief Asks whether this editor may discard its buffer because its file is being removed.
     * @param callback Called exactly once with true when the removal may proceed.
     * @details Unlike canClose(), the path is about to disappear: a Save/Keep option would be
     *          misleading because the file is deleted immediately afterwards. A dirty buffer is
     *          therefore offered only Discard and Cancel. The default delegates to canClose()
     *          for editors without a text document.
     */
    virtual void canRemove(const std::function<void(bool)>& callback)
    {
        canClose(callback);
    }

    /// True when the editor refuses edits (a read-only document). Operations that rewrite
    /// several files check this before changing anything; the default is editable.
    virtual bool isReadOnly() const
    {
        return false;
    }

    /// True when the editor shows a read-only historical snapshot (no workspace file behind it).
    virtual bool isSnapshot() const
    {
        return false;
    }

    virtual QString text() const = 0;

    /**
     * @brief The text currently selected in the editor's input, or an empty string.
     * @details Used by window-level commands such as Find in Files, which seed their query
     * from the editor the user was last working in even while another view holds the focus.
     * The default is empty for editors without a text selection concept.
     */
    virtual QString selectedText() const
    {
        return {};
    }

    /**
     * @brief Puts the cursor at a 0-based QTextDocument character @p position.
     * @param center Also scroll so the target line is vertically centered when possible.
     *        Navigation features such as Go to Definition use it; plain cursor moves do not.
     */
    virtual void revealPosition(int position, bool center = false) = 0;

    /**
     * @brief Reveals @p start..@p end as a selection and centers its line.
     * @details The text cursor selects @p start..@p end (anchor at the start, caret at the end),
     * so the match is the editor's real selection and can be copied or typed over, and the
     * viewport is centered on it when the document allows it. Search results and the Outline
     * use it; @p end <= @p start degrades to revealPosition(), which clears any selection.
     */
    virtual void revealRange(int start, int end) = 0;

    /// The document offset of a 1-based @p line and @p column, clamped to that line.
    virtual int positionAt(int line, int column) const = 0;

    /**
     * @brief Applies replacement edits to the buffer in one undo step.
     * @return The number of edits applied; an edit whose range no longer contains its
     *         @c expected text is skipped.
     * @details The default is a no-op for editors that cannot edit text. SuTextEditor
     *          delegates to SuDocument::applyTextEdits(), so the tab is marked dirty and a
     *          single undo restores all edits. Replace in Files uses this for open buffers.
     */
    virtual int applyTextEdits(const QList<SuTextEdit>& edits)
    {
        Q_UNUSED(edits)
        return 0;
    }

    /// Recomputes the tab title; used when another editor with the same basename appears or
    /// disappears.
    virtual void refreshTitle() = 0;

    /// The Outline model this editor provides, or nullptr when it has none. The editor owns it;
    /// the Outline view only borrows it and never asks the editor for symbols.
    virtual SuOutlineProxyModel* outlineModel()
    {
        return nullptr;
    }

    /// The file itself moved to @p newPath (renamed or moved in the Project tree). The buffer
    /// is kept; only the path, the title and the watch change.
    virtual void fileMoved(const QString& newPath) = 0;

    /**
     * @brief Replaces the file decoration owned by @p owner.
     * @details The default does nothing for editors that have no tab/status decoration. An
     * empty badge and tooltip is equivalent to clearFileDecoration(). Decorations are owner
     * keyed, so independent producers compose instead of overwriting each other.
     */
    virtual void setFileDecoration(const QString& owner, const SuEditorDecoration& decoration)
    {
        Q_UNUSED(owner)
        Q_UNUSED(decoration)
    }

    /// Removes the file decoration owned by @p owner.
    virtual void clearFileDecoration(const QString& owner)
    {
        Q_UNUSED(owner)
    }

    /// Replaces the line change bars owned by @p owner. The default does nothing.
    virtual void setLineChangeBars(const QString& owner, const QList<SuLineChangeBar>& bars)
    {
        Q_UNUSED(owner)
        Q_UNUSED(bars)
    }

    /// Removes the line change bars owned by @p owner.
    virtual void clearLineChangeBars(const QString& owner)
    {
        Q_UNUSED(owner)
    }

    /// Replaces the inline annotation column owned by @p owner (VCS annotate). Default: none.
    virtual void setInlineAnnotations(const QString& owner, const QHash<int, SuInlineAnnotation>& annotations)
    {
        Q_UNUSED(owner)
        Q_UNUSED(annotations)
    }

    /// Removes the inline annotations owned by @p owner.
    virtual void clearInlineAnnotations(const QString& owner)
    {
        Q_UNUSED(owner)
    }

    /// The inline annotations owned by @p owner (empty by default).
    virtual QHash<int, SuInlineAnnotation> inlineAnnotations(const QString& owner) const;

signals:
    /// The buffer text changed: typing, undo, a reload or a formatter rewrite.
    void textChanged();

    /// The document was written to disk by saveDocument(). VCS annotate re-reads blame from
    /// this signal; it is not emitted for a reload or an autosave of an untouched buffer.
    void saved();

    /// The editor's context menu is about to show; owners may append their own section.
    void contextMenuAboutToShow(QMenu* menu, const QString& path);
};

QT_END_NAMESPACE
