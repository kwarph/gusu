// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsDiffView.h"

#include "SuDiffModel.h"
#include "SuEditorService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuVcsService.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QMenu>
#include <QToolBar>

#include <QcwNotification.h>
#include <QcwNotificationManager.h>

QT_BEGIN_NAMESPACE

namespace
{
QString revisionName(SuVcsRevision revision)
{
    switch (revision)
    {
    case SuVcsRevision::Head:
        return SuVcsDiffView::tr("HEAD");
    case SuVcsRevision::Index:
        return SuVcsDiffView::tr("Index");
    case SuVcsRevision::WorkTree:
        return SuVcsDiffView::tr("Working Tree");
    case SuVcsRevision::Base:
        return SuVcsDiffView::tr("Base");
    case SuVcsRevision::Ours:
        return SuVcsDiffView::tr("Ours");
    case SuVcsRevision::Theirs:
        return SuVcsDiffView::tr("Theirs");
    case SuVcsRevision::Commit:
        return SuVcsDiffView::tr("Commit");
    case SuVcsRevision::Empty:
        return SuVcsDiffView::tr("Empty");
    }
    return {};
}

QString displayPath(const QString& root, const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }
    if (root.isEmpty())
    {
        return QFileInfo { path }.fileName();
    }
    const QString relative = QDir { root }.relativeFilePath(QDir::cleanPath(path));
    return relative.isEmpty() ? QFileInfo { path }.fileName() : relative;
}

void postWarning(const QString& text)
{
    QcwNotification notification;
    notification.level = QcwNotification::Level::Warning;
    notification.title = SuVcsDiffView::tr("Diff");
    notification.text = text;
    notificationManager->post(notification);
}
} // namespace

class SuVcsDiffViewPrivate
{
public:
    explicit SuVcsDiffViewPrivate(SuVcsDiffView* owner);

    SuVcsService* resolveService();
    bool validTarget() const;
    bool conflictTarget() const;
    QString sideLabel(const SuVcsDiffView::Side& side) const;
    void updateLabels();
    void read();
    void handleContent(const SuVcsFileContent& content);
    void finishRead();
    void applyMessage(const QString& message);
    void updateActions();
    void requestOperation(SuVcsOperationKind kind);
    void requestResolution(SuVcsConflictResolution resolution);
    void requestHunk(SuVcsHunkOperation operation);
    QByteArray buildHunkPatch(int hunkIndex) const;
    void applyHighlights();
    QStringList operationPaths() const;
    SuVcsFileStatus currentStatus() const;
    void openFile();

    SuVcsDiffView* owner;
    SuVcsService* service { nullptr };
    SuDiffModel* model { nullptr };

    QString root;
    SuVcsDiffView::Side left;
    SuVcsDiffView::Side right;

    QAction* stageAction { nullptr };
    QAction* unstageAction { nullptr };
    QAction* openFileAction { nullptr };
    QAction* acceptOursAction { nullptr };
    QAction* acceptTheirsAction { nullptr };
    QAction* markResolvedAction { nullptr };
    QAction* stageHunkAction { nullptr };
    QAction* unstageHunkAction { nullptr };

    quint64 leftRequestId { 0 };
    quint64 rightRequestId { 0 };
    SuVcsFileContent leftContent;
    SuVcsFileContent rightContent;
    bool leftReady { false };
    bool rightReady { false };
    bool loading { false };

    bool operationPending { false };
    quint64 operationId { 0 };
    bool resolutionPending { false };
    quint64 resolutionId { 0 };
    bool resolved { false };
    bool hunkPending { false };
    quint64 hunkId { 0 };
    bool connected { false };
    bool comparisonReady { false };

    QString message;
    SuVcsDiffView::HighlightFunction highlightFunction;
};

SuVcsDiffViewPrivate::SuVcsDiffViewPrivate(SuVcsDiffView* owner) :
    owner { owner }
{
}

