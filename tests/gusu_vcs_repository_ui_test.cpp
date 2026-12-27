// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The V5 UI seams: the branch picker dialog, the stash manager against a real repository, and
// the repository controller's resolution/enablement plus a merge driven through its branch
// dialog.

#include "TestTools.h"
#include "SuVcsBranchDialog.h"
#include "SuVcsCommitDialog.h"
#include "SuVcsRepositoryController.h"
#include "SuVcsServiceImpl.h"
#include "SuVcsService.h"
#include "SuVcsStashDialog.h"
#include "SuVcsTagDialog.h"

#include "SuProjectManager.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"
#include "TestGitProcess.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QcwPluginManager.h>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>

#include <functional>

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

bool runGit(const QString& directory, const QStringList& arguments)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.setProcessEnvironment(gitTestEnvironment());
    process.setProgram(QStringLiteral("git"));
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(30000))
    {
        process.kill();
        process.waitForFinished(1000);
        return false;
    }
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

QString gitOutput(const QString& directory, const QStringList& arguments)
{
    QProcess process;
    process.setWorkingDirectory(directory);
    process.setProcessEnvironment(gitTestEnvironment());
    process.setProgram(QStringLiteral("git"));
    process.setArguments(arguments);
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(20000))
    {
        process.kill();
        process.waitForFinished(1000);
        return {};
    }
    return QString::fromUtf8(process.readAllStandardOutput());
}

bool writeFile(const QString& path, const QByteArray& text)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    file.write(text);
    file.close();
    return true;
}

QByteArray readFile(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray {};
}

