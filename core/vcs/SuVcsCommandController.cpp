// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsCommandController.h"

#include "SuVcsDiffOpener.h"
#include "SuVcsDiffView.h"
#include "SuVcsHistoryOpener.h"
#include "SuVcsService.h"

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuServices.h"
#include "SuTextViewer.h"

#include <QAbstractButton>
#include <QDir>
#include <QPushButton>
#include <QFileInfo>
#include <QMessageBox>
#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwWindow.h>

QT_BEGIN_NAMESPACE

namespace
{
QString cleanedPath(const QString& path)
{
    return path.isEmpty() ? QString {} : QDir::cleanPath(QFileInfo { path }.absoluteFilePath());
}

bool isNewFile(const SuVcsFileStatus& status)
{
    return status.staged == SuVcsChangeKind::Added || status.unstaged == SuVcsChangeKind::Untracked;
}
} // namespace

SuVcsCommandController::SuVcsCommandController(SuVcsService* service,
                                               QcwPluginManager* plugins,
                                               const QString& diffViewType,
                                               const QString& historyViewType,
                                               QObject* parent) :
    QObject { parent },
    mService { service },
    mPlugins { plugins },
    mDiffViewType { diffViewType },
    mHistoryViewType { historyViewType }
{
    if (mService)
    {
        QObject::connect(mService, &SuVcsService::operationFinished, this, [this](const SuVcsOperationResult& result)
        {
            if (!mPendingOperations.remove(result.id))
            {
                return;
            }
            if (!result.success && !result.canceled && !result.error.isEmpty())
            {
                notifyWarning(result.error);
            }
        });
        QObject::connect(mService, &SuVcsService::blameReady, this, [this](const SuVcsBlameResult& result)
        {
            SuEditor* editor = mBlameEditors.take(result.id);
            if (!editor)
            {
                return;
            }
            if (!result.success)
            {
                if (!result.canceled)
                {
                    QMessageBox::warning(editor, tr("Annotate"), result.error);
                }
                return;
            }
            QHash<int, SuInlineAnnotation> annotations;
            QHash<int, QString> commits;
            for (const SuVcsBlameLine& line : result.lines)
            {
                const bool uncommitted = line.commitId.startsWith(QStringLiteral("0000000"));
                const QString date = line.authorDate.isValid() ?
                                         line.authorDate.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) :
                                         QString {};
                QString author = line.author;
                if (author.size() > 18)
                {
                    author = author.left(17) + QStringLiteral("…");
                }
                SuInlineAnnotation annotation;
                annotation.text = uncommitted ?
                                      tr("Uncommitted") :
                                      QStringLiteral("%1  %2  %3")
                                          .arg(line.shortId, -7, QLatin1Char { ' ' })
                                          .arg(author, -18, QLatin1Char { ' ' })
                                          .arg(date);
                annotation.toolTip =
                    tr("Commit: %1\nAuthor: %2 <%3>\nDate: %4\n\n%5")
                        .arg(line.commitId, line.author, line.authorEmail,
                             line.authorDate.isValid() ?
                                 line.authorDate.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")) :
                                 tr("unknown"),
                             line.summary);
                annotations.insert(line.line - 1, annotation);
                if (!uncommitted)
                {
                    commits.insert(line.line - 1, line.commitId);
                }
            }
            editor->setInlineAnnotations(QStringLiteral("vcs"), annotations);
            mAnnotationCommits.insert(editor, commits);
            mAnnotatedEditors.insert(editor);
        });
        QObject::connect(mService, &QObject::destroyed, this, [this]()
        {
            mService = nullptr;
            mAnnotationCommits.clear();
            mAnnotatedEditors.clear();
            mSaveHookEditors.clear();
        });
    }
}

SuVcsCommandController::~SuVcsCommandController() = default;

SuVcsCommandController::FileState SuVcsCommandController::stateFor(const QString& absolutePath) const
{
    FileState state;
    if (!mService)
    {
        return state;
    }
    const QString path = cleanedPath(absolutePath);
    if (path.isEmpty())
    {
        return state;
    }

    if (mService->statusForPath(path, &state.status, &state.repositoryRoot))
    {
        state.inRepository = true;
        state.hasStatus = true;
        return state;
    }

    for (const SuVcsRepository& repository : mService->repositories())
    {
        const QString root = QDir::cleanPath(repository.root);
        if (root.isEmpty() || !(path == root || path.startsWith(root + QLatin1Char { '/' })))
        {
            continue;
        }
        if (root.size() > state.repositoryRoot.size())
        {
            state.repositoryRoot = root;
        }
    }
    state.inRepository = !state.repositoryRoot.isEmpty();
    return state;
}