SuVcsService* SuVcsDiffViewPrivate::resolveService()
{
    if (!service)
    {
        service = SuServices::get<SuVcsService>();
    }
    if (!service || connected)
    {
        return service;
    }
    connected = true;

    QObject::connect(service, &SuVcsService::fileContentReady, owner, [this](const SuVcsFileContent& content)
    {
        handleContent(content);
    });
    QObject::connect(service, &SuVcsService::repositoryStatusChanged, owner, [this](const SuVcsRepositoryStatus& status)
    {
        if (root.isEmpty() || QDir::cleanPath(status.root) != root)
        {
            return;
        }
        // Two immutable sides (commit/empty) are not changed by a status refresh; a comparison
        // with the working tree still is, so only skip when both sides are immutable.
        const bool immutableLeft = left.revision == SuVcsRevision::Commit || left.revision == SuVcsRevision::Empty;
        const bool immutableRight = right.revision == SuVcsRevision::Commit || right.revision == SuVcsRevision::Empty;
        if (immutableLeft && immutableRight)
        {
            return;
        }
        // The snapshot changed: the two sides may have moved (a save, a stage from the panel).
        // The operation completion path already re-reads, so skip the duplicate while it runs.
        // A resolved conflict has no stages left to read.
        if (!operationPending && !hunkPending && !resolved)
        {
            read();
        }
    });
    QObject::connect(service, &SuVcsService::operationFinished, owner, [this](const SuVcsOperationResult& result)
    {
        if (!operationPending || result.id != operationId)
        {
            return;
        }
        operationPending = false;
        operationId = 0;
        if (!result.success && !result.error.isEmpty())
        {
            postWarning(result.error);
        }
        // Read even after a failure: the result may still have changed part of the set.
        read();
    });
    QObject::connect(service, &SuVcsService::resolutionFinished, owner, [this](const SuVcsResolutionResult& result)
    {
        if (!resolutionPending || result.id != resolutionId)
        {
            return;
        }
        resolutionPending = false;
        resolutionId = 0;
        if (result.success)
        {
            resolved = true;
            applyMessage(SuVcsDiffView::tr("The conflict has been resolved."));
        }
        else if (!result.canceled && !result.error.isEmpty())
        {
            postWarning(result.error);
        }
        updateActions();
    });
    QObject::connect(service, &SuVcsService::hunkFinished, owner, [this](const SuVcsHunkResult& result)
    {
        if (!hunkPending || result.id != hunkId)
        {
            return;
        }
        hunkPending = false;
        hunkId = 0;
        if (!result.success && !result.canceled && !result.error.isEmpty())
        {
            postWarning(result.error);
        }
        // Read even after a failure: the hunk may have partially changed the index.
        read();
    });
    QObject::connect(service, &QObject::destroyed, owner, [this]()
    {
        service = nullptr;
        connected = false;
    });
    return service;
}

bool SuVcsDiffViewPrivate::validTarget() const
{
    const bool hasLeft = left.revision == SuVcsRevision::Empty || !left.path.isEmpty();
    const bool hasRight = right.revision == SuVcsRevision::Empty || !right.path.isEmpty();
    return !root.isEmpty() && hasLeft && hasRight && !right.path.isEmpty();
}

bool SuVcsDiffViewPrivate::conflictTarget() const
{
    return validTarget() && left.revision == SuVcsRevision::Ours && right.revision == SuVcsRevision::Theirs;
}

QString SuVcsDiffViewPrivate::sideLabel(const SuVcsDiffView::Side& side) const
{
    if (side.revision == SuVcsRevision::Empty)
    {
        return revisionName(side.revision);
    }
    if (side.path.isEmpty())
    {
        return {};
    }
    if (side.revision == SuVcsRevision::Commit && !side.revisionId.isEmpty())
    {
        return QStringLiteral("%1 %2 · %3")
            .arg(revisionName(side.revision), side.revisionId.left(8), displayPath(root, side.path));
    }
    return QStringLiteral("%1 · %2").arg(revisionName(side.revision), displayPath(root, side.path));
}

void SuVcsDiffViewPrivate::updateLabels()
{
    if (model)
    {
        owner->setSideLabels(sideLabel(left), sideLabel(right));
    }
}

