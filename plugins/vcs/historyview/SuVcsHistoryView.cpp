// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsHistoryView.h"

#include "SuVcsCommitFilesModel.h"
#include "SuVcsHistoryModel.h"

#include "SuEditorService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuToolBar.h"
#include "SuVcsDiffView.h"
#include "SuVcsService.h"

#include <QcwNotification.h>
#include <QcwNotificationManager.h>
#include <QcwSplitter.h>
#include <QcwTableView.h>
#include <QcwTableProxyModel.h>
#include <QcwTreeProxyModel.h>
#include <QcwTreeView.h>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QItemSelectionModel>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QSaveFile>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QHeaderView>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

/// How many commits one load asks for. The provider still reports hasMore when more exist.
constexpr int HistoryMaxEntries = 300;

QString cleanedPath(const QString& path)
{
    return path.isEmpty() ? QString {} : QDir::cleanPath(path);
}

void postWarning(const QString& text)
{
    QcwNotification notification;
    notification.level = QcwNotification::Level::Warning;
    notification.title = SuVcsHistoryView::tr("History");
    notification.text = text;
    QcwNotificationManager::instance()->post(notification);
}

void postInformation(const QString& text)
{
    QcwNotification notification;
    notification.level = QcwNotification::Level::Information;
    notification.title = SuVcsHistoryView::tr("History");
    notification.text = text;
    QcwNotificationManager::instance()->post(notification);
}

QVariantList sizesToVariantList(const QList<int>& sizes)
{
    QVariantList list;
    for (int size : sizes)
    {
        list.append(size);
    }
    return list;
}

QList<int> variantListToSizes(const QVariantList& list)
{
    QList<int> sizes;
    for (const QVariant& value : list)
    {
        sizes.append(value.toInt());
    }
    return sizes;
}

QString absolutePathFor(const QString& root, const QString& relative)
{
    if (relative.isEmpty())
    {
        return {};
    }
    if (root.isEmpty())
    {
        return cleanedPath(relative);
    }
    return cleanedPath(QDir { root }.absoluteFilePath(relative));
}

/// Paints the id column the way the reference IDE's History view does: a commit icon, the short hash
/// in the link colour and one rounded label per ref. The row's display text is still the short
/// hash, so sorting and accessibility keep working without the delegate.
class RefPillDelegate : public QStyledItemDelegate
{
public:
    explicit RefPillDelegate(QObject* parent = nullptr) :
        QStyledItemDelegate { parent }, mCommitIcon { SuIcons::icon(SuIconNames::GitCommit) }
    {
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem opt { option };
        initStyleOption(&opt, index);
        opt.text.clear();

        QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const QString shortId = index.data(Qt::DisplayRole).toString();
        const QStringList refs = index.data(SuVcsHistoryRoles::RefsRole).toStringList();
        const bool selected = (opt.state & QStyle::State_Selected) != 0;
        QPalette palette = opt.palette;
        const QColor hashColor = selected ? palette.color(QPalette::HighlightedText) : palette.color(QPalette::Link);
        const QColor pillTextColor =
            selected ? palette.color(QPalette::HighlightedText) : palette.color(QPalette::WindowText);

        QRect rect = opt.rect.adjusted(4, 2, -4, -2);
        if (rect.isEmpty())
        {
            return;
        }

        painter->save();
        const int iconSide = 16;
        QRect iconRect { rect.left(), rect.top() + (rect.height() - iconSide) / 2, iconSide, iconSide };
        mCommitIcon.paint(painter, iconRect, Qt::AlignCenter, selected ? QIcon::Selected : QIcon::Normal);
        int x = iconRect.right() + 6;

        QFont hashFont = opt.font;
        hashFont.setBold(true);
        painter->setFont(hashFont);
        QFontMetrics hashMetrics { hashFont };
        const int hashWidth = qMin(hashMetrics.horizontalAdvance(shortId), qMax(0, rect.right() - x));
        painter->setPen(hashColor);
        painter->drawText(QRect { x, rect.top(), hashWidth, rect.height() }, Qt::AlignLeft | Qt::AlignVCenter, shortId);
        x += hashWidth + 8;

        QFont pillFont = opt.font;
        if (pillFont.pointSizeF() > 0.0)
        {
            pillFont.setPointSizeF(qMax(6.0, pillFont.pointSizeF() - 1.0));
        }
        painter->setFont(pillFont);
        QFontMetrics pillMetrics { pillFont };
        const int pillHeight = pillMetrics.height() + 2;
        const int pillTop = rect.top() + (rect.height() - pillHeight) / 2;

        QColor pillBackground = palette.color(QPalette::Highlight);
        pillBackground.setAlpha(selected ? 120 : 45);

        for (const QString& ref : refs)
        {
            const int pillWidth = pillMetrics.horizontalAdvance(ref) + 10;
            if (x + pillWidth > rect.right())
            {
                if (rect.right() - x > 8)
                {
                    painter->setPen(pillTextColor);
                    painter->drawText(QRect { x, rect.top(), rect.right() - x, rect.height() },
                                      Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("…"));
                }
                break;
            }
            const QRect pill { x, pillTop, pillWidth, pillHeight };
            painter->setPen(Qt::NoPen);
            painter->setBrush(pillBackground);
            painter->drawRoundedRect(pill, 3, 3);
            painter->setPen(pillTextColor);
            painter->drawText(pill.adjusted(5, 0, -5, 0), Qt::AlignCenter, ref);
            x += pillWidth + 4;
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QSize base = QStyledItemDelegate::sizeHint(option, index);
        const QString shortId = index.data(Qt::DisplayRole).toString();
        const QStringList refs = index.data(SuVcsHistoryRoles::RefsRole).toStringList();

        QFont pillFont = option.font;
        if (pillFont.pointSizeF() > 0.0)
        {
            pillFont.setPointSizeF(qMax(6.0, pillFont.pointSizeF() - 1.0));
        }
        QFontMetrics pillMetrics { pillFont };
        int width = 4 + 16 + 6 + QFontMetrics { option.font }.horizontalAdvance(shortId) + 8;
        for (const QString& ref : refs)
        {
            width += pillMetrics.horizontalAdvance(ref) + 14;
        }
        base.setWidth(qMin(width + 4, 420));
        base.setHeight(qMax(base.height(), pillMetrics.height() + 8));
        return base;
    }

private:
    QIcon mCommitIcon;
};

} // namespace

class SuVcsHistoryViewPrivate
{
public:
    explicit SuVcsHistoryViewPrivate(SuVcsHistoryView* owner);

    SuVcsService* resolveService();
    void connectService();

    enum class LogLoad
    {
        Replace,
        Append
    };

    void requestLog(LogLoad mode = LogLoad::Replace);
    void handleLog(const SuVcsLogResult& result);
    bool repositoryKnown(const QString& repositoryRoot) const;
    void selectCommit(const QString& commitId);
    void handleCommitSelection();

    void requestCommitFiles();
    void handleCommitFiles(const SuVcsCommitFilesResult& result);
    void selectFile(const QString& relativePath);
    void handleFileSelection();

    void loadDiff();
    void resetContent();
    void clearSelectionContent();
    void updateHeader();
    void updateFilesLabel();
    void updateStatus();
    void updateActions();

    const SuVcsCommitEntry* currentEntry() const;
    const SuVcsCommitFile* currentFile() const;
    QString currentCommitId() const;
    QString currentFilePath() const;
    int currentCommitRow() const;

    void openSelectedFile();
    void copySelectedCommit();
    void copySelectedDetails();

    void buildCommitFileSides(const SuVcsCommitEntry& entry,
                              const SuVcsCommitFile& file,
                              SuVcsHistoryView::CompareSide* left,
                              SuVcsHistoryView::CompareSide* right) const;
    void compareWithPrevious();
    void compareWithWorkingTree();
    void openThisVersion();
    void exportThisVersion();
    void handleVersionContent(const SuVcsFileContent& content);
    void writeExportedVersion(const SuVcsFileContent& content);
    QString exportedFileName(const QString& path, const QString& revisionLabel) const;
    void applySplitterSizes();

