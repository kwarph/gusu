// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProject.h"
#include "SuWorkspace.h"

#include <QObject>
#include <QMap>
#include <QString>

#include <memory>

QT_BEGIN_NAMESPACE

class SuProject;

/**
 * @class SuProjectManager
 * @brief The projects of the one workspace this process has open.
 *
 * @details initialize() opens a SuWorkspace, loads its project files and is allowed to
 * succeed once per process; the application acquires the workspace lock before calling it.
 * The workspace owns the on-disk project files; the manager owns the SuProject objects and
 * publishes their lifecycle as signals.
 */
class GUSU_EXPORT SuProjectManager : public QObject
{
    Q_OBJECT
public:
    static SuProjectManager* instance();
    ~SuProjectManager() override;

    /// Opens @p workspaceName; false with @p error when the directory is missing or the
    /// manager was already initialized with a different workspace.
    bool initialize(const QString& workspaceName, QString* error = nullptr);

    bool isInitialized() const;

    /// The workspace name passed to initialize(), or an empty string before that.
    QString workspaceName() const;

    /**
     * @brief Records @p project, which must come from the creator.
     * @details @p project comes from SuProjectCreator::create() or addExisting(); all project
     * checks happened there. add() only writes the workspace project file and takes ownership
     * on success. A refusal leaves @p project with the caller.
     */
    QPair<bool, QString> add(SuProject* project);

    /**
     * @brief Removes @p name from the workspace.
     * @param deleteDirectory Also delete the project directory from disk.
     * @param error Receives the reason when the project file or directory cannot be removed.
     * @return True when the project was removed from the workspace. When @p deleteDirectory is
     *         true, false can also mean that the project was removed but the directory could
     *         not be fully deleted; the message says so.
     */
    bool remove(const QString& name, bool deleteDirectory = false, QString* error = nullptr);

    /**
     * @brief Renames a project and its directory together.
     * @details Keeps the invariant that the project name and the directory basename are equal.
     * The settings path is updated when the settings file lives inside the project directory.
     */
    bool rename(const QString& newName, const QString& oldName, QString* error = nullptr);

    void close(const QString& name);
    void open(const QString& name);

    SuProject* getByName(const QString& name) const;
    SuProject* getByLocation(const QString& location) const;

    /**
     * @brief The project whose location is the longest prefix of @p path, or nullptr.
     * @details A path counts as inside a project when it equals the project location or starts
     * with `<location>/`; nested projects resolve to the innermost one. The query is factual
     * (no policy), so task code that must show a project-qualified path can use it without
     * depending on the project view.
     */
    SuProject* containingProject(const QString& path) const;

    /**
     * @brief The path the task UI shows for @p path: `<projectName>/<relative path>` inside a
     *        project, the absolute path otherwise.
     * @details The same rule Find References and Find in Files use. The absolute path remains
     * the navigation path; callers keep it separately.
     */
    QString displayPathFor(const QString& path) const;

    const QMap<QString, SuProject*>& allProjects() const;

    bool isLocationUsed(const QString& location) const;

    bool exists(const QString& name) const;

    QString currentWorkspace() const;

    QList<QString> listProjects(const QString& workspaceName) const;

signals:
    void projectAdded(const QString& name);
    void projectRemoved(const QString& name);
    void projectClosed(const QString& name);
    void projectOpened(const QString& name);
    void projectRenamed(const QString& newName, const QString& oldName);

    /// The project directory moved: every path below @p oldLocation is now below
    /// @p newLocation. Emitted before projectRenamed, so open files follow the move before the
    /// tree rebuilds.
    void projectRelocated(const QString& oldLocation, const QString& newLocation);

private:
    QMap<QString, SuProject*> mProjects;
    std::unique_ptr<SuWorkspace> mWorkspace;
    QString mWorkspaceName;
    bool mInitialized { false };
};

#ifndef projectManager
#define projectManager SuProjectManager::instance()
#endif

QT_END_NAMESPACE