void SuVcsDiffViewPrivate::read()
{
    comparisonReady = false;
    leftReady = false;
    rightReady = false;
    leftContent = {};
    rightContent = {};
    leftRequestId = 0;
    rightRequestId = 0;

    auto* vcs = resolveService();
    if (!vcs)
    {
        loading = false;
        model->setTexts({}, {});
        applyMessage(SuVcsDiffView::tr("Version control is not available."));
        updateActions();
        return;
    }
    if (!validTarget())
    {
        loading = false;
        model->setTexts({}, {});
        applyMessage(SuVcsDiffView::tr("No file is selected."));
        updateActions();
        return;
    }

    loading = true;
    const auto emptySide = [](const SuVcsDiffView::Side& side)
    {
        SuVcsFileContent content;
        content.path = side.path;
        content.revision = SuVcsRevision::Empty;
        return content;
    };
    if (left.revision == SuVcsRevision::Empty)
    {
        leftContent = emptySide(left);
        leftReady = true;
    }
    else
    {
        leftRequestId = vcs->requestFileContent({ root, left.path, left.revision, left.revisionId });
    }
    if (right.revision == SuVcsRevision::Empty)
    {
        rightContent = emptySide(right);
        rightReady = true;
    }
    else
    {
        rightRequestId = vcs->requestFileContent({ root, right.path, right.revision, right.revisionId });
    }
    if (leftReady && rightReady)
    {
        finishRead();
        return;
    }
    updateActions();
}

void SuVcsDiffViewPrivate::handleContent(const SuVcsFileContent& content)
{
    if (!loading)
    {
        return;
    }

    if (content.id == leftRequestId && !leftReady)
    {
        leftContent = content;
        leftReady = true;
    }
    else if (content.id == rightRequestId && !rightReady)
    {
        rightContent = content;
        rightReady = true;
    }
    else
    {
        return;
    }

    if (leftReady && rightReady)
    {
        finishRead();
    }
}

void SuVcsDiffViewPrivate::finishRead()
{
    loading = false;

    QString error;
    if (!leftContent.error.isEmpty())
    {
        error = leftContent.error;
    }
    else if (!rightContent.error.isEmpty())
    {
        error = rightContent.error;
    }
    if (!error.isEmpty())
    {
        model->setTexts({}, {});
        applyMessage(SuVcsDiffView::tr("The diff could not be read: %1").arg(error));
        owner->setSourceHighlights({}, {});
        updateActions();
        return;
    }

    if (leftContent.binary || rightContent.binary)
    {
        model->setTexts({}, {});
        applyMessage(SuVcsDiffView::tr("Binary files cannot be compared as text."));
        owner->setSourceHighlights({}, {});
        updateActions();
        return;
    }
    if (leftContent.tooLarge || rightContent.tooLarge)
    {
        model->setTexts({}, {});
        applyMessage(SuVcsDiffView::tr("The file is too large to compare (limit: %1 MiB).")
                         .arg(SuVcsContentLimits::MaxBytes / (1024 * 1024)));
        owner->setSourceHighlights({}, {});
        updateActions();
        return;
    }
    if (!leftContent.exists && !rightContent.exists)
    {
        model->setTexts({}, {});
        applyMessage(SuVcsDiffView::tr("The file exists in neither version."));
        owner->setSourceHighlights({}, {});
        updateActions();
        return;
    }

    applyMessage({});
    model->setTexts(leftContent.text, rightContent.text);
    comparisonReady = true;
    applyHighlights();
    updateActions();
}

void SuVcsDiffViewPrivate::applyHighlights()
{
    if (!highlightFunction)
    {
        owner->setSourceHighlights({}, {});
        return;
    }
    owner->setSourceHighlights(highlightFunction(left.path, leftContent.text),
                               highlightFunction(right.path, rightContent.text));
}

void SuVcsDiffViewPrivate::applyMessage(const QString& text)
{
    message = text;
    owner->setScenarioMessage(text);
}

