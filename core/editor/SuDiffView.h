// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuTextHighlight.h"

#include <QcwView.h>

#include <QString>

QT_BEGIN_NAMESPACE

class QMenu;
class QToolBar;
class SuDiffModel;
class SuDiffViewPrivate;

/**
 * @class SuDiffView
 * @brief The generic read-only diff view: two aligned text panes plus hunk navigation.
 *
 * @details The view owns its widgets and the two QTextDocuments it displays, but borrows the
 * SuDiffModel (the caller keeps it alive). It knows nothing about files or VCS: a caller
 * supplies the two text snapshots, a generic Compare command reads them from disk, and the VCS
 * module builds them from blobs. Scenario-specific actions are added by overriding
 * populateToolBar(), extendContextMenu() and updateScenarioState(); the rendering, padding and
 * scroll synchronization stay in this class.
 */
class GUSU_EXPORT SuDiffView : public QcwView
{
    Q_OBJECT
public:
    enum class Layout
    {
        /// Two panes side by side; the default layout.
        SideBySide,
        /// A single lane with +/- prefixes.
        Unified
    };

    explicit SuDiffView(QWidget* parent = nullptr);
    ~SuDiffView() override;

    /// Borrows @p model (null clears the view); the caller owns it.
    void setModel(SuDiffModel* model);
    SuDiffModel* model() const;

    /// Display labels above the panes; an empty label hides that header.
    void setSideLabels(const QString& left, const QString& right);

    void setLayout(Layout layout);
    Layout layout() const;

    /// Collapse long unchanged runs; the choice is remembered in QcwSettings for new views.
    void setCompactMode(bool compact);
    bool isCompactMode() const;

    /**
     * @brief Applies a layout and compact mode without writing the app-wide remembered choice.
     *
     * @details setLayout() and setCompactMode() persist the choice so every new diff view
     * inherits it. A host with a view-local default (the History view's small embedded diff,
     * for example) calls this instead: the panes change, the view's own actions follow, but
     * the QcwSettings values and therefore the standalone diff views are untouched. One
     * rebuild covers both changes.
     */
    void setPresentation(Layout layout, bool compact);

    /// Returns the hunk index reached by hunk navigation, or -1 when none is selected.
    int currentHunk() const;

    /// Moves the selection to the next/previous hunk and centers both panes; wraps around.
    void nextHunk();
    void previousHunk();

    /// Emits refreshRequested() so the producer can re-read its inputs.
    void refresh();

    /**
     * @brief Replaces the panes with @p message; an empty message returns to the model.
     *
     * @details A scenario subclass uses it for states the generic view cannot render — a binary
     * side, an oversized input, a failed snapshot read. A later model rebuild switches back to
     * the panes on its own, so callers only have to set the message for the state they enter.
     * An empty message is a no-op while the panes are already showing.
     */
    void setScenarioMessage(const QString& message);

    /**
     * @brief Colours the two source snapshots by syntax role.
     *
     * @details @p left and @p right are UTF-16 ranges in SuDiffModel::leftText()/rightText(),
     * produced by an editor's highlighter for the corresponding path. The view maps source
     * lines onto its aligned display rows (padding rows, gap markers and the unified prefixes
     * are accounted for) and re-colours from the pane palette's SuEditorTheme, so a palette
     * change keeps the spans and only re-derives the formats. Spans that do not belong to the
     * current model texts are dropped, and empty lists clear the colours.
     */
    void setSourceHighlights(const SuTextHighlightSpans& left, const SuTextHighlightSpans& right);

    QToolBar* topRightToolBar() const override;
    QWidget* statusBarWidget() const override;

signals:
    /// The refresh action was triggered; the producer reloads the snapshots.
    void refreshRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void retranslateUi() override;

    /// Appended after the base Previous/Next/Refresh actions; a VCS subclass adds stage/
    /// unstage/open-file here.
    virtual void populateToolBar(QToolBar* toolbar);

    /// Appended to the standard text context menu of either pane.
    virtual void extendContextMenu(QMenu* menu);

    /// Called after a model rebuild or a hunk navigation; a subclass refreshes its own state.
    virtual void updateScenarioState();

private:
    SuDiffViewPrivate* impl;
    friend class SuDiffViewPrivate;
};

QT_END_NAMESPACE
