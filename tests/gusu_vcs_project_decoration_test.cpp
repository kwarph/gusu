// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuProjectModel's nested VCS status table and the SuVcsProjectDecoration adapter.

#include "SuProjectManager.h"
#include "SuProjectModel.h"
#include "SuVcsProjectDecoration.h"
#include "SuVcsService.h"
#include "SuVcsStatusColors.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QcwPluginManager.h>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTextStream>

namespace
{

int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

class FakeVcsService : public SuVcsService
{
public:
    explicit FakeVcsService(QObject* parent = nullptr) :
        SuVcsService { parent }
    {
    }
    
    QString serviceName() const override
    {
        return QString { "FakeVcsService" };
    }

    QList<SuVcsRepository> repositories() const override
    {
        return mRepositories;
    }

    QList<SuVcsRepositoryStatus> repositoryStatuses() const override
    {
        return mStatuses;
    }

    bool statusForPath(const QString&, SuVcsFileStatus*, QString*) const override
    {
        return false;
    }

    QString lastError() const override
    {
        return {};
    }

    void requestDiscovery() override
    {
    }

    void requestRefresh(const QString& path) override
    {
        refreshedPaths.append(path);
    }

    void requestRefreshAll() override
    {
    }

    quint64 requestFileContent(const SuVcsContentRequest&) override
    {
        return 0;
    }

    quint64 requestStage(const QString&, const QStringList&) override
    {
        return 0;
    }

    quint64 requestUnstage(const QString&, const QStringList&) override
    {
        return 0;
    }

    quint64 requestRevert(const QString&, const QStringList&) override
    {
        return 0;
    }

    quint64 requestLog(const SuVcsLogRequest&) override
    {
        return 0;
    }

    quint64 requestCommitFiles(const SuVcsCommitFilesRequest&) override
    {
        return 0;
    }

    quint64 requestBlame(const SuVcsBlameRequest&) override
    {
        return 0;
    }

    quint64 requestRemote(const SuVcsRemoteRequest&) override
    {
        return 0;
    }

    quint64 requestBranches(const SuVcsBranchListRequest&) override
    {
        return 0;
    }

    quint64 requestBranchSwitch(const SuVcsBranchSwitchRequest&) override
    {
        return 0;
    }

    quint64 requestPick(const SuVcsPickRequest&) override
    {
        return 0;
    }

    quint64 requestCreateTag(const SuVcsTagRequest&) override
    {
        return 0;
    }

    SuVcsPullModeState pullMode(const QString&) const override
    {
        return {};
    }

    bool setPullMode(const QString&, SuVcsPullMode, bool, QString* = nullptr) override
    {
        return false;
    }

    quint64 requestTags(const SuVcsTagListRequest&) override
    {
        return 0;
    }

    quint64 requestDeleteTag(const SuVcsTagDeleteRequest&) override
    {
        return 0;
    }

    quint64 requestPushTag(const SuVcsTagPushRequest&) override
    {
        return 0;
    }

    quint64 requestFetchTags(const SuVcsTagFetchRequest&) override
    {
        return 0;
    }

    quint64 requestIntegration(const SuVcsIntegrationRequest&) override
    {
        return 0;
    }

    quint64 requestMultiStep(const SuVcsMultiStepRequest&) override
    {
        return 0;
    }

    quint64 requestStash(const SuVcsStashRequest&) override
    {
        return 0;
    }

    quint64 requestStashList(const SuVcsStashListRequest&) override
    {
        return 0;
    }

    quint64 requestStashFiles(const SuVcsStashFilesRequest&) override
    {
        return 0;
    }

    quint64 requestCommit(const SuVcsCommitRequest&) override
    {
        return 0;
    }

    quint64 requestApplyHunk(const SuVcsHunkRequest&) override
    {
        return 0;
    }

    quint64 requestResolveConflicts(const QString&, const QStringList&, SuVcsConflictResolution) override
    {
        return 0;
    }

    void setRepositories(const QList<SuVcsRepository>& repositories)
    {
        mRepositories = repositories;
    }