void SuVcsDiffViewPrivate::updateActions()
{
    const bool valid = validTarget() && service;
    const SuVcsFileStatus status = currentStatus();
    // A history comparison (a commit on either side) is a read-only view of the past; staging
    // the working tree from it would apply the whole file, not the compared version.
    const bool historyComparison = left.revision == SuVcsRevision::Commit || left.revision == SuVcsRevision::Empty ||
                                   right.revision == SuVcsRevision::Commit || right.revision == SuVcsRevision::Empty;
    const bool canStage = valid && !historyComparison && right.revision == SuVcsRevision::WorkTree &&
                          status.hasUnstagedChange() && !status.conflict;
    const bool canUnstage = valid && !historyComparison && right.revision == SuVcsRevision::Index &&
                            status.hasStagedChange() && !status.conflict;

    if (stageAction)
    {
        stageAction->setEnabled(canStage && !operationPending);
    }
    if (unstageAction)
    {
        unstageAction->setEnabled(canUnstage && !operationPending);
    }
    if (openFileAction)
    {
        openFileAction->setEnabled(!right.path.isEmpty() && QFileInfo { right.path }.isFile());
    }

    const bool conflict = valid && conflictTarget() && status.conflict;
    const bool canResolve = conflict && !resolutionPending && !resolved;
    const QList<QAction*> conflictActions { acceptOursAction, acceptTheirsAction, markResolvedAction };
    for (QAction* action : conflictActions)
    {
        if (action)
        {
            action->setVisible(conflictTarget());
            action->setEnabled(canResolve);
        }
    }

    // Hunk staging only makes sense for the two whole-file comparisons of one path, and only
    // after the user selected a hunk with F7/Shift+F7.
    const bool hunkable = valid && !conflictTarget() && comparisonReady && !loading &&
                          left.revision != SuVcsRevision::WorkTree && left.path == right.path;
    const bool canStageHunk =
        hunkable && left.revision == SuVcsRevision::Index && right.revision == SuVcsRevision::WorkTree;
    const bool canUnstageHunk =
        hunkable && left.revision == SuVcsRevision::Head && right.revision == SuVcsRevision::Index;
    const bool hasHunk = owner->currentHunk() >= 0;
    if (stageHunkAction)
    {
        stageHunkAction->setVisible(canStageHunk);
        stageHunkAction->setEnabled(canStageHunk && hasHunk && !hunkPending);
    }
    if (unstageHunkAction)
    {
        unstageHunkAction->setVisible(canUnstageHunk);
        unstageHunkAction->setEnabled(canUnstageHunk && hasHunk && !hunkPending);
    }
}

QStringList SuVcsDiffViewPrivate::operationPaths() const
{
    QStringList paths;
    const auto add = [&paths](const QString& path)
    {
        if (!path.isEmpty() && !paths.contains(path))
        {
            paths.append(path);
        }
    };
    add(right.path);
    add(left.path);
    return paths;
}

void SuVcsDiffViewPrivate::requestResolution(SuVcsConflictResolution resolution)
{
    auto* vcs = resolveService();
    if (!vcs || !conflictTarget())
    {
        return;
    }

    resolutionPending = true;
    resolutionId = vcs->requestResolveConflicts(root, { right.path }, resolution);
    updateActions();
}

