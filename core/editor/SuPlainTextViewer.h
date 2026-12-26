// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextViewer.h"

QT_BEGIN_NAMESPACE

class QEvent;
class QShowEvent;
class SuPlainTextViewerPrivate;

/**
 * @class SuPlainTextViewer
 * @brief The QPlainTextEdit implementation of SuTextViewer.
 *
 * @details Wraps the widget instead of inheriting it, so the document layer and the editor keep
 * working against SuTextViewer and other presentations can implement the contract without
 * touching either. The wrapped edit borrows the document: binding installs the QPlainTextDocumentLayout
 * that QPlainTextEdit requires and leaves the parent alone, so SuDocument stays the owner.
 *
 * @note Destroy the viewer before the document it shows.
 */
class GUSU_EXPORT SuPlainTextViewer : public SuTextViewer
{
    Q_OBJECT
public:
    explicit SuPlainTextViewer(QWidget* parent = nullptr);
    ~SuPlainTextViewer() override;

    void setDocument(QTextDocument* document) override;
    QTextDocument* document() const override;

    QTextCursor textCursor() const override;
    void setTextCursor(const QTextCursor& cursor) override;

    void undo() override;
    void redo() override;
    void cut() override;
    void copy() override;
    void paste() override;
    void selectAll() override;
    void deleteSelection() override;

    bool canPaste() const override;
    bool hasSelection() const override;
    bool isUndoAvailable() const override;
    bool isRedoAvailable() const override;

    bool isReadOnly() const override;
    void setReadOnly(bool readOnly) override;

    int positionAt(const QPoint& viewportPosition) const override;
    QWidget* inputWidget() const override;
    QWidget* viewportWidget() const override;
    QRect cursorRect() const override;
    void setCursorStyle(SuCursorStyle style) override;
    SuCursorStyle cursorStyle() const override;
    QRect cursorCellRect() const override;

    void setFont(const QFont& font) override;
    QFont font() const override;
    void setEditorTheme(const SuEditorTheme& theme) override;
    void setTabStopDistance(qreal distance) override;

    void setCurrentLineHighlighted(bool highlighted) override;
    bool isCurrentLineHighlighted() const override;

    void setLineNumbersVisible(bool visible) override;
    bool lineNumbersVisible() const override;
    void setLineNumberLabelProvider(SuLineNumberLabelProvider provider) override;
    QString lineNumberLabel(int blockNumber) const override;
    void setLineNumberWidthHint(int characters) override;

    void setDecorations(const QString& owner, const QList<SuTextDecoration>& decorations) override;
    void clearDecorations(const QString& owner) override;
    QList<SuTextDecoration> decorations(const QString& owner) const override;

    void setGutterMarks(const QString& owner, const QList<SuGutterMark>& marks) override;
    QList<SuGutterMark> gutterMarks(const QString& owner) const override;
    void clearGutterMarks(const QString& owner) override;

    void setInlineAnnotations(const QString& owner, const QHash<int, SuInlineAnnotation>& annotations) override;
    void clearInlineAnnotations(const QString& owner) override;
    QHash<int, SuInlineAnnotation> inlineAnnotations(const QString& owner) const override;

    void setLineChangeBars(const QString& owner, const QList<SuLineChangeBar>& bars) override;
    QList<SuLineChangeBar> lineChangeBars(const QString& owner) const override;
    void clearLineChangeBars(const QString& owner) override;

    void setOverviewMarks(const QString& owner, const QList<SuOverviewMark>& marks) override;
    QList<SuOverviewMark> overviewMarks(const QString& owner) const override;
    void clearOverviewMarks(const QString& owner) override;
    void setOverviewRulerVisible(bool visible) override;
    bool isOverviewRulerVisible() const override;

    void setDiagnosticsColumnVisible(bool visible) override;
    bool diagnosticsColumnVisible() const override;

    void addToolTipHandler(const QString& owner, int priority, SuToolTipHandler handler) override;
    void removeToolTipHandler(const QString& owner) override;

    void setFoldMarkers(const QList<SuFoldMarker>& markers) override;
    void setFoldPreviewHighlighter(std::function<SuTextHighlightSpans(const QString& text)> highlighter) override;

    void centerCursor() override;

    void setWordWrap(bool wrap) override;
    bool wordWrap() const override;
    void setWhitespaceVisible(bool visible) override;
    bool whitespaceVisible() const override;
    void scrollToBottom() override;
    bool isScrolledToBottom() const override;
    QPair<int, int> visibleBlockRange() const override;

    SuViewerState viewState() const override;
    void restoreViewState(const SuViewerState& state) override;

    /// Builds the standard text context menu with codicon icons and announces it.
    QMenu* createContextMenu() override;

protected:
    void changeEvent(QEvent* event) override;
    void retranslateUi();
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void updateExtraSelections();

    SuPlainTextViewerPrivate* impl;
};

QT_END_NAMESPACE
