// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuSearchTypes.h"
#include "SuTreeView.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

class QAction;
class QLabel;
class QResizeEvent;
class QShowEvent;
class QToolBar;
class QToolButton;
class QcwTreeProxyModel;
class SuSearchResultsModel;
class SuSearchResultsService;
class SuSearchResultsViewPrivate;

/**
 * @class SuSearchResultsView
 * @brief The per-window Search Results panel: a consumer of SuSearchResultsService.
 *
 * @details The panel renders the session the service owns. It subscribes to the service's
 * reset/progress signals in postSetupUi(), filters them by its owning window's
 * suSearchWindowId(), pulls sessionState() after a reset and appends later batches through
 * searchMatchesAppended(). It never receives an imperative call from the service implementation
 * and owns no result lifecycle: a new search replaces the whole model, and Clear goes back
 * through the service so every consumer drops the same rows.
 *
 * The view owns its model and proxy because results are window-scoped state while the view
 * creator is one instance per process (the documented exception to "the creator owns the
 * model"). Grouping, sorting, deduplication and the counts come from SuSearchResultsModel;
 * navigation is one signal. The creator wires matchActivated() to
 * SuEditorService::openFileRange(), so this class knows no editor. It never publishes the window
 * selection topic and never refreshes the result after an edit.
 *
 * A result can carry a Rename or Replace intent (SuSearchOptions). The view then shows one
 * rewrite row above the status line; confirming it emits applyRequested() and the creator runs
 * SuSearchResultApplier over matches(). The view still never reads or edits a file itself.
 *
 * The window title and the tab text are always "Search Results": QCW persists the tab text in the
 * saved layout, so a result-specific title would describe content the restored, empty panel no
 * longer holds. The result title and the counts live in the one-line status above the filter bar
 * (or "No results.").
 */
class GUSU_EXPORT SuSearchResultsView : public SuTreeView
{
    Q_OBJECT
public:
    explicit SuSearchResultsView(QWidget* parent = nullptr);
    ~SuSearchResultsView() override;

    /// True while the service's current session is still searching.
    bool isSearching() const;

    /// The base title of the shown result; it is shown in the status line, not in the tab.
    QString title() const;

    /// The number of distinct matches currently shown.
    int matchCount() const;

    /// The number of file groups currently shown.
    int fileCount() const;

    /// Every match of the shown result, in model order. The creator applies a Rename/Replace
    /// operation to this snapshot; the panel itself never edits a file.
    QList<SuSearchMatch> matches() const;

    /// The rewrite instructions that arrived with the current result.
    SuSearchOptions searchOptions() const;

    /// Gives the rewrite field focus and selects its text. Called after a reset brought a
    /// rewrite result or an in-progress replace search forward, so the user can type at once.
    void focusTransformField();

    /// Reports the outcome of one apply. A successful apply disables the row until the next
    /// result arrives; a refused one leaves it editable so the user can retry.
    void setTransformResult(const QString& message, bool applied);

    /// The panel's top-right toolbar: expand/collapse, Clear All Results plus the streaming
    /// Cancel action.
    QToolBar* topRightToolBar() const override;

signals:
    /// The user pressed Cancel in the top-right toolbar. The creator forwards this to
    /// SuSearchResultsService::cancelSearch().
    void cancelRequested();

    /// A match row was activated; the start and end are one-based, like the Problems contract.
    /// The end lets the consumer reveal the whole hit instead of a single caret position.
    /// @p matchedText is the text the hit covered when the result was captured: the editor
    /// re-anchors on it, because a file edited after the search can shift the recorded column.
    void
    matchActivated(const QString& path, int line, int column, int endLine, int endColumn, const QString& matchedText);

    /// The user confirmed the rewrite row with @p replacement. The creator applies it to
    /// matches() through SuSearchResultApplier; the panel does not know what an editor is.
    void applyRequested(const QString& replacement);

    /// The whole shown result was replaced or cleared (not emitted for a streamed batch). The
    /// creator republishes SuSearchTopics::Matches from this, so an editor drops the old hits
    /// even when the new result is empty; the model's insert/data signals only cover appends.
    void resultChanged();

protected:
    bool postSetupUi() override;
    void retranslateUi() override;
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    SuSearchResultsViewPrivate* impl;

    friend class SuSearchResultsViewPrivate;
};

QT_END_NAMESPACE