QString SuVcsCommandController::repositoryRootFor(const QString& contextPath) const
{
    if (!mService)
    {
        return {};
    }

    const FileState state = stateFor(contextPath);
    if (state.inRepository && !state.repositoryRoot.isEmpty())
    {
        return state.repositoryRoot;
    }

    // The ProjectView context can be a project root or a directory that has no file status;
    // with one repository in the workspace the menu still has an unambiguous target.
    const QList<SuVcsRepository> repositories = mService->repositories();
    return repositories.size() == 1 ? QDir::cleanPath(repositories.first().root) : QString {};
}

bool SuVcsCommandController::canDiff(const QString& absolutePath) const
{
    const FileState state = stateFor(absolutePath);
    if (!state.hasStatus || state.status.path.isEmpty())
    {
        return false;
    }
    return state.status.conflict || state.status.staged != SuVcsChangeKind::Untouched ||
           state.status.unstaged != SuVcsChangeKind::Untouched;
}

bool SuVcsCommandController::canStage(const QString& absolutePath) const
{
    const FileState state = stateFor(absolutePath);
    return state.hasStatus && !state.status.conflict && state.status.hasUnstagedChange();
}

bool SuVcsCommandController::canUnstage(const QString& absolutePath) const
{
    const FileState state = stateFor(absolutePath);
    return state.hasStatus && !state.status.conflict && state.status.hasStagedChange();
}

bool SuVcsCommandController::canRevert(const QString& absolutePath) const
{
    const FileState state = stateFor(absolutePath);
    return state.hasStatus && !state.status.conflict && !isNewFile(state.status) &&
           (state.status.staged != SuVcsChangeKind::Untouched || state.status.unstaged != SuVcsChangeKind::Untouched);
}

bool SuVcsCommandController::canLog(const QString& absolutePath) const
{
    return stateFor(absolutePath).inRepository;
}

bool SuVcsCommandController::canRepositoryLog(const QString& contextPath) const
{
    return !repositoryRootFor(contextPath).isEmpty();
}

bool SuVcsCommandController::canAnnotate(const QString& absolutePath) const
{
    const FileState state = stateFor(absolutePath);
    if (!state.inRepository)
    {
        return false;
    }
    const QFileInfo info { cleanedPath(absolutePath) };
    if (!info.exists() || !info.isFile())
    {
        return false;
    }
    return !state.hasStatus ||
           (state.status.staged != SuVcsChangeKind::Added && state.status.unstaged != SuVcsChangeKind::Untracked);
}

bool SuVcsCommandController::diff(QcwWindow* window, const QString& absolutePath)
{
    if (!mService || !window || !mPlugins)
    {
        return false;
    }
    const FileState state = stateFor(absolutePath);
    if (!state.hasStatus)
    {
        return false;
    }

    const QString path = cleanedPath(absolutePath);
    SuVcsDiffView::Side left;
    SuVcsDiffView::Side right;
    right.path = path;
    left.path = path;

    if (state.status.conflict)
    {
        left.revision = SuVcsRevision::Ours;
        right.revision = SuVcsRevision::Theirs;
    }
    else if (state.status.unstaged != SuVcsChangeKind::Untouched)
    {
        const SuVcsChangeKind kind = state.status.unstaged;
        if (!state.status.originalPath.isEmpty() &&
            (kind == SuVcsChangeKind::Renamed || kind == SuVcsChangeKind::Copied))
        {
            left.path = cleanedPath(state.status.originalPath);
        }
        left.revision = SuVcsRevision::Index;
        right.revision = SuVcsRevision::WorkTree;
    }
    else if (state.status.staged != SuVcsChangeKind::Untouched)
    {
        const SuVcsChangeKind kind = state.status.staged;
        if (!state.status.originalPath.isEmpty() &&
            (kind == SuVcsChangeKind::Renamed || kind == SuVcsChangeKind::Copied))
        {
            left.path = cleanedPath(state.status.originalPath);
        }
        left.revision = SuVcsRevision::Head;
        right.revision = SuVcsRevision::Index;
    }
    else
    {
        return false;
    }

    return SuVcsDiffOpener::open(window, mPlugins, mDiffViewType, state.repositoryRoot, left, right) != nullptr;
}

void SuVcsCommandController::stage(QcwWindow* window, const QString& absolutePath)
{
    Q_UNUSED(window)
    if (!mService)
    {
        return;
    }
    const FileState state = stateFor(absolutePath);
    if (!state.hasStatus)
    {
        return;
    }
    trackOperation(mService->requestStage(state.repositoryRoot, { cleanedPath(absolutePath) }));
}

void SuVcsCommandController::unstage(QcwWindow* window, const QString& absolutePath)
{
    Q_UNUSED(window)
    if (!mService)
    {
        return;
    }
    const FileState state = stateFor(absolutePath);
    if (!state.hasStatus)
    {
        return;
    }
    trackOperation(mService->requestUnstage(state.repositoryRoot, { cleanedPath(absolutePath) }));
}

