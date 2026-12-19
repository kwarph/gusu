// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuWorkspacePaths
 * @brief The on-disk layout of workspaces and the rules for their names.
 *
 * @details Workspaces are direct children of
 * <tt>QStandardPaths::AppConfigLocation()</tt>, one directory per workspace. This root is
 * intentionally independent of QcwAppDirectories::configDirectory(): that function is later
 * pointed at one workspace so the workbench settings are isolated, and resolving the
 * workspace root through it would become circular. Every workspace owns a hidden
 * @c .workspace directory for metadata and a @c projects directory holding one
 * extension-less INI file per project; the workspace root itself is reserved for
 * QcwSettings.ini, QcwWorkbench.xml, QcwWindow-*.xml and perspectives/.
 *
 * Because the application configuration directory also contains legacy QCW files and
 * directories, list() only reports directories that carry the @c .workspace marker and
 * rejects the reserved names @c workspaces and @c perspectives.
 */
class GUSU_EXPORT SuWorkspacePaths
{
public:
    /// The directory that holds every workspace; it may not exist yet.
    static QString baseDirectory();

    /// The directory of one workspace, whether or not it exists.
    static QString pathFor(const QString& name);

    /// The directory holding the project INI files of one workspace.
    static QString projectsDirectory(const QString& name);

    /// The hidden metadata directory of one workspace (.workspace).
    static QString metadataDirectory(const QString& name);

    static QString projectSettingsDirectory(const QString& name);

    /// The existing workspace names, sorted; hidden directories are skipped.
    static QStringList list();

    /// Whether @p name is usable as a workspace directory name; @p error explains a refusal.
    static bool isValidName(const QString& name, QString* error = nullptr);

    /// Creates the workspace and its metadata directory; an existing workspace is accepted.
    static bool ensure(const QString& name, QString* error = nullptr);
};

QT_END_NAMESPACE
