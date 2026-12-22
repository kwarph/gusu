// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCompilerPreferencesPage.h"

#include "SuCompilerScanner.h"
#include "SuCompilerStore.h"
#include "SuItemViewDefaults.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QHeaderView>
#include <QTreeWidgetItemIterator>
#include <QUuid>
#include <QVBoxLayout>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int EntryIndexRole = Qt::UserRole;
const char* const AutoGroupLabel = QT_TRANSLATE_NOOP("SuCompilerPreferencesPage", "Automatically Managed");
const char* const ManualGroupLabel = QT_TRANSLATE_NOOP("SuCompilerPreferencesPage", "Manual");

QString joinedFlags(const QStringList& flags)
{
    return flags.join(QLatin1Char(' '));
}

QStringList splitFlags(const QString& text)
{
    return QProcess::splitCommand(text);
}

/// gcc -> g++, clang -> clang++, cc -> c++. Version suffixes are preserved.
QString derivedCxxCompiler(const QString& cCompiler)
{
    const QFileInfo info { cCompiler };
    if (cCompiler.trimmed().isEmpty())
    {
        return {};
    }

    QString base = info.fileName();
    QString suffix;
    const int dash = base.indexOf(QLatin1Char('-'));
    if (dash > 0)
    {
        suffix = base.mid(dash);
        base = base.left(dash);
    }

    QString derived;
    if (base == QLatin1String("gcc"))
    {
        derived = QStringLiteral("g++");
    }
    else if (base == QLatin1String("clang"))
    {
        derived = QStringLiteral("clang++");
    }
    else if (base == QLatin1String("cc"))
    {
        derived = QStringLiteral("c++");
    }
    else
    {
        return cCompiler;
    }

    return QDir { info.absolutePath() }.filePath(derived + suffix);
}
} // namespace

SuCompilerPreferencesPage::SuCompilerPreferencesPage(SuToolchainDescriptor descriptor, QString group, QWidget* parent) :
    SuPreferencesPage { parent }, mDescriptor { std::move(descriptor) }, mGroup { std::move(group) }
{
    buildUi();
    // Read the stored list (cheap) so the filter can see it before the page is shown; the
    // first scan happens in loadSettings(), when the widget displays the page.
    mEntries = SuCompilerStore::entries(providerId());
    rebuildTree();
}

