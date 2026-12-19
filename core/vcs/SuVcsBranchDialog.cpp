// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsBranchDialog.h"

#include "SuItemViewDefaults.h"

#include <QDialogButtonBox>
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
constexpr int RevisionRole = Qt::UserRole + 1;
constexpr int BranchNameRole = Qt::UserRole + 2;
} // namespace

SuVcsBranchDialog::SuVcsBranchDialog(const QString& repositoryName,
                                     SuVcsIntegrationKind kind,
                                     const QList<SuVcsBranch>& branches,
                                     QWidget* parent) :
    SuVcsBranchDialog { repositoryName, kind == SuVcsIntegrationKind::Merge ? Mode::Merge : Mode::Rebase, branches,
                        parent }
{
}

SuVcsBranchDialog::SuVcsBranchDialog(const QString& repositoryName,
                                     Mode mode,
                                     const QList<SuVcsBranch>& branches,
                                     QWidget* parent) :
    QDialog { parent },
    mRepositoryName { repositoryName },
    mMode { mode },
    mKind { mode == Mode::Rebase ? SuVcsIntegrationKind::Rebase : SuVcsIntegrationKind::Merge },
    mBranches { branches }
{
    setObjectName(QStringLiteral("vcsBranchDialog"));
    setWindowTitle(mode == Mode::Merge  ? tr("Merge Branch") :
                   mode == Mode::Rebase ? tr("Rebase onto Branch") :
                                          tr("Switch Branch"));
    setModal(true);
    resize(520, 420);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    auto* title = new QLabel { this };
    title->setObjectName(QStringLiteral("vcsBranchTitle"));
    title->setTextFormat(Qt::RichText);
    title->setText(mRepositoryName.isEmpty() ? tr("<b>Repository</b>") :
                                               tr("<b>%1</b>").arg(mRepositoryName.toHtmlEscaped()));
    layout->addWidget(title);

    auto* hint = new QLabel { this };
    hint->setObjectName(QStringLiteral("vcsBranchHint"));
    hint->setWordWrap(true);
    hint->setText(mode == Mode::Merge  ? tr("Merge the selected branch into the current branch.") :
                  mode == Mode::Rebase ? tr("Rebase the current branch onto the selected branch.") :
                                         tr("Switch the working tree to the selected local branch."));
    layout->addWidget(hint);

    mFilter = new QLineEdit { this };
    mFilter->setObjectName(QStringLiteral("vcsBranchFilter"));
    mFilter->setPlaceholderText(tr("Filter branches"));
    mFilter->setClearButtonEnabled(true);
    layout->addWidget(mFilter);

    mList = new QTreeWidget { this };
    mList->setObjectName(QStringLiteral("vcsBranchList"));
    mList->setColumnCount(3);
    mList->setHeaderLabels({ tr("Branch"), tr("Id"), tr("Upstream") });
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

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this };
    mAccept = buttons->button(QDialogButtonBox::Ok);
    mAccept->setObjectName(QStringLiteral("vcsBranchAccept"));
    mAccept->setText(mode == Mode::Merge ? tr("Merge") : mode == Mode::Rebase ? tr("Rebase") : tr("Switch"));
    layout->addWidget(buttons);

    connect(mFilter, &QLineEdit::textChanged, this, [this]()
    {
        applyFilter();
    });
    connect(mList, &QTreeWidget::itemSelectionChanged, this, [this]()
    {
        updateAcceptState();
    });
    connect(mList, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item, int)
    {
        if (item && (item->flags() & Qt::ItemIsEnabled))
        {
            accept();
        }
    });
    connect(mAccept, &QPushButton::clicked, this, &QDialog::accept);

    connect(buttons, &QDialogButtonBox::rejected, this, qOverload<>(&QDialog::reject));

    fillBranches();
    updateAcceptState();
}

SuVcsBranchDialog::~SuVcsBranchDialog() = default;

SuVcsBranchDialog::Mode SuVcsBranchDialog::mode() const
{
    return mMode;
}

SuVcsIntegrationKind SuVcsBranchDialog::kind() const
{
    return mKind;
}

