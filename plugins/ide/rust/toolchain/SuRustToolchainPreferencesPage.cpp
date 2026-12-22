// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustToolchainPreferencesPage.h"

#include "SuCompilerScanner.h"
#include "SuCompilerStore.h"
#include "SuItemViewDefaults.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QTreeWidgetItemIterator>
#include <QHeaderView>
#include <QUuid>
#include <QVBoxLayout>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int EntryIndexRole = Qt::UserRole;
const char* const AutoGroupLabel = QT_TRANSLATE_NOOP("SuRustToolchainPreferencesPage", "Automatically Managed");
const char* const ManualGroupLabel = QT_TRANSLATE_NOOP("SuRustToolchainPreferencesPage", "Manual");
constexpr QLatin1String Scope { "rust" };
} // namespace

SuRustToolchainPreferencesPage::SuRustToolchainPreferencesPage(QString group, QWidget* parent) :
    SuPreferencesPage { parent }, mGroup { std::move(group) }
{
    buildUi();
    // Cheap read for the filter; the first rustup scan happens when the page is shown.
    mEntries = SuCompilerStore::entries(Scope);
    rebuildTree();
}

void SuRustToolchainPreferencesPage::buildUi()
{
    mTree = new QTreeWidget { this };
    mTree->setObjectName(QStringLiteral("rustToolchainTree"));
    mTree->setColumnCount(3);
    mTree->setHeaderLabels({ tr("Name"), tr("rustc"), tr("Version") });
    mTree->setRootIsDecorated(true);
    mTree->setUniformRowHeights(true);
    mTree->setSelectionMode(QAbstractItemView::SingleSelection);
    mTree->header()->resizeSection(0, 300);
    mTree->header()->resizeSection(1, 300);
    SuItemViewDefaults::apply(mTree, this);

    mAddButton = new QPushButton { tr("Add rustc..."), this };
    mAddButton->setObjectName(QStringLiteral("rustToolchainAdd"));
    mRemoveButton = new QPushButton { tr("Remove"), this };
    mRemoveButton->setObjectName(QStringLiteral("rustToolchainRemove"));
    mRemoveAllButton = new QPushButton { tr("Remove All"), this };
    mRemoveAllButton->setObjectName(QStringLiteral("rustToolchainRemoveAll"));
    mRedetectButton = new QPushButton { tr("Re-detect"), this };
    mRedetectButton->setObjectName(QStringLiteral("rustToolchainRedetect"));

    auto* buttons = new QVBoxLayout;
    buttons->addWidget(mAddButton);
    buttons->addWidget(mRemoveButton);
    buttons->addWidget(mRemoveAllButton);
    buttons->addStretch(1);
    buttons->addWidget(mRedetectButton);

    auto* treeRow = new QHBoxLayout;
    treeRow->addWidget(mTree, 1);
    treeRow->addLayout(buttons);

    auto* details = new QGroupBox { tr("Tool chain details"), this };
    mDetailsGroup = details;
    auto* form = new QFormLayout { details };
    mName = new QLineEdit { details };
    mName->setObjectName(QStringLiteral("rustToolchainName"));
    mToolchain = new QLineEdit { details };
    mToolchain->setObjectName(QStringLiteral("rustToolchainNameId"));
    mRustc = new QLineEdit { details };
    mRustc->setObjectName(QStringLiteral("rustToolchainRustc"));
    mHost = new QLabel { details };
    mHost->setObjectName(QStringLiteral("rustToolchainHost"));
    mVersion = new QLabel { details };
    mVersion->setObjectName(QStringLiteral("rustToolchainVersion"));
    mAbi = new QLabel { details };
    mAbi->setObjectName(QStringLiteral("rustToolchainAbi"));

    auto* rustcRow = new QWidget { details };
    auto* rustcLayout = new QHBoxLayout { rustcRow };
    rustcLayout->setContentsMargins(0, 0, 0, 0);
    rustcLayout->setSpacing(4);
    rustcLayout->addWidget(mRustc, 1);
    mBrowse = new QPushButton { tr("Browse..."), rustcRow };
    mBrowse->setObjectName(QStringLiteral("rustToolchainBrowse"));
    rustcLayout->addWidget(mBrowse);
    connect(mBrowse, &QPushButton::clicked, this, [this]()
    {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select rustc"), mRustc->text());
        if (!path.isEmpty())
        {
            mRustc->setText(path);
        }
    });

    mNameLabel = new QLabel { tr("Name:"), details };
    form->addRow(mNameLabel, mName);
    mToolchainLabel = new QLabel { tr("rustup toolchain:"), details };
    form->addRow(mToolchainLabel, mToolchain);
    mRustcLabel = new QLabel { tr("rustc:"), details };
    form->addRow(mRustcLabel, rustcRow);
    mHostLabel = new QLabel { tr("Host triple:"), details };
    form->addRow(mHostLabel, mHost);
    mVersionLabel = new QLabel { tr("Version:"), details };
    form->addRow(mVersionLabel, mVersion);
    mAbiLabel = new QLabel { tr("ABI:"), details };
    form->addRow(mAbiLabel, mAbi);

    mDetailsHint =
        new QLabel { tr("Automatically detected tool chains are read-only. Use Add rustc... to create a custom "
                        "entry that you can edit."),
                     details };
    mDetailsHint->setObjectName(QStringLiteral("rustToolchainDetailsHint"));
    mDetailsHint->setWordWrap(true);
    mDetailsHint->hide();
    form->addRow(mDetailsHint);

    mNote = new QLabel { tr("The list is machine-wide. The Cargo page selects which tool chain a project uses "
                            "through RUSTUP_TOOLCHAIN; a manual entry without a rustup name only supplies rustc."),
                         this };
    mNote->setWordWrap(true);
    QFont noteFont = mNote->font();
    noteFont.setItalic(true);
    mNote->setFont(noteFont);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(treeRow, 1);
    layout->addWidget(details);
    layout->addWidget(mNote);

    connect(mTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* current, QTreeWidgetItem*)
    {
        showEntry(current ? current->data(0, EntryIndexRole).toInt() : -1);
    });
    connect(mRemoveButton, &QPushButton::clicked, this, [this]()
    {
        removeSelected();
    });
    connect(mRemoveAllButton, &QPushButton::clicked, this, [this]()
    {
        removeAll();
    });
    connect(mRedetectButton, &QPushButton::clicked, this, [this]()
    {
        redetect();
    });
    connect(mAddButton, &QPushButton::clicked, this, [this]()
    {
        addManual();
    });
    for (QLineEdit* edit : { mName, mToolchain, mRustc })
    {
        connect(edit, &QLineEdit::textChanged, this, [this](const QString&)
        {
            updateEntryFromUi();
        });
    }
}

