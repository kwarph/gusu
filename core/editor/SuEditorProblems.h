// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProblems.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>

QT_BEGIN_NAMESPACE

class SuDocument;
class SuProblemManager;
class SuTextViewer;
class SuEditorProblemsPrivate;

/**
 * @class SuEditorProblems
 * @brief Projects the process Problems store into one text editor.
 *
 * @details The projection is owned by SuTextEditor (one per document, so one per open file in
 * the process). It subscribes to SuProblemManager::changed, keeps only the records whose path
 * is the document's path, merges cross-owner duplicates for drawing and turns the result into
 * owner-keyed viewer decorations, gutter marks, a tooltip provider and status-bar counts.
 *
 * The store is the only merge point: this class never calls a store write method. It also owns
 * the per-owner freshness model: a buffer edit marks every owner on the path untrusted (the
 * wave underline keeps its severity color with reduced alpha and the gutter icon becomes
 * hollow/faded) until that owner publishes a batch for the path again. The store revision is
 * used only for gap detection; the LSP document version stays clangd's concern.
 *
 * The projection is deleted before its viewer and document. It removes its tooltip handler in
 * the destructor.
 */
class GUSU_EXPORT SuEditorProblems : public QObject
{
    Q_OBJECT
public:
    /**
     * @param store The process store; null uses the SuProblemManager singleton. Tests may pass
     *              the singleton explicitly, which is the same object.
     */
    explicit SuEditorProblems(SuDocument* document,
                              SuTextViewer* viewer,
                              SuProblemManager* store = nullptr,
                              QObject* parent = nullptr);
    ~SuEditorProblems() override;

    QString path() const;

    /// True when at least one record maps to the current text (navigation/commands use this).
    bool hasProblems() const;

    /// Every record for the path, including ones whose line no longer exists.
    int problemCount() const;

    /// Records whose owner is untrusted (the buffer changed after they were published).
    int staleCount() const;

    /// Records that could not be mapped to the current text.
    int unmappedCount() const;

    /// Diagnostics omitted by the rendering cap (the file has more than the viewer draws).
    int hiddenCount() const;

    /// Errors and warnings for the path (the status label uses these).
    QPair<int, int> counts() const;

    /// Info and note counts (the status tooltip uses these; the label omits them).
    int infoCount() const;
    int noteCount() const;

    /// Records per producer source (`clangd`, `compiler`, `cmake`, ...).
    QHash<QString, int> sourceCounts() const;

    /// Every record for the path in document order (tests and the status tooltip).
    QList<SuProblem> problems() const;

    /// HTML for the diagnostics covering @p position (UTF-16 offset), or empty.
    QString toolTipHtmlAt(int position) const;

    /**
     * @brief The next/previous mapped diagnostic from @p position.
     * @details If @p position is inside a diagnostic, the search starts after (forward) or
     * before (backward) that diagnostic; otherwise it starts from the position. It wraps.
     * @return false when the path has no mapped diagnostics.
     */
    bool nextProblem(int position, bool forward, int* start, int* end) const;

    /// The first mapped diagnostic on @p block (used by a gutter-mark click).
    bool problemAtBlock(int block, int* start, int* end) const;

    /// Discards the local cache and reads problemsForFile() again (revision gap, tests).
    void refreshFromStore();

    /// Reloads the display settings (squiggles, gutter, error-line tint, info/note) and reapplies.
    void applyDisplaySettings();

signals:
    /// Records, trust, mapping or counts changed. The status label listens to this.
    void problemsChanged();

private:
    friend class SuEditorProblemsPrivate;
    void notifyChanged();

    SuEditorProblemsPrivate* impl;
};

QT_END_NAMESPACE