QByteArray SuVcsDiffViewPrivate::buildHunkPatch(int hunkIndex) const
{
    if (!model || hunkIndex < 0 || hunkIndex >= model->hunks().size())
    {
        return {};
    }

    const SuDiffHunk hunk = model->hunks().at(hunkIndex);
    const QList<SuDiffRow>& rows = model->rows();
    if (hunk.firstRow < 0 || hunk.rowCount <= 0 || hunk.firstRow + hunk.rowCount > rows.size())
    {
        return {};
    }

    const QString relative = QDir::fromNativeSeparators(QDir { root }.relativeFilePath(right.path));
    if (relative.isEmpty() || relative.startsWith(QLatin1String("../")))
    {
        return {};
    }

    int oldStart = 0;
    int oldCount = 0;
    int newStart = 0;
    int newCount = 0;
    for (int row = hunk.firstRow; row < hunk.firstRow + hunk.rowCount; ++row)
    {
        const SuDiffRow& line = rows.at(row);
        if (line.leftLine >= 0)
        {
            if (oldCount == 0)
            {
                oldStart = line.leftLine + 1;
            }
            ++oldCount;
        }
        if (line.rightLine >= 0)
        {
            if (newCount == 0)
            {
                newStart = line.rightLine + 1;
            }
            ++newCount;
        }
    }

    const bool leftMissing = !leftContent.exists;
    const bool rightMissing = !rightContent.exists;
    QString patch;
    patch += QStringLiteral("diff --git a/%1 b/%2\n").arg(relative, relative);
    if (leftMissing)
    {
        patch += QStringLiteral("new file mode 100644\n");
    }
    else if (rightMissing)
    {
        patch += QStringLiteral("deleted file mode 100644\n");
    }
    patch += leftMissing ? QStringLiteral("--- /dev/null\n") : QStringLiteral("--- a/%1\n").arg(relative);
    patch += rightMissing ? QStringLiteral("+++ /dev/null\n") : QStringLiteral("+++ b/%1\n").arg(relative);
    patch += QStringLiteral("@@ -%1,%2 +%3,%4 @@\n").arg(oldStart).arg(oldCount).arg(newStart).arg(newCount);

    for (int row = hunk.firstRow; row < hunk.firstRow + hunk.rowCount; ++row)
    {
        const SuDiffRow& line = rows.at(row);
        switch (line.kind)
        {
        case SuDiffRowKind::Context:
            patch += QLatin1Char { ' ' } + line.leftText + QLatin1Char { '\n' };
            break;
        case SuDiffRowKind::Changed:
            patch += QLatin1Char { '-' } + line.leftText + QLatin1Char { '\n' };
            patch += QLatin1Char { '+' } + line.rightText + QLatin1Char { '\n' };
            break;
        case SuDiffRowKind::Removed:
            patch += QLatin1Char { '-' } + line.leftText + QLatin1Char { '\n' };
            break;
        case SuDiffRowKind::Added:
            patch += QLatin1Char { '+' } + line.rightText + QLatin1Char { '\n' };
            break;
        }
    }
    return patch.toUtf8();
}

void SuVcsDiffViewPrivate::requestHunk(SuVcsHunkOperation operation)
{
    auto* vcs = resolveService();
    if (!vcs || !comparisonReady)
    {
        return;
    }

    const QByteArray patch = buildHunkPatch(owner->currentHunk());
    if (patch.isEmpty())
    {
        return;
    }

    hunkPending = true;
    hunkId = vcs->requestApplyHunk({ root, right.path, patch, operation });
    updateActions();
}

void SuVcsDiffViewPrivate::requestOperation(SuVcsOperationKind kind)
{
    auto* vcs = resolveService();
    if (!vcs || !validTarget())
    {
        return;
    }

    operationPending = true;
    operationId = kind == SuVcsOperationKind::Stage ? vcs->requestStage(root, operationPaths()) :
                                                      vcs->requestUnstage(root, operationPaths());
    updateActions();
}

SuVcsFileStatus SuVcsDiffViewPrivate::currentStatus() const
{
    if (!service || right.path.isEmpty())
    {
        return {};
    }

    SuVcsFileStatus status;
    QString repositoryRoot;
    if (!service->statusForPath(right.path, &status, &repositoryRoot))
    {
        return {};
    }
    if (!root.isEmpty() && QDir::cleanPath(repositoryRoot) != root)
    {
        return {};
    }
    return status;
}

void SuVcsDiffViewPrivate::openFile()
{
    if (right.path.isEmpty())
    {
        return;
    }
    if (!QFileInfo { right.path }.isFile())
    {
        postWarning(SuVcsDiffView::tr("The file no longer exists:\n%1").arg(QDir::toNativeSeparators(right.path)));
        return;
    }

    if (auto* editors = SuServices::get<SuEditorService>())
    {
        editors->openFile(owner, right.path);
        return;
    }
    postWarning(SuVcsDiffView::tr("The editor service is not available."));
}

// -----------------------------------------------------------------------------

