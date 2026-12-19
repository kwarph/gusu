// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuWorkspaceProject
 * @brief The metadata stored in one project file of a workspace.
 *
 * @details The workspace's @c projects directory holds one extension-less INI file per
 * project, with the @c [General] group; the file name is the project name. The workspace root
 * is reserved for the workbench's own QcwSettings.ini and session files.
 */
struct SuWorkspaceProject
{
    QString type;
    QString name;
    QString location;
    QString settingsFile;
    bool opened { true };
};

/**
 * @class SuWorkspace
 * @brief One workspace directory and the project files it holds.
 *
 * @details The class owns the on-disk layout of a workspace: it validates the name and
 * existence, lists the project files, and performs the file operations the project manager
 * needs (write, open/close flag, rename, remove). It never creates the workspace or its
 * lock; SuWorkspacePaths::ensure() and SuWorkspaceLock own those steps.
 */
class GUSU_EXPORT SuWorkspace
{
public:
    explicit SuWorkspace(const QString& name);

    bool isValid() const;
    QString name() const;
    QString path() const;

    /// The project file path for @p projectName, whether or not it exists.
    QString projectFilePath(const QString& projectName) const;

    /// Reads every project file; malformed files are skipped with a warning.
    QList<SuWorkspaceProject> projects(QString* error = nullptr) const;

    /// Writes a project file with the [General] group.
    bool writeProject(const QString& name,
                      const QString& type,
                      const QString& location,
                      const QString& settingsFile,
                      bool opened,
                      QString* error = nullptr);

    bool writeProject(
        const QString& name, const QString& type, const QString& location, bool opened, QString* error = nullptr);

    /// Changes the persisted opened flag of an existing project file.
    bool setProjectOpened(const QString& name, bool opened, QString* error = nullptr);

    bool removeProject(const QString& name, QString* error = nullptr);

    bool renameProject(const QString& oldName, const QString& newName, QString* error = nullptr);

    /// Whether @p name is usable as a project file name.
    static bool isValidProjectName(const QString& name, QString* error = nullptr);

private:
    QString mName;
    QString mPath;
    QString mProjectsPath;
    bool mValid { false };
};

QT_END_NAMESPACE