    void buildActions();
    void buildToolBar();
    void buildCommitContextMenu(QMenu* menu) const;
    void buildFileContextMenu(QMenu* menu) const;
    void syncDiffPresentationActions();
    void retranslate();

    SuVcsHistoryView* owner;
    SuVcsService* service { nullptr };
    bool serviceConnected { false };

    QString root;
    QString targetPath;

    QLabel* header { nullptr };
    QLabel* status { nullptr };
    QLabel* filesLabel { nullptr };
    SuVcsHistoryModel* commitModel { nullptr };
    SuVcsCommitFilesModel* filesModel { nullptr };
    QcwTableProxyModel* commitProxy { nullptr };
    QcwTreeProxyModel* fileProxy { nullptr };
    QcwTableView* commitTable { nullptr };
    QcwTreeView* fileList { nullptr };
    SuVcsDiffView* diff { nullptr };
    SuToolBar* toolBar { nullptr };
    QMenu* fileContextMenu { nullptr };

    QAction* refreshAction { nullptr };
    QAction* copyCommitAction { nullptr };
    QAction* copyDetailsAction { nullptr };
    QAction* openFileAction { nullptr };
    QAction* comparePreviousAction { nullptr };
    QAction* compareWorkingAction { nullptr };
    QAction* cherryPickAction { nullptr };
    QAction* revertAction { nullptr };
    QAction* tagAction { nullptr };
    QAction* openVersionAction { nullptr };
    QAction* exportVersionAction { nullptr };
    QAction* loadMoreAction { nullptr };
    QAction* unifiedDiffAction { nullptr };
    QAction* collapseUnchangedAction { nullptr };

    quint64 openVersionRequestId { 0 };
    QString openVersionPath;
    QString openVersionCommit;
    QString openVersionLabel;

    quint64 exportVersionRequestId { 0 };
    QString exportVersionPath;
    QString exportVersionCommit;
    QString exportVersionLabel;
    SuVcsHistoryView::ExportPathChooser exportPathChooser;

    QSplitter* mainSplitter { nullptr };
    QSplitter* bottomSplitter { nullptr };
    QList<int> savedMainSizes;
    QList<int> savedBottomSizes;
    bool splitterSizesPending { false };

    SuVcsCommitFilesResult commitFiles;

    quint64 logRequestId { 0 };
    quint64 filesRequestId { 0 };
    bool logPending { false };
    bool filesPending { false };
    LogLoad logLoad { LogLoad::Replace };
    int logRequestOffset { 0 };
    bool hasMore { false };
    bool restorePending { false };

    QString pendingCommitId;
    QString requestedCommitId;
    QString pendingFilePath;
    QString message;

    SuVcsHistoryView::HighlightFunction highlightFunction;
};

SuVcsHistoryViewPrivate::SuVcsHistoryViewPrivate(SuVcsHistoryView* owner) :
    owner { owner }
{
}

SuVcsService* SuVcsHistoryViewPrivate::resolveService()
{
    if (!service)
    {
        service = SuServices::get<SuVcsService>();
    }
    connectService();
    return service;
}

void SuVcsHistoryViewPrivate::connectService()
{
    if (!service || serviceConnected)
    {
        return;
    }
    serviceConnected = true;

    QObject::connect(service, &SuVcsService::logReady, owner, [this](const SuVcsLogResult& result)
    {
        handleLog(result);
    });
    QObject::connect(service, &SuVcsService::commitFilesReady, owner, [this](const SuVcsCommitFilesResult& result)
    {
        handleCommitFiles(result);
    });
    QObject::connect(service, &SuVcsService::fileContentReady, owner, [this](const SuVcsFileContent& content)
    {
        handleVersionContent(content);
    });
    QObject::connect(service, &SuVcsService::commitFinished, owner, [this](const SuVcsCommitResult& result)
    {
        // A commit changes the file's history. Keep the view current without making the user
        // press Refresh; the selection is restored by the log answer.
        if (result.success && !root.isEmpty() && !result.root.isEmpty() &&
            cleanedPath(result.root) == cleanedPath(root))
        {
            owner->refresh();
        }
    });
    QObject::connect(service, &SuVcsService::repositoriesChanged, owner, [this]()
    {
        // A window restored with a saved History target asks for its log before discovery has
        // listed the repository; retry as soon as it appears. Once discovery has produced a
        // different repository set, the saved root is gone for good instead of waiting forever.
        if (!restorePending)
        {
            return;
        }
        if (repositoryKnown(root))
        {
            restorePending = false;
            requestLog();
        }
        else if (service && !service->repositories().isEmpty())
        {
            restorePending = false;
            message = SuVcsHistoryView::tr("The saved repository is no longer open.");
            updateStatus();
            updateActions();
        }
    });
    QObject::connect(service, &SuVcsService::repositoryRemoved, owner, [this](const QString& removedRoot)
    {
        if (!root.isEmpty() && cleanedPath(removedRoot) == cleanedPath(root))
        {
            owner->setTarget({}, {});
        }
    });
    QObject::connect(service, &QObject::destroyed, owner, [this]()
    {
        service = nullptr;
        serviceConnected = false;
        message = SuVcsHistoryView::tr("Version control is not available.");
        updateStatus();
        updateActions();
    });
}

int SuVcsHistoryViewPrivate::currentCommitRow() const
{
    if (!commitModel || !commitTable)
    {
        return -1;
    }
    const QModelIndex current = commitTable->currentIndex();
    if (!current.isValid())
    {
        return -1;
    }
    const QModelIndex source = commitProxy ? commitProxy->mapToSource(current) : current;
    return source.isValid() ? source.row() : -1;
}

QString SuVcsHistoryViewPrivate::currentCommitId() const
{
    const int row = currentCommitRow();
    const SuVcsCommitEntry* entry = commitModel ? commitModel->entryAt(row) : nullptr;
    return entry ? entry->id : QString {};
}

QString SuVcsHistoryViewPrivate::currentFilePath() const
{
    if (!filesModel || !fileList)
    {
        return {};
    }
    const QModelIndex current = fileList->currentIndex();
    if (!current.isValid())
    {
        return {};
    }
    const QModelIndex source = fileProxy ? fileProxy->mapToSource(current) : current;
    const SuVcsCommitFile* file = filesModel->fileAt(source.row());
    return file ? file->path : QString {};
}

const SuVcsCommitEntry* SuVcsHistoryViewPrivate::currentEntry() const
{
    return commitModel ? commitModel->entryAt(currentCommitRow()) : nullptr;
}

const SuVcsCommitFile* SuVcsHistoryViewPrivate::currentFile() const
{
    if (!filesModel || !fileList)
    {
        return nullptr;
    }
    const QModelIndex current = fileList->currentIndex();
    if (!current.isValid())
    {
        return nullptr;
    }
    const QModelIndex source = fileProxy ? fileProxy->mapToSource(current) : current;
    return filesModel->fileAt(source.row());
}

void SuVcsHistoryViewPrivate::requestLog(LogLoad mode)
{
    logPending = false;
    logRequestId = 0;

    pendingCommitId = currentCommitId();
    if (!requestedCommitId.isEmpty())
    {
        pendingCommitId = requestedCommitId;
        requestedCommitId.clear();
    }
    pendingFilePath = currentFilePath();

    if (root.isEmpty())
    {
        resetContent();
        hasMore = false;
        updateHeader();
        message = SuVcsHistoryView::tr("Open a file's or repository's history from the Git menu.");
        updateStatus();
        updateActions();
        return;
    }

    updateHeader();
    message = SuVcsHistoryView::tr("Loading history…");
    updateStatus();
    updateActions();

    if (!resolveService())
    {
        resetContent();
        message = SuVcsHistoryView::tr("Version control is not available.");
        updateStatus();
        updateActions();
        return;
    }

    // A restored target can arrive before discovery has listed the repository; wait for
    // repositoriesChanged() instead of showing the provider's "unknown repository" error.
    if (restorePending && !repositoryKnown(root))
    {
        message = SuVcsHistoryView::tr("Waiting for the repository…");
        updateStatus();
        updateActions();
        return;
    }
    if (restorePending)
    {
        restorePending = false;
    }

    if (mode == LogLoad::Append)
    {
        logRequestOffset = commitModel ? commitModel->count() : 0;
    }
    else
    {
        logRequestOffset = 0;
    }
    logLoad = mode;

    logRequestId = service->requestLog({ root, targetPath, HistoryMaxEntries, logRequestOffset });
    logPending = true;
    updateActions();
}

