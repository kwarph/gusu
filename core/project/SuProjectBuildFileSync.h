// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProjectResourceSink.h"
#include "SuService.h"

#include <QString>
#include <QStringList>

#include <memory>

QT_BEGIN_NAMESPACE

/**
 * @struct SuProjectBuildFileSyncResult
 * @brief What one explicit add-existing-files request did.
 *
 * @details The manual action is user-initiated, so it answers in full: what was added, what was
 * deliberately left alone, and why. Automatic synchronization reports only failures (through
 * Problems) because it must not interrupt the operation that triggered it.
 */
struct GUSU_EXPORT SuProjectBuildFileSyncResult
{
    QStringList added;    ///< Files now listed in a build file.
    QStringList skipped;  ///< Files that were considered and left alone.
    QStringList messages; ///< Translated reasons, one per skipped group.

    bool ok() const
    {
        return skipped.isEmpty() && messages.isEmpty();
    }
};

/**
 * @class SuProjectBuildFileSync
 * @brief A language plugin's ability to keep a build-configuration file in sync with project
 *        resources.
 *
 * @details The service is provided by the language plugin that owns the build language (the CMake
 * plugin today) and consumed by the project view: automatic file operations arrive through
 * SuProjectResourceSink, and the user's `Add Existing Files...` action calls addExistingFiles().
 * The service never shows UI: the view owns the file picker and the result dialog, so the
 * decision logic is testable headlessly.
 *
 * A project controls participation with the build-system setting `manageBuildFiles`; when it is
 * off the automatic sink calls do nothing, while addExistingFiles() still answers an explicit
 * user request.
 */
class GUSU_EXPORT SuProjectBuildFileSync : public SuService, public SuProjectResourceSink
{
public:
    QString serviceName() const override;

    /// True when a build file this service understands covers @p path.
    virtual bool isAvailableFor(const QString& path) const = 0;

    /**
     * @brief True when the project that owns @p path lets gusu manage its build files.
     *
     * @details The switch lives in the project's own settings (`GusuProject.ini`), not in
     * Preferences: whether a project may be edited is a property of that project, and the
     * project tree is where the user thinks about it. Defaults to true. A path outside every
     * project answers false.
     */
    virtual bool isManaging(const QString& path) const = 0;

    /**
     * @brief Stores the management switch for the project that owns @p path.
     * @return False when there is no such project or its settings file is not writable.
     */
    virtual bool setManaging(const QString& path, bool enabled) = 0;

    /// The context-menu label, e.g. `Add Existing Files to CMakeLists.txt...`.
    virtual QString actionText(const QString& path = {}) const = 0;

    /// The file picker filter for the manual action.
    virtual QString fileDialogFilter(const QString& path = {}) const = 0;

    /**
     * @brief Adds @p files to the build file that covers them.
     * @details The explicit user action: it ignores the `manageBuildFiles` switch and reports
     * what it did instead of failing silently. Never shows UI.
     */
    virtual SuProjectBuildFileSyncResult addExistingFiles(const QStringList& files) = 0;
};

GUSU_EXPORT void suRegisterProjectBuildFileSync(std::unique_ptr<SuProjectBuildFileSync> backend);

QT_END_NAMESPACE
