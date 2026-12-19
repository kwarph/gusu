// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsTagDialog.h"

#include "SuItemViewDefaults.h"
#include "SuVcsService.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int TagNameRole = Qt::UserRole + 1;
constexpr int TagIdRole = Qt::UserRole + 2;
} // namespace

SuVcsTagDialog::SuVcsTagDialog(SuVcsService* service, const QString& repositoryRoot, QWidget* parent) :
    QDialog { parent }, mService { service }, mRoot { QDir::cleanPath(repositoryRoot) }
{
    setObjectName(QStringLiteral("vcsTagDialog"));
    setWindowTitle(tr("Tags"));
    setModal(true);
    resize(560, 420);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    const QString name = QFileInfo { mRoot }.fileName();
    mHeader = new QLabel { this };
    mHeader->setObjectName(QStringLiteral("vcsTagHeader"));
    mHeader->setTextFormat(Qt::RichText);
    mHeader->setText(tr("<b>%1</b>").arg((name.isEmpty() ? mRoot : name).toHtmlEscaped()));
    mHeader->setToolTip(QDir::toNativeSeparators(mRoot));
    layout->addWidget(mHeader);

    mList = new QTreeWidget { this };
    mList->setObjectName(QStringLiteral("vcsTagList"));
    mList->setColumnCount(3);
    mList->setHeaderLabels({ tr("Tag"), tr("Target"), tr("Type") });
    mList->setRootIsDecorated(false);
    mList->setAlternatingRowColors(true);
    SuItemViewDefaults::apply(mList, this);
    mList->setAllColumnsShowFocus(true);
    mList->setSelectionMode(QAbstractItemView::SingleSelection);
    mList->setSelectionBehavior(QAbstractItemView::SelectRows);
    mList->setEditTriggers(QAbstractItemView::NoEditTriggers);
    mList->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    mList->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    mList->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    layout->addWidget(mList, 1);

    auto* actions = new QHBoxLayout { this };
    mPush = new QPushButton { tr("Push"), this };
    mPush->setObjectName(QStringLiteral("vcsTagPush"));
    mFetch = new QPushButton { tr("Fetch"), this };
    mFetch->setObjectName(QStringLiteral("vcsTagFetch"));
    mDelete = new QPushButton { tr("Delete"), this };
    mDelete->setObjectName(QStringLiteral("vcsTagDelete"));
    mRefresh = new QPushButton { tr("Refresh"), this };
    mRefresh->setObjectName(QStringLiteral("vcsTagRefresh"));
    actions->addWidget(mPush);
    actions->addWidget(mFetch);
    actions->addWidget(mDelete);
    actions->addStretch(1);
    actions->addWidget(mRefresh);
    layout->addLayout(actions);

    mStatus = new QLabel { this };
    mStatus->setObjectName(QStringLiteral("vcsTagStatus"));
    mStatus->setTextFormat(Qt::PlainText);
    mStatus->setWordWrap(true);
    mStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(mStatus);

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Close, this };
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(mPush, &QPushButton::clicked, this, [this]()
    {
        pushSelected();
    });
    connect(mFetch, &QPushButton::clicked, this, [this]()
    {
        fetchTags();
    });
    connect(mDelete, &QPushButton::clicked, this, [this]()
    {
        deleteSelected();
    });
    connect(mRefresh, &QPushButton::clicked, this, [this]()
    {
        refresh();
    });
    connect(mList, &QTreeWidget::itemSelectionChanged, this, [this]()
    {
        updateActions();
    });

    connectService();
    updateActions();
    showStatus(service ? tr("Loading tags…") : tr("Version control is not available."));
    if (service)
    {
        refresh();
    }
}

SuVcsTagDialog::~SuVcsTagDialog()
{
    if (mService)
    {
        QObject::disconnect(mService, nullptr, this, nullptr);
    }
}

QString SuVcsTagDialog::repositoryRoot() const
{
    return mRoot;
}

QTreeWidget* SuVcsTagDialog::tagList() const
{
    return mList;
}

QPushButton* SuVcsTagDialog::deleteButton() const
{
    return mDelete;
}

QPushButton* SuVcsTagDialog::pushButton() const
{
    return mPush;
}

QPushButton* SuVcsTagDialog::fetchButton() const
{
    return mFetch;
}

QPushButton* SuVcsTagDialog::refreshButton() const
{
    return mRefresh;
}

QLabel* SuVcsTagDialog::statusLabel() const
{
    return mStatus;
}

bool SuVcsTagDialog::isBusy() const
{
    return mBusy;
}

QString SuVcsTagDialog::selectedTagName() const
{
    const QList<QTreeWidgetItem*> selected = mList->selectedItems();
    return selected.isEmpty() ? QString {} : selected.first()->data(0, TagNameRole).toString();
}

void SuVcsTagDialog::refresh()
{
    if (!mService)
    {
        showStatus(tr("Version control is not available."));
        return;
    }
    setBusy(true);
    showStatus(tr("Loading tags…"));
    mListRequestId = mService->requestTags({ mRoot });
}