void SuVcsHistoryViewPrivate::handleLog(const SuVcsLogResult& result)
{
    if (!logPending || result.id != logRequestId)
    {
        return;
    }
    if (result.offset != logRequestOffset)
    {
        // A service that answers a different page would corrupt the append; drop it and let the
        // next Refresh/Load More start clean instead of staying "pending" forever.
        logPending = false;
        logRequestId = 0;
        logLoad = LogLoad::Replace;
        updateActions();
        return;
    }
    const LogLoad load = logLoad;
    logPending = false;
    logRequestId = 0;
    logLoad = LogLoad::Replace;

    if (!result.success)
    {
        if (load == LogLoad::Append)
        {
            // A failed "load more" keeps the page already on screen.
            message = result.canceled ? SuVcsHistoryView::tr("Loading more commits was canceled.") :
                                        SuVcsHistoryView::tr("Could not load more commits: %1").arg(result.error);
            updateStatus();
            updateActions();
            return;
        }

        hasMore = false;
        clearSelectionContent();
        message = result.canceled ? SuVcsHistoryView::tr("History request canceled.") :
                                    SuVcsHistoryView::tr("Could not read the history: %1").arg(result.error);
        updateStatus();
        updateActions();
        return;
    }

    if (load == LogLoad::Append)
    {
        commitModel->appendCommitEntries(result.entries);
        hasMore = result.hasMore;
        message = hasMore ? SuVcsHistoryView::tr("Showing %1 commits, more available.").arg(commitModel->count()) :
                            SuVcsHistoryView::tr("%1 commit(s).").arg(commitModel->count());
        updateStatus();
        updateActions();
        return;
    }

    hasMore = result.hasMore;
    if (commitTable)
    {
        const QSignalBlocker blocker { commitTable->selectionModel() };
        commitModel->setCommitEntries(result.entries);
    }
    else
    {
        commitModel->setCommitEntries(result.entries);
    }

    if (commitModel->count() == 0)
    {
        clearSelectionContent();
        message = targetPath.isEmpty() ? SuVcsHistoryView::tr("No commits in this repository.") :
                                         SuVcsHistoryView::tr("No commits touch this file.");
        updateStatus();
        updateActions();
        return;
    }

    message = hasMore ?
                  SuVcsHistoryView::tr("Showing the newest %1 commits, more available.").arg(commitModel->count()) :
                  SuVcsHistoryView::tr("%1 commit(s).").arg(commitModel->count());
    updateStatus();
    selectCommit(pendingCommitId);
}

bool SuVcsHistoryViewPrivate::repositoryKnown(const QString& repositoryRoot) const
{
    if (!service || repositoryRoot.isEmpty())
    {
        return false;
    }
    const QString wanted = cleanedPath(repositoryRoot);
    for (const SuVcsRepository& repository : service->repositories())
    {
        if (cleanedPath(repository.root) == wanted)
        {
            return true;
        }
    }
    return false;
}

void SuVcsHistoryViewPrivate::selectCommit(const QString& commitId)
{
    int row = commitModel ? commitModel->rowOfCommit(commitId) : -1;
    if (row < 0 && commitModel && commitModel->count() > 0)
    {
        row = 0;
    }
    if (row < 0)
    {
        clearSelectionContent();
        return;
    }

    const QModelIndex source = commitModel->index(row, 0);
    const QModelIndex wanted = commitProxy ? commitProxy->mapFromSource(source) : source;
    if (!wanted.isValid() || !commitTable)
    {
        clearSelectionContent();
        return;
    }

    {
        const QSignalBlocker blocker { commitTable->selectionModel() };
        commitTable->setCurrentIndex(wanted);
        commitTable->scrollTo(wanted);
    }
    handleCommitSelection();
}

void SuVcsHistoryViewPrivate::handleCommitSelection()
{
    // While a reload is in flight the table still shows the previous answer; a selection made
    // then would index the list that is about to be replaced.
    if (logPending)
    {
        return;
    }
    requestCommitFiles();
    updateActions();
}

void SuVcsHistoryViewPrivate::requestCommitFiles()
{
    const QString previousFile = currentFilePath();
    filesPending = false;
    filesRequestId = 0;
    commitFiles = {};
    if (filesModel)
    {
        filesModel->clearFiles();
    }
    loadDiff();
    updateFilesLabel();

    const SuVcsCommitEntry* entry = currentEntry();
    if (!entry)
    {
        updateActions();
        return;
    }

    if (!resolveService())
    {
        updateActions();
        return;
    }

    pendingFilePath = previousFile;
    if (filesLabel)
    {
        filesLabel->setText(SuVcsHistoryView::tr("Files — loading…"));
    }
    filesRequestId = service->requestCommitFiles(
        { root, entry->id, entry->parents.isEmpty() ? QString {} : entry->parents.first() });
    filesPending = true;
    updateActions();
}

void SuVcsHistoryViewPrivate::handleCommitFiles(const SuVcsCommitFilesResult& result)
{
    if (!filesPending || result.id != filesRequestId)
    {
        return;
    }
    filesPending = false;
    filesRequestId = 0;

    if (!result.success)
    {
        commitFiles = {};
        if (filesModel)
        {
            filesModel->clearFiles();
        }
        if (filesLabel)
        {
            filesLabel->setText(SuVcsHistoryView::tr("Could not read the commit's files: %1").arg(result.error));
        }
        loadDiff();
        updateActions();
        return;
    }

    commitFiles = result;
    if (filesModel)
    {
        filesModel->setFiles(result.files);
    }
    updateFilesLabel();
    selectFile(pendingFilePath);
}

void SuVcsHistoryViewPrivate::selectFile(const QString& relativePath)
{
    int row = filesModel ? filesModel->rowOfPath(relativePath) : -1;
    if (row < 0 && filesModel && filesModel->count() > 0)
    {
        row = 0;
    }
    if (row < 0 || !fileList || !filesModel)
    {
        pendingFilePath.clear();
        loadDiff();
        return;
    }

    const QModelIndex source = filesModel->index(row, 0);
    const QModelIndex wanted = fileProxy ? fileProxy->mapFromSource(source) : source;
    if (!wanted.isValid())
    {
        pendingFilePath.clear();
        loadDiff();
        return;
    }

    {
        const QSignalBlocker blocker { fileList->selectionModel() };
        fileList->setCurrentIndex(wanted);
        fileList->scrollTo(wanted);
    }
    handleFileSelection();
}

void SuVcsHistoryViewPrivate::handleFileSelection()
{
    pendingFilePath = currentFilePath();
    loadDiff();
    updateActions();
}

void SuVcsHistoryViewPrivate::buildCommitFileSides(const SuVcsCommitEntry& entry,
                                                   const SuVcsCommitFile& file,
                                                   SuVcsHistoryView::CompareSide* left,
                                                   SuVcsHistoryView::CompareSide* right) const
{
    const QString baseId = entry.parents.isEmpty() ? QString {} : entry.parents.first();
    const bool renamed = file.kind == SuVcsChangeKind::Renamed || file.kind == SuVcsChangeKind::Copied;
    const QString leftRelative = renamed && !file.originalPath.isEmpty() ? file.originalPath : file.path;

    SuVcsHistoryView::CompareSide leftSide;
    leftSide.path = absolutePathFor(root, leftRelative);
    leftSide.revision = SuVcsRevision::Commit;
    leftSide.revisionId = baseId;

    SuVcsHistoryView::CompareSide rightSide;
    rightSide.path = absolutePathFor(root, file.path);
    rightSide.revision = SuVcsRevision::Commit;
    rightSide.revisionId = entry.id;

    if (baseId.isEmpty() || file.kind == SuVcsChangeKind::Added)
    {
        // The root commit, or an added file: there is no left object at all.
        leftSide.path.clear();
        leftSide.revision = SuVcsRevision::Empty;
        leftSide.revisionId.clear();
    }
    if (file.kind == SuVcsChangeKind::Deleted)
    {
        // The commit has no right object; the path stays so the pane label and the working-tree
        // comparison keep naming the file.
        rightSide.revision = SuVcsRevision::Empty;
        rightSide.revisionId.clear();
    }

    *left = leftSide;
    *right = rightSide;
}

