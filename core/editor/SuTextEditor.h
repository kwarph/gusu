// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuEditor.h"
#include "SuLanguageTypes.h"
#include "SuTextViewer.h"

#include <QHash>
#include <QString>
#include <QVariantMap>

#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE

class QEvent;
class QHideEvent;
class QKeyEvent;
class QMenu;
class QTextDocument;
class QToolButton;
class QcwCommandHandler;
class SuDocument;
class SuDocumentSyntax;
class SuEditorProblems;
class SuFoldingController;
class SuFindBar;
class SuFindController;
class SuOutlineProxyModel;
class SuTextEditorPrivate;

/**
 * @class SuTextEditor
 * @brief One file in one tab: the shared text editor implementation the plugins build on.
 *
 * @details The view owns a SuDocument (text, path, encoding, watch) and a SuTextViewer (the
 * display, normally SuPlainTextViewer) and mediates between them. It contributes the File/Edit
 * actions to the window, marks its tab dirty, asks before closing with unsaved work, and saves
 * the cursor and scroll position in the session state.
 *
 * @par Session state
 * `extraState` carries `path` (authoritative after a Save As), `cursor`, `anchor` and the
 * viewer's scroll position. A restored document is always loaded clean from disk; unsaved
 * buffers are not restored.
 */
class GUSU_EXPORT SuTextEditor : public SuEditor
{
    Q_OBJECT
public:
    /// Builds the editor's context menu, including the contextMenuAboutToShow() hook.
    QMenu* createContextMenu();

    /// How the editor paints occurrences of the symbol under the cursor.
    enum class SuOccurrenceMode
    {
        /// A same-document, whole-word scan; language-agnostic and synchronous.
        Lexical,
        /// File-local ranges supplied by the language service's document-highlight answer.
        Semantic
    };

    explicit SuTextEditor(QWidget* parent = nullptr);
    ~SuTextEditor() override;

    /// The bound text model; nullptr only during teardown.
    QTextDocument* document() const;

    void openPath(const QString& path) override;
    QString filePath() const override;
    bool openSnapshot(const QString& path, const QString& text, const QString& readOnlyReason) override;
    void setSnapshotTitle(const QString& title) override;
    int currentBlock() const override;
    int currentColumn() const override;
    int currentOffset() const override;
    bool saveDocument(QString* error = nullptr) override;
    bool reloadDocument(QString* error = nullptr) override;
    /// The document's canonical text encoding (for example "UTF-8" or "GBK").
    QString textEncoding() const;
    /// Re-reads the file using @p encoding as an explicit override; discards unsaved changes.
    bool reopenWithEncoding(const QString& encoding, QString* error = nullptr);
    /// Changes the encoding and writes the current buffer immediately.
    bool saveWithEncoding(const QString& encoding, QString* error = nullptr);
    /// Changes the encoding for the next save; the buffer becomes modified.
    bool convertToEncoding(const QString& encoding, QString* error = nullptr);
    bool isModified() const override;
    bool isReadOnly() const override;
    bool isSnapshot() const override;
    QString text() const override;
    QString selectedText() const override;

    /// Enlarges the selection to the next tree-sitter node (word -> expression -> ...).
    void expandSelection();
    /// Reverts one expandSelection() step.
    void shrinkSelection();

    void focusEditor() override;
    void revealPosition(int position, bool center = false) override;
    void revealRange(int start, int end) override;
    int positionAt(int line, int column) const override;
    int applyTextEdits(const QList<SuTextEdit>& edits) override;
    void refreshTitle() override;
    SuOutlineProxyModel* outlineModel() override;
    void fileMoved(const QString& newPath) override;
    void setFileDecoration(const QString& owner, const SuEditorDecoration& decoration) override;
    void clearFileDecoration(const QString& owner) override;
    void setLineChangeBars(const QString& owner, const QList<SuLineChangeBar>& bars) override;
    void clearLineChangeBars(const QString& owner) override;
    void setInlineAnnotations(const QString& owner, const QHash<int, SuInlineAnnotation>& annotations) override;
    void clearInlineAnnotations(const QString& owner) override;
    QHash<int, SuInlineAnnotation> inlineAnnotations(const QString& owner) const override;

    /// Switches the occurrence source; Semantic expects setSemanticOccurrences() from the
    /// language editor.
    void setOccurrenceMode(SuOccurrenceMode mode);
    SuOccurrenceMode occurrenceMode() const;

    /// Replaces the semantic occurrence ranges drawn with the occurrence owner.
    void setSemanticOccurrences(const QList<SuDocumentHighlight>& highlights);