void SuCompilerPreferencesPage::buildUi()
{
    mTree = new QTreeWidget { this };
    mTree->setObjectName(QStringLiteral("toolchainTree"));
    mTree->setColumnCount(3);
    mTree->setHeaderLabels({ tr("Name"), tr("Type"), tr("Language") });
    mTree->setRootIsDecorated(true);
    mTree->setUniformRowHeights(true);
    mTree->setSelectionMode(QAbstractItemView::SingleSelection);
    mTree->header()->resizeSection(0, 450);
    SuItemViewDefaults::apply(mTree, this);

    // A normal QPushButton opens its menu on click and matches the Remove/Re-detect buttons
    // beside it; QToolButton's InstantPopup looked out of place in this page.
    mAddButton = new QPushButton { tr("Add"), this };
    mAddButton->setObjectName(QStringLiteral("toolchainAdd"));
    auto* addMenu = new QMenu { mAddButton };
    for (const SuCompilerKind& kind : mDescriptor.compilerKinds)
    {
        QAction* action = addMenu->addAction(kind.displayName);
        connect(action, &QAction::triggered, this, [this, kind]()
        {
            addManual(kind);
        });
    }
    mAddButton->setMenu(addMenu);

    mRemoveButton = new QPushButton { tr("Remove"), this };
    mRemoveButton->setObjectName(QStringLiteral("toolchainRemove"));
    mRemoveAllButton = new QPushButton { tr("Remove All"), this };
    mRemoveAllButton->setObjectName(QStringLiteral("toolchainRemoveAll"));
    mRedetectButton = new QPushButton { tr("Re-detect"), this };
    mRedetectButton->setObjectName(QStringLiteral("toolchainRedetect"));

    auto* buttons = new QVBoxLayout;
    buttons->addWidget(mAddButton);
    buttons->addWidget(mRemoveButton);
    buttons->addWidget(mRemoveAllButton);
    buttons->addStretch(1);
    buttons->addWidget(mRedetectButton);

    auto* treeRow = new QHBoxLayout;
    treeRow->addWidget(mTree, 1);
    treeRow->addLayout(buttons);

    auto* details = new QGroupBox { tr("Compiler details"), this };
    mDetailsGroup = details;
    auto* form = new QFormLayout { details };

    mName = new QLineEdit { details };
    mName->setObjectName(QStringLiteral("toolchainName"));
    mCCompiler = new QLineEdit { details };
    mCCompiler->setObjectName(QStringLiteral("toolchainCCompiler"));
    mCxxCompiler = new QLineEdit { details };
    mCxxCompiler->setObjectName(QStringLiteral("toolchainCxxCompiler"));
    mCodegenFlags = new QLineEdit { details };
    mCodegenFlags->setObjectName(QStringLiteral("toolchainCodegenFlags"));
    mLinkerFlags = new QLineEdit { details };
    mLinkerFlags->setObjectName(QStringLiteral("toolchainLinkerFlags"));
    mTargetTriple = new QLineEdit { details };
    mTargetTriple->setObjectName(QStringLiteral("toolchainTargetTriple"));
    mToolchainFile = new QLineEdit { details };
    mToolchainFile->setObjectName(QStringLiteral("toolchainFile"));
    mSysroot = new QLineEdit { details };
    mSysroot->setObjectName(QStringLiteral("toolchainSysroot"));
    mType = new QLabel { details };
    mType->setObjectName(QStringLiteral("toolchainType"));
    mAbi = new QLabel { details };
    mAbi->setObjectName(QStringLiteral("toolchainAbi"));
    mVersion = new QLabel { details };
    mVersion->setObjectName(QStringLiteral("toolchainVersion"));

    const auto browseRow = [this, details](QLineEdit* edit) -> QWidget*
    {
        auto* row = new QWidget { details };
        auto* layout = new QHBoxLayout { row };
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);
        layout->addWidget(edit, 1);
        auto* browse = new QPushButton { tr("Browse..."), row };
        browse->setObjectName(QStringLiteral("toolchainBrowse_%1").arg(edit->objectName()));
        mBrowseButtons.append(browse);
        layout->addWidget(browse);
        connect(browse, &QPushButton::clicked, this, [this, edit]()
        {
            const QString path = QFileDialog::getOpenFileName(this, tr("Select a tool"), edit->text());
            if (!path.isEmpty())
            {
                edit->setText(path);
            }
        });
        return row;
    };

    mProvideCxx = new QCheckBox { tr("Provide the C++ compiler manually"), details };
    mProvideCxx->setObjectName(QStringLiteral("toolchainProvideCxx"));
    mProvideCxx->setChecked(true);

    auto* cxxRow = new QWidget { details };
    auto* cxxLayout = new QHBoxLayout { cxxRow };
    cxxLayout->setContentsMargins(0, 0, 0, 0);
    cxxLayout->setSpacing(4);
    cxxLayout->addWidget(browseRow(mCxxCompiler), 1);
    cxxLayout->addWidget(mProvideCxx);

    mNameLabel = new QLabel { tr("Name:"), details };
    form->addRow(mNameLabel, mName);
    mTypeLabel = new QLabel { tr("Type:"), details };
    form->addRow(mTypeLabel, mType);
    mCCompilerLabel = new QLabel { tr("C compiler path:"), details };
    form->addRow(mCCompilerLabel, browseRow(mCCompiler));
    mCxxCompilerLabel = new QLabel { tr("C++ compiler path:"), details };
    form->addRow(mCxxCompilerLabel, cxxRow);
    mCodegenFlagsLabel = new QLabel { tr("Platform codegen flags:"), details };
    form->addRow(mCodegenFlagsLabel, mCodegenFlags);
    mLinkerFlagsLabel = new QLabel { tr("Platform linker flags:"), details };
    form->addRow(mLinkerFlagsLabel, mLinkerFlags);
    mAbiLabel = new QLabel { tr("ABI:"), details };
    form->addRow(mAbiLabel, mAbi);
    mTargetTripleLabel = new QLabel { tr("Target triple:"), details };
    form->addRow(mTargetTripleLabel, mTargetTriple);
    mToolchainFileLabel = new QLabel { tr("CMake toolchain file:"), details };
    form->addRow(mToolchainFileLabel, browseRow(mToolchainFile));
    mSysrootLabel = new QLabel { tr("Sysroot:"), details };
    form->addRow(mSysrootLabel, browseRow(mSysroot));
    mVersionLabel = new QLabel { tr("Version:"), details };
    form->addRow(mVersionLabel, mVersion);

    mDetailsHint = new QLabel { tr("Automatically detected entries are read-only. Use Add to create a custom compiler "
                                   "entry that you can edit."),
                                details };
    mDetailsHint->setObjectName(QStringLiteral("toolchainDetailsHint"));
    mDetailsHint->setWordWrap(true);
    mDetailsHint->hide();
    form->addRow(mDetailsHint);

    mNote = new QLabel { tr("The list is machine-wide and stored in workspace settings. A build system "
                            "chooses one of these tool chains as its default."),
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
    connect(mProvideCxx, &QCheckBox::toggled, this, [this](bool checked)
    {
        mCxxCompiler->setEnabled(checked);
        if (!checked)
        {
            mCxxCompiler->setText(derivedCxxCompiler(mCCompiler->text()));
        }
    });
    connect(mName, &QLineEdit::textChanged, this, [this](const QString&)
    {
        updateEntryFromUi();
    });
    for (QLineEdit* edit :
         { mCCompiler, mCxxCompiler, mCodegenFlags, mLinkerFlags, mTargetTriple, mToolchainFile, mSysroot })
    {
        connect(edit, &QLineEdit::textChanged, this, [this](const QString&)
        {
            updateEntryFromUi();
        });
    }
    connect(mCCompiler, &QLineEdit::textChanged, this, [this](const QString& text)
    {
        if (!mProvideCxx->isChecked())
        {
            mCxxCompiler->setText(derivedCxxCompiler(text));
        }
    });
}