void SuVcsHistoryViewPrivate::loadDiff()
{
    if (!diff)
    {
        return;
    }
    const SuVcsCommitEntry* entry = currentEntry();
    const SuVcsCommitFile* file = currentFile();
    if (!entry || !file)
    {
        diff->setTarget(root, {}, {});
        return;
    }

    SuVcsHistoryView::CompareSide left;
    SuVcsHistoryView::CompareSide right;
    buildCommitFileSides(*entry, *file, &left, &right);

    diff->setService(service);
    diff->setTarget(root, { left.path, left.revision, left.revisionId },
                    { right.path, right.revision, right.revisionId });
}

void SuVcsHistoryViewPrivate::resetContent()
{
    pendingCommitId.clear();
    pendingFilePath.clear();
    clearSelectionContent();
}

void SuVcsHistoryViewPrivate::clearSelectionContent()
{
    commitFiles = {};
    if (commitModel)
    {
        commitModel->clearCommitEntries();
    }
    if (filesModel)
    {
        filesModel->clearFiles();
    }
    updateFilesLabel();
    if (diff)
    {
        diff->setTarget(root, {}, {});
    }
}

void SuVcsHistoryViewPrivate::updateHeader()
{
    if (!header)
    {
        return;
    }
    if (root.isEmpty())
    {
        header->setText(SuVcsHistoryView::tr("No target selected"));
        header->setToolTip({});
        return;
    }

    const QString repositoryName = QFileInfo { root }.fileName();
    if (targetPath.isEmpty())
    {
        header->setText(repositoryName.isEmpty() ? SuVcsHistoryView::tr("Repository") :
                                                   SuVcsHistoryView::tr("Repository: %1").arg(repositoryName));
        header->setToolTip(QDir::toNativeSeparators(root));
        return;
    }

    const QString relative = QDir { root }.relativeFilePath(targetPath);
    header->setText(repositoryName.isEmpty() ? SuVcsHistoryView::tr("File: %1").arg(relative) :
                                               SuVcsHistoryView::tr("File: %1  [%2]").arg(relative, repositoryName));
    header->setToolTip(QDir::toNativeSeparators(targetPath));
}

void SuVcsHistoryViewPrivate::updateFilesLabel()
{
    if (!filesLabel)
    {
        return;
    }
    if (!commitFiles.success)
    {
        return;
    }
    filesLabel->setText(SuVcsHistoryView::tr("Files (%1)").arg(commitFiles.files.size()));
}

void SuVcsHistoryViewPrivate::updateStatus()
{
    if (status)
    {
        status->setText(message);
    }
}

void SuVcsHistoryViewPrivate::updateActions()
{
    const bool hasTarget = !root.isEmpty();
    if (refreshAction)
    {
        refreshAction->setEnabled(hasTarget && service != nullptr && !logPending);
    }
    if (loadMoreAction)
    {
        loadMoreAction->setEnabled(hasTarget && service != nullptr && hasMore && !logPending);
    }
    if (copyCommitAction)
    {
        copyCommitAction->setEnabled(currentEntry() != nullptr);
    }
    if (copyDetailsAction)
    {
        copyDetailsAction->setEnabled(currentEntry() != nullptr);
    }
    if (openFileAction)
    {
        const QString relative = currentFilePath();
        const QString absolute = absolutePathFor(root, relative);
        openFileAction->setEnabled(!absolute.isEmpty() && QFileInfo { absolute }.isFile());
    }

    // Both comparisons need the selected commit and one of its changed files; the history
    // view loads the file list for the selected commit, so this is normally true right after
    // the commit's files arrive.
    const SuVcsCommitFile* file = currentFile();
    const bool canCompare = currentEntry() != nullptr && file != nullptr;
    if (comparePreviousAction)
    {
        comparePreviousAction->setEnabled(canCompare);
    }
    if (compareWorkingAction)
    {
        compareWorkingAction->setEnabled(canCompare);
    }
    const bool canReadVersion = canCompare && file->kind != SuVcsChangeKind::Deleted && service != nullptr;
    if (cherryPickAction)
    {
        cherryPickAction->setEnabled(currentEntry() != nullptr);
    }
    if (revertAction)
    {
        revertAction->setEnabled(currentEntry() != nullptr);
    }
    if (tagAction)
    {
        tagAction->setEnabled(currentEntry() != nullptr);
    }
    if (openVersionAction)
    {
        openVersionAction->setEnabled(canReadVersion);
    }
    if (exportVersionAction)
    {
        exportVersionAction->setEnabled(canReadVersion);
    }
}

void SuVcsHistoryViewPrivate::applySplitterSizes()
{
    if (!splitterSizesPending)
    {
        return;
    }
    // A splitter in a hidden or not-yet-laid-out folder has no extent; QSplitter clamps every
    // requested size to its minimum. Wait for the first real show instead of losing the state.
    if (!mainSplitter || mainSplitter->width() <= 0 || mainSplitter->height() <= 0)
    {
        return;
    }
    if (savedMainSizes.size() == mainSplitter->count())
    {
        mainSplitter->setSizes(savedMainSizes);
    }
    if (bottomSplitter && savedBottomSizes.size() == bottomSplitter->count())
    {
        bottomSplitter->setSizes(savedBottomSizes);
    }
    splitterSizesPending = false;
}

void SuVcsHistoryViewPrivate::openSelectedFile()
{
    const QString relative = currentFilePath();
    const QString absolute = absolutePathFor(root, relative);
    if (absolute.isEmpty() || !QFileInfo { absolute }.isFile())
    {
        return;
    }
    if (auto* editors = SuServices::get<SuEditorService>())
    {
        editors->openFile(owner, absolute);
    }
}

void SuVcsHistoryViewPrivate::copySelectedCommit()
{
    const QString id = currentCommitId();
    if (!id.isEmpty() && QApplication::clipboard())
    {
        QApplication::clipboard()->setText(id);
    }
}

void SuVcsHistoryViewPrivate::copySelectedDetails()
{
    const int row = currentCommitRow();
    const QString detailsText = commitModel ? commitModel->detailsText(row) : QString {};
    if (!detailsText.isEmpty() && QApplication::clipboard())
    {
        QApplication::clipboard()->setText(detailsText);
    }
}

void SuVcsHistoryViewPrivate::compareWithPrevious()
{
    const SuVcsCommitEntry* entry = currentEntry();
    const SuVcsCommitFile* file = currentFile();
    if (!entry || !file)
    {
        return;
    }

    SuVcsHistoryView::CompareSide left;
    SuVcsHistoryView::CompareSide right;
    buildCommitFileSides(*entry, *file, &left, &right);
    emit owner->compareRequested(root, left, right);
}

void SuVcsHistoryViewPrivate::compareWithWorkingTree()
{
    const SuVcsCommitEntry* entry = currentEntry();
    const SuVcsCommitFile* file = currentFile();
    if (!entry || !file)
    {
        return;
    }

    SuVcsHistoryView::CompareSide commitSide;
    SuVcsHistoryView::CompareSide unusedPrevious;
    buildCommitFileSides(*entry, *file, &unusedPrevious, &commitSide);

    SuVcsHistoryView::CompareSide workingSide;
    workingSide.path = absolutePathFor(root, file->path);
    workingSide.revision = SuVcsRevision::WorkTree;

    emit owner->compareRequested(root, commitSide, workingSide);
}

