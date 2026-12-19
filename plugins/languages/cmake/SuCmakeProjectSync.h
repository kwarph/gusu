// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuProjectBuildFileSync.h"
#include "SuTextTypes.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

class SuCmakeFileModel;
class SuProject;

/**
 * @class SuCmakeProjectSync
 * @brief Keeps CMake target source lists in sync with the project tree (CMake plugin side).
 *
 * @details Implements SuProjectBuildFileSync for CMake:
 * - automatic notifications add, rename/move and remove literal source arguments of the nearest
 *   `CMakeLists.txt`, but only when the project's `manageBuildFiles` setting is on and the file
 *   defines exactly one target;
 * - `addExistingFiles()` is the explicit context-menu action and ignores that switch;
 * - a failure never rolls back the filesystem operation; it is reported through Problems
 *   (owner `cmake-sync/<project>`) and cleared by the next successful edit.
 *
 * Text edits are `SuTextEdit`s with expected text: an open build file is edited in its buffer
 * (one undo step), a closed one through SuDocument, so a stale range is refused instead of
 * corrupting the file. The file model and the splice rules live in SuCmakeFileModel.
 */
class SuCmakeProjectSync : public QObject, public SuProjectBuildFileSync
{
    Q_OBJECT
public:
    explicit SuCmakeProjectSync(QObject* parent = nullptr);

    // --- SuProjectBuildFileSync ----------------------------------------------------------
    bool isAvailableFor(const QString& path) const override;
    bool isManaging(const QString& path) const override;
    bool setManaging(const QString& path, bool enabled) override;
    QString actionText(const QString& path = {}) const override;
    QString fileDialogFilter(const QString& path = {}) const override;
    SuProjectBuildFileSyncResult addExistingFiles(const QStringList& files) override;

    // --- SuProjectResourceSink ------------------------------------------------------------
    void pathsCreated(const QStringList& paths) override;
    void pathsMoved(const QString& oldPath, const QString& newPath) override;
    void pathsRemoved(const QStringList& paths) override;

private:
    struct Batch
    {
        QStringList added;
        QStringList skipped;
        QStringList messages;
        QHash<QString, QStringList> failures; // build file -> reasons
    };

    void addFile(const QString& file, Batch* batch);
    bool removeFile(const QString& file, Batch* batch);
    bool replaceInBuildFile(const QString& buildFile, const QString& oldValue, const QString& newValue, Batch* batch);
    void moveFile(const QString& oldPath, const QString& newPath, Batch* batch);
    void moveDirectory(const QString& oldPath, const QString& newPath, Batch* batch);

    /// Applies @p plan against the current text of @p buildFile and reports whether it changed
    /// anything. @p plan returns a refusal or fills the edits from the parsed model.
    using VerifyPlan = std::function<QString(const SuCmakeFileModel&, const SuCmakeFileModel&)>;

    bool mutate(const QString& buildFile,
                const std::function<QString(const SuCmakeFileModel&, QList<SuTextEdit>*)>& plan,
                const VerifyPlan& verify,
                bool* changed,
                Batch* batch);

    bool managedFor(const QString& path) const;
    QString projectRootFor(const QString& path) const;
    QString projectNameFor(const QString& path) const;
    QString nearestBuildFile(const QString& path) const;
    QString relativePath(const QString& buildFile, const QString& file) const;
    QString ownerIdFor(const QString& path) const;

    void reportFailures(const Batch& batch) const;
    void clearFailures(const QString& path) const;

    static bool isDirectory(const QString& path);
};

QT_END_NAMESPACE