void SuVcsTagDialog::deleteSelected()
{
    if (!mService || mBusy)
    {
        return;
    }
    const QString name = selectedTagName();
    if (name.isEmpty())
    {
        return;
    }
    const auto answer = QMessageBox::question(
        this, tr("Delete Tag"),
        tr("Delete the local tag %1?\n\nThe commit itself is not changed.").arg(name),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes)
    {
        return;
    }
    setBusy(true);
    showStatus(tr("Deleting %1…").arg(name));
    mDeleteRequestId = mService->requestDeleteTag({ mRoot, name });
}

void SuVcsTagDialog::pushSelected()
{
    if (!mService || mBusy)
    {
        return;
    }
    const QString name = selectedTagName();
    if (name.isEmpty())
    {
        return;
    }
    setBusy(true);
    showStatus(tr("Pushing %1 to origin…").arg(name));
    mPushRequestId = mService->requestPushTag({ mRoot, name });
}

void SuVcsTagDialog::fetchTags()
{
    if (!mService || mBusy)
    {
        return;
    }
    setBusy(true);
    showStatus(tr("Fetching tags…"));
    mFetchRequestId = mService->requestFetchTags({ mRoot });
}

void SuVcsTagDialog::connectService()
{
    if (!mService)
    {
        return;
    }
    QObject::connect(mService.data(), &SuVcsService::tagListReady, this,
                     [this](const SuVcsTagListResult& result)
    {
        handleList(result);
    });
    QObject::connect(mService.data(), &SuVcsService::tagDeleteFinished, this,
                     [this](const SuVcsTagDeleteResult& result)
    {
        handleDelete(result);
    });
    QObject::connect(mService.data(), &SuVcsService::tagPushFinished, this,
                     [this](const SuVcsTagPushResult& result)
    {
        handlePush(result);
    });
    QObject::connect(mService.data(), &SuVcsService::tagFetchFinished, this,
                     [this](const SuVcsTagFetchResult& result)
    {
        handleFetch(result);
    });
}

void SuVcsTagDialog::fillList(const QList<SuVcsTagEntry>& tags)
{
    const QString previous = selectedTagName();
    mList->clear();
    for (const SuVcsTagEntry& tag : tags)
    {
        auto* item = new QTreeWidgetItem { mList, { tag.name, tag.commitId.left(8), tag.objectType } };
        item->setData(0, TagNameRole, tag.name);
        item->setData(0, TagIdRole, tag.commitId);
        item->setToolTip(1, tag.commitId);
        item->setToolTip(2, tag.objectType == QStringLiteral("tag") ? tr("Annotated tag") : tr("Commit"));
        if (tag.name == previous)
        {
            mList->setCurrentItem(item);
        }
    }
    if (!mList->currentItem() && mList->topLevelItemCount() > 0)
    {
        mList->setCurrentItem(mList->topLevelItem(0));
    }
}

void SuVcsTagDialog::updateActions()
{
    const bool hasSelection = !selectedTagName().isEmpty();
    mDelete->setEnabled(!mBusy && hasSelection);
    mPush->setEnabled(!mBusy && hasSelection);
    mFetch->setEnabled(!mBusy);
    mRefresh->setEnabled(!mBusy);
}

void SuVcsTagDialog::setBusy(bool busy)
{
    mBusy = busy;
    updateActions();
}

void SuVcsTagDialog::showStatus(const QString& text)
{
    mStatus->setText(text);
}

void SuVcsTagDialog::handleList(const SuVcsTagListResult& result)
{
    if (result.id != mListRequestId)
    {
        return;
    }
    mListRequestId = 0;
    setBusy(false);
    if (!result.success)
    {
        showStatus(tr("Listing tags failed: %1").arg(result.error));
        return;
    }
    fillList(result.tags);
    showStatus(result.tags.isEmpty() ? tr("No tags.") : tr("%1 tag(s).").arg(result.tags.size()));
}

void SuVcsTagDialog::handleDelete(const SuVcsTagDeleteResult& result)
{
    if (result.id != mDeleteRequestId)
    {
        return;
    }
    mDeleteRequestId = 0;
    if (!result.success)
    {
        setBusy(false);
        showStatus(tr("Deleting %1 failed: %2").arg(result.name, result.error));
        return;
    }
    refresh();
}

void SuVcsTagDialog::handlePush(const SuVcsTagPushResult& result)
{
    if (result.id != mPushRequestId)
    {
        return;
    }
    mPushRequestId = 0;
    setBusy(false);
    if (!result.success)
    {
        showStatus(tr("Pushing %1 failed: %2").arg(result.name, result.error));
        return;
    }
    showStatus(tr("Pushed %1 to origin.").arg(result.name));
}

void SuVcsTagDialog::handleFetch(const SuVcsTagFetchResult& result)
{
    if (result.id != mFetchRequestId)
    {
        return;
    }
    mFetchRequestId = 0;
    if (!result.success)
    {
        setBusy(false);
        showStatus(tr("Fetching tags failed: %1").arg(result.error));
        return;
    }
    refresh();
}

QT_END_NAMESPACE