void SuVcsCommandController::revert(QcwWindow* window, const QString& absolutePath)
{
    if (!mService)
    {
        return;
    }
    const FileState state = stateFor(absolutePath);
    if (!state.hasStatus || !window)
    {
        return;
    }

    const QString path = cleanedPath(absolutePath);
    QMessageBox box { QMessageBox::Warning, tr("Revert File"),
                      tr("Discard all staged and working-tree changes to \"%1\"? \nThis cannot be undone.")
                          .arg(QFileInfo { path }.fileName()),
                      QMessageBox::Cancel, window };
    QAbstractButton* revertButton = box.addButton(tr("Revert"), QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton() != revertButton)
    {
        return;
    }

    QStringList paths { path };
    const SuVcsChangeKind kind =
        state.status.staged != SuVcsChangeKind::Untouched ? state.status.staged : state.status.unstaged;
    if (!state.status.originalPath.isEmpty() && (kind == SuVcsChangeKind::Renamed || kind == SuVcsChangeKind::Copied))
    {
        paths.append(cleanedPath(state.status.originalPath));
    }
    trackOperation(mService->requestRevert(state.repositoryRoot, paths));
}

void SuVcsCommandController::annotate(QcwWindow* window, const QString& absolutePath)
{
    if (!mService || !window)
    {
        return;
    }
    const FileState state = stateFor(absolutePath);
    if (!canAnnotate(absolutePath))
    {
        return;
    }
    auto* editors = SuServices::get<SuEditorService>();
    if (!editors)
    {
        notifyWarning(tr("The editor service is not available."));
        return;
    }
    SuEditor* editor = editors->openFile(window, cleanedPath(absolutePath));
    if (!editor)
    {
        notifyWarning(tr("The file could not be opened for annotate."));
        return;
    }
    installAnnotationHooks(editor);
    const quint64 id = mService->requestBlame({ state.repositoryRoot, cleanedPath(absolutePath) });
    mBlameEditors.insert(id, QPointer<SuEditor> { editor });
}

void SuVcsCommandController::installAnnotationHooks(SuEditor* editor)
{
    if (!editor || mSaveHookEditors.contains(editor))
    {
        return;
    }
    mSaveHookEditors.insert(editor);

    // A save changes what blame would report (committed lines become uncommitted or vice
    // versa); refresh the annotations without making the user re-run Annotate.
    QObject::connect(editor, &SuEditor::saved, this, [this, editor]()
    {
        if (!mService || !editor || editor->inlineAnnotations(QStringLiteral("vcs")).isEmpty())
        {
            return;
        }
        const FileState state = stateFor(editor->filePath());
        if (!state.inRepository)
        {
            return;
        }
        const quint64 id = mService->requestBlame({ state.repositoryRoot, cleanedPath(editor->filePath()) });
        mBlameEditors.insert(id, QPointer<SuEditor> { editor });
    });
    QObject::connect(editor, &QObject::destroyed, this, [this, editor]()
    {
        mSaveHookEditors.remove(editor);
        mAnnotatedEditors.remove(editor);
        mAnnotationCommits.remove(editor);
    });
}

void SuVcsCommandController::showCommitInHistory(QcwWindow* window, SuEditor* editor, int block)
{
    if (!mService || !window || !editor)
    {
        return;
    }
    const auto commits = mAnnotationCommits.constFind(editor);
    const QString commitId = commits == mAnnotationCommits.constEnd() ? QString {} :
                                                                      commits->value(block);
    if (commitId.isEmpty())
    {
        notifyWarning(tr("No commit annotates this line (it is uncommitted)."));
        return;
    }
    const FileState state = stateFor(editor->filePath());
    if (!state.inRepository)
    {
        return;
    }
    SuVcsHistoryOpener::openAtCommit(window, mPlugins, mHistoryViewType, state.repositoryRoot,
                                     cleanedPath(editor->filePath()), commitId);
}

void SuVcsCommandController::log(QcwWindow* window, const QString& absolutePath)
{
    if (!mService || !window)
    {
        return;
    }
    const FileState state = stateFor(absolutePath);
    if (!state.inRepository)
    {
        return;
    }
    SuVcsHistoryOpener::open(window, mPlugins, mHistoryViewType, state.repositoryRoot, cleanedPath(absolutePath));
}

void SuVcsCommandController::logRepository(QcwWindow* window, const QString& contextPath)
{
    if (!mService || !window)
    {
        return;
    }
    const QString root = repositoryRootFor(contextPath);
    if (root.isEmpty())
    {
        return;
    }
    SuVcsHistoryOpener::openRepository(window, mPlugins, mHistoryViewType, root);
}

void SuVcsCommandController::trackOperation(quint64 id)
{
    if (id != 0)
    {
        mPendingOperations.insert(id);
    }
}

void SuVcsCommandController::notifyWarning(const QString& text) const
{
    if (text.isEmpty())
    {
        return;
    }
    QcwNotification notification;
    notification.level = QcwNotification::Level::Warning;
    notification.title = tr("Vcs");
    notification.text = text;
    QcwNotificationManager::instance()->post(notification);
}

QT_END_NAMESPACE
