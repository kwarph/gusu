// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuVcsHistoryView with a fake VCS service: the commit table, refs data, the commit-details
// tooltip and copy action, the commit-files request, the inline diff sides (commit/empty),
// stale answers, refresh and the empty/error states.

#include "SuDiffModel.h"
#include "SuVcsDiffView.h"
#include "SuVcsHistoryView.h"
#include "SuVcsCommitFilesModel.h"
#include "SuVcsHistoryModel.h"

#include <QcwTableProxyModel.h>
#include <QcwTableView.h>
#include <QcwTreeProxyModel.h>
#include <QcwTreeView.h>
#include "SuVcsService.h"
#include "SuVcsStatusColors.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QMenu>
#include <QFile>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QTreeView>
#include <QToolBar>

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

SuVcsCommitEntry makeEntry(
    const QString& id, const QString& subject, const QString& body, const QStringList& parents, const QStringList& refs)
{
    SuVcsCommitEntry entry;
    entry.id = id;
    entry.shortId = id.left(7);
    entry.author = QStringLiteral("Ada Author");
    entry.authorEmail = QStringLiteral("ada@example.com");
    entry.authorDate = QDateTime::fromString(QStringLiteral("2026-01-02T03:04:05Z"), Qt::ISODate);
    entry.committer = QStringLiteral("Cory Committer");
    entry.committerEmail = QStringLiteral("cory@example.com");
    entry.committerDate = QDateTime::fromString(QStringLiteral("2026-01-03T04:05:06Z"), Qt::ISODate);
    entry.parents = parents;
    entry.refs = refs;
    entry.subject = subject;
    entry.body = body;
    return entry;
}

class FakeVcsService : public SuVcsService
{
public:
    struct LogCall
    {
        SuVcsLogRequest request;
        quint64 id { 0 };
    };

    struct FilesCall
    {
        SuVcsCommitFilesRequest request;
        quint64 id { 0 };
    };

    struct ContentCall
    {
        SuVcsContentRequest request;
        quint64 id { 0 };
    };

    QList<LogCall> logCalls;
    QList<FilesCall> filesCalls;
    QList<ContentCall> contentCalls;
    QList<SuVcsRepository> knownRepositories;

    QString serviceName() const override
    {
        return QString { "FakeVcsService" };
    }

    void setKnownRepository(const QString& repositoryRoot)
    {
        SuVcsRepository repository;
        repository.root = repositoryRoot;
        repository.name = QFileInfo { repositoryRoot }.fileName();
        knownRepositories = { repository };
    }

    QList<SuVcsRepository> repositories() const override
    {
        return knownRepositories;
    }

    QList<SuVcsRepositoryStatus> repositoryStatuses() const override
    {
        return {};
    }

    bool statusForPath(const QString&, SuVcsFileStatus*, QString* = nullptr) const override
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

    void requestRefresh(const QString&) override
    {
    }

    void requestRefreshAll() override
    {
    }

