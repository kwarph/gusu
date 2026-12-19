// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsStashDialog.h"

#include "SuItemViewDefaults.h"
#include "SuVcsService.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{

constexpr int StashIndexRole = Qt::UserRole + 1;
constexpr int StashIdRole = Qt::UserRole + 2;
constexpr int StashFilePathRole = Qt::UserRole + 3;
constexpr int StashOriginalPathRole = Qt::UserRole + 4;

QString formatDate(const QDateTime& utc)
{
    if (!utc.isValid())
    {
        return {};
    }
    return utc.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}
QString changeLabel(SuVcsChangeKind kind)
{
    switch (kind)
    {
    case SuVcsChangeKind::Added:
        return SuVcsStashDialog::tr("Added");
    case SuVcsChangeKind::Modified:
        return SuVcsStashDialog::tr("Modified");
    case SuVcsChangeKind::Deleted:
        return SuVcsStashDialog::tr("Deleted");
    case SuVcsChangeKind::Renamed:
        return SuVcsStashDialog::tr("Renamed");
    case SuVcsChangeKind::Copied:
        return SuVcsStashDialog::tr("Copied");
    case SuVcsChangeKind::TypeChanged:
        return SuVcsStashDialog::tr("Type changed");
    case SuVcsChangeKind::Unmerged:
        return SuVcsStashDialog::tr("Unmerged");
    case SuVcsChangeKind::Untouched:
        break;
    default:
        break;
    }
    return {};
}

} // namespace

SuVcsStashDialog::SuVcsStashDialog(SuVcsService* service, const QString& repositoryRoot, QWidget* parent) :
    QDialog { parent }, mService { service }, mRoot { QDir::cleanPath(repositoryRoot) }
{
    setObjectName(QStringLiteral("vcsStashDialog"));
    setWindowTitle(tr("Stash Changes"));
    setModal(true);
    resize(620, 420);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    const QString name = QFileInfo { mRoot }.fileName();
    mHeader = new QLabel { this };
    mHeader->setObjectName(QStringLiteral("vcsStashHeader"));
    mHeader->setTextFormat(Qt::RichText);
    mHeader->setText(tr("<b>%1</b>").arg((name.isEmpty() ? mRoot : name).toHtmlEscaped()));
    mHeader->setToolTip(QDir::toNativeSeparators(mRoot));
    layout->addWidget(mHeader);

    auto* createRow = new QHBoxLayout { this };
    mMessage = new QLineEdit { this };
    mMessage->setObjectName(QStringLiteral("vcsStashMessage"));
    mMessage->setPlaceholderText(tr("Optional stash message"));
    createRow->addWidget(mMessage, 1);

    mIncludeUntracked = new QCheckBox { tr("Include untracked files"), this };
    mIncludeUntracked->setObjectName(QStringLiteral("vcsStashIncludeUntracked"));
    mIncludeUntracked->setChecked(true);
    createRow->addWidget(mIncludeUntracked);

    mStash = new QPushButton { tr("Stash Changes"), this };
    mStash->setObjectName(QStringLiteral("vcsStashPush"));
    createRow->addWidget(mStash);
    layout->addLayout(createRow);

    mList = new QTreeWidget { this };
    mList->setObjectName(QStringLiteral("vcsStashList"));
    mList->setColumnCount(3);
    mList->setHeaderLabels({ tr("Message"), tr("Date"), tr("Commit") });
    mList->setRootIsDecorated(false);
    mList->setAlternatingRowColors(true);
    mList->setAllColumnsShowFocus(true);
    mList->setSelectionMode(QAbstractItemView::SingleSelection);
    mList->setSelectionBehavior(QAbstractItemView::SelectRows);
    mList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    SuItemViewDefaults::apply(mList, this);
    mList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    mList->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    mList->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(mList, 1);

    mFilesLabel = new QLabel { tr("Changes in the selected stash:"), this };
    mFilesLabel->setObjectName(QStringLiteral("vcsStashFilesLabel"));
    layout->addWidget(mFilesLabel);

    mFiles = new QTreeWidget { this };
    mFiles->setObjectName(QStringLiteral("vcsStashFiles"));
    mFiles->setColumnCount(2);
    mFiles->setHeaderLabels({ tr("Status"), tr("File") });
    mFiles->setRootIsDecorated(false);
    mFiles->setAlternatingRowColors(true);
    mFiles->setAllColumnsShowFocus(true);
    mFiles->setSelectionMode(QAbstractItemView::SingleSelection);
    mFiles->setSelectionBehavior(QAbstractItemView::SelectRows);
    mFiles->setEditTriggers(QAbstractItemView::NoEditTriggers);
    SuItemViewDefaults::apply(mFiles, this);
    mFiles->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    mFiles->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    mFiles->setMaximumHeight(140);
    layout->addWidget(mFiles);

    auto* actions = new QHBoxLayout { this };
    mPop = new QPushButton { tr("Pop"), this };
    mPop->setObjectName(QStringLiteral("vcsStashPop"));
    mApply = new QPushButton { tr("Apply"), this };
    mApply->setObjectName(QStringLiteral("vcsStashApply"));
    mDrop = new QPushButton { tr("Drop"), this };
    mDrop->setObjectName(QStringLiteral("vcsStashDrop"));
    mRefresh = new QPushButton { tr("Refresh"), this };
    mRefresh->setObjectName(QStringLiteral("vcsStashRefreshDialog"));
    actions->addWidget(mPop);
    actions->addWidget(mApply);
    actions->addWidget(mDrop);
    actions->addStretch(1);
    actions->addWidget(mRefresh);
    layout->addLayout(actions);

    mStatus = new QLabel { this };
    mStatus->setObjectName(QStringLiteral("vcsStashStatus"));
    mStatus->setTextFormat(Qt::PlainText);
    mStatus->setWordWrap(true);
    mStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(mStatus);

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Close, this };
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(mStash, &QPushButton::clicked, this, [this]()
    {
        stashChanges();
    });
    connect(mPop, &QPushButton::clicked, this, [this]()
    {
        popSelected();
    });
    connect(mApply, &QPushButton::clicked, this, [this]()
    {
        applySelected();
    });
    connect(mDrop, &QPushButton::clicked, this, [this]()
    {
        dropSelected();
    });
    connect(mRefresh, &QPushButton::clicked, this, [this]()
    {
        refresh();
    });
    connect(mList, &QTreeWidget::itemSelectionChanged, this, [this]()
    {
        mSelectedStashId = mList->currentItem() ? mList->currentItem()->data(0, StashIdRole).toString() : QString {};
        updateActions();
        refreshFiles();
    });
    connect(mFiles, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem*, int)
    {
        openSelectedStashFileDiff();
    });
    connect(mMessage, &QLineEdit::returnPressed, this, [this]()
    {
        stashChanges();
    });

    connectService();
    updateActions();
    showStatus(service ? tr("Loading stashes…") : tr("Version control is not available."));
    if (service)
    {
        refresh();
    }
}

