// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppIncludeUpdateResult
 * @brief What one header rename did to the project's include directives.
 */
struct SuCppIncludeUpdateResult
{
    int filesChanged { 0 };
    int includesChanged { 0 };
    QStringList failures;
};

/**
 * @class SuCppIncludeUpdater
 * @brief Rewrites C/C++ include directives that name a just-renamed header.
 *
 * @details The header has already been renamed in its directory when this runs. An include is
 * rewritten only when its path resolves to the old header through the including file's
 * directory, a project root, or a matching project-relative suffix. A quoted path that
 * resolves to a different existing header is left alone, so two same-named headers in
 * different directories do not collide. Only the header's basename is replaced; the rest of
 * the include spelling is kept. A move to another directory is not handled.
 *
 * Files are processed through SuSearchResultApplier, so open editors receive the edit and are
 * saved, closed files keep their BOM/newline convention, and language servers are told which
 * files changed on disk. Failures are reported instead of rolling the header rename back.
 */
class SuCppIncludeUpdater
{
public:
    static bool isHeaderPath(const QString& path);

    static SuCppIncludeUpdateResult rewriteHeader(const QStringList& projectRoots,
                                                  const QStringList& excludedDirectories,
                                                  const QString& oldHeaderPath,
                                                  const QString& newHeaderPath);
};

QT_END_NAMESPACE