    quint64 requestFileContent(const SuVcsContentRequest& request) override
    {
        const quint64 id = ++counter;
        contentCalls.append({ request, id });
        return id;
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

    quint64 requestCommit(const SuVcsCommitRequest&) override
    {
        return 0;
    }

    quint64 requestApplyHunk(const SuVcsHunkRequest&) override
    {
        return 0;
    }

    quint64 requestLog(const SuVcsLogRequest& request) override
    {
        const quint64 id = ++counter;
        logCalls.append({ request, id });
        return id;
    }

    quint64 requestCommitFiles(const SuVcsCommitFilesRequest& request) override
    {
        const quint64 id = ++counter;
        filesCalls.append({ request, id });
        return id;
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

    quint64 requestResolveConflicts(const QString&, const QStringList&, SuVcsConflictResolution) override
    {
        return 0;
    }

    void answerLog(int call,
                   const QList<SuVcsCommitEntry>& entries,
                   bool hasMore = false,
                   bool success = true,
                   const QString& error = {})
    {
        const LogCall record = logCalls.at(call);
        SuVcsLogResult result;
        result.id = record.id;
        result.root = record.request.root;
        result.path = record.request.path;
        result.offset = record.request.offset;
        result.entries = entries;
        result.hasMore = hasMore;
        result.success = success;
        result.error = error;
        emit logReady(result);
    }

    void answerFiles(int call, const QList<SuVcsCommitFile>& files, const QString& baseId, bool success = true)
    {
        const FilesCall record = filesCalls.at(call);
        SuVcsCommitFilesResult result;
        result.id = record.id;
        result.root = record.request.root;
        result.commitId = record.request.commitId;
        result.baseId = baseId;
        result.files = files;
        result.success = success;
        emit commitFilesReady(result);
    }

    void answerContent(int call, const QString& text, bool exists = true)
    {
        const ContentCall record = contentCalls.at(call);
        SuVcsFileContent content;
        content.id = record.id;
        content.root = record.request.root;
        content.path = record.request.path;
        content.revision = record.request.revision;
        content.revisionId = record.request.revisionId;
        content.exists = exists;
        content.text = text;
        emit fileContentReady(content);
    }

private:
    quint64 counter { 0 };
};

/// A view with the model pair its creator normally supplies. Members are declared in
/// construction order so the view dies before the models it borrows.
struct HistoryViewFixture
{
    SuVcsHistoryModel commits;
    SuVcsCommitFilesModel files;
    QcwTableProxyModel commitsProxy { &commits };
    QcwTreeProxyModel filesProxy;
    SuVcsHistoryView view;

    HistoryViewFixture()
    {
        view.setFilesModel(&files, &filesProxy);
        view.setupUi(&commits, &commitsProxy, false, false);
    }
};

QLabel* historyHeader(const SuVcsHistoryView& view)
{
    return view.findChild<QLabel*>(QStringLiteral("historyHeader"));
}

QLabel* historyStatus(const SuVcsHistoryView& view)
{
    return view.findChild<QLabel*>(QStringLiteral("historyStatus"));
}

QString historyStatusText(const SuVcsHistoryView& view)
{
    QLabel* label = historyStatus(view);
    return label ? label->text() : QString {};
}

QLabel* historyFilesLabel(const SuVcsHistoryView& view)
{
    return view.findChild<QLabel*>(QStringLiteral("historyFilesLabel"));
}

QcwTreeView* historyFileList(const SuVcsHistoryView& view)
{
    return view.findChild<QcwTreeView*>(QStringLiteral("historyFiles"));
}

SuVcsDiffView* historyDiff(const SuVcsHistoryView& view)
{
    return view.findChild<SuVcsDiffView*>(QStringLiteral("historyDiff"));
}

QAction* historyAction(const SuVcsHistoryView& view, const char* name)
{
    return view.findChild<QAction*>(QLatin1String(name));
}

QString historySelectedCommitId(const SuVcsHistoryView& view,
                                const SuVcsHistoryModel& model,
                                const QcwTableProxyModel& proxy)
{
    const QModelIndex current = view.internalView()->currentIndex();
    if (!current.isValid())
    {
        return {};
    }
    const QModelIndex source = proxy.mapToSource(current);
    const SuVcsCommitEntry* entry = model.entryAt(source.row());
    return entry ? entry->id : QString {};
}

int commitRowCount(const SuVcsHistoryView& view)
{
    QAbstractItemModel* model = view.internalView() ? view.internalView()->model() : nullptr;
    return model ? model->rowCount() : 0;
}

QVariant commitData(const SuVcsHistoryView& view, int row, int column, int role = Qt::DisplayRole)
{
    QAbstractItemModel* model = view.internalView() ? view.internalView()->model() : nullptr;
    return model ? model->index(row, column).data(role) : QVariant {};
}

QString commitText(const SuVcsHistoryView& view, int row, int column)
{
    return commitData(view, row, column).toString();
}

void selectCommitRow(SuVcsHistoryView& view, int row)
{
    QAbstractItemModel* model = view.internalView() ? view.internalView()->model() : nullptr;
    if (model)
    {
        view.internalView()->setCurrentIndex(model->index(row, 0));
    }
}

int fileRowCount(const SuVcsHistoryView& view)
{
    QAbstractItemModel* model = historyFileList(view) ? historyFileList(view)->model() : nullptr;
    return model ? model->rowCount() : 0;
}

QString fileText(const SuVcsHistoryView& view, int row, int column)
{
    QAbstractItemModel* model = historyFileList(view) ? historyFileList(view)->model() : nullptr;
    return model ? model->index(row, column).data().toString() : QString {};
}

void selectFileRow(SuVcsHistoryView& view, int row)
{
    QcwTreeView* list = historyFileList(view);
    if (list && list->model())
    {
        list->setCurrentIndex(list->model()->index(row, 0));
    }
}


} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-history-view-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("gusu.dev"));

    const QString root = QStringLiteral("/tmp/history-repo");
    const QString path = root + QStringLiteral("/src/main.cpp");

    FakeVcsService service;
    HistoryViewFixture fixture;
    SuVcsHistoryView& view = fixture.view;
    view.setService(&service);
    view.setTarget(root, path);

    check(historyHeader(view) != nullptr && historyHeader(view)->text().contains(QStringLiteral("src/main.cpp")),
          QStringLiteral("the header names the file"));
    check(historyHeader(view) && historyHeader(view)->text().contains(QStringLiteral("history-repo")),
          QStringLiteral("the header names the repository"));
    check(historyStatus(view) && historyStatusText(view).contains(QStringLiteral("Loading")),
          QStringLiteral("the status line says the history is loading"));
    check(!historyAction(view, "historyRefresh")->isEnabled(),
          QStringLiteral("Refresh is disabled while the log request is outstanding"));
    check(service.logCalls.size() == 1 && service.logCalls.first().request.root == root &&
              service.logCalls.first().request.path == path && service.logCalls.first().request.maxEntries > 0,
          QStringLiteral("the log request carries the target"));
    check(historyAction(view, "historyRefresh") != nullptr, QStringLiteral("the view contributes a Refresh action"));
    check(historyDiff(view)->topRightToolBar() != nullptr && historyDiff(view)->topRightToolBar()->isHidden(),
          QStringLiteral("the embedded diff toolbar is hidden"));
    check(historyDiff(view)->layout() == SuDiffView::Layout::Unified && historyDiff(view)->isCompactMode(),
          QStringLiteral("the embedded diff starts unified and collapsed"));
    check(historyAction(view, "historyUnifiedDiff") != nullptr && historyAction(view, "historyUnifiedDiff")->isCheckable() &&
              historyAction(view, "historyUnifiedDiff")->isChecked(),
          QStringLiteral("the History toolbar has a checked Unified Diff action"));
    check(historyAction(view, "historyCollapseUnchanged") != nullptr && historyAction(view, "historyCollapseUnchanged")->isCheckable() &&
              historyAction(view, "historyCollapseUnchanged")->isChecked(),
          QStringLiteral("the History toolbar has a checked Collapse Unchanged action"));
    check(view.topRightToolBar()->actions().contains(historyAction(view, "historyUnifiedDiff")) &&
              view.topRightToolBar()->actions().contains(historyAction(view, "historyCollapseUnchanged")),
          QStringLiteral("both presentation actions are in the History top-right toolbar"));
    historyAction(view, "historyUnifiedDiff")->setChecked(false);
    check(historyDiff(view)->layout() == SuDiffView::Layout::SideBySide,
          QStringLiteral("Unified Diff off switches the embedded diff to side-by-side"));
    historyAction(view, "historyCollapseUnchanged")->setChecked(false);
    check(!historyDiff(view)->isCompactMode(),
          QStringLiteral("Collapse Unchanged off expands the unchanged runs"));
    historyAction(view, "historyUnifiedDiff")->setChecked(true);
    historyAction(view, "historyCollapseUnchanged")->setChecked(true);
    check(historyDiff(view)->layout() == SuDiffView::Layout::Unified && historyDiff(view)->isCompactMode(),
          QStringLiteral("the presentation actions restore the compact default"));

    const QString newestId = QStringLiteral("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    const QString middleId = QStringLiteral("bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
    const QString rootId = QStringLiteral("cccccccccccccccccccccccccccccccccccccccc");
    const QList<SuVcsCommitEntry> entries {
        makeEntry(newestId, QStringLiteral("Improve the network library"), QStringLiteral("the body"), { middleId },
                  { QStringLiteral("master"), QStringLiteral("origin/master"), QStringLiteral("HEAD") }),
        makeEntry(middleId, QStringLiteral("refactored the network library"), {}, { rootId }, {}),
        makeEntry(rootId, QStringLiteral("initial import"), {}, {}, { QStringLiteral("v1.0") }),
    };
    service.answerLog(0, entries);

    check(commitRowCount(view) == 3, QStringLiteral("the commit table lists the history"));
    check(commitText(view, 0, 1) == QStringLiteral("Improve the network library"),
          QStringLiteral("the newest commit comes first"));
    check(commitText(view, 0, 2) == QStringLiteral("Ada Author"),
          QStringLiteral("the author column is filled"));
    check(commitText(view, 0, 4) == QStringLiteral("Cory Committer"),
          QStringLiteral("the committer column is filled"));
    check(!commitText(view, 0, 3).isEmpty() &&
              !commitText(view, 0, 5).isEmpty(),
          QStringLiteral("both date columns are filled"));
    check(
        commitData(view, 0, 0, SuVcsHistoryRoles::RefsRole).toStringList().contains(QStringLiteral("master")),
        QStringLiteral("the refs are stored for the id delegate"));
    check(commitData(view, 2, 0, SuVcsHistoryRoles::RefsRole).toStringList().contains(QStringLiteral("v1.0")),
          QStringLiteral("the root commit stores its tag ref"));
    check(historySelectedCommitId(view, fixture.commits, fixture.commitsProxy) == newestId, QStringLiteral("the newest commit is selected"));

    // Commit actions apply to the selected commit; the creator owns the prompt and the service.
    check(historyAction(view, "historyCherryPick") != nullptr && historyAction(view, "historyRevertCommit") != nullptr && historyAction(view, "historyCreateTag") != nullptr,
          QStringLiteral("the commit actions exist"));
    check(historyAction(view, "historyCherryPick")->isEnabled() && historyAction(view, "historyRevertCommit")->isEnabled() &&
              historyAction(view, "historyCreateTag")->isEnabled(),
          QStringLiteral("the commit actions are enabled for a selected commit"));
    QString actionRoot;
    QString actionCommit;
    SuVcsCommitAction actionKind { SuVcsCommitAction::CherryPick };
    int actionCount = 0;
    QObject::connect(&view, &SuVcsHistoryView::commitActionRequested, &view,
                     [&actionRoot, &actionCommit, &actionKind,
                      &actionCount](const QString& root, const QString& commitId, SuVcsCommitAction action)
    {
        actionRoot = root;
        actionCommit = commitId;
        actionKind = action;
        ++actionCount;
    });
    historyAction(view, "historyCherryPick")->trigger();
    check(actionCount == 1 && actionRoot == root && actionCommit == newestId &&
              actionKind == SuVcsCommitAction::CherryPick,
          QStringLiteral("Cherry Pick Commit asks for the selected commit"));
    historyAction(view, "historyRevertCommit")->trigger();
    check(actionCount == 2 && actionKind == SuVcsCommitAction::Revert,
          QStringLiteral("Revert Commit asks for the selected commit"));

    QString tagRoot;
    QString tagCommit;
    QObject::connect(&view, &SuVcsHistoryView::tagRequested, &view,
                     [&tagRoot, &tagCommit](const QString& root, const QString& commitId)
    {
        tagRoot = root;
        tagCommit = commitId;
    });
    historyAction(view, "historyCreateTag")->trigger();
    check(tagRoot == root && tagCommit == newestId, QStringLiteral("Create Tag asks for the selected commit"));
    const QString detailsTooltip = commitData(view, 0, SuVcsHistoryModel::Id, Qt::ToolTipRole).toString();
    const QString detailsText = fixture.commits.detailsText(0);
    check(detailsTooltip.startsWith(QStringLiteral("<pre")) &&
              detailsTooltip.contains(QStringLiteral("font-family:'")),
          QStringLiteral("the id tooltip uses the fixed-pitch font the diff viewers use"));
    check(detailsTooltip.contains(newestId) && detailsTooltip.contains(QStringLiteral("Branches:")),
          QStringLiteral("the id tooltip shows the full commit and its branches"));
    check(detailsTooltip.contains(QStringLiteral("the body")),
          QStringLiteral("the id tooltip shows the commit body"));
    check(historyAction(view, "historyCopyDetails") != nullptr && historyAction(view, "historyCopyDetails")->isEnabled(),
          QStringLiteral("the view contributes a Copy Commit Details action"));
    if (historyAction(view, "historyCopyDetails"))
    {
        QApplication::clipboard()->clear();
        historyAction(view, "historyCopyDetails")->trigger();
        check(QApplication::clipboard()->text() == detailsText,
              QStringLiteral("Copy Commit Details puts the plain commit details on the clipboard"));
    }
    check(historyFilesLabel(view) && historyFilesLabel(view)->text().contains(QStringLiteral("loading")),
          QStringLiteral("the file list request is outstanding"));
    check(service.filesCalls.size() == 1 && service.filesCalls.first().request.commitId == newestId &&
              service.filesCalls.first().request.baseId == middleId,
          QStringLiteral("the files request compares the commit with its first parent"));

    const QList<SuVcsCommitFile> newestFiles {
        { QStringLiteral("src/main.cpp"), {}, SuVcsChangeKind::Modified },
        { QStringLiteral("src/added.cpp"), {}, SuVcsChangeKind::Added },
        { QStringLiteral("src/renamed.cpp"), QStringLiteral("src/old.cpp"), SuVcsChangeKind::Renamed },
    };
    service.answerFiles(0, newestFiles, middleId);

    check(fileRowCount(view) == 3, QStringLiteral("the file pane lists the commit's files"));
    check(fileText(view, 0, 0) == QStringLiteral("M  src/main.cpp"),
          QStringLiteral("a modified file shows its status letter and path"));
    check(fileText(view, 1, 0) == QStringLiteral("A  src/added.cpp") &&
              fileText(view, 2, 0) == QStringLiteral("R  src/renamed.cpp"),
          QStringLiteral("added and renamed files show their letters and paths"));
    check(historyFileList(view)->model()->index(0, 0).data(Qt::ForegroundRole).value<QColor>() ==
              SuVcsStatusColors::accent(SuVcsSummaryStatus::Modified),
          QStringLiteral("a modified file is painted with the shared Modified accent"));
    check(historyFileList(view)->model()->index(1, 0).data(Qt::ForegroundRole).value<QColor>() ==
              SuVcsStatusColors::accent(SuVcsSummaryStatus::New),
          QStringLiteral("an added file is painted with the shared New accent"));
    check(historyFilesLabel(view)->text().contains(QStringLiteral("3")),
          QStringLiteral("the file label counts the changed files"));

    const QString modifiedTooltip = historyFileList(view)->model()->index(0, 0).data(Qt::ToolTipRole).toString();
    check(modifiedTooltip ==
              QStringList { QDir::toNativeSeparators(QDir { root }.absoluteFilePath(QStringLiteral("src/main.cpp"))),
                            QStringLiteral("Modified") }
                  .join(QLatin1Char('\n')),
          QStringLiteral("the file tooltip shows the absolute path and the change kind"));
    const QString renamedTooltip = historyFileList(view)->model()->index(2, 0).data(Qt::ToolTipRole).toString();
    check(renamedTooltip.contains(QStringLiteral("Renamed")) &&
              renamedTooltip.contains(
                  QStringLiteral("Original: %1").arg(QDir::toNativeSeparators(
                      QDir { root }.absoluteFilePath(QStringLiteral("src/old.cpp"))))),
          QStringLiteral("a renamed file's tooltip keeps the absolute original path"));

    check(service.contentCalls.size() == 2, QStringLiteral("the selected file is read from both commits"));
    if (service.contentCalls.size() == 2)
    {
        check(service.contentCalls.at(0).request.revision == SuVcsRevision::Commit &&
                  service.contentCalls.at(0).request.revisionId == middleId &&
                  service.contentCalls.at(1).request.revision == SuVcsRevision::Commit &&
                  service.contentCalls.at(1).request.revisionId == newestId,
              QStringLiteral("the diff asks for the parent and the commit"));
        check(service.contentCalls.at(0).request.path == path && service.contentCalls.at(1).request.path == path,
              QStringLiteral("a modified file uses the same path on both sides"));
    }
    if (service.contentCalls.size() >= 2)
    {
        service.answerContent(0, QStringLiteral("old\n"));
        service.answerContent(1, QStringLiteral("new\n"));
        check(historyDiff(view)->model() != nullptr && historyDiff(view)->model()->leftText() == QStringLiteral("old\n") &&
                  historyDiff(view)->model()->rightText() == QStringLiteral("new\n"),
              QStringLiteral("the inline diff shows the two snapshots"));
        check(historyDiff(view)->leftSide().revisionId == middleId && historyDiff(view)->rightSide().revisionId == newestId,
              QStringLiteral("the inline diff keeps both commit ids"));
    }

    // Regression: right-clicking the files row must open the popup. The menu used to be
    // parented to the view, which crashed inside QMenu::exec on some platforms.
    view.resize(900, 600);
    view.show();
    QApplication::processEvents();
    bool filesPopupSeen = false;
    QTimer popupCloser;
    popupCloser.setInterval(20);
    QObject::connect(&popupCloser, &QTimer::timeout, [&filesPopupSeen, &popupCloser]()
    {
        if (QWidget* popup = QApplication::activePopupWidget())
        {
            filesPopupSeen = true;
            popup->close();
            popupCloser.stop();
        }
    });
    popupCloser.start();
    {
        const QModelIndex row = historyFileList(view)->model() ? historyFileList(view)->model()->index(0, 0) : QModelIndex {};
        const QPoint position = row.isValid() ? historyFileList(view)->visualRect(row).center() : QPoint { 10, 10 };
        QContextMenuEvent event { QContextMenuEvent::Mouse, position,
                                  historyFileList(view)->viewport()->mapToGlobal(position) };
        QApplication::sendEvent(historyFileList(view)->viewport(), &event);
    }
    popupCloser.stop();
    QApplication::processEvents();
    check(filesPopupSeen, QStringLiteral("right-clicking the files row opens the context menu"));

    // --- Compare With Previous Version / Compare With Working Tree ---------------------------
    QString compareRoot;
    SuVcsHistoryView::CompareSide compareLeft;
    SuVcsHistoryView::CompareSide compareRight;
    int compareCount = 0;
    QObject::connect(&view, &SuVcsHistoryView::compareRequested, &view,
                     [&](const QString& requestedRoot, const SuVcsHistoryView::CompareSide& left,
                         const SuVcsHistoryView::CompareSide& right)
    {
        compareRoot = requestedRoot;
        compareLeft = left;
        compareRight = right;
        ++compareCount;
    });

    check(historyAction(view, "historyComparePrevious") != nullptr && historyAction(view, "historyCompareWorking") != nullptr,
          QStringLiteral("the view exposes the two comparison actions"));
    check(historyAction(view, "historyComparePrevious")->isEnabled() && historyAction(view, "historyCompareWorking")->isEnabled(),
          QStringLiteral("both comparisons are enabled for a selected commit and file"));

    const auto actionNames = [](QMenu* menu)
    {
        QStringList names;
        for (QAction* action : menu ? menu->actions() : QList<QAction*> {})
        {
            names.append(action->objectName());
        }
        return names;
    };
    const QStringList commitMenuActions = actionNames(view.internalView()->contextMenu());
    check(commitMenuActions.contains(QStringLiteral("historyCherryPick")) &&
              commitMenuActions.contains(QStringLiteral("historyRevertCommit")) &&
              commitMenuActions.contains(QStringLiteral("historyCreateTag")) &&
              commitMenuActions.contains(QStringLiteral("historyCopyCommit")) &&
              commitMenuActions.contains(QStringLiteral("historyCopyDetails")) &&
              commitMenuActions.contains(QStringLiteral("historyLoadMore")) &&
              commitMenuActions.contains(QStringLiteral("historyRefresh")) &&
              !commitMenuActions.contains(QStringLiteral("historyComparePrevious")) &&
              !commitMenuActions.contains(QStringLiteral("historyCompareWorking")) &&
              !commitMenuActions.contains(QStringLiteral("historyOpenThisVersion")) &&
              !commitMenuActions.contains(QStringLiteral("historyExportThisVersion")) &&
              !commitMenuActions.contains(QStringLiteral("historyOpenFile")),
          QStringLiteral("the commit table menu keeps commit-level actions only; got: %1")
              .arg(commitMenuActions.join(QLatin1Char('|'))));
    const QStringList fileMenuActions = actionNames(historyFileList(view)->contextMenu());
    check(fileMenuActions.contains(QStringLiteral("historyComparePrevious")) &&
              fileMenuActions.contains(QStringLiteral("historyCompareWorking")) &&
              fileMenuActions.contains(QStringLiteral("historyOpenThisVersion")) &&
              fileMenuActions.contains(QStringLiteral("historyExportThisVersion")) &&
              fileMenuActions.contains(QStringLiteral("historyOpenFile")) &&
              !fileMenuActions.contains(QStringLiteral("historyCherryPick")) &&
              !fileMenuActions.contains(QStringLiteral("historyRevertCommit")) &&
              !fileMenuActions.contains(QStringLiteral("historyCreateTag")) &&
              !fileMenuActions.contains(QStringLiteral("historyCopyCommit")) &&
              !fileMenuActions.contains(QStringLiteral("historyCopyDetails")) &&
              !fileMenuActions.contains(QStringLiteral("historyRefresh")),
          QStringLiteral("the file list menu keeps file/diff actions only; got: %1")
              .arg(fileMenuActions.join(QLatin1Char('|'))));

    historyAction(view, "historyComparePrevious")->trigger();
    check(compareCount == 1 && compareRoot == root && compareLeft.revision == SuVcsRevision::Commit &&
              compareLeft.revisionId == middleId && compareRight.revision == SuVcsRevision::Commit &&
              compareRight.revisionId == newestId && compareLeft.path == path && compareRight.path == path,
          QStringLiteral("Compare With Previous Version asks for the first parent and the commit"));

    historyAction(view, "historyCompareWorking")->trigger();
    check(compareCount == 2 && compareLeft.revision == SuVcsRevision::Commit && compareLeft.revisionId == newestId &&
              compareRight.revision == SuVcsRevision::WorkTree && compareRight.revisionId.isEmpty() &&
              compareLeft.path == path && compareRight.path == path,
          QStringLiteral("Compare With Working Tree asks for the commit and the working tree"));

    // --- Open This Version ---------------------------------------------------------------
    QString openVersionPath;
    QString openVersionCommit;
    QString openVersionLabel;
    QString openVersionText;
    QString openVersionReason;
    int openVersionCount = 0;
    QObject::connect(&view, &SuVcsHistoryView::openVersionRequested, &view,
                     [&](const QString& sourcePath, const QString& commitId, const QString& label, const QString& text,
                         const QString& reason)
    {
        openVersionPath = sourcePath;
        openVersionCommit = commitId;
        openVersionLabel = label;
        openVersionText = text;
        openVersionReason = reason;
        ++openVersionCount;
    });

    check(historyAction(view, "historyOpenThisVersion") != nullptr && historyAction(view, "historyOpenThisVersion")->isEnabled(),
          QStringLiteral("Open This Version is enabled for a selected commit and file"));
    const int openVersionCall = service.contentCalls.size();
    historyAction(view, "historyOpenThisVersion")->trigger();
    check(service.contentCalls.size() == openVersionCall + 1,
          QStringLiteral("Open This Version reads the commit's file"));
    if (service.contentCalls.size() == openVersionCall + 1)
    {
        const SuVcsContentRequest& request = service.contentCalls.last().request;
        check(request.revision == SuVcsRevision::Commit && request.revisionId == newestId && request.path == path,
              QStringLiteral("Open This Version asks for the selected commit's content"));
        service.answerContent(service.contentCalls.size() - 1, QStringLiteral("version\n"));
    }
    check(openVersionCount == 1 && openVersionPath == path && openVersionCommit == newestId &&
              openVersionLabel == QStringLiteral("aaaaaaa") && openVersionText == QStringLiteral("version\n") &&
              openVersionReason.contains(QStringLiteral("Historical version")),
          QStringLiteral("Open This Version emits the historical snapshot request"));

    // --- Export This Version ---------------------------------------------------------------
    QTemporaryDir exportDirectory;
    const QString exportedPath = exportDirectory.filePath(QStringLiteral("exported.cpp"));
    QString suggestedExport;
    view.setExportPathChooser([&suggestedExport, &exportedPath](const QString& suggested)
    {
        suggestedExport = suggested;
        return exportedPath;
    });
    check(historyAction(view, "historyExportThisVersion") != nullptr && historyAction(view, "historyExportThisVersion")->isEnabled(),
          QStringLiteral("Export This Version is enabled for a selected commit and file"));
    const int exportCall = service.contentCalls.size();
    historyAction(view, "historyExportThisVersion")->trigger();
    check(service.contentCalls.size() == exportCall + 1, QStringLiteral("Export This Version reads the commit's file"));
    if (service.contentCalls.size() == exportCall + 1)
    {
        const SuVcsContentRequest& request = service.contentCalls.last().request;
        check(request.revision == SuVcsRevision::Commit && request.revisionId == newestId && request.path == path,
              QStringLiteral("Export This Version asks for the selected commit's content"));
        service.answerContent(service.contentCalls.size() - 1, QStringLiteral("exported text\n"));
    }
    QFile exportedFile { exportedPath };
    check(exportedFile.open(QIODevice::ReadOnly) && exportedFile.readAll() == QByteArray { "exported text\n" },
          QStringLiteral("the exported file holds the historical text"));
    check(suggestedExport.endsWith(QStringLiteral("main-aaaaaaa.cpp")),
          QStringLiteral("the suggested export name carries the short commit; got: %1").arg(suggestedExport));
    check(historyAction(view, "historyExportThisVersion") != nullptr &&
              historyFileList(view)->contextMenu()->actions().contains(historyAction(view, "historyExportThisVersion")),
          QStringLiteral("the file list context menu offers Export This Version"));

    // The added file has no left object at all: Empty, not a commit read.
    const int contentsBeforeAdded = service.contentCalls.size();
    selectFileRow(view, 1);
    check(historyDiff(view)->leftSide().revision == SuVcsRevision::Empty && historyDiff(view)->leftSide().path.isEmpty(),
          QStringLiteral("an added file compares Empty against the commit"));
    check(service.contentCalls.size() == contentsBeforeAdded + 1,
          QStringLiteral("an empty side does not run a content read"));
    if (service.contentCalls.size() > contentsBeforeAdded)
    {
        service.answerContent(service.contentCalls.size() - 1, QStringLiteral("added\n"));
        check(historyDiff(view)->model() && historyDiff(view)->model()->leftText().isEmpty() &&
                  historyDiff(view)->model()->rightText() == QStringLiteral("added\n"),
              QStringLiteral("the added file shows as new text"));
    }

    historyAction(view, "historyComparePrevious")->trigger();
    check(compareLeft.revision == SuVcsRevision::Empty && compareLeft.path.isEmpty() &&
              compareRight.revision == SuVcsRevision::Commit && compareRight.revisionId == newestId &&
              compareRight.path == root + QStringLiteral("/src/added.cpp"),
          QStringLiteral("an added file compares Empty with the commit"));
    historyAction(view, "historyCompareWorking")->trigger();
    check(compareLeft.revision == SuVcsRevision::Commit && compareRight.revision == SuVcsRevision::WorkTree &&
              compareRight.path == root + QStringLiteral("/src/added.cpp"),
          QStringLiteral("an added file compares the commit with the working tree"));

    // The renamed file reads the old path at the parent and the new path at the commit.
    const int contentsBeforeRename = service.contentCalls.size();
    selectFileRow(view, 2);
    check(historyDiff(view)->leftSide().path == root + QStringLiteral("/src/old.cpp") &&
              historyDiff(view)->rightSide().path == root + QStringLiteral("/src/renamed.cpp"),
          QStringLiteral("a rename uses the old path on the left and the new path on the right"));
    check(service.contentCalls.size() == contentsBeforeRename + 2, QStringLiteral("the renamed file reads both sides"));
    historyAction(view, "historyComparePrevious")->trigger();
    check(compareLeft.revision == SuVcsRevision::Commit && compareLeft.revisionId == middleId &&
              compareLeft.path == root + QStringLiteral("/src/old.cpp") &&
              compareRight.revision == SuVcsRevision::Commit && compareRight.revisionId == newestId &&
              compareRight.path == root + QStringLiteral("/src/renamed.cpp"),
          QStringLiteral("a rename comparison keeps the old path on the parent side"));
    historyAction(view, "historyCompareWorking")->trigger();
    check(compareLeft.revision == SuVcsRevision::Commit &&
              compareLeft.path == root + QStringLiteral("/src/renamed.cpp") &&
              compareRight.revision == SuVcsRevision::WorkTree &&
              compareRight.path == root + QStringLiteral("/src/renamed.cpp"),
          QStringLiteral("a rename comparison uses the new path for the working tree"));

    // Selecting another commit asks for its own file list; a late answer for the previous one
    // must be ignored.
    selectCommitRow(view, 1);
    const int callsBeforeSwitch = service.filesCalls.size();
    check(callsBeforeSwitch >= 2, QStringLiteral("a second commit asks for its files"));
    check(service.filesCalls.last().request.commitId == middleId && service.filesCalls.last().request.baseId == rootId,
          QStringLiteral("the second commit uses its own parent"));
    check(fileRowCount(view) == 0, QStringLiteral("the old file list is cleared"));

    // A late answer for the previous commit's files is dropped.
    service.answerFiles(0, newestFiles, middleId);
    check(fileRowCount(view) == 0, QStringLiteral("a stale commit-files answer is ignored"));

    const QList<SuVcsCommitFile> middleFiles {
        { QStringLiteral("src/deleted.cpp"), {}, SuVcsChangeKind::Deleted },
    };
    service.answerFiles(callsBeforeSwitch - 1, middleFiles, rootId);
    check(fileRowCount(view) == 1 && fileText(view, 0, 0) == QStringLiteral("D  src/deleted.cpp"),
          QStringLiteral("the second commit's file list is shown"));
    check(historyDiff(view)->leftSide().revision == SuVcsRevision::Commit &&
              historyDiff(view)->rightSide().revision == SuVcsRevision::Empty,
          QStringLiteral("a deleted file compares the parent against Empty"));
    historyAction(view, "historyComparePrevious")->trigger();
    check(compareLeft.revision == SuVcsRevision::Commit && compareLeft.revisionId == rootId &&
              compareRight.revision == SuVcsRevision::Empty &&
              compareLeft.path == root + QStringLiteral("/src/deleted.cpp") &&
              compareRight.path == root + QStringLiteral("/src/deleted.cpp"),
          QStringLiteral("a deletion comparison keeps the commit and an empty right side"));
    historyAction(view, "historyCompareWorking")->trigger();
    check(compareLeft.revision == SuVcsRevision::Empty && compareRight.revision == SuVcsRevision::WorkTree &&
              compareRight.path == root + QStringLiteral("/src/deleted.cpp"),
          QStringLiteral("a deletion comparison uses the working tree on the right"));

    // The root commit has no parent: baseId is empty and the left side is Empty.
    selectCommitRow(view, 2);
    check(service.filesCalls.last().request.commitId == rootId && service.filesCalls.last().request.baseId.isEmpty(),
          QStringLiteral("a root commit asks for files without a base"));
    service.answerFiles(service.filesCalls.size() - 1, newestFiles, {});
    check(historyDiff(view)->leftSide().revision == SuVcsRevision::Empty,
          QStringLiteral("the root commit's first file starts from Empty"));
    historyAction(view, "historyComparePrevious")->trigger();
    check(compareLeft.revision == SuVcsRevision::Empty && compareLeft.path.isEmpty() &&
              compareRight.revision == SuVcsRevision::Commit && compareRight.revisionId == rootId,
          QStringLiteral("the root commit compares Empty with the commit"));
    historyAction(view, "historyCompareWorking")->trigger();
    check(compareLeft.revision == SuVcsRevision::Commit && compareLeft.revisionId == rootId &&
              compareRight.revision == SuVcsRevision::WorkTree,
          QStringLiteral("the root commit compares the commit with the working tree"));

    // Refresh keeps the selected commit when it still exists; the stale log answer is dropped.
    selectCommitRow(view, 0);
    const int previousLogCalls = service.logCalls.size();
    view.refresh();
    check(service.logCalls.size() == previousLogCalls + 1, QStringLiteral("Refresh asks for the log again"));
    service.answerLog(0, entries);
    check(commitRowCount(view) == 3, QStringLiteral("a stale log answer does not replace the table"));
    service.answerLog(previousLogCalls, entries);
    check(historySelectedCommitId(view, fixture.commits, fixture.commitsProxy) == newestId, QStringLiteral("Refresh restores the selected commit"));

    // --- Paging / Load More ---------------------------------------------------------------
    {
        FakeVcsService pagingService;
        HistoryViewFixture pagingFixture;
        SuVcsHistoryView& pagingView = pagingFixture.view;
        pagingView.setService(&pagingService);
        pagingView.setTarget(root, path);
        const QList<SuVcsCommitEntry> firstPage { entries.at(0), entries.at(1) };
        pagingService.answerLog(0, firstPage, true);
        check(commitRowCount(pagingView) == 2 && historyAction(pagingView, "historyLoadMore")->isEnabled(),
              QStringLiteral("the first page reports that more commits exist"));
        check(historyAction(pagingView, "historyLoadMore") != nullptr && historyAction(pagingView, "historyLoadMore")->isEnabled(),
              QStringLiteral("Load More is enabled for a paginated history"));
        check(historyStatusText(pagingView).contains(QStringLiteral("more available")),
              QStringLiteral("the status line says more commits are available"));

        const int nextCall = pagingService.logCalls.size();
        historyAction(pagingView, "historyLoadMore")->trigger();
        check(pagingService.logCalls.size() == nextCall + 1 && pagingService.logCalls.last().request.offset == 2 &&
                  pagingService.logCalls.last().request.path == path,
              QStringLiteral("Load More asks for the next offset of the same target"));
        pagingService.answerLog(nextCall, { entries.at(2) }, false);
        check(commitRowCount(pagingView) == 3 && !historyAction(pagingView, "historyLoadMore")->isEnabled(),
              QStringLiteral("the appended page completes the commit table"));
        check(commitText(pagingView, 2, 1) == QStringLiteral("initial import"),
              QStringLiteral("the appended page keeps the newest-first order"));
        check(!historyAction(pagingView, "historyLoadMore")->isEnabled(),
              QStringLiteral("Load More is disabled once the last page arrived"));
    }

    // --- Repository-wide history -----------------------------------------------------------
    {
        FakeVcsService repoService;
        repoService.setKnownRepository(root);
        HistoryViewFixture repoFixture;
        SuVcsHistoryView& repoView = repoFixture.view;
        repoView.setService(&repoService);
        repoView.setTarget(root, {});
        check(repoView.path().isEmpty(),
              QStringLiteral("an empty path asks for the repository-wide history"));
        check(historyHeader(repoView)->text().contains(QStringLiteral("Repository")) &&
                  historyHeader(repoView)->text().contains(QStringLiteral("history-repo")),
              QStringLiteral("the repository mode header names the repository; got: %1")
                  .arg(historyHeader(repoView)->text()));
        check(repoService.logCalls.size() == 1 && repoService.logCalls.first().request.path.isEmpty(),
              QStringLiteral("the repository-wide log request carries no path"));
        repoService.answerLog(0, entries);
        check(commitRowCount(repoView) == 3,
              QStringLiteral("the repository-wide history fills the commit table"));
        selectCommitRow(repoView, 0);
        check(repoService.filesCalls.size() == 1 && repoService.filesCalls.first().request.commitId == newestId,
              QStringLiteral("selecting a repository commit still reads its files"));
        repoService.answerFiles(0, { { QStringLiteral("src/main.cpp"), {}, SuVcsChangeKind::Modified } }, middleId);
        check(fileRowCount(repoView) == 1 &&
                  fileText(repoView, 0, 0) == QStringLiteral("M  src/main.cpp"),
              QStringLiteral("the repository mode shows the selected commit's files"));
        check(historyDiff(repoView)->leftSide().revisionId == middleId &&
                  historyDiff(repoView)->rightSide().revisionId == newestId,
              QStringLiteral("the repository mode diffs a file against the commit's first parent"));
    }

    // --- Splitter sizes and last target persist --------------------------------------------
    {
        service.setKnownRepository(root);
        view.resize(900, 600);
        view.show();
        QApplication::processEvents();
        historyAction(view, "historyUnifiedDiff")->setChecked(false);
        historyAction(view, "historyCollapseUnchanged")->setChecked(false);
        QVariantMap savedState;
        view.saveExtraState(savedState);
        check(savedState.value(QStringLiteral("historyRoot")).toString() == root &&
                  savedState.value(QStringLiteral("historyPath")).toString() == path,
              QStringLiteral("the view saves its last target"));
        check(savedState.value(QStringLiteral("historyMainSizes")).toList().size() == 2 &&
                  savedState.value(QStringLiteral("historyBottomSizes")).toList().size() == 2 &&
                  !savedState.contains(QStringLiteral("historyDetailSizes")),
              QStringLiteral("the view saves the two splitter sizes and no details splitter"));
        check(!savedState.value(QStringLiteral("historyUnifiedDiff")).toBool() &&
                  !savedState.value(QStringLiteral("historyCollapseUnchanged")).toBool(),
              QStringLiteral("the view saves the embedded diff's presentation choices"));

        HistoryViewFixture restoredFixture;
        SuVcsHistoryView& restored = restoredFixture.view;
        restored.setService(&service);
        const int restoredCalls = service.logCalls.size();
        restored.restoreExtraState(savedState);
        restored.resize(900, 600);
        restored.show();
        QApplication::processEvents();
        check(restored.repositoryRoot() == root && restored.path() == path,
              QStringLiteral("the restored view targets the saved file"));
        check(service.logCalls.size() == restoredCalls + 1 && service.logCalls.last().request.root == root &&
                  service.logCalls.last().request.path == path,
              QStringLiteral("the restored view asks for the saved history"));
        check(historyDiff(restored)->layout() == SuDiffView::Layout::SideBySide &&
                  !historyDiff(restored)->isCompactMode(),
              QStringLiteral("the restored view keeps the saved diff presentation"));
        check(!historyAction(restored, "historyUnifiedDiff")->isChecked() && !historyAction(restored, "historyCollapseUnchanged")->isChecked(),
              QStringLiteral("the restored toolbar mirrors the saved presentation"));
        service.answerLog(restoredCalls, entries);
        check(commitRowCount(restored) == 3, QStringLiteral("the restored view shows the history"));
    }

    // Empty and failed histories.
    view.refresh();
    service.answerLog(service.logCalls.size() - 1, {});
    check(commitRowCount(view) == 0 && historyStatusText(view).contains(QStringLiteral("No commits")),
          QStringLiteral("an empty history reports it"));
    view.refresh();
    service.answerLog(service.logCalls.size() - 1, {}, false, false, QStringLiteral("git failed"));
    check(historyStatusText(view).contains(QStringLiteral("git failed")),
          QStringLiteral("a failed history shows the error"));

    // Without a service the view degrades instead of reading.
    HistoryViewFixture bareFixture;
    SuVcsHistoryView& bare = bareFixture.view;
    bare.setTarget(root, path);
    check(historyStatusText(bare).contains(QStringLiteral("Version control is not available")),
          QStringLiteral("a missing service leaves an explanatory message"));

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