SuVcsDiffView::SuVcsDiffView(QWidget* parent) :
    SuDiffView { parent }, impl { new SuVcsDiffViewPrivate { this } }
{
    impl->model = new SuDiffModel { this };
    // setModel() installs the scenario actions through populateToolBar() once; doing it here
    // (not in setTarget()) keeps them present for an empty view too.
    setModel(impl->model);
    QObject::connect(this, &SuDiffView::refreshRequested, this, [this]()
    {
        impl->read();
    });
    retranslateUi();
    impl->updateActions();
}

SuVcsDiffView::~SuVcsDiffView()
{
    delete impl;
    impl = nullptr;
}

void SuVcsDiffView::setService(SuVcsService* service)
{
    if (impl->service == service)
    {
        return;
    }
    if (impl->service)
    {
        QObject::disconnect(impl->service, nullptr, this, nullptr);
    }
    impl->service = service;
    impl->connected = false;
    impl->resolveService();
    impl->read();
}

SuVcsService* SuVcsDiffView::service() const
{
    return impl->service;
}

void SuVcsDiffView::setTarget(const QString& repositoryRoot, const Side& left, const Side& right)
{
    impl->root = repositoryRoot.isEmpty() ? QString {} : QDir::cleanPath(repositoryRoot);
    impl->left = left;
    impl->right = right;
    impl->left.path = left.path.isEmpty() ? QString {} : QDir::cleanPath(left.path);
    impl->right.path = right.path.isEmpty() ? QString {} : QDir::cleanPath(right.path);
    impl->updateLabels();
    impl->read();
}

QString SuVcsDiffView::repositoryRoot() const
{
    return impl->root;
}

SuVcsDiffView::Side SuVcsDiffView::leftSide() const
{
    return impl->left;
}

SuVcsDiffView::Side SuVcsDiffView::rightSide() const
{
    return impl->right;
}

QString SuVcsDiffView::suggestedTitle() const
{
    const QString name = impl->right.path.isEmpty() ? QString {} : QFileInfo { impl->right.path }.fileName();
    const QString base = name.isEmpty() ? tr("Diff") : name;
    if (impl->left.revision == SuVcsRevision::Head && impl->right.revision == SuVcsRevision::Index)
    {
        return tr("%1 (Staged)").arg(base);
    }
    if (impl->left.revision == SuVcsRevision::Index && impl->right.revision == SuVcsRevision::WorkTree)
    {
        return tr("%1 (Unstaged)").arg(base);
    }
    if (impl->left.revision == SuVcsRevision::Ours && impl->right.revision == SuVcsRevision::Theirs)
    {
        return tr("%1 (Conflict)").arg(base);
    }
    if (impl->left.revision == SuVcsRevision::Commit && impl->right.revision == SuVcsRevision::Commit)
    {
        return tr("%1 (%2 → %3)").arg(base, impl->left.revisionId.left(7), impl->right.revisionId.left(7));
    }
    if (impl->left.revision == SuVcsRevision::Empty && impl->right.revision == SuVcsRevision::Commit)
    {
        return tr("%1 (%2)").arg(base, impl->right.revisionId.left(7));
    }
    if (impl->left.revision == SuVcsRevision::Commit && impl->right.revision == SuVcsRevision::WorkTree)
    {
        return tr("%1 (%2 vs Working Tree)").arg(base, impl->left.revisionId.left(7));
    }
    if (impl->left.revision == SuVcsRevision::Commit && impl->right.revision == SuVcsRevision::Empty)
    {
        return tr("%1 (%2)").arg(base, impl->left.revisionId.left(7));
    }
    return tr("%1 (Diff)").arg(base);
}

void SuVcsDiffView::setHighlightFunction(HighlightFunction function)
{
    impl->highlightFunction = std::move(function);
    if (impl->comparisonReady)
    {
        impl->applyHighlights();
    }
}

bool SuVcsDiffView::isLoading() const
{
    return impl->loading;
}

QString SuVcsDiffView::messageText() const
{
    return impl->message;
}

QAction* SuVcsDiffView::stageAction() const
{
    return impl->stageAction;
}

QAction* SuVcsDiffView::unstageAction() const
{
    return impl->unstageAction;
}