SuVcsStashDialog::~SuVcsStashDialog()
{
    if (mService)
    {
        QObject::disconnect(mService, nullptr, this, nullptr);
    }
}

QString SuVcsStashDialog::repositoryRoot() const
{
    return mRoot;
}

QTreeWidget* SuVcsStashDialog::stashList() const
{
    return mList;
}

QTreeWidget* SuVcsStashDialog::stashFiles() const
{
    return mFiles;
}

QLineEdit* SuVcsStashDialog::messageEdit() const
{
    return mMessage;
}

QCheckBox* SuVcsStashDialog::includeUntrackedCheck() const
{
    return mIncludeUntracked;
}

QLabel* SuVcsStashDialog::statusLabel() const
{
    return mStatus;
}

QPushButton* SuVcsStashDialog::stashButton() const
{
    return mStash;
}

QPushButton* SuVcsStashDialog::popButton() const
{
    return mPop;
}

QPushButton* SuVcsStashDialog::applyButton() const
{
    return mApply;
}

QPushButton* SuVcsStashDialog::dropButton() const
{
    return mDrop;
}

void SuVcsStashDialog::connectService()
{
    if (!mService)
    {
        return;
    }
    connect(mService, &SuVcsService::stashListReady, this, [this](const SuVcsStashListResult& result)
    {
        handleList(result);
    });
    connect(mService, &SuVcsService::stashFinished, this, [this](const SuVcsStashResult& result)
    {
        handleStash(result);
    });
    connect(mService, &SuVcsService::stashFilesReady, this, [this](const SuVcsStashFilesResult& result)
    {
        handleFiles(result);
    });
    connect(mService, &QObject::destroyed, this, [this]()
    {
        mService = nullptr;
        setBusy(false);
        showStatus(tr("Version control is not available."));
    });
}