void SuRustToolchainPreferencesPage::retranslateUi()
{
    mTree->headerItem()->setText(0, tr("Name"));
    mTree->headerItem()->setText(1, tr("rustc"));
    mTree->headerItem()->setText(2, tr("Version"));
    mAddButton->setText(tr("Add rustc..."));
    mRemoveButton->setText(tr("Remove"));
    mRemoveAllButton->setText(tr("Remove All"));
    mRedetectButton->setText(tr("Re-detect"));
    mBrowse->setText(tr("Browse..."));
    mDetailsGroup->setTitle(tr("Tool chain details"));
    mNameLabel->setText(tr("Name:"));
    mToolchainLabel->setText(tr("rustup toolchain:"));
    mRustcLabel->setText(tr("rustc:"));
    mHostLabel->setText(tr("Host triple:"));
    mVersionLabel->setText(tr("Version:"));
    mAbiLabel->setText(tr("ABI:"));
    mDetailsHint->setText(tr("Automatically detected tool chains are read-only. Use Add rustc... to create a "
                             "custom entry that you can edit."));
    mNote->setText(tr("The list is machine-wide. The Cargo page selects which tool chain a project uses "
                      "through RUSTUP_TOOLCHAIN; a manual entry without a rustup name only supplies rustc."));
    if (mAutoGroupItem)
    {
        mAutoGroupItem->setText(0, tr(AutoGroupLabel));
    }
    if (mManualGroupItem)
    {
        mManualGroupItem->setText(0, tr(ManualGroupLabel));
    }
}

QString SuRustToolchainPreferencesPage::settingsGroup() const
{
    return mGroup;
}

