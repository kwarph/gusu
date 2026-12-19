// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QcwPlugin.h>

#include <QVariantMap>

QT_BEGIN_NAMESPACE

class SuProject;
struct SuProjectContext;
class SuProjectCreatingPanel;

/**
 * @class SuProjectCreator
 * @brief Creates and opens the projects of one project type.
 *
 * @details This is the only entry point for SuProject objects. A panel collects user input,
 * hands a SuProjectContext to validate()/create(), and never creates the project itself.
 * Loading the workspace uses load(), which validates an existing project without running the
 * type-specific postCreate() hook.
 *
 * All name, path, permission, nesting and settings-file checks live here. validate() is pure
 * and may be called repeatedly while the user types; create() is the only method with side
 * effects.
 */
class GUSU_EXPORT SuProjectCreator : public QcwPlugin
{
public:
    static constexpr QLatin1String Category { "Project" };

    QString category() const override
    {
        return Category;
    }

    // for examples: "C++", "C", "Python", etc.
    virtual QString projectCategory() const = 0;

    // for examples: "C++ CMake", "C++ Makefile", "C++ Meson", etc., all these types with the same projectCategory
    // "C++".
    virtual QString typeDisplayText() const = 0;

    /// The build-system adapter id this project type builds with; empty when it has no build
    /// system. The build manager resolves the adapter by this id, not by project type.
    virtual QString buildSystemId() const
    {
        return {};
    }

    /// The toolchain provider plugin id this project type uses by default ("cpp", "rust", ...).
    virtual QString toolchainProviderId() const
    {
        return {};
    }

    /**
     * @brief Checks a new project request without creating anything.
     * @param name Project name collected by the panel.
     * @param location Project directory collected by the panel.
     * @param error Receives the reason when the request is refused.
     *
     * @details The base implementation checks the workspace, project name, location, nesting,
     * existing project marker, workspace configuration directory and settings-file plan. A
     * derived creator overrides this, calls the base implementation first and adds its own
     * checks. Type-specific values are not part of this signature: a concrete panel and its
     * concrete creator share them directly. It must not create files or directories.
     */
    virtual bool validate(const QString& name, const QString& location, QString* error = nullptr) const;

    /**
     * @brief Creates a new project for @p name at @p location.
     * @param name Project name collected by the panel.
     * @param location Project directory collected by the panel.
     * @param error Receives the reason when creation fails.
     * @return The new project, or nullptr on failure.
     *
     * @details Calls validate(), constructs the SuProject and runs postCreate(). The project
     * directory itself is created by postCreate(); before that call the base has checked that
     * the nearest existing parent is writable. The settings file is created after postCreate()
     * because a new project directory may not exist yet. The caller owns the returned project.
     */
    SuProject* create(const QString& name, const QString& location, QString* error = nullptr);

    /**
     * @brief Loads an existing project from the workspace.
     * @param context Persisted project name, location, settingsFile and fallback directory.
     * @param error Receives the reason when the project cannot be opened.
     * @return The project, or nullptr on failure.
     *
     * @details Unlike create(), this does not run postCreate() and does not create the project
     * directory or type-specific files. It only validates the existing location and resolves
     * the settings file. This is the low-level entry SuProjectManager uses during initialize();
     * the context must be complete, and the call does not require the manager to be initialized.
     */
    SuProject* load(const SuProjectContext& context, QString* error = nullptr);

    /**
     * @brief Adds an existing project (for example one from another workspace).
     * @param name Name to register in the current workspace.
     * @param location Directory containing an existing project recognized by this creator.
     * @param error Receives the reason when the project cannot be added.
     * @return The project, or nullptr on failure.
     *
     * @details This is not a creation: it does not run postCreate() and does not create the
     * project directory or type-specific files. It validates the name/path against the current
     * workspace, resolves the settings file (creating a local `.gusu` file when the project
     * directory is writable, or the workspace fallback when it is read-only) and returns the
     * project. The caller then calls
     * SuProjectManager::add() to write the workspace project file.
     */
    SuProject* addExisting(const QString& name, const QString& location, QString* error = nullptr);

    /**
     * @brief Validates either a new project or an existing project.
     * @details The UI uses this single entry: if the creator recognizes @p location as an
     * existing project (a gusu project or a matching build file), it validates an addition;
     * otherwise it validates creation. No separate "Add Existing Project" type list is needed.
     */
    bool validateTarget(const QString& name, const QString& location, QString* error = nullptr) const;

    void setExtraDataForCreating(const QVariantMap& extraData)
    {
        mExtraData = extraData;
    }

    /**
     * @brief Creates a new project or adds an existing project.
     * @details Dispatches to addExisting() when the creator recognizes @p location as an
     * existing project, otherwise to create(). This is the New Project dialog's single
     * operation; the existing path never runs postCreate().
     */
    SuProject* createOrAdd(const QString& name, const QString& location, QString* error = nullptr);

    /// Creates the panel that collects this type's creation input. The caller owns it.
    virtual SuProjectCreatingPanel* createCreatingPanel() = 0;

    /**
     * @brief Discards @p project after a failed create or add.
     * @details Runs cleanupAfterFailedCreate() and deletes the project. Used when
     * SuProjectManager::add() refuses a project, because add() only takes ownership on success.
     */
    void discardProject(SuProject* project);

protected:
    const QVariantMap& extraData() const
    {
        return mExtraData;
    }

    /**
     * @brief Checks an existing project loaded from the workspace.
     * @details Derived creators may add type-specific checks, but must not require the
     * project name or location to be unused: the workspace entry itself owns both.
     */
    virtual bool validateExisting(const SuProjectContext& context, QString* error = nullptr) const;

    /**
     * @brief Whether @p location already contains a project this creator can add.
     * @details The base implementation recognizes a gusu project through
     * `.gusu/GusuProject.ini`. A build-system creator also recognizes its own marker file
     * (for example CMakeLists.txt), so a normal project from another workspace can be added
     * without being mistaken for a new-project request.
     */
    virtual bool hasExistingProject(const QString& location) const;

    /**
     * @brief Checks adding @p location to the current workspace.
     * @details The base implementation checks the current workspace name/path rules and that
     * the location is an existing directory. A derived creator adds its own marker checks
     * (for example CMakeLists.txt). This must not create anything.
     */
    virtual bool validateAddition(const QString& name, const QString& location, QString* error = nullptr) const;

    /**
     * @brief Creates the type-specific directory tree, files and initial content.
     * @param project Project that was already constructed; the project directory may still be
     *        missing and this hook is responsible for creating it.
     * @param error Receives the reason when creation fails.
     * @return True on success.
     *
     * @details Called only by create(), never by load(). A concrete creator that needs values
     * from its panel keeps them in its own state; they are not passed through the base context.
     * Everything that can fail should have been rejected by validate() first; this hook
     * performs the writes. The project settings file is created after this hook returns, so do
     * not read or write project settings here.
     */
    virtual bool postCreate(SuProject* project, QString* error = nullptr) = 0;

    /**
     * @brief Removes what postCreate() wrote after a failed create.
     * @details The default does nothing. A derived creator that writes files overrides this
     * so a failed create leaves as little behind as possible. It must not delete the project.
     */
    virtual void cleanupAfterFailedCreate(SuProject* project);

private:
    QVariantMap mExtraData;
};

#define SuProjectCreator_iid "org.gusu.SuProjectCreator"

Q_DECLARE_INTERFACE(SuProjectCreator, SuProjectCreator_iid)

QT_END_NAMESPACE
