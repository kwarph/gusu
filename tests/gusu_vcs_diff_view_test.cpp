// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuVcsDiffView with a fake VCS service: requests and revisions, labels, the async pairing and
// stale-answer handling, scenario messages, and the stage/unstage/open-file actions.

#include "SuDiffModel.h"
#include "SuEditorTheme.h"
#include "SuPlainTextViewer.h"
#include "SuPlainTextViewer.h"
#include "SuVcsDiffView.h"
#include "SuVcsService.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLabel>
#include <QString>
#include <QTextBlock>
#include <QTextLayout>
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
    struct OperationCall
    {
        QString root;
        QStringList paths;
    };

    struct ResolutionCall
    {
        QString root;
        QStringList paths;
        SuVcsConflictResolution resolution { SuVcsConflictResolution::MarkResolved };
    };
    
    QString serviceName() const override
    {
        return QString { "FakeVcsService" };
    }

    QList<SuVcsRepository> repositories() const override
    {
        return {};
    }

    QList<SuVcsRepositoryStatus> repositoryStatuses() const override
    {
        return {};
    }

    bool statusForPath(const QString& absolutePath,
                       SuVcsFileStatus* status,
                       QString* repositoryRoot = nullptr) const override
    {
        const auto it = statuses.constFind(QDir::cleanPath(absolutePath));
        if (it == statuses.constEnd())
        {
            return false;
        }
        if (status)
        {
            *status = it.value();
        }
        if (repositoryRoot)
        {
            *repositoryRoot = root;
        }
        return true;
    }

    QString lastError() const override
    {
        return {};
    }

    void requestDiscovery() override
    {
    }

    void requestRefresh(const QString&) override
    {
    }

    void requestRefreshAll() override
    {
    }

    quint64 requestFileContent(const SuVcsContentRequest& request) override
    {
        requests.append(request);
        requestIds.append(++counter);
        return requestIds.last();
    }

    quint64 requestStage(const QString& repositoryRoot, const QStringList& paths) override
    {
        stages.append({ repositoryRoot, paths });
        lastOperationId = ++counter;
        return lastOperationId;
    }

    quint64 requestUnstage(const QString& repositoryRoot, const QStringList& paths) override
    {
        unstages.append({ repositoryRoot, paths });
        lastOperationId = ++counter;
        return lastOperationId;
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

    quint64 requestApplyHunk(const SuVcsHunkRequest& request) override
    {
        hunkRequests.append(request);
        lastHunkId = ++counter;
        return lastHunkId;
    }

    quint64 requestResolveConflicts(const QString& repositoryRoot,
                                    const QStringList& paths,
                                    SuVcsConflictResolution resolution) override
    {
        resolutions.append({ repositoryRoot, paths, resolution });
        lastResolutionId = ++counter;
        return lastResolutionId;
    }

    void setStatus(const QString& path, SuVcsChangeKind staged, SuVcsChangeKind unstaged, bool conflict = false)
    {
        SuVcsFileStatus status;
        status.path = path;
        status.staged = staged;
        status.unstaged = unstaged;
        status.conflict = conflict;
        statuses.insert(QDir::cleanPath(path), status);
    }

    void deliver(const SuVcsFileContent& content)
    {
        emit fileContentReady(content);
    }

    void finishHunk(bool success, const QString& error = {})
    {
        SuVcsHunkResult result;
        result.id = lastHunkId;
        result.root = hunkRequests.isEmpty() ? QString {} : hunkRequests.last().root;
        result.path = hunkRequests.isEmpty() ? QString {} : hunkRequests.last().path;
        result.operation = hunkRequests.isEmpty() ? SuVcsHunkOperation::Stage : hunkRequests.last().operation;
        result.success = success;
        result.error = error;
        emit hunkFinished(result);
    }

    void finishResolution(bool success, const QString& error = {})
    {
        SuVcsResolutionResult result;
        result.id = lastResolutionId;
        result.root = root;
        result.paths = resolutions.isEmpty() ? QStringList {} : resolutions.last().paths;
        result.resolution =
            resolutions.isEmpty() ? SuVcsConflictResolution::MarkResolved : resolutions.last().resolution;
        result.success = success;
        result.error = error;
        emit resolutionFinished(result);
    }

    void finishOperation(bool success, const QString& error = {})
    {
        SuVcsOperationResult result;
        result.id = lastOperationId;
        result.root = root;
        result.success = success;
        result.error = error;
        emit operationFinished(result);
    }

    SuVcsFileContent
    content(quint64 id, const QString& path, SuVcsRevision revision, const QString& text, bool exists = true)
    {
        SuVcsFileContent value;
        value.id = id;
        value.root = root;
        value.path = path;
        value.revision = revision;
        value.exists = exists;
        value.text = text;
        return value;
    }

    /// The ids of the two requests the last setTarget() issued.
    QList<quint64> lastRequestIds() const
    {
        if (requestIds.size() < 2)
        {
            return {};
        }
        return { requestIds.at(requestIds.size() - 2), requestIds.last() };
    }

    QString root;
    QHash<QString, SuVcsFileStatus> statuses;
    QList<SuVcsContentRequest> requests;
    QList<quint64> requestIds;
    QList<OperationCall> stages;
    QList<OperationCall> unstages;
    QList<ResolutionCall> resolutions;
    QList<SuVcsHunkRequest> hunkRequests;
    quint64 counter { 0 };
    quint64 lastOperationId { 0 };
    quint64 lastResolutionId { 0 };
    quint64 lastHunkId { 0 };
};