void SuCompilerPreferencesPage::retranslateUi()
{
    mTree->headerItem()->setText(0, tr("Name"));
    mTree->headerItem()->setText(1, tr("Type"));
    mTree->headerItem()->setText(2, tr("Language"));
    mAddButton->setText(tr("Add"));
    mRemoveButton->setText(tr("Remove"));
    mRemoveAllButton->setText(tr("Remove All"));
    mRedetectButton->setText(tr("Re-detect"));
    for (QPushButton* browse : std::as_const(mBrowseButtons))
    {
        browse->setText(tr("Browse..."));
    }
    mDetailsGroup->setTitle(tr("Compiler details"));
    mNameLabel->setText(tr("Name:"));
    mTypeLabel->setText(tr("Type:"));
    mCCompilerLabel->setText(tr("C compiler path:"));
    mCxxCompilerLabel->setText(tr("C++ compiler path:"));
    mCodegenFlagsLabel->setText(tr("Platform codegen flags:"));
    mLinkerFlagsLabel->setText(tr("Platform linker flags:"));
    mAbiLabel->setText(tr("ABI:"));
    mTargetTripleLabel->setText(tr("Target triple:"));
    mToolchainFileLabel->setText(tr("CMake toolchain file:"));
    mSysrootLabel->setText(tr("Sysroot:"));
    mVersionLabel->setText(tr("Version:"));
    mProvideCxx->setText(tr("Provide the C++ compiler manually"));
    mDetailsHint->setText(tr("Automatically detected entries are read-only. Use Add to create a custom compiler "
                             "entry that you can edit."));
    mNote->setText(tr("The list is machine-wide and stored in workspace settings. A build system "
                      "chooses one of these tool chains as its default."));
    if (mAutoGroupItem)
    {
        mAutoGroupItem->setText(0, tr(AutoGroupLabel));
    }
    if (mManualGroupItem)
    {
        mManualGroupItem->setText(0, tr(ManualGroupLabel));
    }
    for (QTreeWidgetItemIterator it { mTree }; *it; ++it)
    {
        if ((*it)->data(0, EntryIndexRole).toInt() >= 0)
        {
            (*it)->setText(2, tr("C/C++"));
        }
    }
}

QString SuCompilerPreferencesPage::settingsGroup() const
{
    return mGroup;
}

