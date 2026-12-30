// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonToolchainPreferencesPage.h"

#include "SuInterpreterStore.h"
#include "SuItemViewDefaults.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuPythonInterpreterScanner.h"

#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUuid>
#include <QVBoxLayout>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int EntryIndexRole = Qt::UserRole;
constexpr QLatin1String Scope { "python" };

QString manualId()
{
    return QStringLiteral("manual/%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
}
} // namespace

SuPythonToolchainPreferencesPage::SuPythonToolchainPreferencesPage(QString group, QWidget* parent) :
    SuPreferencesPage { parent }, mGroup { std::move(group) }
{
    buildUi();
    mEntries = SuInterpreterStore::entries(Scope);
    rebuildTree();
}

void SuPythonToolchainPreferencesPage::buildUi()
{
    mTree = new QTreeWidget { this };
    mTree->setObjectName(QStringLiteral("pythonInterpreterTree"));
    mTree->setColumnCount(4);
    mTree->setHeaderLabels({ tr("Name"), tr("Kind"), tr("Interpreter"), tr("Version") });
    mTree->setRootIsDecorated(false);
    mTree->setUniformRowHeights(true);
    mTree->setSelectionMode(QAbstractItemView::SingleSelection);
    mTree->header()->resizeSection(0, 280);
    mTree->header()->resizeSection(1, 130);
    mTree->header()->resizeSection(2, 320);
    SuItemViewDefaults::apply(mTree, this);

    mAddButton = new QPushButton { tr("Add Interpreter..."), this };
    mAddButton->setObjectName(QStringLiteral("pythonInterpreterAdd"));
    mRemoveButton = new QPushButton { tr("Remove"), this };
    mRemoveButton->setObjectName(QStringLiteral("pythonInterpreterRemove"));
    mRemoveAllButton = new QPushButton { tr("Remove All"), this };
    mRemoveAllButton->setObjectName(QStringLiteral("pythonInterpreterRemoveAll"));
    mRedetectButton = new QPushButton { tr("Re-detect"), this };
    mRedetectButton->setObjectName(QStringLiteral("pythonInterpreterRedetect"));

    auto* buttons = new QVBoxLayout;
    buttons->addWidget(mAddButton);
    buttons->addWidget(mRemoveButton);
    buttons->addWidget(mRemoveAllButton);
    buttons->addStretch(1);
    buttons->addWidget(mRedetectButton);

    auto* treeRow = new QHBoxLayout;
    treeRow->addWidget(mTree, 1);
    treeRow->addLayout(buttons);

    mNote = new QLabel { tr("Interpreters are discovered from PATH, conda, project environments "
                            "(.venv/venv/env) and pipenv/Poetry/uv/hatch. The list is machine-wide; "
                            "each project selects one on the Python main toolbar."),
                         this };
    mNote->setWordWrap(true);
    QFont noteFont = mNote->font();
    noteFont.setItalic(true);
    mNote->setFont(noteFont);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(treeRow, 1);
    layout->addWidget(mNote);

    connect(mAddButton, &QPushButton::clicked, this, [this]()
    {
        addManual();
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
}

QString SuPythonToolchainPreferencesPage::settingsGroup() const
{
    return mGroup.isEmpty() ? QStringLiteral("python/toolchains") : mGroup;
}

QString SuPythonToolchainPreferencesPage::name() const
{
    return tr("Interpreters");
}

bool SuPythonToolchainPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(),           tr("Python interpreter"),
                         tr("virtualenv"), tr("conda"),
                         tr("poetry"),     tr("pipenv"),
                         tr("uv"),         tr("hatch") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuPythonToolchainPreferencesPage::loadSettings()
{
    mEntries = SuInterpreterStore::entries(Scope);
    rebuildTree();
}

void SuPythonToolchainPreferencesPage::writeSettings()
{
    SuInterpreterStore::setEntries(Scope, mEntries);
}

void SuPythonToolchainPreferencesPage::rebuildTree()
{
    mTree->clear();
    for (int index = 0; index < mEntries.size(); ++index)
    {
        const SuInterpreterEntry& entry = mEntries.at(index);
        auto* item = new QTreeWidgetItem { mTree };
        item->setText(0, entry.name);
        item->setText(1, entry.kind);
        item->setText(2, entry.executable);
        item->setText(3, entry.version);
        item->setData(0, EntryIndexRole, index);
    }
}

int SuPythonToolchainPreferencesPage::selectedEntryIndex() const
{
    const QList<QTreeWidgetItem*> selected = mTree->selectedItems();
    if (selected.isEmpty())
    {
        return -1;
    }
    return selected.first()->data(0, EntryIndexRole).toInt();
}

void SuPythonToolchainPreferencesPage::addManual()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Select Python interpreter"), {});
    if (path.isEmpty())
    {
        return;
    }
    SuInterpreterEntry entry = SuPythonInterpreterScanner::probe(path, {}, QStringLiteral("manual"));
    if (!entry.isValid())
    {
        return;
    }
    entry.id = manualId();
    entry.source = QStringLiteral("manual");
    mEntries.append(entry);
    writeSettings();
    rebuildTree();
}

void SuPythonToolchainPreferencesPage::removeSelected()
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

void SuPythonToolchainPreferencesPage::removeAll()
{
    mEntries.clear();
    writeSettings();
    rebuildTree();
}

void SuPythonToolchainPreferencesPage::redetect()
{
    QList<SuInterpreterEntry> detected = SuPythonInterpreterScanner::scan();
    if (projectManager && projectManager->isInitialized())
    {
        const auto projects = projectManager->allProjects();
        for (auto it = projects.cbegin(); it != projects.cend(); ++it)
        {
            if (it.value())
            {
                detected.append(SuPythonInterpreterScanner::projectEnvironments(it.value()->location()));
            }
        }
    }

    // Preserve manual entries; refresh automatic entries by executable path.
    QList<SuInterpreterEntry> merged;
    for (const SuInterpreterEntry& entry : std::as_const(mEntries))
    {
        if (entry.source == QLatin1String("manual"))
        {
            merged.append(entry);
        }
    }
    QSet<QString> seen;
    for (const SuInterpreterEntry& entry : std::as_const(detected))
    {
        if (!entry.isValid() || seen.contains(entry.executable))
        {
            continue;
        }
        seen.insert(entry.executable);
        merged.append(entry);
    }
    mEntries = merged;
    writeSettings();
    rebuildTree();
}

void SuPythonToolchainPreferencesPage::restoreDefaults()
{
    mEntries.clear();
    redetect();
}

void SuPythonToolchainPreferencesPage::retranslateUi()
{
    mTree->setHeaderLabels({ tr("Name"), tr("Kind"), tr("Interpreter"), tr("Version") });
    mAddButton->setText(tr("Add Interpreter..."));
    mRemoveButton->setText(tr("Remove"));
    mRemoveAllButton->setText(tr("Remove All"));
    mRedetectButton->setText(tr("Re-detect"));
    mNote->setText(tr("Interpreters are discovered from PATH, conda, project environments "
                      "(.venv/venv/env) and pipenv/Poetry/uv/hatch. The list is machine-wide; "
                      "projects select one on the Python Build page."));
}

QT_END_NAMESPACE
