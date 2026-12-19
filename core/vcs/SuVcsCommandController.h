// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuVcsTypes.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

class QcwPluginManager;
class QcwWindow;
class SuEditor;
class SuVcsService;

/**
 * @class SuVcsCommandController
 * @brief The file-level VCS actions shared by the Vcs menu and the view context menus.
 *
 * @details The controller resolves one absolute file to its repository/status and exposes
 * enablement predicates plus the actions themselves: diff (the revision pair follows the
 * status), whole-file stage/unstage and revert (restore from HEAD, confirmed first). It owns no
 * UI beyond the revert confirmation and the failure notifications; the Vcs menu and the
 * ProjectView/editor context menus call the same methods, so a command means the same thing
 * everywhere. The diff view type is passed in because the view type ids live in the plugin
 * contracts, not in core.
 */
class GUSU_EXPORT SuVcsCommandController : public QObject
{
    Q_OBJECT
public:
    /// The resolved repository context of one file.
    struct FileState
    {
        bool inRepository { false };
        bool hasStatus { false };
        SuVcsFileStatus status;
        QString repositoryRoot;
    };

    SuVcsCommandController(SuVcsService* service,
                           QcwPluginManager* plugins,
                           const QString& diffViewType,
                           const QString& historyViewType,
                           QObject* parent = nullptr);
    ~SuVcsCommandController() override;

    FileState stateFor(const QString& absolutePath) const;

    bool canDiff(const QString& absolutePath) const;
    bool canStage(const QString& absolutePath) const;
    bool canUnstage(const QString& absolutePath) const;
    bool canRevert(const QString& absolutePath) const;
    bool canLog(const QString& absolutePath) const;
    bool canRepositoryLog(const QString& contextPath) const;
    bool canAnnotate(const QString& absolutePath) const;

    /// Opens (or reuses) the comparison appropriate for the file's current status.
    bool diff(QcwWindow* window, const QString& absolutePath);
    void stage(QcwWindow* window, const QString& absolutePath);
    void unstage(QcwWindow* window, const QString& absolutePath);
    /// Asks for confirmation, then restores the file from HEAD (index and working tree).
    void revert(QcwWindow* window, const QString& absolutePath);

    /// Opens the file's commit history in the window's History view.
    void log(QcwWindow* window, const QString& absolutePath);

    /// Opens the repository-wide history (HEAD) in the window's History view.
    void logRepository(QcwWindow* window, const QString& contextPath);

    /// Opens the file and fills its editor gutter with per-line commit annotations.
    void annotate(QcwWindow* window, const QString& absolutePath);

    /// Opens the History view at the commit annotating @p block (0-based) of @p editor.
    void showCommitInHistory(QcwWindow* window, SuEditor* editor, int block);

private:
    QString repositoryRootFor(const QString& contextPath) const;
    void installAnnotationHooks(SuEditor* editor);
    void trackOperation(quint64 id);
    void notifyWarning(const QString& text) const;

    SuVcsService* mService { nullptr };
    QcwPluginManager* mPlugins { nullptr };
    QString mDiffViewType;
    QString mHistoryViewType;
    QSet<quint64> mPendingOperations;
    QHash<quint64, QPointer<SuEditor>> mBlameEditors;
    QHash<SuEditor*, QHash<int, QString>> mAnnotationCommits;
    QSet<SuEditor*> mAnnotatedEditors;
    QSet<SuEditor*> mSaveHookEditors;
};

QT_END_NAMESPACE
