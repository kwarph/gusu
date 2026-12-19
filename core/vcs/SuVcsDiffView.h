// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDiffView.h"
#include "SuVcsTypes.h"

#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

class QAction;
class QMenu;
class QToolBar;
class SuDiffModel;
class SuVcsDiffViewPrivate;
class SuVcsService;

/**
 * @class SuVcsDiffView
 * @brief The VCS comparison of two versions of one file.
 *
 * @details Rendering, padding, scroll synchronization and hunk navigation stay in the generic
 * SuDiffView; this class only adds the VCS scenario: it owns its SuDiffModel, asks the VCS
 * service for the two snapshots (asynchronously, with request ids, through the content API),
 * labels them by revision and offers whole-file Stage/Unstage/Open File. It never runs Git and
 * never reads the repository itself.
 *
 * The target is expressed as revisions, not as a Changes-panel group, so V4's arbitrary
 * revision comparison can reuse the same view: an unstaged change is Index vs WorkTree and a
 * staged change is HEAD vs Index. A path that is missing in one revision (a new file, a staged
 * deletion) simply produces an empty side. A rename shows the original path on the left.
 *
 * Actions follow the current status snapshot: Stage is enabled only while the right side is the
 * working tree with an unstaged change, Unstage only while the right side is the index with a
 * staged change, so after a successful operation the now-empty comparison disables its own
 * button. A conflicted file compares the ours/theirs index stages (the Changes creator maps a
 * conflict row to Ours vs Theirs); Stage/Unstage stay disabled and Accept Ours, Accept Theirs
 * and Mark Resolved settle the conflict through the service's conflict-resolution requests.
 *
 * Hunk staging is the per-hunk counterpart: after F7/Shift+F7 selects a hunk, Stage Hunk turns
 * the model rows of that hunk into a one-hunk unified diff and asks the service to apply it to
 * the index; Unstage Hunk does the reverse on a HEAD-vs-index comparison.
 * After a successful resolution the view shows a short confirmation instead of re-reading the
 * now-gone stages.
 */
class GUSU_EXPORT SuVcsDiffView : public SuDiffView
{
    Q_OBJECT
public:
    /**
     * @struct Side
     * @brief One version of a file to display.
     *
     * @details @c path is absolute and must be inside the repository root; @c revision selects
     * HEAD, the index, the working tree or a commit object. For SuVcsRevision::Commit,
     * @c revisionId is the commit id. SuVcsRevision::Empty describes a side with no object (the
     * parent of a root commit), so the pane starts empty without running the backend.
     */
    struct Side
    {
        QString path;
        SuVcsRevision revision { SuVcsRevision::Head };
        QString revisionId;
    };

    explicit SuVcsDiffView(QWidget* parent = nullptr);
    ~SuVcsDiffView() override;

    /// Borrows the service; a null argument makes the view resolve SuServices::get<SuVcsService>()
    /// when it next needs one.
    void setService(SuVcsService* service);
    SuVcsService* service() const;

    /// Sets the two versions to compare and starts the asynchronous reads. A second call
    /// invalidates the answers of the previous one.
    void setTarget(const QString& repositoryRoot, const Side& left, const Side& right);

    QString repositoryRoot() const;
    Side leftSide() const;
    Side rightSide() const;

    /// The tab title the creator uses, e.g. "main.cpp (Unstaged)".
    QString suggestedTitle() const;

    /**
     * @brief Supplies syntax roles for a snapshot path.
     *
     * @details The creator resolves the editor plugin that owns the path (normally the C/C++
     * editor's tree-sitter/lexical highlighter). The view asks once per side after a successful
     * read; a missing function or an empty answer simply leaves the panes uncoloured.
     */
    using HighlightFunction = std::function<SuTextHighlightSpans(const QString& path, const QString& text)>;
    void setHighlightFunction(HighlightFunction function);

    /// True while an answer for the current target is still outstanding.
    bool isLoading() const;

    /// The scenario message currently shown instead of the panes; empty while the panes show.
    QString messageText() const;

    QAction* stageAction() const;
    QAction* unstageAction() const;
    QAction* openFileAction() const;
    QAction* acceptOursAction() const;
    QAction* acceptTheirsAction() const;
    QAction* markResolvedAction() const;
    QAction* stageHunkAction() const;
    QAction* unstageHunkAction() const;

protected:
    void populateToolBar(QToolBar* toolbar) override;
    void extendContextMenu(QMenu* menu) override;
    void updateScenarioState() override;
    void retranslateUi() override;

private:
    SuVcsDiffViewPrivate* impl;

    friend class SuVcsDiffViewPrivate;
};

QT_END_NAMESPACE