QString SuVcsBranchDialog::selectedBranchName() const
{
    const QTreeWidgetItem* item = mList ? mList->currentItem() : nullptr;
    return item ? item->data(0, BranchNameRole).toString() : QString {};
}

QString SuVcsBranchDialog::selectedRevision() const
{
    const QTreeWidgetItem* item = mList ? mList->currentItem() : nullptr;
    return item ? item->data(0, RevisionRole).toString() : QString {};
}

QTreeWidget* SuVcsBranchDialog::branchList() const
{
    return mList;
}

QLineEdit* SuVcsBranchDialog::filterEdit() const
{
    return mFilter;
}

QPushButton* SuVcsBranchDialog::acceptButton() const
{
    return mAccept;
}

bool SuVcsBranchDialog::selectBranch(const QString& name)
{
    for (int index = 0; index < mList->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem* item = mList->topLevelItem(index);
        if (item && item->data(0, BranchNameRole).toString() == name)
        {
            if (!(item->flags() & Qt::ItemIsEnabled))
            {
                return false;
            }
            mList->setCurrentItem(item);
            return true;
        }
    }
    return false;
}

void SuVcsBranchDialog::setFilter(const QString& text)
{
    if (mFilter)
    {
        mFilter->setText(text);
    }
}

void SuVcsBranchDialog::fillBranches()
{
    if (!mList)
    {
        return;
    }
    mList->clear();

    for (const SuVcsBranch& branch : mBranches)
    {
        if (mMode == Mode::Switch && branch.remote)
        {
            // Git checkout of a remote-tracking name detaches HEAD; branch switching is a
            // local-branch gesture, so remote rows are not offered here.
            continue;
        }
        QString label = branch.name;
        if (branch.current)
        {
            label += QLatin1Char { ' ' } + tr("(current)");
        }
        auto* item = new QTreeWidgetItem { mList, { label, branch.id, branch.upstream } };
        item->setData(0, RevisionRole, branch.name);
        item->setData(0, BranchNameRole, branch.name);
        item->setToolTip(0, branch.fullRef);
        if (branch.remote)
        {
            item->setToolTip(0, tr("%1 (remote-tracking)").arg(branch.fullRef));
        }
        if (branch.current)
        {
            // Merging the checked-out branch into itself or rebasing it onto itself is a
            // no-op Git refuses; keep the row visible as context but not selectable.
            item->setFlags(item->flags() & ~(Qt::ItemIsEnabled | Qt::ItemIsSelectable));
            item->setToolTip(0, tr("The current branch cannot be its own target."));
        }
    }

    // Prefer the first valid local branch; otherwise the first valid remote-tracking branch.
    for (int index = 0; index < mList->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem* item = mList->topLevelItem(index);
        if (item && (item->flags() & Qt::ItemIsEnabled))
        {
            mList->setCurrentItem(item);
            break;
        }
    }
}

void SuVcsBranchDialog::applyFilter()
{
    if (!mList || !mFilter)
    {
        return;
    }
    const QString needle = mFilter->text().trimmed();
    QTreeWidgetItem* firstVisible = nullptr;
    for (int index = 0; index < mList->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem* item = mList->topLevelItem(index);
        if (!item)
        {
            continue;
        }
        const bool matches = needle.isEmpty() || item->text(0).contains(needle, Qt::CaseInsensitive) ||
                             item->text(2).contains(needle, Qt::CaseInsensitive);
        item->setHidden(!matches);
        if (matches && !firstVisible && (item->flags() & Qt::ItemIsEnabled))
        {
            firstVisible = item;
        }
    }

    const QTreeWidgetItem* current = mList->currentItem();
    if (!current || current->isHidden())
    {
        if (firstVisible)
        {
            mList->setCurrentItem(firstVisible);
        }
        else
        {
            mList->clearSelection();
        }
    }
    updateAcceptState();
}

void SuVcsBranchDialog::updateAcceptState()
{
    if (!mAccept)
    {
        return;
    }
    const QTreeWidgetItem* item = mList ? mList->currentItem() : nullptr;
    mAccept->setEnabled(item && (item->flags() & Qt::ItemIsEnabled) && !item->isHidden());
}

QT_END_NAMESPACE