QString SuCompilerPreferencesPage::name() const
{
    return tr("Tool Chains");
}

bool SuCompilerPreferencesPage::matchesFilter(const QString& filterText) const
{
    QStringList terms { name(), tr("compilers"), tr("toolchain") };
    for (const SuCompilerEntry& entry : mEntries)
    {
        terms.append(entry.name);
        terms.append(entry.type);
        terms.append(entry.abi);
        terms.append(entry.cCompiler);
        terms.append(entry.cxxCompiler);
        terms.append(entry.targetTriple);
    }
    return terms.join(QLatin1Char(' ')).contains(filterText, Qt::CaseInsensitive);
}

QString SuCompilerPreferencesPage::providerId() const
{
    return mDescriptor.id;
}

QString SuCompilerPreferencesPage::newManualId() const
{
    return QStringLiteral("manual/%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
}

int SuCompilerPreferencesPage::selectedEntryIndex() const
{
    QTreeWidgetItem* item = mTree->currentItem();
    return item ? item->data(0, EntryIndexRole).toInt() : -1;
}

const SuCompilerKind* SuCompilerPreferencesPage::kindForType(const QString& type) const
{
    for (const SuCompilerKind& kind : mDescriptor.compilerKinds)
    {
        if (kind.displayName == type)
        {
            return &kind;
        }
    }
    return nullptr;
}

void SuCompilerPreferencesPage::rebuildTree()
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
        item->setText(1, entry.type);
        item->setText(2, tr("C/C++"));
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

void SuCompilerPreferencesPage::showEntry(int index)
{
    const bool valid = index >= 0 && index < mEntries.size();
    mUpdatingUi = true;
    const QSignalBlocker nameBlocker { mName };
    const QSignalBlocker cBlocker { mCCompiler };
    const QSignalBlocker cxxBlocker { mCxxCompiler };
    const QSignalBlocker codegenBlocker { mCodegenFlags };
    const QSignalBlocker linkerBlocker { mLinkerFlags };
    const QSignalBlocker tripleBlocker { mTargetTriple };
    const QSignalBlocker toolchainBlocker { mToolchainFile };
    const QSignalBlocker sysrootBlocker { mSysroot };
    const QSignalBlocker provideBlocker { mProvideCxx };

    for (QWidget* widget : { static_cast<QWidget*>(mName), static_cast<QWidget*>(mCCompiler),
                             static_cast<QWidget*>(mCxxCompiler), static_cast<QWidget*>(mCodegenFlags),
                             static_cast<QWidget*>(mLinkerFlags), static_cast<QWidget*>(mTargetTriple),
                             static_cast<QWidget*>(mToolchainFile), static_cast<QWidget*>(mSysroot) })
    {
        widget->setEnabled(valid);
    }
    mProvideCxx->setEnabled(valid);
    for (QPushButton* browse : std::as_const(mBrowseButtons))
    {
        browse->setEnabled(valid);
    }
    if (mDetailsHint)
    {
        mDetailsHint->hide();
    }

    if (!valid)
    {
        mName->clear();
        mCCompiler->clear();
        mCxxCompiler->clear();
        mCodegenFlags->clear();
        mLinkerFlags->clear();
        mTargetTriple->clear();
        mToolchainFile->clear();
        mSysroot->clear();
        mType->clear();
        mAbi->clear();
        mVersion->clear();
        mUpdatingUi = false;
        return;
    }

    const SuCompilerEntry& entry = mEntries.at(index);
    const bool automatic = entry.source != QLatin1String("manual");
    for (QLineEdit* edit :
         { mName, mCCompiler, mCxxCompiler, mCodegenFlags, mLinkerFlags, mTargetTriple, mToolchainFile, mSysroot })
    {
        edit->setReadOnly(automatic);
    }
    mProvideCxx->setEnabled(!automatic);
    for (QPushButton* browse : std::as_const(mBrowseButtons))
    {
        browse->setEnabled(!automatic);
    }
    if (mDetailsHint)
    {
        mDetailsHint->setVisible(automatic);
    }

    mName->setText(entry.name);
    mCCompiler->setText(entry.cCompiler);
    mCxxCompiler->setText(entry.cxxCompiler);
    mCodegenFlags->setText(joinedFlags(entry.platformCodegenFlags));
    mLinkerFlags->setText(joinedFlags(entry.platformLinkerFlags));
    mTargetTriple->setText(entry.targetTriple);
    mToolchainFile->setText(entry.toolchainFile);
    mSysroot->setText(entry.sysroot);
    mType->setText(entry.type);
    mAbi->setText(entry.abi);
    mVersion->setText(entry.version);
    mProvideCxx->setChecked(true);
    mCxxCompiler->setEnabled(true);
    mUpdatingUi = false;
}

void SuCompilerPreferencesPage::updateEntryFromUi()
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
    entry.cCompiler = mCCompiler->text().trimmed();
    entry.cxxCompiler = mCxxCompiler->text().trimmed();
    entry.platformCodegenFlags = splitFlags(mCodegenFlags->text());
    entry.platformLinkerFlags = splitFlags(mLinkerFlags->text());
    entry.targetTriple = mTargetTriple->text().trimmed();
    entry.toolchainFile = mToolchainFile->text().trimmed();
    entry.sysroot = mSysroot->text().trimmed();
    entry.abi = SuCompilerScanner::abiForTarget(entry.targetTriple);
    mAbi->setText(entry.abi);

    QTreeWidgetItem* item = mTree->currentItem();
    if (item)
    {
        item->setText(0, entry.name);
        item->setText(1, entry.type);
    }
    writeSettings();
}