void SuVcsStashDialog::refresh()
{
    if (!mService || mRoot.isEmpty() || mBusy)
    {
        return;
    }
    setBusy(true);
    if (mPendingSummary.isEmpty())
    {
        showStatus(tr("Loading stashes…"));
    }
    mListRequestId = mService->requestStashList({ mRoot });
}

void SuVcsStashDialog::stashChanges()
{
    if (!mService || mRoot.isEmpty() || mBusy)
    {
        return;
    }
    SuVcsStashRequest request;
    request.root = mRoot;
    request.action = SuVcsStashAction::Push;
    request.message = mMessage->text().trimmed();
    request.includeUntracked = mIncludeUntracked->isChecked();
    setBusy(true);
    mStashRequestId = mService->requestStash(request);
}

void SuVcsStashDialog::popSelected()
{
    if (!mService || mRoot.isEmpty() || mBusy)
    {
        return;
    }
    const int index = selectedIndex();
    if (index < 0)
    {
        return;
    }
    SuVcsStashRequest request;
    request.root = mRoot;
    request.action = SuVcsStashAction::Pop;
    request.index = index;
    setBusy(true);
    mStashRequestId = mService->requestStash(request);
}

void SuVcsStashDialog::applySelected()
{
    if (!mService || mRoot.isEmpty() || mBusy)
    {
        return;
    }
    const int index = selectedIndex();
    if (index < 0)
    {
        return;
    }
    SuVcsStashRequest request;
    request.root = mRoot;
    request.action = SuVcsStashAction::Apply;
    request.index = index;
    setBusy(true);
    mStashRequestId = mService->requestStash(request);
}

void SuVcsStashDialog::dropSelected()
{
    if (!mService || mRoot.isEmpty() || mBusy)
    {
        return;
    }
    const int index = selectedIndex();
    if (index < 0)
    {
        return;
    }
    SuVcsStashRequest request;
    request.root = mRoot;
    request.action = SuVcsStashAction::Drop;
    request.index = index;
    setBusy(true);
    mStashRequestId = mService->requestStash(request);
}

void SuVcsStashDialog::setMessage(const QString& message)
{
    if (mMessage)
    {
        mMessage->setText(message);
    }
}

void SuVcsStashDialog::setIncludeUntracked(bool include)
{
    if (mIncludeUntracked)
    {
        mIncludeUntracked->setChecked(include);
    }
}

int SuVcsStashDialog::selectedIndex() const
{
    const QTreeWidgetItem* item = mList ? mList->currentItem() : nullptr;
    return item ? item->data(0, StashIndexRole).toInt() : -1;
}

QString SuVcsStashDialog::selectedStashId() const
{
    return mSelectedStashId;
}

void SuVcsStashDialog::openSelectedStashFileDiff()
{
    const QTreeWidgetItem* item = mFiles ? mFiles->currentItem() : nullptr;
    if (!item || mSelectedStashId.isEmpty())
    {
        return;
    }
    const QString path = item->data(1, StashFilePathRole).toString();
    if (path.isEmpty())
    {
        return;
    }
    emit stashFileDiffRequested(mRoot, mSelectedStashId, path, item->data(1, StashOriginalPathRole).toString());
}

bool SuVcsStashDialog::isBusy() const
{
    return mBusy;
}

void SuVcsStashDialog::handleList(const SuVcsStashListResult& result)
{
    if (result.id != mListRequestId)
    {
        return;
    }
    mListRequestId = 0;
    setBusy(false);
    if (!result.success)
    {
        mPendingSummary.clear();
        mList->clear();
        showStatus(tr("Could not read the stashes: %1").arg(result.error));
        updateActions();
        return;
    }
    fillList(result.entries);
    refreshFiles();
    if (!mPendingSummary.isEmpty())
    {
        showStatus(mPendingSummary);
        mPendingSummary.clear();
    }
    else
    {
        showStatus(result.entries.isEmpty() ? tr("No stashes.") : tr("%1 stash(es).").arg(result.entries.size()));
    }
}

