// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuClangdProjectRoot
 * @brief One project the root finder may use as an upper search boundary.
 */
struct SuClangdProjectRoot
{
    QString name;
    QString location;
};

/**
 * @struct SuClangdRoot
 * @brief The directory clangd should treat as its root, plus the compile database directory.
 */
struct SuClangdRoot
{
    QString root;
    QString compileCommandsDir;
    QString projectName;
};

/**
 * @class SuClangdRootDiscovery
 * @brief Finds the project root and compilation database for one C/C++ file.
 *
 * @details The search starts at the file's directory and never crosses above the containing
 * project: a stray compile database in an ancestor of the project must not capture the file.
 * At each directory it checks, in order, compile_commands.json, compile_flags.txt,
 * build/compile_commands.json, .clangd and CMakeLists.txt. Without a project the search runs
 * to the filesystem root. Falling back to the project root, then to the file's directory,
 * lets clangd run with its fallback flags instead of leaving the file without diagnostics.
 *
 * The function is pure filesystem logic so it can be tested without a project manager.
 */
class SuClangdRootDiscovery
{
public:
    static SuClangdRoot discover(const QString& filePath, const QList<SuClangdProjectRoot>& projects);

    /**
     * @brief Points @p root at @p buildDirectory when it contains compile_commands.json.
     *
     * @details Root discovery only checks the conventional `<root>/build/` directory. The
     * build service knows the configured directory (for example `build/debug`), so the clangd
     * service supplies it after discovery. Returns false, leaving @p root unchanged, when the
     * directory is empty or has no compile database.
     */
    static bool useBuildDirectory(SuClangdRoot& root, const QString& buildDirectory);
};

QT_END_NAMESPACE