void SuVcsHistoryViewPrivate::openThisVersion()
{
    const SuVcsCommitEntry* entry = currentEntry();
    const SuVcsCommitFile* file = currentFile();
    if (!entry || !file || file->kind == SuVcsChangeKind::Deleted)
    {
        return;
    }
    if (!resolveService())
    {
        return;
    }

    const QString path = absolutePathFor(root, file->path);
    if (path.isEmpty())
    {
        return;
    }

    openVersionPath = path;
    openVersionCommit = entry->id;
    openVersionLabel = entry->shortId.isEmpty() ? entry->id.left(7) : entry->shortId;
    openVersionRequestId = service->requestFileContent({ root, path, SuVcsRevision::Commit, entry->id });
}

void SuVcsHistoryViewPrivate::exportThisVersion()
{
    const SuVcsCommitEntry* entry = currentEntry();
    const SuVcsCommitFile* file = currentFile();
    if (!entry || !file || file->kind == SuVcsChangeKind::Deleted)
    {
        return;
    }
    if (!resolveService())
    {
        return;
    }

    const QString path = absolutePathFor(root, file->path);
    if (path.isEmpty())
    {
        return;
    }

    exportVersionPath = path;
    exportVersionCommit = entry->id;
    exportVersionLabel = entry->shortId.isEmpty() ? entry->id.left(7) : entry->shortId;
    exportVersionRequestId = service->requestFileContent({ root, path, SuVcsRevision::Commit, entry->id });
}

void SuVcsHistoryViewPrivate::handleVersionContent(const SuVcsFileContent& content)
{
    if (content.id == 0)
    {
        return;
    }
    if (content.id == openVersionRequestId)
    {
        openVersionRequestId = 0;
        if (!content.error.isEmpty())
        {
            postWarning(SuVcsHistoryView::tr("Could not open the version: %1").arg(content.error));
            return;
        }
        if (content.binary)
        {
            postWarning(SuVcsHistoryView::tr("Binary files cannot be opened as text."));
            return;
        }
        if (content.tooLarge)
        {
            postWarning(SuVcsHistoryView::tr("The file is too large to open (limit: %1 MiB).")
                            .arg(SuVcsContentLimits::MaxBytes / (1024 * 1024)));
            return;
        }
        if (!content.exists)
        {
            postWarning(SuVcsHistoryView::tr("The file does not exist in this commit."));
            return;
        }

        emit owner->openVersionRequested(
            openVersionPath, openVersionCommit, openVersionLabel, content.text,
            SuVcsHistoryView::tr("Historical version from commit %1 — read-only.").arg(openVersionLabel));
        return;
    }

    if (content.id == exportVersionRequestId)
    {
        exportVersionRequestId = 0;
        writeExportedVersion(content);
    }
}

QString SuVcsHistoryViewPrivate::exportedFileName(const QString& path, const QString& revisionLabel) const
{
    const QFileInfo info { path };
    const QString base = info.completeBaseName().isEmpty() ? QStringLiteral("version") : info.completeBaseName();
    const QString suffix = info.completeSuffix();
    return suffix.isEmpty() ? QStringLiteral("%1-%2").arg(base, revisionLabel) :
                              QStringLiteral("%1-%2.%3").arg(base, revisionLabel, suffix);
}

void SuVcsHistoryViewPrivate::writeExportedVersion(const SuVcsFileContent& content)
{
    if (!content.error.isEmpty())
    {
        postWarning(SuVcsHistoryView::tr("Could not export the version: %1").arg(content.error));
        return;
    }
    if (content.binary)
    {
        // The content API answers binary sides with no text; exporting raw bytes would need a
        // separate contract, so this stays a documented limitation.
        postWarning(SuVcsHistoryView::tr("Binary files cannot be exported from the History view."));
        return;
    }
    if (content.tooLarge)
    {
        postWarning(SuVcsHistoryView::tr("The file is too large to export (limit: %1 MiB).")
                        .arg(SuVcsContentLimits::MaxBytes / (1024 * 1024)));
        return;
    }
    if (!content.exists)
    {
        postWarning(SuVcsHistoryView::tr("The file does not exist in this commit."));
        return;
    }

    const QFileInfo info { exportVersionPath };
    const QString directory = info.absolutePath().isEmpty() ? root : info.absolutePath();
    const QString suggested = QDir { directory }.filePath(exportedFileName(exportVersionPath, exportVersionLabel));
    QString target;
    if (exportPathChooser)
    {
        target = exportPathChooser(suggested);
    }
    else
    {
        target = QFileDialog::getSaveFileName(owner, SuVcsHistoryView::tr("Export Version"), suggested,
                                              SuVcsHistoryView::tr("All Files (*)"));
    }
    if (target.isEmpty())
    {
        return;
    }

    QSaveFile file { target };
    if (!file.open(QIODevice::WriteOnly))
    {
        postWarning(
            SuVcsHistoryView::tr("Could not write %1: %2").arg(QDir::toNativeSeparators(target), file.errorString()));
        return;
    }
    const QByteArray bytes = content.text.toUtf8();
    if (file.write(bytes) != bytes.size() || !file.commit())
    {
        postWarning(
            SuVcsHistoryView::tr("Could not write %1: %2").arg(QDir::toNativeSeparators(target), file.errorString()));
        return;
    }
    postInformation(SuVcsHistoryView::tr("Exported %1.").arg(QDir::toNativeSeparators(target)));
}

void SuVcsHistoryViewPrivate::buildActions()
{
    if (comparePreviousAction)
    {
        return;
    }

    comparePreviousAction = new QAction { owner };
    comparePreviousAction->setObjectName(QStringLiteral("historyComparePrevious"));
    comparePreviousAction->setIcon(SuIcons::icon(SuIconNames::GitCompare));
    QObject::connect(comparePreviousAction, &QAction::triggered, owner, [this]()
    {
        compareWithPrevious();
    });

    compareWorkingAction = new QAction { owner };
    compareWorkingAction->setObjectName(QStringLiteral("historyCompareWorking"));
    compareWorkingAction->setIcon(SuIcons::icon(SuIconNames::GitCompare));
    QObject::connect(compareWorkingAction, &QAction::triggered, owner, [this]()
    {
        compareWithWorkingTree();
    });

    openVersionAction = new QAction { owner };
    openVersionAction->setObjectName(QStringLiteral("historyOpenThisVersion"));
    openVersionAction->setIcon(SuIcons::icon(SuIconNames::FileCode));
    QObject::connect(openVersionAction, &QAction::triggered, owner, [this]()
    {
        openThisVersion();
    });

    cherryPickAction = new QAction { owner };
    cherryPickAction->setObjectName(QStringLiteral("historyCherryPick"));
    cherryPickAction->setIcon(SuIcons::icon(SuIconNames::GitCommit));
    QObject::connect(cherryPickAction, &QAction::triggered, owner, [this]()
    {
        if (const SuVcsCommitEntry* entry = currentEntry())
        {
            emit owner->commitActionRequested(root, entry->id, SuVcsCommitAction::CherryPick);
        }
    });

    revertAction = new QAction { owner };
    revertAction->setObjectName(QStringLiteral("historyRevertCommit"));
    revertAction->setIcon(SuIcons::icon(SuIconNames::Undo));
    QObject::connect(revertAction, &QAction::triggered, owner, [this]()
    {
        if (const SuVcsCommitEntry* entry = currentEntry())
        {
            emit owner->commitActionRequested(root, entry->id, SuVcsCommitAction::Revert);
        }
    });

    tagAction = new QAction { owner };
    tagAction->setObjectName(QStringLiteral("historyCreateTag"));
    tagAction->setIcon(SuIcons::icon(SuIconNames::Tag));
    QObject::connect(tagAction, &QAction::triggered, owner, [this]()
    {
        if (const SuVcsCommitEntry* entry = currentEntry())
        {
            emit owner->tagRequested(root, entry->id);
        }
    });

    exportVersionAction = new QAction { owner };
    exportVersionAction->setObjectName(QStringLiteral("historyExportThisVersion"));
    exportVersionAction->setIcon(SuIcons::icon(SuIconNames::Export));
    QObject::connect(exportVersionAction, &QAction::triggered, owner, [this]()
    {
        exportThisVersion();
    });
}