void SuVcsStashDialog::handleStash(const SuVcsStashResult& result)
{
    if (result.id != mStashRequestId)
    {
        return;
    }
    mStashRequestId = 0;
    setBusy(false);
    if (!result.success)
    {
        mPendingSummary.clear();
        showStatus(tr("The stash operation failed: %1").arg(result.error));
        updateActions();
        return;
    }

    if (result.action == SuVcsStashAction::Push)
    {
        mMessage->clear();
    }
    mPendingSummary = result.output.isEmpty() ? tr("Done.") : result.output;
    refresh();
}

void SuVcsStashDialog::refreshFiles()
{
    if (!mService || !mFiles)
    {
        return;
    }
    const int index = selectedIndex();
    mFiles->clear();
    if (index < 0)
    {
        mFilesLabel->setText(tr("Changes in the selected stash:"));
        return;
    }
    mFilesLabel->setText(tr("Loading the stash's files…"));
    mFilesRequestId = mService->requestStashFiles({ mRoot, index });
}

void SuVcsStashDialog::handleFiles(const SuVcsStashFilesResult& result)
{
    if (result.id != mFilesRequestId)
    {
        return;
    }
    mFilesRequestId = 0;
    mFiles->clear();
    if (!result.success)
    {
        mFilesLabel->setText(tr("Reading the stash's files failed: %1").arg(result.error));
        return;
    }
    for (const SuVcsCommitFile& file : result.files)
    {
        const QString path =
            file.originalPath.isEmpty() ? file.path : file.originalPath + QStringLiteral(" → ") + file.path;
        auto* item = new QTreeWidgetItem { mFiles, { changeLabel(file.kind), path } };
        item->setData(1, StashFilePathRole, file.path);
        item->setData(1, StashOriginalPathRole, file.originalPath);
        item->setToolTip(1, path);
    }
    mFilesLabel->setText(result.files.isEmpty() ? tr("The selected stash has no file changes.") :
                                                  tr("%1 file(s) in the selected stash:").arg(result.files.size()));
}

void SuVcsStashDialog::fillList(const QList<SuVcsStashEntry>& entries)
{
    const int previous = selectedIndex();
    mList->clear();
    for (const SuVcsStashEntry& entry : entries)
    {
        auto* item = new QTreeWidgetItem { mList,
                                           { entry.message.isEmpty() ? QStringLiteral("stash@{%1}").arg(entry.index) :
                                                                       entry.message,
                                             formatDate(entry.date), entry.id.left(8) } };
        item->setData(0, StashIndexRole, entry.index);
        item->setData(0, StashIdRole, entry.id);
        item->setToolTip(0, entry.message);
        item->setToolTip(2, entry.id);
    }

    QTreeWidgetItem* wanted = nullptr;
    int fallbackRow = -1;
    for (int row = 0; row < mList->topLevelItemCount(); ++row)
    {
        QTreeWidgetItem* item = mList->topLevelItem(row);
        if (!item)
        {
            continue;
        }
        if (fallbackRow < 0)
        {
            fallbackRow = row;
        }
        if (previous >= 0 && item->data(0, StashIndexRole).toInt() == previous)
        {
            wanted = item;
        }
    }
    if (!wanted && fallbackRow >= 0)
    {
        wanted = mList->topLevelItem(fallbackRow);
    }
    if (wanted)
    {
        mList->setCurrentItem(wanted);
    }
    mSelectedStashId = mList->currentItem() ? mList->currentItem()->data(0, StashIdRole).toString() : QString {};
    updateActions();
}

void SuVcsStashDialog::updateActions()
{
    const bool busy = mBusy || !mService;
    const bool hasSelection = selectedIndex() >= 0;
    if (mStash)
    {
        mStash->setEnabled(!busy);
    }
    if (mPop)
    {
        mPop->setEnabled(!busy && hasSelection);
    }
    if (mApply)
    {
        mApply->setEnabled(!busy && hasSelection);
    }
    if (mDrop)
    {
        mDrop->setEnabled(!busy && hasSelection);
    }
    if (mRefresh)
    {
        mRefresh->setEnabled(!busy);
    }
}

void SuVcsStashDialog::setBusy(bool busy)
{
    mBusy = busy;
    updateActions();
}

void SuVcsStashDialog::showStatus(const QString& text)
{
    if (mStatus)
    {
        mStatus->setText(text);
    }
}

QT_END_NAMESPACE