QString SuRustToolchainPreferencesPage::name() const
{
    return tr("Tool Chains");
}

bool SuRustToolchainPreferencesPage::matchesFilter(const QString& filterText) const
{
    QStringList terms { name(), tr("rust"), tr("rustup"), tr("rustc"), tr("toolchain") };
    for (const SuCompilerEntry& entry : mEntries)
    {
        terms.append(entry.name);
        terms.append(entry.toolchainName);
        terms.append(entry.cxxCompiler);
        terms.append(entry.version);
        terms.append(entry.targetTriple);
    }
    return terms.join(QLatin1Char(' ')).contains(filterText, Qt::CaseInsensitive);
}

QString SuRustToolchainPreferencesPage::newManualId() const
{
    return QStringLiteral("manual/%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
}

int SuRustToolchainPreferencesPage::selectedEntryIndex() const
{
    QTreeWidgetItem* item = mTree->currentItem();
    return item ? item->data(0, EntryIndexRole).toInt() : -1;
}

void SuRustToolchainPreferencesPage::rebuildTree()
{
    const int selected = selectedEntryIndex();
    mTree->clear();

    auto* autoGroup = new QTreeWidgetItem { mTree };
    mAutoGroupItem = autoGroup;
    autoGroup->setText(0, tr(AutoGroupLabel));
    autoGroup->setData(0, EntryIndexRole, -1);
    autoGroup->setFirstColumnSpanned(true);
    QFont groupFont = autoGroup->font(0);
    groupFont.setBold(true);
    autoGroup->setFont(0, groupFont);

    auto* manualGroup = new QTreeWidgetItem { mTree };
    mManualGroupItem = manualGroup;
    manualGroup->setText(0, tr(ManualGroupLabel));
    manualGroup->setData(0, EntryIndexRole, -1);
    manualGroup->setFirstColumnSpanned(true);
    manualGroup->setFont(0, groupFont);

    QTreeWidgetItem* firstEntry = nullptr;
    for (int index = 0; index < mEntries.size(); ++index)
    {
        const SuCompilerEntry& entry = mEntries.at(index);
        QTreeWidgetItem* parent = entry.source == QLatin1String("manual") ? manualGroup : autoGroup;
        auto* item = new QTreeWidgetItem { parent };
        item->setText(0, entry.name);
        item->setText(1, entry.cxxCompiler);
        item->setText(2, entry.version);
        item->setData(0, EntryIndexRole, index);
        if (!firstEntry)
        {
            firstEntry = item;
        }
    }

    mTree->expandAll();
    if (selected >= 0 && selected < mEntries.size())
    {
        for (QTreeWidgetItemIterator it { mTree }; *it; ++it)
        {
            if ((*it)->data(0, EntryIndexRole).toInt() == selected)
            {
                mTree->setCurrentItem(*it);
                return;
            }
        }
    }
    mTree->setCurrentItem(firstEntry);
    showEntry(firstEntry ? firstEntry->data(0, EntryIndexRole).toInt() : -1);
}

void SuRustToolchainPreferencesPage::showEntry(int index)
{
    const bool valid = index >= 0 && index < mEntries.size();
    mUpdatingUi = true;
    const QSignalBlocker nameBlocker { mName };
    const QSignalBlocker toolchainBlocker { mToolchain };
    const QSignalBlocker rustcBlocker { mRustc };

    for (QWidget* widget : { static_cast<QWidget*>(mName), static_cast<QWidget*>(mToolchain),
                             static_cast<QWidget*>(mRustc) })
    {
        widget->setEnabled(valid);
    }
    if (mBrowse)
    {
        mBrowse->setEnabled(valid);
    }
    if (mDetailsHint)
    {
        mDetailsHint->hide();
    }

    if (!valid)
    {
        mName->clear();
        mToolchain->clear();
        mRustc->clear();
        mHost->clear();
        mVersion->clear();
        mAbi->clear();
        mUpdatingUi = false;
        return;
    }

    const SuCompilerEntry& entry = mEntries.at(index);
    const bool automatic = entry.source != QLatin1String("manual");
    for (QLineEdit* edit : { mName, mToolchain, mRustc })
    {
        edit->setReadOnly(automatic);
    }
    if (mBrowse)
    {
        mBrowse->setEnabled(!automatic);
    }
    if (mDetailsHint)
    {
        mDetailsHint->setVisible(automatic);
    }

    mName->setText(entry.name);
    mToolchain->setText(entry.toolchainName);
    mRustc->setText(entry.cxxCompiler);
    mHost->setText(entry.targetTriple);
    mVersion->setText(entry.version);
    mAbi->setText(entry.abi);
    mUpdatingUi = false;
}

void SuRustToolchainPreferencesPage::updateEntryFromUi()
{
    if (mUpdatingUi)
    {
        return;
    }
    const int index = selectedEntryIndex();
    if (index < 0 || index >= mEntries.size())
    {
        return;
    }

    SuCompilerEntry& entry = mEntries[index];
    entry.name = mName->text().trimmed();
    entry.toolchainName = mToolchain->text().trimmed();
    entry.cxxCompiler = mRustc->text().trimmed();

    QTreeWidgetItem* item = mTree->currentItem();
    if (item)
    {
        item->setText(0, entry.name);
        item->setText(1, entry.cxxCompiler);
    }
    writeSettings();
}

void SuRustToolchainPreferencesPage::addManual()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Select rustc"), mRustc->text());
    if (path.isEmpty())
    {
        return;
    }

    SuCompilerEntry entry = SuCompilerScanner::probeRustc(path);
    if (!entry.isValid())
    {
        QMessageBox::warning(this, tr("Add rustc"), tr("The selected file is not an executable rustc."));
        return;
    }

    entry.id = newManualId();
    entry.source = QStringLiteral("manual");
    mEntries.append(entry);
    writeSettings();
    rebuildTree();
}