    void publishStatus(const SuVcsRepositoryStatus& status)
    {
        bool replaced = false;
        for (SuVcsRepositoryStatus& existing : mStatuses)
        {
            if (QDir::cleanPath(existing.root) == QDir::cleanPath(status.root))
            {
                existing = status;
                replaced = true;
                break;
            }
        }
        if (!replaced)
        {
            mStatuses.append(status);
        }
        emit repositoryStatusChanged(status);
    }

    void removeRepository(const QString& root)
    {
        const QString cleaned = QDir::cleanPath(root);
        for (qsizetype index = 0; index < mRepositories.size(); ++index)
        {
            if (QDir::cleanPath(mRepositories.at(index).root) == cleaned)
            {
                mRepositories.removeAt(index);
                break;
            }
        }
        for (qsizetype index = 0; index < mStatuses.size(); ++index)
        {
            if (QDir::cleanPath(mStatuses.at(index).root) == cleaned)
            {
                mStatuses.removeAt(index);
                break;
            }
        }
        emit repositoryRemoved(root);
        emit repositoriesChanged();
    }

    QStringList refreshedPaths;
    QList<SuVcsRepository> mRepositories;
    QList<SuVcsRepositoryStatus> mStatuses;
};

SuVcsRepository repositoryFor(const QString& root)
{
    SuVcsRepository repository;
    repository.root = QDir::cleanPath(root);
    repository.name = QFileInfo { repository.root }.fileName();
    repository.projects = { QStringLiteral("project") };
    return repository;
}

SuVcsRepositoryStatus statusFor(const QString& root,
                                const QList<QPair<QString, SuVcsStatus>>& files,
                                const QString& branch = QStringLiteral("main"),
                                int ahead = 0,
                                int behind = 0)
{
    SuVcsRepositoryStatus status;
    status.root = QDir::cleanPath(root);
    status.name = QFileInfo { status.root }.fileName();
    status.branch = branch;
    status.ahead = ahead;
    status.behind = behind;
    for (const auto& [path, summary] : files)
    {
        SuVcsFileStatus file;
        file.path = path;
        switch (summary)
        {
        case SuVcsStatus::New:
            file.unstaged = SuVcsChangeKind::Untracked;
            break;
        case SuVcsStatus::Modified:
            file.unstaged = SuVcsChangeKind::Modified;
            break;
        case SuVcsStatus::Renamed:
            file.staged = SuVcsChangeKind::Renamed;
            break;
        case SuVcsStatus::Deleted:
            file.unstaged = SuVcsChangeKind::Deleted;
            break;
        case SuVcsStatus::Conflicted:
            file.conflict = true;
            file.staged = SuVcsChangeKind::Unmerged;
            file.unstaged = SuVcsChangeKind::Unmerged;
            break;
        case SuVcsStatus::Untouched:
            break;
        }
        status.files.append(file);
    }
    return status;
}

SuVcsStatus statusOf(SuProjectModel* model, const QString& path)
{
    const QModelIndex index = model->indexForPath(path);
    if (!index.isValid())
    {
        return SuVcsStatus::Untouched;
    }
    return static_cast<SuVcsStatus>(index.data(SuProjectItemRoles::VcsStatusRole).toInt());
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-project-decoration-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString workspaceName = QStringLiteral("vcs-decoration-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator),
          QStringLiteral("the test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString projectRoot = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = creator.create(QStringLiteral("project"), projectRoot, &error);
    check(project != nullptr, QStringLiteral("the project is created: %1").arg(error));
    if (!project)
    {
        return 1;
    }
    const auto [added, addError] = SuProjectManager::instance()->add(project);
    check(added, QStringLiteral("the project is added: %1").arg(addError));
    if (!SuProjectManager::instance()->getByName(QStringLiteral("project"))->isOpened())
    {
        SuProjectManager::instance()->open(QStringLiteral("project"));
    }

    const QString alpha = QDir { projectRoot }.filePath(QStringLiteral("alpha.txt"));
    const QString beta = QDir { projectRoot }.filePath(QStringLiteral("beta.txt"));
    const QString plain = QDir { projectRoot }.filePath(QStringLiteral("plain.txt"));
    const QString nestedRoot = QDir { projectRoot }.filePath(QStringLiteral("nested"));
    const QString inner = QDir { nestedRoot }.filePath(QStringLiteral("inner.txt"));

    for (const QString& path : { alpha, beta, plain, inner })
    {
        QDir {}.mkpath(QFileInfo { path }.absolutePath());
        QFile file { path };
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            check(false, QStringLiteral("the test file is writable: %1").arg(path));
            return 1;
        }
        file.write("content\n");
        file.close();
    }

    SuProjectModel model;
    const QModelIndex projectIndex = model.index(0, 0);
    check(projectIndex.isValid(), QStringLiteral("the project row is present"));
    model.fetchMore(projectIndex);
    const QModelIndex nestedIndex = model.indexForPath(nestedRoot);
    check(nestedIndex.isValid(), QStringLiteral("the nested directory row is present"));
    model.fetchMore(nestedIndex);

    check(model.indexForPath(alpha).isValid(), QStringLiteral("alpha.txt is loaded"));
    check(model.indexForPath(beta).isValid(), QStringLiteral("beta.txt is loaded"));
    check(model.indexForPath(plain).isValid(), QStringLiteral("plain.txt is loaded"));
    check(model.indexForPath(inner).isValid(), QStringLiteral("nested/inner.txt is loaded"));

    FakeVcsService service;
    service.setRepositories({ repositoryFor(projectRoot), repositoryFor(nestedRoot) });
    service.publishStatus(statusFor(projectRoot, { { QStringLiteral("alpha.txt"), SuVcsStatus::Modified },
                                                   { QStringLiteral("beta.txt"), SuVcsStatus::New } },
                                    QStringLiteral("main"), 2));
    service.publishStatus(statusFor(nestedRoot, { { QStringLiteral("inner.txt"), SuVcsStatus::New } }));

    SuVcsProjectDecoration decoration { &model, &service, nullptr };

    const QModelIndex alphaIndex = model.indexForPath(alpha);
    check(statusOf(&model, alpha) == SuVcsStatus::Modified, QStringLiteral("alpha.txt is Modified"));
    check(statusOf(&model, beta) == SuVcsStatus::New, QStringLiteral("beta.txt is New"));
    check(statusOf(&model, inner) == SuVcsStatus::New, QStringLiteral("the inner repository wins"));
    check(statusOf(&model, plain) == SuVcsStatus::Untouched, QStringLiteral("plain.txt is untouched"));
    check(statusOf(&model, projectRoot) == SuVcsStatus::Modified,
          QStringLiteral("the project root aggregates a changed leaf as Modified"));
    check(statusOf(&model, nestedRoot) == SuVcsStatus::Modified,
          QStringLiteral("an intermediate directory aggregates a changed leaf as Modified"));
    check(model.data(projectIndex, Qt::DisplayRole).toString() == QStringLiteral("project"),
          QStringLiteral("the project row's name does not carry the branch"));
    check(model.data(projectIndex, SuProjectItemRoles::VcsBranchRole).toString() == QStringLiteral("main ↑2"),
          QStringLiteral("the project row exposes its branch and unpushed commit count"));
    check(model.data(projectIndex, Qt::EditRole).toString() == QStringLiteral("project"),
          QStringLiteral("the branch is not part of the editable name"));
    check(model.data(alphaIndex, SuProjectItemRoles::VcsBranchRole).toString().isEmpty(),
          QStringLiteral("file rows do not expose a branch"));

    const QString tooltip = model.data(alphaIndex, Qt::ToolTipRole).toString();
    check(tooltip.contains(QStringLiteral("VCS: Modified")), QStringLiteral("the tooltip carries the status"));
    check(model.data(alphaIndex, Qt::ForegroundRole).value<QColor>() ==
              SuVcsStatusColors::accent(SuVcsStatus::Modified),
          QStringLiteral("the project row uses the shared modified accent"));
    check(model.data(model.indexForPath(beta), Qt::ForegroundRole).value<QColor>() ==
              SuVcsStatusColors::accent(SuVcsStatus::New),
          QStringLiteral("the project row uses the shared new-file accent"));
    check(!model.data(alphaIndex, Qt::FontRole).value<QFont>().bold(),
          QStringLiteral("the VCS status does not force a bold font"));

    // A branch change refreshes the project row without making the branch an editable name.
    service.publishStatus(statusFor(
        projectRoot,
        { { QStringLiteral("alpha.txt"), SuVcsStatus::Modified }, { QStringLiteral("beta.txt"), SuVcsStatus::New } },
        QStringLiteral("feature"), 1, 3));
    check(model.data(projectIndex, Qt::DisplayRole).toString() == QStringLiteral("project") &&
              model.data(projectIndex, SuProjectItemRoles::VcsBranchRole).toString() ==
                  QStringLiteral("feature ↑1 ↓3"),
          QStringLiteral("the branch role follows a branch and ahead/behind change without changing the name"));

    // An outer refresh must not clear the nested repository's decoration.
    service.publishStatus(statusFor(projectRoot, { { QStringLiteral("alpha.txt"), SuVcsStatus::New },
                                                   { QStringLiteral("beta.txt"), SuVcsStatus::Deleted },
                                                   { QStringLiteral("nested/inner.txt"), SuVcsStatus::Deleted } }));
    check(statusOf(&model, alpha) == SuVcsStatus::New, QStringLiteral("the outer status updates alpha"));
    check(statusOf(&model, beta) == SuVcsStatus::Deleted, QStringLiteral("the outer status updates beta"));
    check(statusOf(&model, inner) == SuVcsStatus::New,
          QStringLiteral("an outer refresh keeps the inner repository status"));

    // A directory loaded after the snapshot gets the same aggregate without another status push.
    SuProjectModel lazyModel;
    SuVcsProjectDecoration lazyDecoration { &lazyModel, &service, nullptr };
    lazyModel.fetchMore(lazyModel.index(0, 0));
    check(statusOf(&lazyModel, nestedRoot) == SuVcsStatus::Modified,
          QStringLiteral("a directory loaded after the snapshot aggregates its children"));
    check(statusOf(&lazyModel, projectRoot) == SuVcsStatus::Modified,
          QStringLiteral("a project root loaded after the snapshot aggregates its subtree"));
    check(statusOf(&lazyModel, QDir { projectRoot }.filePath(QStringLiteral("plain.txt"))) == SuVcsStatus::Untouched,
          QStringLiteral("an untouched file loaded later stays untouched"));

    // A directory fact becomes a refresh request; the project layer does not call the model.
    service.refreshedPaths.clear();
    model.watchedDirectoryChanged(alpha);
    check(service.refreshedPaths == QStringList { alpha },
          QStringLiteral("a watched directory change requests a VCS refresh"));

    // Removing the inner repository falls back to the outer status, then to untouched.
    service.removeRepository(nestedRoot);
    check(statusOf(&model, inner) == SuVcsStatus::Deleted,
          QStringLiteral("removing the inner repository falls back to the outer status"));
    service.removeRepository(projectRoot);
    check(statusOf(&model, inner) == SuVcsStatus::Untouched,
          QStringLiteral("removing the outer repository clears the nested row"));
    check(statusOf(&model, alpha) == SuVcsStatus::Untouched,
          QStringLiteral("removing the outer repository clears alpha"));
    check(statusOf(&model, projectRoot) == SuVcsStatus::Untouched,
          QStringLiteral("removing the outer repository clears the project aggregate"));
    check(model.data(projectIndex, Qt::DisplayRole).toString() == QStringLiteral("project"),
          QStringLiteral("removing the outer repository clears the branch decoration"));

    // No service is a safe configuration (a deployment without the VCS plugin).
    SuVcsProjectDecoration inert { &model, nullptr, nullptr };
    Q_UNUSED(inert)

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
