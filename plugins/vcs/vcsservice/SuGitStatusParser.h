// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuVcsTypes.h"

#include <QByteArray>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuGitStatusParser
 * @brief Parses `git status --porcelain=v2 --branch -z` output into a status snapshot.
 *
 * @details The parser is pure: it has no QObject, process, filesystem access or Git knowledge
 * beyond the porcelain format. The provider supplies the raw stdout and the repository root;
 * the parser fills the branch fields and file list. Operation-in-progress detection, the
 * metadata directory, revisions and error text are the provider's job.
 *
 * Records are NUL-delimited. A rename/copy record is followed by one extra NUL field with the
 * original path. A header line is `# branch.*`; its value is read from the second field.
 * Malformed records are skipped; they never fail the whole parse.
 */
class SuGitStatusParser
{
public:
    /**
     * @struct Limits
     * @brief Parser-side caps. Zero means "no cap" for that dimension.
     *
     * @details @c maxBytes is applied before splitting; a cut that does not end on a record
     * boundary is backed up to the last NUL and marks the snapshot truncated. @c maxRecords
     * limits the number of file records; the first record beyond the cap also marks it
     * truncated. The provider additionally caps the process output, so this is a second line of
     * defence and the unit-test seam.
     */
    struct Limits
    {
        qsizetype maxBytes { 16 * 1024 * 1024 };
        int maxRecords { 20000 };
    };

    /**
     * @brief Parses @p output for @p root with the production limits.
     * @param output The complete (or capped) stdout of the status command.
     * @param root The repository worktree root; normalized to an absolute cleaned path.
     * @return A snapshot with @c root/@c name set, branch fields filled when headers are
     *         present, and @c revision/operation/metadataDir/error left to the provider.
     */
    static SuVcsRepositoryStatus parse(const QByteArray& output, const QString& root);

    /**
     * @brief Parses @p output for @p root with explicit @p limits.
     * @details This is the unit-test and provider seam; the provider passes its own caps.
     */
    static SuVcsRepositoryStatus parse(const QByteArray& output, const QString& root, const Limits& limits);
};

QT_END_NAMESPACE