void SuVcsHistoryViewPrivate::buildToolBar()
{
    if (toolBar)
    {
        return;
    }
    buildActions();

    toolBar = new SuToolBar { owner };
    toolBar->setObjectName(QStringLiteral("historyToolBar"));
    toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolBar->setMovable(false);
    toolBar->setFloatable(false);

    refreshAction = new QAction { owner };
    refreshAction->setObjectName(QStringLiteral("historyRefresh"));
    refreshAction->setIcon(SuIcons::icon(SuIconNames::Refresh));
    QObject::connect(refreshAction, &QAction::triggered, owner, [this]()
    {
        owner->refresh();
    });
    toolBar->addAction(refreshAction);

    copyCommitAction = new QAction { owner };
    copyCommitAction->setObjectName(QStringLiteral("historyCopyCommit"));
    copyCommitAction->setIcon(SuIcons::icon(SuIconNames::Copy));
    QObject::connect(copyCommitAction, &QAction::triggered, owner, [this]()
    {
        copySelectedCommit();
    });
    toolBar->addAction(copyCommitAction);

    copyDetailsAction = new QAction { owner };
    copyDetailsAction->setObjectName(QStringLiteral("historyCopyDetails"));
    copyDetailsAction->setIcon(SuIcons::icon(SuIconNames::Copy));
    QObject::connect(copyDetailsAction, &QAction::triggered, owner, [this]()
    {
        copySelectedDetails();
    });
    toolBar->addAction(copyDetailsAction);

    openFileAction = new QAction { owner };
    openFileAction->setObjectName(QStringLiteral("historyOpenFile"));
    openFileAction->setIcon(SuIcons::icon(SuIconNames::FileCode));
    QObject::connect(openFileAction, &QAction::triggered, owner, [this]()
    {
        openSelectedFile();
    });
    toolBar->addAction(openFileAction);

    loadMoreAction = new QAction { owner };
    loadMoreAction->setObjectName(QStringLiteral("historyLoadMore"));
    loadMoreAction->setIcon(SuIcons::icon(SuIconNames::ArrowDown));
    QObject::connect(loadMoreAction, &QAction::triggered, owner, [this]()
    {
        owner->loadMore();
    });
    toolBar->addAction(loadMoreAction);

    toolBar->addSeparator();

    unifiedDiffAction = new QAction { owner };
    unifiedDiffAction->setObjectName(QStringLiteral("historyUnifiedDiff"));
    unifiedDiffAction->setIcon(SuIcons::icon(SuIconNames::Diff));
    unifiedDiffAction->setCheckable(true);
    unifiedDiffAction->setChecked(diff && diff->layout() == SuDiffView::Layout::Unified);
    QObject::connect(unifiedDiffAction, &QAction::toggled, owner, [this](bool unified)
    {
        if (!diff)
        {
            return;
        }
        diff->setPresentation(unified ? SuDiffView::Layout::Unified : SuDiffView::Layout::SideBySide,
                              diff->isCompactMode());
        unifiedDiffAction->setToolTip(unified ? SuVcsHistoryView::tr("Switch to side-by-side diff") :
                                                SuVcsHistoryView::tr("Switch to unified diff"));
    });
    toolBar->addAction(unifiedDiffAction);

    collapseUnchangedAction = new QAction { owner };
    collapseUnchangedAction->setObjectName(QStringLiteral("historyCollapseUnchanged"));
    collapseUnchangedAction->setIcon(SuIcons::icon(SuIconNames::Fold));
    collapseUnchangedAction->setCheckable(true);
    collapseUnchangedAction->setChecked(diff && diff->isCompactMode());
    QObject::connect(collapseUnchangedAction, &QAction::toggled, owner, [this](bool compact)
    {
        if (!diff)
        {
            return;
        }
        diff->setPresentation(diff->layout(), compact);
    });
    toolBar->addAction(collapseUnchangedAction);

    retranslate();
    updateActions();
}

void SuVcsHistoryViewPrivate::syncDiffPresentationActions()
{
    if (!diff)
    {
        return;
    }
    if (unifiedDiffAction)
    {
        const QSignalBlocker blocker { unifiedDiffAction };
        const bool unified = diff->layout() == SuDiffView::Layout::Unified;
        unifiedDiffAction->setChecked(unified);
        unifiedDiffAction->setToolTip(unified ? SuVcsHistoryView::tr("Switch to side-by-side diff") :
                                                SuVcsHistoryView::tr("Switch to unified diff"));
    }
    if (collapseUnchangedAction)
    {
        const QSignalBlocker blocker { collapseUnchangedAction };
        collapseUnchangedAction->setChecked(diff->isCompactMode());
    }
}

void SuVcsHistoryViewPrivate::buildCommitContextMenu(QMenu* menu) const
{
    // Commit-level actions only. The comparison/open-version/export entries need the selected
    // changed file, so they belong to the file list's menu, not here.
    menu->addAction(cherryPickAction);
    menu->addAction(revertAction);
    menu->addAction(tagAction);
    menu->addSeparator();
    menu->addAction(copyCommitAction);
    menu->addAction(copyDetailsAction);
    menu->addSeparator();
    menu->addAction(loadMoreAction);
    menu->addAction(refreshAction);
}

void SuVcsHistoryViewPrivate::buildFileContextMenu(QMenu* menu) const
{
    // File-level actions only: they read the file selected in the file list.
    menu->addAction(comparePreviousAction);
    menu->addAction(compareWorkingAction);
    menu->addSeparator();
    menu->addAction(openFileAction);
    menu->addAction(openVersionAction);
    menu->addAction(exportVersionAction);
}