    /// Per-editor text zoom, in percent of the configured editor font (100 is normal).
    /// Ctrl++/Ctrl+=, Ctrl+- and Ctrl+0 step it; Ctrl+wheel does the same from the text area.
    int zoomPercent() const;
    void zoomIn();
    void zoomOut();
    void resetZoom();

    /// Marks the 1-based line the debugger is stopped at; 0 clears the marker.
    /// The marker is a separate decoration/gutter owner from problems and breakpoints.
    void setDebugExecutionLine(int line);
    void clearDebugExecutionLine();

    /// The in-editor find strip and its behavior object; both are owned by the editor.
    SuFindBar* findBar() const;
    SuFindController* findController() const;

    /**
     * @brief The tree-sitter syntax session attached to this editor's document, or nullptr.
     * @details A language plugin installs one in documentOpened(); the highlighter and other
     * structure consumers (Outline, folding, indent) read the same session. The editor
     * owns it and destroys it before the document.
     */
    SuDocumentSyntax* documentSyntax() const;

    /// The document's folding controller, or nullptr when the editor has no syntax session.
    SuFoldingController* foldingController() const;

    /**
     * @brief The Problems projection of this editor, or nullptr during teardown.
     * @details The editor owns it and deletes it before the viewer and the document. The
     * abstract SuEditor interface stays unchanged; consumers that need the projection use this
     * concrete accessor (the status label, the navigation handlers and tests).
     */
    SuEditorProblems* problemsProjection() const;

    QHash<QString, QcwCommandHandler*> commandHandlers() const override;
    QWidget* statusBarWidget() const override;
    void canClose(const std::function<void(bool)>& callback) override;
    void canRemove(const std::function<void(bool)>& callback) override;
    void saveExtraState(QVariantMap& state) const override;
    void restoreExtraState(const QVariantMap& state) override;

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void changeEvent(QEvent* event) override;
    void retranslateUi() override;
    bool eventFilter(QObject* watched, QEvent* event) override;

    /// Opens the counterpart of the current file when the editor knows one (C++ header/source).
    /// The default does nothing; Ctrl+Tab is handled by the text editor only when this returns true.
    virtual bool openCounterpart();

    /// True when openCounterpart() has a target; Navigate > Switch Header/Source uses it to
    /// decide whether the command is available.
    virtual bool canOpenCounterpart() const
    {
        return false;
    }

    /**
     * @brief Language-neutral document lifecycle hooks for subclasses.
     * @details A language plugin overrides these to attach its own collaborator; the text
     * editor itself knows nothing about language services. The defaults do nothing.
     */
    virtual void documentOpened(const QString& path);
    /// Called after openSnapshot() installed a read-only historical version. A language plugin
    /// installs syntax/highlighting here but must not attach a language service: the pseudo path
    /// is not a workspace file.
    virtual void documentSnapshotOpened(const QString& path);
    virtual void documentSaved(const QString& path);
    virtual void documentPathChanged(const QString& oldPath, const QString& newPath);

    /// The document object, for a subclass that attaches a collaborator to it.
    SuDocument* textDocument() const;

    /// The viewer, for a subclass that attaches a language collaborator to it.
    SuTextViewer* textViewer() const;

    /// Installs or replaces this editor's syntax session; the previous one is destroyed.
    void setDocumentSyntax(std::unique_ptr<SuDocumentSyntax> syntax);

    /// Creates this editor's Outline model (proxy and source) on first use; the default
    /// provides none.
    virtual SuOutlineProxyModel* createOutlineModel();

    /**
     * @brief The find actions (Find, Replace, Find Next/Previous) route through these hooks.
     *
     * @details The default target is this editor's own source viewer. A subclass with a second
     * searchable surface (the Markdown preview) overrides them to pick the pane under the user's
     * focus. The keyboard shortcuts and context-menu entries still belong to the same actions.
     */
    virtual void showFind();
    virtual void showReplace();
    virtual void findNext();
    virtual void findPrevious();

    /**
     * @brief True when Tab must always insert a real tab, regardless of the global
     *        `insertSpaces` setting.
     * @details Makefiles need tabs in recipes; the Make editor overrides this. The default
     * leaves the user's Editor preference in charge.
     */
    virtual bool forceTabIndentation() const
    {
        return false;
    }

    /// Adds this editor's actions to the context menu. Subclasses call the base implementation
    /// first, then append their language actions.
    virtual void populateContextMenu(QMenu* menu);