bool initRepository(const QString& path)
{
    if (!runGit(path, { QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main") }))
    {
        return false;
    }
    runGit(path, { QStringLiteral("config"), QStringLiteral("user.name"), QStringLiteral("Gusu Test") });
    runGit(path, { QStringLiteral("config"), QStringLiteral("user.email"), QStringLiteral("gusu@example.com") });
    runGit(path, { QStringLiteral("config"), QStringLiteral("commit.gpgsign"), QStringLiteral("false") });
    return writeFile(QDir { path }.filePath(QStringLiteral("README.md")), "initial\n") &&
           runGit(path, { QStringLiteral("add"), QStringLiteral("README.md") }) &&
           runGit(path, { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), QStringLiteral("initial") });
}

bool commitFile(const QString& repository, const QString& relative, const QByteArray& text, const QString& message)
{
    if (!writeFile(QDir { repository }.filePath(relative), text))
    {
        return false;
    }
    return runGit(repository, { QStringLiteral("add"), relative }) &&
           runGit(repository,
                  { QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), message,
                    QStringLiteral("--"), relative });
}

bool waitUntil(const std::function<bool()>& predicate, int timeoutMs = 20000)
{
    QElapsedTimer elapsed;
    elapsed.start();
    while (!predicate())
    {
        if (elapsed.elapsed() > timeoutMs)
        {
            return false;
        }
        QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
        QThread::msleep(5);
    }
    return true;
}

bool waitDialogIdle(const SuVcsStashDialog& dialog)
{
    return waitUntil([&dialog]()
    {
        return !dialog.isBusy();
    });
}

/// Runs @p open while a repeating timer accepts the branch dialog with @p branch. Returns false
/// if the dialog never appeared or the branch could not be selected.
bool acceptBranchDialog(const QString& branch, const std::function<void()>& open)
{
    bool seen = false;
    QTimer automation;
    automation.setInterval(20);
    QObject::connect(&automation, &QTimer::timeout, [&seen, &branch, &automation]()
    {
        auto* dialog = qobject_cast<SuVcsBranchDialog*>(QApplication::activeModalWidget());
        if (!dialog)
        {
            return;
        }
        seen = true;
        if (dialog->selectBranch(branch))
        {
            dialog->accept();
        }
        else
        {
            dialog->reject();
        }
        automation.stop();
    });
    automation.start();
    open();
    const bool accepted = waitUntil([&seen]()
    {
        return seen;
    });
    automation.stop();
    return accepted;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-repository-ui-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
    {
        QTextStream { stderr } << "skip: git is unavailable\n";
        return 77;
    }

    QTemporaryDir configDirectory;
    if (!configDirectory.isValid())
    {
        return 1;
    }
    const QString globalConfig = configDirectory.filePath(QStringLiteral("gitconfig"));
    QFile configFile { globalConfig };
    if (configFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        configFile.close();
    }
    qputenv("GIT_CONFIG_GLOBAL", globalConfig.toUtf8());
    qputenv("GIT_CONFIG_SYSTEM", gusuTestNullDevice().toUtf8());
    qputenv("GIT_AUTHOR_NAME", "Gusu Test");
    qputenv("GIT_AUTHOR_EMAIL", "gusu@example.com");
    qputenv("GIT_COMMITTER_NAME", "Gusu Test");
    qputenv("GIT_COMMITTER_EMAIL", "gusu@example.com");

    // --- Branch dialog ---------------------------------------------------------------
    {
        QList<SuVcsBranch> branches;
        SuVcsBranch current;
        current.name = QStringLiteral("main");
        current.fullRef = QStringLiteral("refs/heads/main");
        current.id = QStringLiteral("1234567");
        current.current = true;
        branches.append(current);
        SuVcsBranch feature;
        feature.name = QStringLiteral("feature");
        feature.fullRef = QStringLiteral("refs/heads/feature");
        feature.id = QStringLiteral("89abcde");
        branches.append(feature);
        SuVcsBranch remote;
        remote.name = QStringLiteral("origin/main");
        remote.fullRef = QStringLiteral("refs/remotes/origin/main");
        remote.id = QStringLiteral("1234567");
        remote.remote = true;
        branches.append(remote);

        SuVcsBranchDialog dialog { QStringLiteral("project"), SuVcsIntegrationKind::Merge, branches };
        check(dialog.windowTitle() == QStringLiteral("Merge Branch"),
              QStringLiteral("the merge dialog names the merge action"));
        check(dialog.acceptButton()->text() == QStringLiteral("Merge"),
              QStringLiteral("the merge dialog's accept button says Merge"));
        check(!dialog.selectBranch(QStringLiteral("main")),
              QStringLiteral("the current branch cannot be selected as its own target"));
        check(dialog.selectBranch(QStringLiteral("feature")),
              QStringLiteral("a feature branch can be selected"));
        check(dialog.selectedRevision() == QStringLiteral("feature") &&
                  dialog.acceptButton()->isEnabled(),
              QStringLiteral("the selected branch is the merge revision and Merge is enabled"));
        check(dialog.branchList()->topLevelItemCount() == 3,
              QStringLiteral("the dialog lists local and remote branches"));

        dialog.setFilter(QStringLiteral("origin"));
        check(dialog.branchList()->topLevelItem(1)->isHidden() &&
                  !dialog.branchList()->topLevelItem(2)->isHidden(),
              QStringLiteral("the filter hides non-matching branches"));
        dialog.setFilter({});
        check(dialog.selectBranch(QStringLiteral("origin/main")) &&
                  dialog.selectedRevision() == QStringLiteral("origin/main"),
              QStringLiteral("a remote-tracking branch is a valid merge target"));

        SuVcsBranchDialog rebase { QStringLiteral("project"), SuVcsIntegrationKind::Rebase, branches };
        check(rebase.windowTitle() == QStringLiteral("Rebase onto Branch") &&
                  rebase.acceptButton()->text() == QStringLiteral("Rebase"),
              QStringLiteral("the rebase dialog names the rebase action"));
        check(rebase.kind() == SuVcsIntegrationKind::Rebase,
              QStringLiteral("the rebase dialog keeps its kind"));

        SuVcsBranchDialog switchDialog { QStringLiteral("project"), SuVcsBranchDialog::Mode::Switch,
                                         branches };
        check(switchDialog.windowTitle() == QStringLiteral("Switch Branch") &&
                  switchDialog.acceptButton()->text() == QStringLiteral("Switch") &&
                  switchDialog.mode() == SuVcsBranchDialog::Mode::Switch,
              QStringLiteral("the switch dialog names the switch action"));
        check(switchDialog.branchList()->topLevelItemCount() == 2 &&
                  switchDialog.branchList()->topLevelItem(1)->text(0) == QStringLiteral("feature"),
              QStringLiteral("switch mode lists local branches only"));
        check(switchDialog.selectBranch(QStringLiteral("feature")) &&
                  switchDialog.selectedRevision() == QStringLiteral("feature"),
              QStringLiteral("a local branch is a valid switch target"));
    }

    const QString workspaceName = QStringLiteral("vcs-repository-ui-test-%1").arg(QCoreApplication::applicationPid());
    QString error;
    check(SuWorkspacePaths::ensure(workspaceName, &error), QStringLiteral("workspace is created: %1").arg(error));

    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator),
          QStringLiteral("the test project creator is registered"));
    check(SuProjectManager::instance()->initialize(workspaceName, &error),
          QStringLiteral("the project manager initializes: %1").arg(error));

    QTemporaryDir temporary;
    const QString repository = QDir { temporary.path() }.filePath(QStringLiteral("project"));
    SuProject* project = creator.create(QStringLiteral("project"), repository, &error);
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
    if (!initRepository(repository))
    {
        return 1;
    }
    const auto path = [&repository](const QString& relative)
    {
        return QDir { repository }.filePath(relative);
    };

    // A branch for the controller's merge-dialog path and one for the conflict check.
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                         QStringLiteral("dialog-merge") });
    commitFile(repository, QStringLiteral("dialog.txt"), "merged\n", QStringLiteral("dialog merge"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("-b"),
                         QStringLiteral("ui-conflict") });
    commitFile(repository, QStringLiteral("shared.txt"), "theirs\n", QStringLiteral("theirs"));
    runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    commitFile(repository, QStringLiteral("shared.txt"), "ours\n", QStringLiteral("ours"));

    SuVcsServiceImpl service;
    QHash<quint64, SuVcsStashListResult> stashLists;
    QHash<quint64, SuVcsStashResult> stashResults;
    QObject::connect(&service, &SuVcsService::stashListReady, &service,
                     [&stashLists](const SuVcsStashListResult& result)
    {
        stashLists.insert(result.id, result);
    });
    QObject::connect(&service, &SuVcsService::stashFinished, &service,
                     [&stashResults](const SuVcsStashResult& result)
    {
        stashResults.insert(result.id, result);
    });
    check(service.start(&error), QStringLiteral("the VCS service starts"));
    check(waitUntil(
              [&service]()
    {
        return service.repositories().size() == 1 && service.repositoryStatuses().size() == 1;
    }),
          QStringLiteral("the repository status arrives"));
    if (service.repositories().isEmpty())
    {
        return 1;
    }
    const QString root = QDir::cleanPath(service.repositories().first().root);

    // --- Controller resolution and enablement -----------------------------------------
    {
        SuVcsRepositoryController controller { &service };
        check(controller.repositoryRootFor(path(QStringLiteral("README.md"))) == root,
              QStringLiteral("the controller resolves the repository from a file"));
        check(controller.repositoryRootFor(repository) == root,
              QStringLiteral("the controller resolves the repository from the root directory"));
        check(controller.repositoryRootFor({}) == root,
              QStringLiteral("without a context the only repository is used"));
        check(controller.canRemote({}) && controller.canIntegrate({}) && controller.canStash({}) &&
                  controller.canManageTags({}),
              QStringLiteral("remote, integration, stash and tag commands are enabled on a clean repository"));
        check(!controller.canContinueRebase({}) && !controller.canAbortMerge({}),
              QStringLiteral("no multi-step action is enabled without an operation"));
        check(controller.operationFor(root) == SuVcsOperation::None,
              QStringLiteral("the repository reports no operation"));
    }

    // --- Stash dialog against the real repository -------------------------------------
    {
        check(writeFile(path(QStringLiteral("README.md")), "stash me\n") &&
                  writeFile(path(QStringLiteral("untracked-ui.txt")), "untracked\n"),
              QStringLiteral("the stash fixture changes the tree"));

        SuVcsStashDialog dialog { &service, root };
        check(waitDialogIdle(dialog), QStringLiteral("the stash dialog finishes its first list"));
        check(dialog.stashList()->topLevelItemCount() == 0,
              QStringLiteral("the empty stash list starts with no rows"));
        check(dialog.statusLabel()->text() == QStringLiteral("No stashes."),
              QStringLiteral("the empty state is explained; got: %1").arg(dialog.statusLabel()->text()));
        check(!dialog.popButton()->isEnabled() && !dialog.applyButton()->isEnabled() &&
                  !dialog.dropButton()->isEnabled(),
              QStringLiteral("pop/apply/drop are disabled without a selection"));

        dialog.setMessage(QStringLiteral("ui stash"));
        dialog.includeUntrackedCheck()->setChecked(true);
        dialog.stashButton()->click();
        check(waitUntil(
                  [&dialog]()
        {
            return !dialog.isBusy() && dialog.stashList()->topLevelItemCount() == 1;
        }),
              QStringLiteral("stashing through the dialog fills its list"));
        check(dialog.stashList()->topLevelItem(0)->text(0).contains(QStringLiteral("ui stash")),
              QStringLiteral("the stash row shows the message; got: %1")
                  .arg(dialog.stashList()->topLevelItem(0)->text(0)));
        check(waitUntil(
                  [&dialog]()
        {
            return dialog.stashFiles()->topLevelItemCount() > 0;
        }),
              QStringLiteral("the stash dialog lists the selected entry's files"));
        QStringList previewPaths;
        for (int row = 0; row < dialog.stashFiles()->topLevelItemCount(); ++row)
        {
            previewPaths.append(dialog.stashFiles()->topLevelItem(row)->text(1));
        }
        check(previewPaths.contains(QStringLiteral("README.md")) &&
                  previewPaths.contains(QStringLiteral("untracked-ui.txt")),
              QStringLiteral("the stash file preview includes tracked and untracked files: %1")
                  .arg(previewPaths.join(QStringLiteral(", "))));
        QString diffRoot;
        QString diffStash;
        QString diffPath;
        QObject::connect(&dialog, &SuVcsStashDialog::stashFileDiffRequested, &dialog,
                         [&diffRoot, &diffStash, &diffPath](const QString& repositoryRoot,
                                                            const QString& stashCommitId,
                                                            const QString& path, const QString&)
        {
            diffRoot = repositoryRoot;
            diffStash = stashCommitId;
            diffPath = path;
        });
        dialog.stashFiles()->setCurrentItem(dialog.stashFiles()->topLevelItem(0));
        dialog.openSelectedStashFileDiff();
        check(QDir::cleanPath(diffRoot) == QDir::cleanPath(root) && !diffStash.isEmpty() &&
                  !diffPath.isEmpty(),
              QStringLiteral("double-clicking a stash file asks for its two revisions"));
        check(readFile(path(QStringLiteral("README.md"))) == QByteArray { "initial\n" } &&
                  !QFileInfo::exists(path(QStringLiteral("untracked-ui.txt"))),
              QStringLiteral("the stash dialog clears the working tree including untracked files"));
        check(dialog.popButton()->isEnabled() && dialog.applyButton()->isEnabled() &&
                  dialog.dropButton()->isEnabled(),
              QStringLiteral("the entry enables pop/apply/drop"));

        dialog.popButton()->click();
        check(waitUntil(
                  [&dialog]()
        {
            return !dialog.isBusy() && dialog.stashList()->topLevelItemCount() == 0;
        }),
              QStringLiteral("popping through the dialog empties the list"));
        check(readFile(path(QStringLiteral("README.md"))) == QByteArray { "stash me\n" } &&
                  QFileInfo::exists(path(QStringLiteral("untracked-ui.txt"))),
              QStringLiteral("popping restores the stashed changes"));

        check(writeFile(path(QStringLiteral("README.md")), "apply me\n"),
              QStringLiteral("the apply fixture changes the tree"));
        dialog.setMessage(QStringLiteral("apply stash"));
        dialog.stashButton()->click();
        check(waitUntil(
                  [&dialog]()
        {
            return !dialog.isBusy() && dialog.stashList()->topLevelItemCount() == 1;
        }),
              QStringLiteral("the second stash is listed"));
        dialog.applyButton()->click();
        check(waitUntil(
                  [&dialog]()
        {
            return !dialog.isBusy() && dialog.stashList()->topLevelItemCount() == 1;
        }),
              QStringLiteral("applying keeps the entry"));
        check(readFile(path(QStringLiteral("README.md"))) == QByteArray { "apply me\n" },
              QStringLiteral("apply restores the changes"));
        dialog.dropButton()->click();
        check(waitUntil(
                  [&dialog]()
        {
            return !dialog.isBusy() && dialog.stashList()->topLevelItemCount() == 0;
        }),
              QStringLiteral("dropping removes the entry"));
        check(runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("--"),
                                   QStringLiteral("README.md") }) &&
                  QFile::remove(path(QStringLiteral("untracked-ui.txt"))),
              QStringLiteral("the stash fixture is cleaned up"));
    }

    // --- Tag dialog lists and deletes a tag --------------------------------------------
    {
        check(runGit(repository, { QStringLiteral("tag"), QStringLiteral("ui-tag") }),
              QStringLiteral("the tag fixture creates a tag"));
        SuVcsTagDialog dialog { &service, root };
        check(waitUntil(
                  [&dialog]()
        {
            return !dialog.isBusy() && dialog.tagList()->topLevelItemCount() == 1;
        }),
              QStringLiteral("the tag dialog lists the repository's tags"));
        check(dialog.tagList()->topLevelItem(0)->text(0) == QStringLiteral("ui-tag"),
              QStringLiteral("the tag row shows the name"));
        check(dialog.deleteButton()->isEnabled(), QStringLiteral("a selected tag enables Delete"));
        check(dialog.pushButton() != nullptr && dialog.pushButton()->isEnabled() &&
                  dialog.fetchButton() != nullptr && dialog.fetchButton()->isEnabled(),
              QStringLiteral("the tag dialog exposes Push and Fetch"));

        QTimer closer;
        closer.setInterval(20);
        QObject::connect(&closer, &QTimer::timeout, [&closer]()
        {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            if (!box)
            {
                return;
            }
            closer.stop();
            for (QAbstractButton* button : box->buttons())
            {
                if (box->buttonRole(button) == QMessageBox::YesRole)
                {
                    button->click();
                    return;
                }
            }
        });
        closer.start();
        dialog.deleteSelected();
        closer.stop();
        check(waitUntil(
                  [&dialog]()
        {
            return !dialog.isBusy() && dialog.tagList()->topLevelItemCount() == 0;
        }),
              QStringLiteral("deleting through the tag dialog empties the list"));
        check(gitOutput(repository, { QStringLiteral("tag"), QStringLiteral("--list"), QStringLiteral("ui-tag") })
                      .trimmed()
                      .isEmpty(),
              QStringLiteral("the tag deletion removes only the tag ref"));
    }

    // --- Controller merge through the branch dialog -----------------------------------
    {
        QWidget dialogParent;
        SuVcsRepositoryController controller { &service };
        QList<SuVcsIntegrationResult> integrationResults;
        const QMetaObject::Connection integrationConnection =
            QObject::connect(&service, &SuVcsService::integrationFinished, &service,
                             [&integrationResults](const SuVcsIntegrationResult& result)
        {
            integrationResults.append(result);
        });
        const bool seen = acceptBranchDialog(QStringLiteral("dialog-merge"), [&controller, &dialogParent, &path]()
        {
            controller.mergeBranch(&dialogParent, path(QStringLiteral("README.md")));
        });
        check(seen, QStringLiteral("Merge Branch... opens the branch dialog"));
        check(waitUntil(
                  [&integrationResults]()
        {
            return !integrationResults.isEmpty();
        }),
              QStringLiteral("the clean merge reports its result"));
        if (!integrationResults.isEmpty())
        {
            check(integrationResults.last().success && !integrationResults.last().conflicts,
                  QStringLiteral("the clean merge succeeds: %1").arg(integrationResults.last().error));
        }
        QObject::disconnect(integrationConnection);
        check(waitUntil(
                  [&path]()
        {
            return QFileInfo::exists(path(QStringLiteral("dialog.txt")));
        }),
              QStringLiteral("the merge from the branch dialog lands in the working tree"));
        check(waitUntil(
                  [&controller]()
        {
            return controller.operationFor(controller.repositoryRootFor({})) == SuVcsOperation::None;
        }),
              QStringLiteral("the merged repository has no operation left"));
    }

    // --- Controller sees a merge conflict and enables Abort Merge ---------------------
    {
        QWidget dialogParent;
        SuVcsRepositoryController controller { &service };
        QList<SuVcsIntegrationResult> integrationResults;
        const QMetaObject::Connection integrationConnection =
            QObject::connect(&service, &SuVcsService::integrationFinished, &service,
                             [&integrationResults](const SuVcsIntegrationResult& result)
        {
            integrationResults.append(result);
        });
        acceptBranchDialog(QStringLiteral("ui-conflict"), [&controller, &dialogParent, &path]()
        {
            controller.mergeBranch(&dialogParent, path(QStringLiteral("README.md")));
        });
        // Wait for the merge process itself, not just the watcher-driven status that turns
        // Abort Merge on. On Windows a status refresh can observe MERGE_HEAD before git exits;
        // sending merge --abort into that window fails and leaves the repository stuck.
        check(waitUntil(
                  [&integrationResults]()
        {
            return !integrationResults.isEmpty();
        }),
              QStringLiteral("the conflicting merge reports its result"));
        if (!integrationResults.isEmpty())
        {
            check(integrationResults.last().success && integrationResults.last().conflicts,
                  QStringLiteral("the conflicting merge stops on conflicts: %1").arg(integrationResults.last().error));
        }
        QObject::disconnect(integrationConnection);
        check(waitUntil(
                  [&controller]()
        {
            return controller.canAbortMerge(controller.repositoryRootFor({}));
        }),
              QStringLiteral("a conflicted merge enables Abort Merge"));
        check(waitUntil(
                  [&controller]()
        {
            return controller.canContinueRebase(controller.repositoryRootFor({})) == false;
        }),
              QStringLiteral("Abort Merge does not enable the rebase actions"));
        QList<SuVcsMultiStepResult> abortResults;
        const QMetaObject::Connection abortConnection = QObject::connect(
            &service, &SuVcsService::multiStepFinished, &service, [&abortResults](const SuVcsMultiStepResult& result)
        {
            abortResults.append(result);
        });
        service.requestMultiStep({ root, SuVcsOperation::Merge, SuVcsMultiStepAction::Abort });
        check(waitUntil(
                  [&abortResults]()
        {
            return !abortResults.isEmpty();
        }),
              QStringLiteral("the abort reports its result"));
        if (!abortResults.isEmpty())
        {
            check(abortResults.last().success,
                  QStringLiteral("aborting the merge succeeds: %1").arg(abortResults.last().error));
        }
        QObject::disconnect(abortConnection);
        check(waitUntil(
                  [&controller]()
        {
            return controller.operationFor(controller.repositoryRootFor({})) == SuVcsOperation::None;
        }),
              QStringLiteral("the conflict fixture is cleaned up by aborting"));
    }

    // --- Controller branch switch / create ------------------------------------------------
    {
        QWidget dialogParent;
        SuVcsRepositoryController controller { &service };
        const QString rootPath = controller.repositoryRootFor(path(QStringLiteral("README.md")));
        check(controller.canSwitchBranch(rootPath) && controller.canCreateBranch(rootPath),
              QStringLiteral("branch switching and creation are enabled on a clean repository"));

        const bool seen = acceptBranchDialog(QStringLiteral("dialog-merge"), [&controller, &dialogParent, &path]()
        {
            controller.switchBranch(&dialogParent, path(QStringLiteral("README.md")));
        });
        check(seen, QStringLiteral("Switch Branch... opens the branch picker"));
        check(waitUntil(
                  [&repository]()
        {
            return gitOutput(repository, { QStringLiteral("branch"), QStringLiteral("--show-current") })
                       .trimmed() == QStringLiteral("dialog-merge");
        }),
              QStringLiteral("the switch reaches the working tree"));

        acceptBranchDialog(QStringLiteral("main"), [&controller, &dialogParent, &path]()
        {
            controller.switchBranch(&dialogParent, path(QStringLiteral("README.md")));
        });
        check(waitUntil(
                  [&repository]()
        {
            return gitOutput(repository, { QStringLiteral("branch"), QStringLiteral("--show-current") })
                       .trimmed() == QStringLiteral("main");
        }),
              QStringLiteral("the controller switches back to main"));

        bool inputSeen = false;
        QTimer inputCloser;
        inputCloser.setInterval(20);
        QObject::connect(&inputCloser, &QTimer::timeout, [&inputSeen, &inputCloser]()
        {
            auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            if (!dialog)
            {
                return;
            }
            inputSeen = true;
            inputCloser.stop();
            dialog->setTextValue(QStringLiteral("ui-created-branch"));
            dialog->accept();
        });
        inputCloser.start();
        controller.createBranch(&dialogParent, path(QStringLiteral("README.md")));
        inputCloser.stop();
        check(inputSeen, QStringLiteral("New Branch... asks for a branch name"));
        check(waitUntil(
                  [&repository]()
        {
            return gitOutput(repository, { QStringLiteral("branch"), QStringLiteral("--show-current") })
                       .trimmed() == QStringLiteral("ui-created-branch");
        }),
              QStringLiteral("the created branch is checked out"));
        runGit(repository, { QStringLiteral("checkout"), QStringLiteral("-q"), QStringLiteral("main") });
    }

    // --- Controller amend -----------------------------------------------------------------
    {
        QWidget dialogParent;
        SuVcsRepositoryController controller { &service };
        check(controller.canAmend(path(QStringLiteral("README.md"))),
              QStringLiteral("Amend is enabled for a repository with HEAD"));
        // An amend that keeps the same message, tree and committer second produces the same commit
        // id, so "HEAD changed" is not a valid expectation. Amend with a new subject instead.
        const QString amendedSubject = QStringLiteral("ui amended commit");
        bool amendSeen = false;
        QString amendMessage;
        QTimer amendCloser;
        amendCloser.setInterval(20);
        QObject::connect(&amendCloser, &QTimer::timeout,
                         [&amendSeen, &amendMessage, &amendCloser, &amendedSubject]()
        {
            auto* dialog = qobject_cast<SuVcsCommitDialog*>(QApplication::activeModalWidget());
            if (!dialog)
            {
                return;
            }
            amendSeen = true;
            amendMessage = dialog->message();
            amendCloser.stop();
            dialog->setMessage(amendedSubject);
            dialog->accept();
        });
        amendCloser.start();
        QString amendFailure;
        QObject::connect(&service, &SuVcsService::commitFinished, &dialogParent,
                         [&amendFailure](const SuVcsCommitResult& result)
        {
            if (!result.success)
            {
                amendFailure = result.error;
            }
        });
        controller.amendCommit(&dialogParent, path(QStringLiteral("README.md")));
        check(waitUntil(
                  [&amendSeen]()
        {
            return amendSeen;
        }),
              QStringLiteral("Amend Last Commit opens the amend dialog"));
        amendCloser.stop();
        check(!amendMessage.trimmed().isEmpty(),
              QStringLiteral("the amend dialog pre-fills the last commit message"));
        check(waitUntil(
                  [&repository, &amendedSubject]()
        {
            return gitOutput(repository, { QStringLiteral("log"), QStringLiteral("-1"),
                                           QStringLiteral("--format=%s") })
                       .trimmed() == amendedSubject;
        }),
              QStringLiteral("the amended commit carries the new subject; error=%1").arg(amendFailure));
    }

    service.stop();
    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED: " : "passed: ") << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