QAction* SuVcsDiffView::openFileAction() const
{
    return impl->openFileAction;
}

QAction* SuVcsDiffView::acceptOursAction() const
{
    return impl->acceptOursAction;
}

QAction* SuVcsDiffView::acceptTheirsAction() const
{
    return impl->acceptTheirsAction;
}

QAction* SuVcsDiffView::markResolvedAction() const
{
    return impl->markResolvedAction;
}

QAction* SuVcsDiffView::stageHunkAction() const
{
    return impl->stageHunkAction;
}

QAction* SuVcsDiffView::unstageHunkAction() const
{
    return impl->unstageHunkAction;
}

void SuVcsDiffView::populateToolBar(QToolBar* toolbar)
{
    if (!toolbar || impl->stageAction)
    {
        return;
    }

    toolbar->addSeparator();

    impl->stageAction = new QAction { this };
    impl->stageAction->setObjectName(QStringLiteral("vcsDiffStage"));
    impl->stageAction->setIcon(SuIcons::icon(SuIconNames::Add));
    QObject::connect(impl->stageAction, &QAction::triggered, this, [this]()
    {
        impl->requestOperation(SuVcsOperationKind::Stage);
    });
    toolbar->addAction(impl->stageAction);

    impl->unstageAction = new QAction { this };
    impl->unstageAction->setObjectName(QStringLiteral("vcsDiffUnstage"));
    impl->unstageAction->setIcon(SuIcons::icon(SuIconNames::Remove));
    QObject::connect(impl->unstageAction, &QAction::triggered, this, [this]()
    {
        impl->requestOperation(SuVcsOperationKind::Unstage);
    });
    toolbar->addAction(impl->unstageAction);

    impl->stageHunkAction = new QAction { this };
    impl->stageHunkAction->setObjectName(QStringLiteral("vcsDiffStageHunk"));
    impl->stageHunkAction->setIcon(SuIcons::icon(SuIconNames::Add));
    impl->stageHunkAction->setVisible(false);
    QObject::connect(impl->stageHunkAction, &QAction::triggered, this, [this]()
    {
        impl->requestHunk(SuVcsHunkOperation::Stage);
    });
    toolbar->addAction(impl->stageHunkAction);

    impl->unstageHunkAction = new QAction { this };
    impl->unstageHunkAction->setObjectName(QStringLiteral("vcsDiffUnstageHunk"));
    impl->unstageHunkAction->setIcon(SuIcons::icon(SuIconNames::Remove));
    impl->unstageHunkAction->setVisible(false);
    QObject::connect(impl->unstageHunkAction, &QAction::triggered, this, [this]()
    {
        impl->requestHunk(SuVcsHunkOperation::Unstage);
    });
    toolbar->addAction(impl->unstageHunkAction);

    impl->acceptOursAction = new QAction { this };
    impl->acceptOursAction->setObjectName(QStringLiteral("vcsDiffAcceptOurs"));
    impl->acceptOursAction->setIcon(SuIcons::icon(SuIconNames::ArrowLeft));
    impl->acceptOursAction->setVisible(false);
    QObject::connect(impl->acceptOursAction, &QAction::triggered, this, [this]()
    {
        impl->requestResolution(SuVcsConflictResolution::Ours);
    });
    toolbar->addAction(impl->acceptOursAction);

    impl->acceptTheirsAction = new QAction { this };
    impl->acceptTheirsAction->setObjectName(QStringLiteral("vcsDiffAcceptTheirs"));
    impl->acceptTheirsAction->setIcon(SuIcons::icon(SuIconNames::ArrowRight));
    impl->acceptTheirsAction->setVisible(false);
    QObject::connect(impl->acceptTheirsAction, &QAction::triggered, this, [this]()
    {
        impl->requestResolution(SuVcsConflictResolution::Theirs);
    });
    toolbar->addAction(impl->acceptTheirsAction);

    impl->markResolvedAction = new QAction { this };
    impl->markResolvedAction->setObjectName(QStringLiteral("vcsDiffMarkResolved"));
    impl->markResolvedAction->setIcon(SuIcons::icon(SuIconNames::Check));
    impl->markResolvedAction->setVisible(false);
    QObject::connect(impl->markResolvedAction, &QAction::triggered, this, [this]()
    {
        impl->requestResolution(SuVcsConflictResolution::MarkResolved);
    });
    toolbar->addAction(impl->markResolvedAction);

    impl->openFileAction = new QAction { this };
    impl->openFileAction->setObjectName(QStringLiteral("vcsDiffOpenFile"));
    impl->openFileAction->setIcon(SuIcons::icon(SuIconNames::FileCode));
    QObject::connect(impl->openFileAction, &QAction::triggered, this, [this]()
    {
        impl->openFile();
    });
    toolbar->addAction(impl->openFileAction);

    impl->updateActions();
}

