// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuSearchTypes.h"

#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuSearchApplyResult
 * @brief The outcome of applying one search result to the workspace.
 *
 * @details @c aborted means the atomic pass refused the whole operation and nothing was
 * changed. @c editsSkipped counts matches whose text no longer matched the snapshot (best
 * effort) and @c filesSkipped counts files that could not be read, written or are read-only.
 * @c failures carries translated, user-facing details for the first few files.
 */
struct SuSearchApplyResult
{
    bool aborted { false };
    int filesChanged { 0 };
    /// Files written to disk by the operation (closed files plus saved open editors).
    QStringList changedFilesOnDisk;
    int editsApplied { 0 };
    int editsSkipped { 0 };
    int filesSkipped { 0 };
    QStringList failures;
};

/**
 * @class SuSearchResultApplier
 * @brief Rewrites the workspace from the matches of one Search Results snapshot.
 *
 * @details Rename and Replace are the same operation over a result: every match range is
 * replaced with the entered text (captures expanded for a regex search). Open editors are
 * edited through SuEditor::applyTextEdits(), which keeps the change as one undo step, then
 * saved; closed files go through SuDocument::load()/applyTextEdits()/save(), which keeps the
 * BOM and newline convention. Saving the open buffers keeps the disk consistent for language
 * servers, which resolve headers of closed files from disk; when such a save fails the buffer
 * stays dirty and the failure is reported.
 *
 * Every edit carries the text the search saw. In atomic mode (rename) the applier validates
 * every file and every match before touching anything: a stale range, an unreadable file or a
 * read-only file aborts the operation with no partial rename. In best-effort mode (replace) the
 * stale matches and unreadable files are skipped and reported.
 *
 * The applier writes closed files first (keeping the originals so an atomic pass can roll a
 * failed write back) and then edits the open buffers. It runs synchronously on the GUI thread.
 */
class GUSU_EXPORT SuSearchResultApplier
{
public:
    /**
     * @brief Applies @p replacement to every match in @p matches.
     * @param atomic Validate everything first and abort without changes when anything is stale.
     * @return Counts plus the user-facing failures.
     */
    static SuSearchApplyResult apply(const QList<SuSearchMatch>& matches, const QString& replacement, bool atomic);

    /**
     * @brief Expands `$0`/`$1`/`${12}`/`\1`/`$$`/`\\` against @p captures.
     * @details A literal search stores no captures, so @p replacement is returned verbatim.
     */
    static QString expandReplacement(const QString& replacement, const QStringList& captures);
};

QT_END_NAMESPACE