void SuRustToolchainPreferencesPage::removeSelected()
{
    const int index = selectedEntryIndex();
    if (index < 0 || index >= mEntries.size())
    {
        return;
    }
    mEntries.removeAt(index);
    writeSettings();
    rebuildTree();
}

void SuRustToolchainPreferencesPage::removeAll()
{
    if (mEntries.isEmpty())
    {
        return;
    }
    if (QMessageBox::question(this, tr("Remove All"),
                              tr("Remove every Rust tool chain from the list? Cargo falls back to the rustup "
                                 "default.")) != QMessageBox::Yes)
    {
        return;
    }
    mEntries.clear();
    writeSettings();
    rebuildTree();
}

void SuRustToolchainPreferencesPage::redetect()
{
    const QList<SuCompilerEntry> detected = SuCompilerScanner::scanRustup();
    QList<SuCompilerEntry> merged;
    QSet<QString> consumed;

    for (const SuCompilerEntry& existing : std::as_const(mEntries))
    {
        if (existing.source == QLatin1String("manual"))
        {
            merged.append(existing);
            continue;
        }

        bool matched = false;
        for (const SuCompilerEntry& candidate : detected)
        {
            if (candidate.id != existing.id && candidate.toolchainName != existing.toolchainName)
            {
                continue;
            }
            SuCompilerEntry updated = candidate;
            updated.name = existing.name;
            merged.append(updated);
            consumed.insert(candidate.id);
            matched = true;
            break;
        }
        if (!matched && QFileInfo::exists(existing.cxxCompiler))
        {
            merged.append(existing);
        }
    }

    for (const SuCompilerEntry& candidate : detected)
    {
        if (!consumed.contains(candidate.id))
        {
            merged.append(candidate);
        }
    }

    mEntries = merged;
    writeSettings();
    rebuildTree();
}

void SuRustToolchainPreferencesPage::writeSettings()
{
    SuCompilerStore::setEntries(Scope, mEntries);
}

void SuRustToolchainPreferencesPage::loadSettings()
{
    mEntries = SuCompilerStore::entries(Scope);
    if (mEntries.isEmpty())
    {
        mEntries = SuCompilerScanner::scanRustup();
        writeSettings();
    }
    rebuildTree();
}

void SuRustToolchainPreferencesPage::restoreDefaults()
{
    SuCompilerStore::setEntries(Scope, {});
    mEntries = SuCompilerScanner::scanRustup();
    writeSettings();
    rebuildTree();
}

QT_END_NAMESPACE