void SuVcsDiffView::extendContextMenu(QMenu* menu)
{
    if (!menu || !impl->stageAction)
    {
        return;
    }
    menu->addSeparator();
    menu->addAction(impl->openFileAction);
    menu->addAction(impl->stageAction);
    menu->addAction(impl->unstageAction);
    menu->addAction(impl->stageHunkAction);
    menu->addAction(impl->unstageHunkAction);
    menu->addAction(impl->acceptOursAction);
    menu->addAction(impl->acceptTheirsAction);
    menu->addAction(impl->markResolvedAction);
}

void SuVcsDiffView::updateScenarioState()
{
    impl->updateActions();
}

void SuVcsDiffView::retranslateUi()
{
    SuDiffView::retranslateUi();

    if (impl->stageAction)
    {
        impl->stageAction->setText(tr("Stage File"));
        impl->stageAction->setToolTip(tr("Stage the whole file"));
        impl->stageAction->setStatusTip(tr("Add both versions of the file to the staging area"));
    }
    if (impl->unstageAction)
    {
        impl->unstageAction->setText(tr("Unstage File"));
        impl->unstageAction->setToolTip(tr("Unstage the whole file"));
        impl->unstageAction->setStatusTip(tr("Remove the file from the staging area"));
    }
    if (impl->stageHunkAction)
    {
        impl->stageHunkAction->setText(tr("Stage Hunk"));
        impl->stageHunkAction->setToolTip(tr("Stage the hunk at the cursor"));
        impl->stageHunkAction->setStatusTip(
            tr("Click a change to select its hunk (or press F7 / Shift+F7), then apply it to the index"));
    }
    if (impl->unstageHunkAction)
    {
        impl->unstageHunkAction->setText(tr("Unstage Hunk"));
        impl->unstageHunkAction->setToolTip(tr("Unstage the hunk at the cursor"));
        impl->unstageHunkAction->setStatusTip(
            tr("Click a change to select its hunk (or press F7 / Shift+F7), then remove it from the index"));
    }
    if (impl->acceptOursAction)
    {
        impl->acceptOursAction->setText(tr("Accept Ours"));
        impl->acceptOursAction->setToolTip(tr("Take our side of the conflict and stage it"));
        impl->acceptOursAction->setStatusTip(tr("Replace the working-tree file with index stage 2"));
    }
    if (impl->acceptTheirsAction)
    {
        impl->acceptTheirsAction->setText(tr("Accept Theirs"));
        impl->acceptTheirsAction->setToolTip(tr("Take their side of the conflict and stage it"));
        impl->acceptTheirsAction->setStatusTip(tr("Replace the working-tree file with index stage 3"));
    }
    if (impl->markResolvedAction)
    {
        impl->markResolvedAction->setText(tr("Mark Resolved"));
        impl->markResolvedAction->setToolTip(tr("Stage the edited file and mark the conflict resolved"));
        impl->markResolvedAction->setStatusTip(tr("Stage the current working-tree content as the resolution"));
    }
    if (impl->openFileAction)
    {
        impl->openFileAction->setText(tr("Open File"));
        impl->openFileAction->setToolTip(tr("Open the working-tree file"));
        impl->openFileAction->setStatusTip(tr("Open the file in the editor"));
    }
    impl->updateLabels();
}

QT_END_NAMESPACE