void SuVcsHistoryViewPrivate::retranslate()
{
    if (refreshAction)
    {
        refreshAction->setText(SuVcsHistoryView::tr("Refresh"));
        refreshAction->setToolTip(SuVcsHistoryView::tr("Refresh the history"));
        refreshAction->setStatusTip(SuVcsHistoryView::tr("Read the file's history again."));
    }
    if (copyCommitAction)
    {
        copyCommitAction->setText(SuVcsHistoryView::tr("Copy Commit ID"));
        copyCommitAction->setToolTip(SuVcsHistoryView::tr("Copy the selected commit id"));
        copyCommitAction->setStatusTip(SuVcsHistoryView::tr("Put the full commit id on the clipboard."));
    }
    if (copyDetailsAction)
    {
        copyDetailsAction->setText(SuVcsHistoryView::tr("Copy Commit Details"));
        copyDetailsAction->setToolTip(SuVcsHistoryView::tr("Copy the selected commit's metadata and message"));
        copyDetailsAction->setStatusTip(
            SuVcsHistoryView::tr("Put the same text the commit tooltip shows on the clipboard."));
    }
    if (openFileAction)
    {
        openFileAction->setText(SuVcsHistoryView::tr("Open File"));
        openFileAction->setToolTip(SuVcsHistoryView::tr("Open the selected file in the editor"));
        openFileAction->setStatusTip(SuVcsHistoryView::tr("Open the selected file's working-copy version."));
    }
    if (comparePreviousAction)
    {
        comparePreviousAction->setText(SuVcsHistoryView::tr("Compare With Previous Version"));
        comparePreviousAction->setToolTip(
            SuVcsHistoryView::tr("Compare the selected file at this commit with its first parent"));
        comparePreviousAction->setStatusTip(
            SuVcsHistoryView::tr("Open a diff of the selected file against the version before this commit."));
    }
    if (compareWorkingAction)
    {
        compareWorkingAction->setText(SuVcsHistoryView::tr("Compare With Working Tree"));
        compareWorkingAction->setToolTip(
            SuVcsHistoryView::tr("Compare the selected file at this commit with the working-tree version"));
        compareWorkingAction->setStatusTip(
            SuVcsHistoryView::tr("Open a diff of the selected file against the file on disk."));
    }
    if (cherryPickAction)
    {
        cherryPickAction->setText(SuVcsHistoryView::tr("Cherry Pick Commit"));
        cherryPickAction->setToolTip(SuVcsHistoryView::tr("Apply the selected commit to the current branch"));
        cherryPickAction->setStatusTip(SuVcsHistoryView::tr("Replay the selected commit on the current HEAD."));
    }
    if (revertAction)
    {
        revertAction->setText(SuVcsHistoryView::tr("Revert Commit"));
        revertAction->setToolTip(SuVcsHistoryView::tr("Create a commit that undoes the selected commit"));
        revertAction->setStatusTip(SuVcsHistoryView::tr("Apply the inverse of the selected commit."));
    }
    if (tagAction)
    {
        tagAction->setText(SuVcsHistoryView::tr("Create Tag..."));
        tagAction->setToolTip(SuVcsHistoryView::tr("Create a tag at the selected commit"));
        tagAction->setStatusTip(SuVcsHistoryView::tr("Ask for a name and create a lightweight tag at this commit."));
    }
    if (openVersionAction)
    {
        openVersionAction->setText(SuVcsHistoryView::tr("Open This Version"));
        openVersionAction->setToolTip(
            SuVcsHistoryView::tr("Open the selected file as it was in this commit (read-only)"));
        openVersionAction->setStatusTip(
            SuVcsHistoryView::tr("Open a read-only tab with the selected file's content at this commit."));
    }
    if (exportVersionAction)
    {
        exportVersionAction->setText(SuVcsHistoryView::tr("Export This Version..."));
        exportVersionAction->setToolTip(
            SuVcsHistoryView::tr("Write the selected file as it was in this commit to disk"));
        exportVersionAction->setStatusTip(
            SuVcsHistoryView::tr("Export a text copy of the selected file at this commit."));
    }
    if (loadMoreAction)
    {
        loadMoreAction->setText(SuVcsHistoryView::tr("Load More"));
        loadMoreAction->setToolTip(SuVcsHistoryView::tr("Load the next page of commits"));
        loadMoreAction->setStatusTip(SuVcsHistoryView::tr("Ask for the commits after the ones already listed."));
    }
    if (unifiedDiffAction)
    {
        unifiedDiffAction->setText(SuVcsHistoryView::tr("Unified Diff"));
        unifiedDiffAction->setToolTip(diff && diff->layout() == SuDiffView::Layout::Unified ?
                                          SuVcsHistoryView::tr("Switch to side-by-side diff") :
                                          SuVcsHistoryView::tr("Switch to unified diff"));
        unifiedDiffAction->setStatusTip(SuVcsHistoryView::tr("Toggle the unified diff layout"));
    }
    if (collapseUnchangedAction)
    {
        collapseUnchangedAction->setText(SuVcsHistoryView::tr("Collapse Unchanged"));
        collapseUnchangedAction->setToolTip(
            SuVcsHistoryView::tr("Hide long runs of unchanged lines; click a collapsed row to expand that run"));
        collapseUnchangedAction->setStatusTip(SuVcsHistoryView::tr("Collapse long unchanged runs in the inline diff"));
    }
    if (filesModel)
    {
        filesModel->retranslate();
    }
    if (filesLabel && commitFiles.success)
    {
        filesLabel->setText(SuVcsHistoryView::tr("Files (%1)").arg(commitFiles.files.size()));
    }
    else if (filesLabel && !filesPending)
    {
        filesLabel->setText(SuVcsHistoryView::tr("Files"));
    }
}

// -----------------------------------------------------------------------------

SuVcsHistoryView::SuVcsHistoryView(QWidget* parent) :
    SuTableView { parent }, impl { new SuVcsHistoryViewPrivate { this } }
{
    setObjectName(QStringLiteral("vcsHistoryView"));
}

SuVcsHistoryView::~SuVcsHistoryView()
{
    delete impl;
    impl = nullptr;
}

void SuVcsHistoryView::setFilesModel(SuVcsCommitFilesModel* model, QcwTreeProxyModel* proxy)
{
    impl->filesModel = model;
    impl->fileProxy = proxy;
    if (impl->filesModel)
    {
        impl->filesModel->setRepositoryRoot(impl->root);
    }
}

bool SuVcsHistoryView::postSetupUi()
{
    impl->commitModel = qobject_cast<SuVcsHistoryModel*>(sourceModel());
    if (!impl->commitModel || !impl->filesModel)
    {
        return false;
    }
    impl->commitTable = internalView();
    impl->commitProxy = qobject_cast<QcwTableProxyModel*>(internalView()->model());
    impl->mainSplitter = splitter();
    impl->mainSplitter->setOrientation(Qt::Orientation::Vertical);

    auto headerLayout = new QHBoxLayout;
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(6);

    impl->header = new QLabel { this };
    impl->header->setObjectName(QStringLiteral("historyHeader"));
    impl->header->setTextFormat(Qt::PlainText);
    impl->header->setContentsMargins(6, 3, 6, 3);
    impl->header->setSizePolicy(QSizePolicy::Policy::Preferred, QSizePolicy::Policy::Preferred);
    impl->header->setTextInteractionFlags(Qt::TextSelectableByMouse);
    headerLayout->addWidget(impl->header);

    auto line1 = new QFrame { this };
    line1->setFrameShape(QFrame::Shape::VLine);
    line1->setFrameShadow(QFrame::Shadow::Sunken);
    line1->setFixedHeight(16);
    headerLayout->addWidget(line1);

    impl->status = new QLabel { this };
    impl->status->setObjectName(QStringLiteral("historyStatus"));
    impl->status->setTextFormat(Qt::PlainText);
    impl->status->setContentsMargins(6, 3, 6, 3);
    impl->status->setSizePolicy(QSizePolicy::Policy::Expanding, QSizePolicy::Policy::Preferred);
    impl->status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    headerLayout->addWidget(impl->status);

    mainLayout()->insertLayout(0, headerLayout);

    auto bottomSplitter = new QcwSplitter { impl->mainSplitter };
    bottomSplitter->setObjectName(QStringLiteral("historyBottomSplitter"));
    bottomSplitter->setOrientation(Qt::Orientation::Horizontal);
    bottomSplitter->setChildrenCollapsible(false);
    impl->bottomSplitter = bottomSplitter;

    impl->diff = new SuVcsDiffView { bottomSplitter };
    impl->diff->setObjectName(QStringLiteral("historyDiff"));
    impl->diff->setMinimumHeight(120);
    // The nested diff is not a tab: QcwWindow is not there to place its top-right toolbar, so
    // the orphan toolbar would paint over the diff header. Hide it; F7/Shift+F7 still work, and
    // the standalone diff tabs opened by the compare actions show their own toolbar.
    impl->diff->topRightToolBar()->hide();
    // The History pane is short on space: start with the one-lane unified layout and the long
    // unchanged runs collapsed. This is view-local (setPresentation does not write the shared
    // diff preference), and the two toolbar actions below toggle it.
    impl->diff->setPresentation(SuDiffView::Layout::Unified, true);
    bottomSplitter->addWidget(impl->diff);

    auto* filePane = new QWidget { bottomSplitter };
    filePane->setMinimumWidth(220);
    auto* fileLayout = new QVBoxLayout { filePane };
    fileLayout->setContentsMargins(0, 0, 0, 0);
    fileLayout->setSpacing(0);

    impl->filesLabel = new QLabel { filePane };
    impl->filesLabel->setObjectName(QStringLiteral("historyFilesLabel"));
    impl->filesLabel->setTextFormat(Qt::PlainText);
    impl->filesLabel->setContentsMargins(6, 3, 6, 3);
    fileLayout->addWidget(impl->filesLabel);

    impl->fileList = new QcwTreeView { filePane };
    impl->fileList->setObjectName(QStringLiteral("historyFiles"));
    impl->fileList->setRootIsDecorated(false);
    impl->fileList->setSelectionMode(QAbstractItemView::SingleSelection);
    impl->fileList->setSelectionBehavior(QAbstractItemView::SelectRows);
    impl->fileList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    impl->fileList->header()->setVisible(false);
    // The commit's file order is the backend's path order; sorting would hide it and make the
    // "first changed file" the view selects depend on the header state. Turn it off before the
    // model arrives, otherwise the view sorts once on setModel().
    impl->fileList->setSortable(false);
    if (!impl->fileList->setModels(impl->filesModel, impl->fileProxy))
    {
        return false;
    }
    fileLayout->addWidget(impl->fileList);
    bottomSplitter->addWidget(filePane);
    bottomSplitter->setStretchFactor(0, 3);
    bottomSplitter->setStretchFactor(1, 1);

    impl->mainSplitter->addWidget(bottomSplitter);
    impl->mainSplitter->setStretchFactor(0, 2);
    impl->mainSplitter->setStretchFactor(1, 3);

    auto view = internalView();
    view->setItemDelegateForColumn(0, new RefPillDelegate { view });
    view->setShowGrid(false);

    QObject::connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]()
    {
        impl->handleCommitSelection();
    });
    
    QObject::connect(impl->fileList->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]()
    {
        impl->handleFileSelection();
    });
    
    QObject::connect(impl->fileList, &QTreeView::doubleClicked, this, [this]()
    {
        impl->openSelectedFile();
    });

    impl->buildActions();
    impl->buildToolBar();
    impl->syncDiffPresentationActions();
    impl->updateHeader();
    impl->message = tr("Open a file's history from the Git menu.");
    impl->updateStatus();
    impl->updateActions();

    return true;
}