QString labelText(SuVcsDiffView& view, const char* name)
{
    auto* label = view.findChild<QLabel*>(QString::fromLatin1(name));
    return label ? label->text() : QString {};
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-diff-view-test"));

    QTemporaryDir repositoryDirectory;
    if (!repositoryDirectory.isValid())
    {
        QTextStream { stderr } << "FAIL: no temporary directory\n";
        return 1;
    }
    const QString root = QDir::cleanPath(repositoryDirectory.path());
    const QString filePath = QDir { root }.filePath(QStringLiteral("src/main.cpp"));
    check(QDir { root }.mkpath(QStringLiteral("src")), QStringLiteral("the source directory is created"));
    QFile file { filePath };
    check(file.open(QIODevice::WriteOnly | QIODevice::Truncate), QStringLiteral("the working-tree file is created"));
    file.write("two\n");
    file.close();

    FakeVcsService service;
    service.root = root;
    service.setStatus(filePath, SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified);

    SuVcsDiffView view;
    view.setService(&service);

    int highlightCalls = 0;
    QStringList highlightedPaths;
    view.setHighlightFunction([&](const QString& path, const QString& text)
    {
        ++highlightCalls;
        highlightedPaths.append(path);
        if (path == filePath && !text.isEmpty())
        {
            return SuTextHighlightSpans { SuTextHighlightSpan { 0, 3, SuHighlightRole::Keyword } };
        }
        return SuTextHighlightSpans {};
    });
    check(view.service() == &service, QStringLiteral("the view borrows the injected service"));
    check(view.stageAction() != nullptr && view.unstageAction() != nullptr && view.openFileAction() != nullptr,
          QStringLiteral("the scenario actions are installed"));
    check(!view.stageAction()->isEnabled() && !view.unstageAction()->isEnabled(),
          QStringLiteral("the actions start disabled without a target"));

    // --- The unstaged target (Index vs WorkTree) --------------------------------------------
    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    check(view.repositoryRoot() == root, QStringLiteral("the target root is stored"));
    check(view.isLoading(), QStringLiteral("the view waits for both answers"));
    check(service.requests.size() == 2, QStringLiteral("two content requests are issued"));
    if (service.requests.size() == 2)
    {
        check(service.requests.at(0).revision == SuVcsRevision::Index &&
                  service.requests.at(1).revision == SuVcsRevision::WorkTree,
              QStringLiteral("the unstaged target reads the index and the working tree"));
        check(service.requests.at(0).root == root && service.requests.at(0).path == filePath,
              QStringLiteral("the request carries the repository root and the absolute path"));
    }
    check(labelText(view, "diffLeftLabel").contains(QStringLiteral("Index")) &&
              labelText(view, "diffLeftLabel").contains(QStringLiteral("main.cpp")),
          QStringLiteral("the left side is labelled by revision and file; got: %1")
              .arg(labelText(view, "diffLeftLabel")));
    check(labelText(view, "diffRightLabel").contains(QStringLiteral("Working Tree")),
          QStringLiteral("the right side names the working tree; got: %1").arg(labelText(view, "diffRightLabel")));
    check(view.suggestedTitle() == QStringLiteral("main.cpp (Unstaged)"),
          QStringLiteral("the title describes the comparison; got: %1").arg(view.suggestedTitle()));

    QList<quint64> ids = service.lastRequestIds();
    check(ids.size() == 2, QStringLiteral("the request ids are recorded"));
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Index, "one\n"));
    check(view.isLoading(), QStringLiteral("one answer is not enough"));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "two\n"));
    check(!view.isLoading(), QStringLiteral("the second answer completes the read"));
    check(view.model() && view.model()->leftText() == QStringLiteral("one\n") &&
              view.model()->rightText() == QStringLiteral("two\n"),
          QStringLiteral("the model receives both sides"));
    check(view.model() && !view.model()->hunks().isEmpty(), QStringLiteral("the two sides produce a hunk"));
    check(view.messageText().isEmpty(), QStringLiteral("a successful read clears the scenario message"));
    check(highlightCalls == 2 && highlightedPaths.size() == 2,
          QStringLiteral("the highlight function is asked once per side"));
    auto* leftPane = view.findChild<SuPlainTextViewer*>(QStringLiteral("diffLeftPane"));
    auto* rightPane = view.findChild<SuPlainTextViewer*>(QStringLiteral("diffRightPane"));
    const SuEditorTheme theme = SuEditorTheme::fromPalette(leftPane ? leftPane->palette() : view.palette());
    const auto hasKeywordFormat = [&theme](SuPlainTextViewer* pane)
    {
        if (!pane)
        {
            return false;
        }
        const QTextBlock block = pane->document()->findBlockByNumber(0);
        if (!block.isValid() || !block.layout())
        {
            return false;
        }
        for (const QTextLayout::FormatRange& range : block.layout()->formats())
        {
            if (range.start == 0 && range.length == 3 &&
                range.format.foreground().color() == theme.color(SuHighlightRole::Keyword))
            {
                return true;
            }
        }
        return false;
    };
    check(hasKeywordFormat(leftPane) && hasKeywordFormat(rightPane),
          QStringLiteral("the VCS diff colours both panes through the provider"));
    check(view.stageAction()->isEnabled(), QStringLiteral("Stage is available for an unstaged change"));
    check(!view.unstageAction()->isEnabled(), QStringLiteral("Unstage is not available for an unstaged change"));
    check(view.openFileAction()->isEnabled(), QStringLiteral("Open File is available for an existing file"));

    const QStringList expectedPaths { filePath };
    const int requestsBeforeStage = service.requests.size();
    view.stageAction()->trigger();
    check(service.stages.size() == 1 && service.stages.first().root == root &&
              service.stages.first().paths == expectedPaths,
          QStringLiteral("Stage asks the service for the whole file"));
    check(!view.stageAction()->isEnabled(), QStringLiteral("Stage is disabled while the operation runs"));
    service.finishOperation(true);
    check(service.requests.size() == requestsBeforeStage + 2,
          QStringLiteral("the finished operation re-reads both sides"));
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Index, "two\n"));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "two\n"));
    check(view.model() && view.model()->leftText() == QStringLiteral("two\n"),
          QStringLiteral("the re-read content replaces the stale comparison"));

    // Refresh re-reads through the same path.
    const int requestsBeforeRefresh = service.requests.size();
    view.refresh();
    check(service.requests.size() == requestsBeforeRefresh + 2, QStringLiteral("Refresh re-requests both sides"));
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Index, "refreshed\n"));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "refreshed too\n"));
    check(view.model() && view.model()->rightText() == QStringLiteral("refreshed too\n"),
          QStringLiteral("Refresh replaces the comparison"));

    // --- Scenario messages ----------------------------------------------------------------
    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    ids = service.lastRequestIds();
    SuVcsFileContent failed = service.content(ids.at(0), filePath, SuVcsRevision::Index, {}, false);
    failed.error = QStringLiteral("git exploded");
    service.deliver(failed);
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "two\n"));
    check(view.messageText().contains(QStringLiteral("git exploded")),
          QStringLiteral("a read error becomes the scenario message; got: %1").arg(view.messageText()));
    check(view.model() && view.model()->leftText().isEmpty(), QStringLiteral("a failed read shows no text"));

    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    ids = service.lastRequestIds();
    SuVcsFileContent binary = service.content(ids.at(0), filePath, SuVcsRevision::Index, {}, false);
    binary.binary = true;
    service.deliver(binary);
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "two\n"));
    check(view.messageText().contains(QStringLiteral("Binary")),
          QStringLiteral("a binary side becomes the scenario message; got: %1").arg(view.messageText()));

    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    ids = service.lastRequestIds();
    SuVcsFileContent tooLarge = service.content(ids.at(0), filePath, SuVcsRevision::Index, {}, false);
    tooLarge.tooLarge = true;
    service.deliver(tooLarge);
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "two\n"));
    check(view.messageText().contains(QStringLiteral("too large")),
          QStringLiteral("an oversized side becomes the scenario message; got: %1").arg(view.messageText()));

    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Index, {}, false));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, {}, false));
    check(view.messageText().contains(QStringLiteral("neither version")),
          QStringLiteral("two missing sides become the scenario message; got: %1").arg(view.messageText()));

    // A later good read clears the message and returns to the panes.
    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Index, "one\n"));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "two\n"));
    check(view.messageText().isEmpty(), QStringLiteral("a later good read clears the message"));
    check(view.model() && !view.model()->hunks().isEmpty(), QStringLiteral("the panes show the comparison again"));

    // --- Stale answers ----------------------------------------------------------------------
    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    const QList<quint64> staleIds = service.lastRequestIds();
    view.setTarget(root, { filePath, SuVcsRevision::Head }, { filePath, SuVcsRevision::Index });
    const QList<quint64> freshIds = service.lastRequestIds();
    service.deliver(service.content(staleIds.at(0), filePath, SuVcsRevision::Index, "stale left\n"));
    service.deliver(service.content(staleIds.at(1), filePath, SuVcsRevision::WorkTree, "stale right\n"));
    check(view.isLoading(), QStringLiteral("stale answers do not complete the current read"));
    check(view.model() && view.model()->leftText() != QStringLiteral("stale left\n"),
          QStringLiteral("stale answers do not reach the model"));
    service.deliver(service.content(freshIds.at(0), filePath, SuVcsRevision::Head, "head\n"));
    service.deliver(service.content(freshIds.at(1), filePath, SuVcsRevision::Index, "index\n"));
    check(!view.isLoading() && view.model()->leftText() == QStringLiteral("head\n") &&
              view.model()->rightText() == QStringLiteral("index\n"),
          QStringLiteral("the answers of the current target win"));

    // --- The staged target (HEAD vs Index) --------------------------------------------------
    service.setStatus(filePath, SuVcsChangeKind::Modified, SuVcsChangeKind::Untouched);
    view.setTarget(root, { filePath, SuVcsRevision::Head }, { filePath, SuVcsRevision::Index });
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Head, "base\n"));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::Index, "staged\n"));
    check(view.suggestedTitle() == QStringLiteral("main.cpp (Staged)"),
          QStringLiteral("the staged target names the staged comparison; got: %1").arg(view.suggestedTitle()));
    check(view.unstageAction()->isEnabled(), QStringLiteral("Unstage is available for a staged change"));
    check(!view.stageAction()->isEnabled(), QStringLiteral("Stage is not available for a staged comparison"));
    view.unstageAction()->trigger();
    check(service.unstages.size() == 1 && service.unstages.first().paths == expectedPaths,
          QStringLiteral("Unstage asks the service for the whole file"));
    service.finishOperation(true);

    // A conflicted file compares the two merge sides (index stages 2 and 3).
    service.setStatus(filePath, SuVcsChangeKind::Unmerged, SuVcsChangeKind::Unmerged, true);
    view.setTarget(root, { filePath, SuVcsRevision::Ours }, { filePath, SuVcsRevision::Theirs });
    ids = service.lastRequestIds();
    check(service.requests.at(service.requests.size() - 2).revision == SuVcsRevision::Ours &&
              service.requests.last().revision == SuVcsRevision::Theirs,
          QStringLiteral("the conflict target reads the ours and theirs stages"));
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Ours, "ours\n"));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::Theirs, "theirs\n"));
    check(labelText(view, "diffLeftLabel").contains(QStringLiteral("Ours")) &&
              labelText(view, "diffRightLabel").contains(QStringLiteral("Theirs")),
          QStringLiteral("the conflict sides are labelled by merge stage"));
    check(view.suggestedTitle() == QStringLiteral("main.cpp (Conflict)"),
          QStringLiteral("the conflict comparison names the tab; got: %1").arg(view.suggestedTitle()));
    check(!view.stageAction()->isEnabled() && !view.unstageAction()->isEnabled(),
          QStringLiteral("a conflict comparison offers neither stage nor unstage"));
    check(view.openFileAction()->isEnabled(), QStringLiteral("the conflicted file can still be opened"));

    // The comparison settles the conflict through the resolution requests.
    auto* acceptOurs = view.acceptOursAction();
    auto* acceptTheirs = view.acceptTheirsAction();
    auto* markResolved = view.markResolvedAction();
    check(acceptOurs && acceptTheirs && markResolved && acceptOurs->isVisible() && acceptTheirs->isVisible() &&
              markResolved->isVisible() && acceptOurs->isEnabled() && acceptTheirs->isEnabled() &&
              markResolved->isEnabled(),
          QStringLiteral("a conflict comparison offers the three resolutions"));
    if (acceptTheirs)
    {
        acceptTheirs->trigger();
    }
    check(service.resolutions.size() == 1 && QDir::cleanPath(service.resolutions.last().root) == root &&
              service.resolutions.last().paths == QStringList { filePath } &&
              service.resolutions.last().resolution == SuVcsConflictResolution::Theirs,
          QStringLiteral("Accept Theirs asks the service for the theirs resolution"));
    check(acceptOurs && !acceptOurs->isEnabled() && markResolved && !markResolved->isEnabled(),
          QStringLiteral("the resolution actions are disabled while the request runs"));
    service.finishResolution(true);
    check(view.messageText() == QStringLiteral("The conflict has been resolved."),
          QStringLiteral("a successful resolution replaces the comparison with a confirmation"));
    check(acceptTheirs && !acceptTheirs->isEnabled() && markResolved && !markResolved->isEnabled(),
          QStringLiteral("the resolution actions stay disabled afterwards"));

    // A failed operation keeps the comparison and re-enables the action.
    service.setStatus(filePath, SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified);
    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Index, "a\n"));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "b\n"));
    view.stageAction()->trigger();
    service.finishOperation(false, QStringLiteral("index is locked"));
    check(view.stageAction()->isEnabled(), QStringLiteral("a failed operation re-enables Stage"));

    // A conflict status disables both operations.
    service.setStatus(filePath, SuVcsChangeKind::Unmerged, SuVcsChangeKind::Unmerged, true);
    view.setTarget(root, { filePath, SuVcsRevision::Index }, { filePath, SuVcsRevision::WorkTree });
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), filePath, SuVcsRevision::Index, "a\n"));
    service.deliver(service.content(ids.at(1), filePath, SuVcsRevision::WorkTree, "b\n"));
    check(!view.stageAction()->isEnabled() && !view.unstageAction()->isEnabled(),
          QStringLiteral("a conflicted file offers neither stage nor unstage"));
    check(!view.acceptOursAction()->isVisible() && !view.markResolvedAction()->isVisible(),
          QStringLiteral("a non-conflict comparison hides the resolution actions"));

    // --- Hunk staging ----------------------------------------------------------------------
    const QString hunkPath = QDir { root }.filePath(QStringLiteral("src/hunks.cpp"));
    service.setStatus(hunkPath, SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified);
    const QString hunkLeft = QStringLiteral("line1\nline2\nline3\nline4\nline5\nline6\nline7\nline8\nline9\nline10\n");
    const QString hunkRight = QStringLiteral("LINE1\nline2\nline3\nline4\nline5\nline6\nline7\nline8\nLINE9\nline10\n");
    view.setTarget(root, { hunkPath, SuVcsRevision::Index }, { hunkPath, SuVcsRevision::WorkTree });
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), hunkPath, SuVcsRevision::Index, hunkLeft));
    service.deliver(service.content(ids.at(1), hunkPath, SuVcsRevision::WorkTree, hunkRight));
    check(view.currentHunk() == -1 && view.stageHunkAction() && !view.stageHunkAction()->isEnabled() &&
              !view.unstageHunkAction()->isVisible(),
          QStringLiteral("a hunk action needs an explicitly selected hunk"));
    auto* hunkRightPane = view.findChild<SuPlainTextViewer*>(QStringLiteral("diffRightPane"));
    check(hunkRightPane != nullptr, QStringLiteral("the right pane is available"));
    if (hunkRightPane)
    {
        QTextCursor cursor = hunkRightPane->textCursor();
        cursor.setPosition(0);
        hunkRightPane->setTextCursor(cursor);
    }
    QCoreApplication::processEvents();
    check(view.currentHunk() == 0 && view.stageHunkAction()->isVisible() && view.stageHunkAction()->isEnabled(),
          QStringLiteral("a caret in a change selects the first hunk and enables Stage Hunk"));
    if (view.stageHunkAction())
    {
        view.stageHunkAction()->trigger();
    }
    check(service.hunkRequests.size() == 1 && service.hunkRequests.last().operation == SuVcsHunkOperation::Stage &&
              QDir::cleanPath(service.hunkRequests.last().path) == hunkPath && service.hunkRequests.last().root == root,
          QStringLiteral("Stage Hunk asks the service for the index"));
    const QString hunkPatch =
        QString::fromUtf8(service.hunkRequests.isEmpty() ? QByteArray {} : service.hunkRequests.last().patch);
    check(hunkPatch.contains(QStringLiteral("--- a/src/hunks.cpp\n+++ b/src/hunks.cpp\n@@ -1,4 +1,4 @@")) &&
              hunkPatch.contains(QStringLiteral("-line1\n+LINE1\n line2\n line3\n line4\n")),
          QStringLiteral("the hunk patch is a complete unified diff; got: %1").arg(hunkPatch));
    check(!view.stageHunkAction()->isEnabled(), QStringLiteral("Stage Hunk is disabled while it runs"));
    service.finishHunk(true);
    ids = service.lastRequestIds();
    const QString hunkAfterStage =
        QStringLiteral("LINE1\nline2\nline3\nline4\nline5\nline6\nline7\nline8\nline9\nline10\n");
    service.deliver(service.content(ids.at(0), hunkPath, SuVcsRevision::Index, hunkAfterStage));
    service.deliver(service.content(ids.at(1), hunkPath, SuVcsRevision::WorkTree, hunkRight));
    check(view.currentHunk() == -1 && !view.stageHunkAction()->isEnabled(),
          QStringLiteral("after the re-read no hunk is selected again"));
    view.nextHunk();
    check(view.currentHunk() == 0, QStringLiteral("the remaining hunk is selectable"));
    if (view.stageHunkAction())
    {
        view.stageHunkAction()->trigger();
    }
    check(service.hunkRequests.size() == 2 &&
              QString::fromUtf8(service.hunkRequests.last().patch).contains(QStringLiteral("@@ -6,5 +6,5 @@")),
          QStringLiteral("the second hunk uses its own line range"));
    service.finishHunk(true);

    // The staged comparison offers the reverse operation.
    view.setTarget(root, { hunkPath, SuVcsRevision::Head }, { hunkPath, SuVcsRevision::Index });
    ids = service.lastRequestIds();
    service.deliver(service.content(ids.at(0), hunkPath, SuVcsRevision::Head, hunkLeft));
    service.deliver(service.content(ids.at(1), hunkPath, SuVcsRevision::Index, hunkRight));
    check(!view.stageHunkAction()->isVisible() && view.unstageHunkAction()->isVisible(),
          QStringLiteral("a staged comparison offers Unstage Hunk instead"));
    view.nextHunk();
    check(view.unstageHunkAction()->isEnabled(), QStringLiteral("Unstage Hunk is enabled for a selected hunk"));
    if (view.unstageHunkAction())
    {
        view.unstageHunkAction()->trigger();
    }
    check(service.hunkRequests.size() == 3 && service.hunkRequests.last().operation == SuVcsHunkOperation::Unstage,
          QStringLiteral("Unstage Hunk reverses the patch"));
    service.finishHunk(true);

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