void SuCompilerPreferencesPage::addManual(const SuCompilerKind& kind)
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Select the %1 C++ compiler").arg(kind.displayName),
                                                      mCxxCompiler->text());
    if (path.isEmpty())
    {
        return;
    }

    SuCompilerEntry entry = SuCompilerScanner::probe(path, kind);
    if (!entry.isValid())
    {
        QMessageBox::warning(this, tr("Add compiler"), tr("The selected file is not an executable C++ compiler."));
        return;
    }

    entry.id = newManualId();
    entry.source = QStringLiteral("manual");
    mEntries.append(entry);
    writeSettings();
    rebuildTree();
}

void SuCompilerPreferencesPage::removeSelected()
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

void SuCompilerPreferencesPage::removeAll()
{
    if (mEntries.isEmpty())
    {
        return;
    }
    if (QMessageBox::question(this, tr("Remove All"),
                              tr("Remove every tool chain from the list? The build systems fall back to their "
                                 "own compiler discovery.")) != QMessageBox::Yes)
    {
        return;
    }
    mEntries.clear();
    writeSettings();
    rebuildTree();
}

void SuCompilerPreferencesPage::redetect()
{
    const QList<SuCompilerEntry> detected = SuCompilerScanner::scan(mDescriptor.compilerKinds);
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
            if (candidate.id != existing.id)
            {
                continue;
            }
            SuCompilerEntry updated = candidate;
            updated.name = existing.name;
            updated.platformCodegenFlags = existing.platformCodegenFlags;
            updated.platformLinkerFlags = existing.platformLinkerFlags;
            updated.toolchainFile = existing.toolchainFile;
            updated.sysroot = existing.sysroot;
            merged.append(updated);
            consumed.insert(candidate.id);
            matched = true;
            break;
        }
        if (!matched)
        {
            // The compiler is gone; keep a manual-looking entry only when it is still valid.
            if (QFileInfo::exists(existing.cxxCompiler))
            {
                merged.append(existing);
            }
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

void SuCompilerPreferencesPage::writeSettings()
{
    SuCompilerStore::setEntries(providerId(), mEntries);
}

void SuCompilerPreferencesPage::loadSettings()
{
    mEntries = SuCompilerStore::entries(providerId());
    if (mEntries.isEmpty() && !mDescriptor.compilerKinds.isEmpty())
    {
        mEntries = SuCompilerScanner::scan(mDescriptor.compilerKinds);
        writeSettings();
    }
    rebuildTree();
}

void SuCompilerPreferencesPage::restoreDefaults()
{
    SuCompilerStore::setEntries(providerId(), {});
    mEntries = SuCompilerScanner::scan(mDescriptor.compilerKinds);
    writeSettings();
    rebuildTree();
}

QT_END_NAMESPACE