void SuVcsHistoryView::prepareExtraActions()
{
    impl->buildActions();
    impl->buildToolBar();

    impl->buildCommitContextMenu(contextMenu());

    if (impl->fileList)
    {
        // Each widget gets the menu that matches what its selection means: commit-level actions
        // on the commit table, file/diff actions on the changed-files list. They also need
        // separate QMenu objects because QcwTableView and QcwTreeView append their own standard
        // entries to whatever menu they are given.
        impl->fileContextMenu = new QMenu { this };
        impl->fileContextMenu->setObjectName(QStringLiteral("historyFileContextMenu"));
        impl->buildFileContextMenu(impl->fileContextMenu);
        impl->fileList->setContextMenu(impl->fileContextMenu);
    }
}

void SuVcsHistoryView::updateActionsState()
{
    impl->updateActions();
}

void SuVcsHistoryView::setService(SuVcsService* service)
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
    impl->serviceConnected = false;
    impl->resolveService();
    if (!impl->targetPath.isEmpty() || !impl->root.isEmpty())
    {
        impl->requestLog();
    }
}

void SuVcsHistoryView::setTarget(const QString& repositoryRoot, const QString& absolutePath)
{
    const QString newRoot = cleanedPath(repositoryRoot);
    const QString newPath = cleanedPath(absolutePath);
    const bool sameTarget = (newRoot == impl->root && newPath == impl->targetPath);

    impl->root = newRoot;
    impl->targetPath = newPath;
    if (impl->filesModel)
    {
        impl->filesModel->setRepositoryRoot(newRoot);
    }
    if (!sameTarget)
    {
        impl->pendingCommitId.clear();
        impl->requestedCommitId.clear();
        impl->pendingFilePath.clear();
        impl->hasMore = false;
        impl->resetContent();
    }
    impl->requestLog();
}

QString SuVcsHistoryView::repositoryRoot() const
{
    return impl->root;
}

QString SuVcsHistoryView::path() const
{
    return impl->targetPath;
}

void SuVcsHistoryView::loadMore()
{
    if (impl->logPending || !impl->hasMore || impl->root.isEmpty())
    {
        return;
    }
    impl->requestLog(SuVcsHistoryViewPrivate::LogLoad::Append);
}

void SuVcsHistoryView::refresh()
{
    impl->requestLog();
}

void SuVcsHistoryView::revealCommit(const QString& commitId)
{
    if (!impl || commitId.isEmpty())
    {
        return;
    }
    if (impl->logPending)
    {
        // The outstanding log answer will select this id instead of the previous selection.
        impl->pendingCommitId = commitId;
        return;
    }
    impl->requestedCommitId = commitId;
    refresh();
}

void SuVcsHistoryView::setHighlightFunction(HighlightFunction function)
{
    impl->highlightFunction = std::move(function);
    if (impl->diff)
    {
        impl->diff->setHighlightFunction(impl->highlightFunction);
    }
}

void SuVcsHistoryView::setExportPathChooser(ExportPathChooser chooser)
{
    impl->exportPathChooser = std::move(chooser);
}

QToolBar* SuVcsHistoryView::topRightToolBar() const
{
    impl->buildToolBar();
    return impl->toolBar;
}

void SuVcsHistoryView::saveExtraState(QVariantMap& state) const
{
    SuTableView::saveExtraState(state);
    if (!impl)
    {
        return;
    }
    state.insert(QStringLiteral("historyRoot"), impl->root);
    state.insert(QStringLiteral("historyPath"), impl->targetPath);
    if (impl->mainSplitter)
    {
        state.insert(QStringLiteral("historyMainSizes"), sizesToVariantList(impl->mainSplitter->sizes()));
    }
    if (impl->bottomSplitter)
    {
        state.insert(QStringLiteral("historyBottomSizes"), sizesToVariantList(impl->bottomSplitter->sizes()));
    }
    if (impl->diff)
    {
        state.insert(QStringLiteral("historyUnifiedDiff"), impl->diff->layout() == SuDiffView::Layout::Unified);
        state.insert(QStringLiteral("historyCollapseUnchanged"), impl->diff->isCompactMode());
    }
}

void SuVcsHistoryView::restoreExtraState(const QVariantMap& state)
{
    SuTableView::restoreExtraState(state);
    if (!impl)
    {
        return;
    }
    impl->savedMainSizes = variantListToSizes(state.value(QStringLiteral("historyMainSizes")).toList());
    impl->savedBottomSizes = variantListToSizes(state.value(QStringLiteral("historyBottomSizes")).toList());
    impl->splitterSizesPending = true;
    if (isVisible())
    {
        QTimer::singleShot(0, this, [this]()
        {
            impl->applySplitterSizes();
        });
    }

    // The embedded diff starts unified + collapsed; a saved session restores the user's own
    // choice. The keys are absent for a state written before the two actions existed, so the
    // view-local default stays in place then.
    if (impl->diff && (state.contains(QStringLiteral("historyUnifiedDiff")) ||
                       state.contains(QStringLiteral("historyCollapseUnchanged"))))
    {
        const bool unified =
            state.value(QStringLiteral("historyUnifiedDiff"), impl->diff->layout() == SuDiffView::Layout::Unified)
                .toBool();
        const bool compact =
            state.value(QStringLiteral("historyCollapseUnchanged"), impl->diff->isCompactMode()).toBool();
        impl->diff->setPresentation(unified ? SuDiffView::Layout::Unified : SuDiffView::Layout::SideBySide, compact);
        impl->syncDiffPresentationActions();
    }

    const QString savedRoot = state.value(QStringLiteral("historyRoot")).toString();
    if (!savedRoot.isEmpty())
    {
        // The repository may not be discovered yet; requestLog() waits for
        // repositoriesChanged() instead of reporting an unknown repository.
        impl->restorePending = true;
        setTarget(savedRoot, state.value(QStringLiteral("historyPath")).toString());
    }
}

void SuVcsHistoryView::showEvent(QShowEvent* event)
{
    SuTableView::showEvent(event);
    if (impl && impl->splitterSizesPending)
    {
        QTimer::singleShot(0, this, [this]()
        {
            impl->applySplitterSizes();
        });
    }
}

void SuVcsHistoryView::retranslateUi()
{
    SuTableView::retranslateUi();
    impl->retranslate();
    impl->updateHeader();
    impl->updateFilesLabel();
}

QT_END_NAMESPACE