    /**
     * @brief Toggles the line comment of the selected lines (Ctrl+/ and Edit > Toggle Comment).
     *
     * @details The operation is virtual so a language supplies its own behavior and token: the
     * default inserts or removes C/C++'s `// ` (SuCppEditor and the generic editor keep it),
     * while SuCmakeEditor overrides this and calls toggleSelectedLines() with `#`. The toggle
     * only adds or removes the token and one space, so it never rewrites the rest of the line.
     */
    virtual void toggleLineComment();

    /**
     * @brief The shared line-comment toggle behind toggleLineComment().
     * @details Inserts @p token plus one space at the first non-blank column of every selected
     * line, or removes the token (and one following space) when every selected line already
     * starts with it. One undo step; the selection is preserved.
     */
    void toggleSelectedLines(const QString& token);

    /**
     * @brief Toggles a comment at the end of the selected lines (Edit > Toggle End-of-Line Comment).
     *
     * @details Same seam as toggleLineComment(): the default appends or removes C/C++'s ` //`,
     * while SuCmakeEditor overrides it with `#`. Blank lines and lines that are already whole
     * comments (`trimmed.startsWith(token)`) are left alone, so the operation only touches code
     * lines; the token is inserted after the line's trimmed content and removed again when the
     * content ends with it.
     */
    virtual void toggleEndOfLineComment();

    /// The shared end-of-line toggle behind toggleEndOfLineComment().
    void toggleSelectedLineEnds(const QString& token);

    /**
     * @brief Whether this editor's language supports line comments.
     * @details The default is true (Ctrl+/ and the two toggle actions in the context menu).
     * A format that has no comment syntax, such as strict JSON, returns false so its context
     * menu does not offer a shortcut that would produce an invalid file.
     */
    virtual bool supportsLineComments() const
    {
        return true;
    }

    /**
     * @brief Whether this editor's language supports C-style block comments.
     *
     * @details The default is true (C/C++, Rust and the generic text editor use C-style
     * block-comment delimiters). The `#`-comment language editors override it to false so they
     * do not offer the two block comment actions.
     */
    virtual bool supportsBlockComments() const
    {
        return true;
    }

    /// The opening delimiter for addBlockComment()/removeBlockComment().
    virtual QString blockCommentStart() const
    {
        return QStringLiteral("/*");
    }

    /// The closing delimiter for addBlockComment()/removeBlockComment().
    virtual QString blockCommentEnd() const
    {
        return QStringLiteral("*/");
    }

    enum class StringLineBreakMode
    {
        None,
        AdjacentLiterals,
        EscapedNewline
    };

    /**
     * @brief How Enter inside a double-quoted string literal splits the line.
     *
     * @details AdjacentLiterals (C/C++ and the generic editor) closes the first literal and
     * opens a second one on the next line at the opening quote's column; the concatenation
     * keeps the string value unchanged. EscapedNewline (Rust) inserts a backslash-newline
     * continuation instead, because Rust does not concatenate adjacent literals. None leaves
     * the normal newline behavior unchanged; a language whose string syntax differs can
     * override stringLineBreakInsertion() instead.
     */
    virtual StringLineBreakMode stringLineBreakMode() const
    {
        return StringLineBreakMode::AdjacentLiterals;
    }

    /**
     * @brief Language-specific Enter insertion when the caret is inside a string literal.
     * @details The returned text replaces the normal Enter handling and may contain the newline
     *          and a reopened literal; an empty result keeps the shared behavior. Languages
     *          whose string syntax differs from C/C++'s double-quoted literals can override
     *          this instead of encoding that syntax in core.
     * @param text The document text at the time of the key press.
     * @param position The caret's UTF-16 position in @p text.
     */
    virtual QString stringLineBreakInsertion(const QString& text, int position) const
    {
        Q_UNUSED(text)
        Q_UNUSED(position)
        return {};
    }

    /**
     * @brief Wraps the selected text, or the current line's content, in block-comment delimiters.
     * @details One undo step. A selection is kept around the content; the caret on a line
     * without a selection stays at the same content offset. An already-wrapped range is left
     * untouched. Ctrl+Shift+/ and the context menu call this.
     */
    virtual void addBlockComment();

    /**
     * @brief Removes the delimiters of the block comment containing the selection or caret.
     * @details A selection exactly wrapped by the delimiters removes those two tokens. One undo
     * step; Ctrl+Shift+backslash and the context menu call this.
     */
    virtual void removeBlockComment();

private:
    friend class SuTextEditorPrivate;

    SuTextEditorPrivate* impl;
};

QT_END_NAMESPACE
