// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebuggerPreferencesPage.h"

#include "SuDebuggerStore.h"
#include "SuItemViewDefaults.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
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
#include <QPushButton>
#include <QSet>
#include <QSettings>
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
const char* const AutoGroupLabel = QT_TRANSLATE_NOOP("SuDebuggerPreferencesPage", "Automatically Managed");
const char* const ManualGroupLabel = QT_TRANSLATE_NOOP("SuDebuggerPreferencesPage", "Manual");

} // namespace

class SuDebuggerPreferencesPagePrivate
{
    Q_DECLARE_TR_FUNCTIONS(SuDebuggerPreferencesPage)
public:
    explicit SuDebuggerPreferencesPagePrivate(SuDebuggerPreferencesPage* interface);

    void buildUi();
    void rebuildTree();
    void rebuildDefaultCombo();
    void showEntry(int index);
    void updateEntryFromUi();
    void addManual(const SuDebuggerKind& kind);
    void removeSelected();
    void removeAll();
    void redetect();
    void retranslateUi();
    void writeSettings();
    QString newManualId() const;
    int selectedEntryIndex() const;

public:
    SuDebuggerPreferencesPage* owner;

    QString scope;
    QString group;
    QList<SuDebuggerKind> kinds;
    QList<SuDebuggerEntry> entries;
    bool updatingUi { false };

    QCheckBox* debuginfod { nullptr };
    QComboBox* defaultCombo { nullptr };
    QLabel* defaultLabel { nullptr };
    QTreeWidget* tree { nullptr };
    QTreeWidgetItem* autoGroup { nullptr };
    QTreeWidgetItem* manualGroup { nullptr };
    QPushButton* addButton { nullptr };
    QPushButton* removeButton { nullptr };
    QPushButton* removeAllButton { nullptr };
    QPushButton* redetectButton { nullptr };

    QGroupBox* detailsBox { nullptr };
    QLineEdit* name { nullptr };
    QLineEdit* path { nullptr };
    QLineEdit* workingDirectory { nullptr };
    QPushButton* browse { nullptr };
    QLabel* detailsHint { nullptr };
    QLabel* nameLabel { nullptr };
    QLabel* pathLabel { nullptr };
    QLabel* typeLabel { nullptr };
    QLabel* abiLabel { nullptr };
    QLabel* versionLabel { nullptr };
    QLabel* dapLabel { nullptr };
    QLabel* workingDirectoryLabel { nullptr };
    QLabel* type { nullptr };
    QLabel* abi { nullptr };
    QLabel* version { nullptr };
    QLabel* dap { nullptr };
    QLabel* note { nullptr };
};

// -----------------------------------------------------------------------------

SuDebuggerPreferencesPage::SuDebuggerPreferencesPage(QString scope,
                                                     QList<SuDebuggerKind> kinds,
                                                     QString group,
                                                     QWidget* parent) :
    SuPreferencesPage { parent }, impl { new SuDebuggerPreferencesPagePrivate { this } }
{
    impl->scope = std::move(scope);
    impl->group = std::move(group);
    impl->kinds = std::move(kinds);

    impl->buildUi();
    // Read the stored list (cheap) so the filter can see it before the page is shown; the
    // first scan happens in loadSettings(), when the widget displays the page.
    impl->entries = SuDebuggerStore::entries(impl->scope);
    impl->rebuildTree();
}

SuDebuggerPreferencesPage::~SuDebuggerPreferencesPage()
{
    delete impl;
}

QString SuDebuggerPreferencesPage::settingsGroup() const
{
    return impl->group;
}

QString SuDebuggerPreferencesPage::name() const
{
    return tr("Debugger");
}

bool SuDebuggerPreferencesPage::matchesFilter(const QString& filterText) const
{
    QStringList terms { name(), tr("gdb"), tr("lldb"), tr("debugger") };
    for (const SuDebuggerEntry& entry : impl->entries)
    {
        terms.append(entry.name);
        terms.append(entry.type);
        terms.append(entry.path);
        terms.append(entry.abi);
    }
    return terms.join(QLatin1Char(' ')).contains(filterText, Qt::CaseInsensitive);
}

void SuDebuggerPreferencesPage::restoreDefaults()
{
    QSettings store = settings();
    store.remove(QStringLiteral("gusu/debug/useDebuginfod"));
    SuDebuggerStore::setEntries(impl->scope, {});
    SuDebuggerStore::setDefaultId(impl->scope, {});
    impl->entries = SuDebuggerScanner::scan(impl->kinds);
    impl->rebuildTree();
    impl->writeSettings();
}

void SuDebuggerPreferencesPage::loadSettings()
{
    const QSignalBlocker debuginfodBlocker { impl->debuginfod };
    impl->debuginfod->setChecked(settings().value(QStringLiteral("gusu/debug/useDebuginfod"), false).toBool());

    impl->entries = SuDebuggerStore::entries(impl->scope);
    if (impl->entries.isEmpty() && !impl->kinds.isEmpty())
    {
        impl->entries = SuDebuggerScanner::scan(impl->kinds);
    }
    impl->rebuildTree();
    // Auto-populate the default with the first detected debugger so a fresh workspace needs no
    // extra step; the combo writes it on construction through rebuildDefaultCombo().
    if (SuDebuggerStore::defaultId(impl->scope).isEmpty() && !impl->entries.isEmpty() &&
        impl->defaultCombo->count() > 1)
    {
        impl->updatingUi = true;
        impl->defaultCombo->setCurrentIndex(1);
        impl->updatingUi = false;
        SuDebuggerStore::setDefaultId(impl->scope, impl->defaultCombo->currentData().toString());
    }
    impl->writeSettings();
}

void SuDebuggerPreferencesPage::retranslateUi()
{
    impl->retranslateUi();
}

// -----------------------------------------------------------------------------

SuDebuggerPreferencesPagePrivate::SuDebuggerPreferencesPagePrivate(SuDebuggerPreferencesPage* interface) :
    owner { interface }
{
}

void SuDebuggerPreferencesPagePrivate::buildUi()
{
    debuginfod = new QCheckBox { tr("Query debuginfod for system symbols (may slow startup)"), owner };
    debuginfod->setObjectName(QStringLiteral("debuggerDebuginfod"));
    debuginfod->setToolTip(tr("Distributions export DEBUGINFOD_URLS. When the symbol server is slow or "
                                     "unreachable, LLDB/GDB can wait a long time before the first stop. Leave this "
                                     "off for fast startup; enable it when you need symbols for system libraries."));

    defaultCombo = new QComboBox { owner };
    defaultCombo->setObjectName(QStringLiteral("debuggerDefault"));

    tree = new QTreeWidget { owner };
    tree->setObjectName(QStringLiteral("debuggerTree"));
    tree->setColumnCount(3);
    tree->setHeaderLabels({ tr("Name"), tr("Path"), tr("Type") });
    tree->setRootIsDecorated(true);
    tree->setUniformRowHeights(true);
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    tree->header()->resizeSection(0, 400);
    SuItemViewDefaults::apply(tree, owner);

    // A normal QPushButton opens its menu on click and matches the Remove/Re-detect buttons
    // beside it; QToolButton's InstantPopup looked out of place in this page.
    addButton = new QPushButton { tr("Add"), owner };
    addButton->setObjectName(QStringLiteral("debuggerAdd"));
    auto* addMenu = new QMenu { addButton };
    for (const SuDebuggerKind& kind : kinds)
    {
        QAction* action = addMenu->addAction(kind.displayName);
        QObject::connect(action, &QAction::triggered, owner, [this, kind]()
        {
            addManual(kind);
        });
    }
    addButton->setMenu(addMenu);

    removeButton = new QPushButton { tr("Remove"), owner };
    removeButton->setObjectName(QStringLiteral("debuggerRemove"));
    removeAllButton = new QPushButton { tr("Remove All"), owner };
    removeAllButton->setObjectName(QStringLiteral("debuggerRemoveAll"));
    redetectButton = new QPushButton { tr("Re-detect"), owner };
    redetectButton->setObjectName(QStringLiteral("debuggerRedetect"));

    auto* buttons = new QVBoxLayout;
    buttons->addWidget(addButton);
    buttons->addWidget(removeButton);
    buttons->addWidget(removeAllButton);
    buttons->addStretch(1);
    buttons->addWidget(redetectButton);

    auto* defaultRow = new QHBoxLayout;
    defaultLabel = new QLabel { tr("Default debugger:"), owner };
    defaultRow->addWidget(defaultLabel);
    defaultRow->addWidget(defaultCombo, 1);

    auto* treeRow = new QHBoxLayout;
    treeRow->addWidget(tree, 1);
    treeRow->addLayout(buttons);

    detailsBox = new QGroupBox { tr("Debugger details"), owner };
    auto* form = new QFormLayout { detailsBox };
    name = new QLineEdit { detailsBox };
    name->setObjectName(QStringLiteral("debuggerName"));
    path = new QLineEdit { detailsBox };
    path->setObjectName(QStringLiteral("debuggerPath"));
    workingDirectory = new QLineEdit { detailsBox };
    workingDirectory->setObjectName(QStringLiteral("debuggerWorkingDirectory"));
    type = new QLabel { detailsBox };
    type->setObjectName(QStringLiteral("debuggerType"));
    abi = new QLabel { detailsBox };
    abi->setObjectName(QStringLiteral("debuggerAbi"));
    version = new QLabel { detailsBox };
    version->setObjectName(QStringLiteral("debuggerVersion"));
    dap = new QLabel { detailsBox };
    dap->setObjectName(QStringLiteral("debuggerDap"));

    auto* pathRow = new QWidget { detailsBox };
    auto* pathLayout = new QHBoxLayout { pathRow };
    pathLayout->setContentsMargins(0, 0, 0, 0);
    pathLayout->setSpacing(4);
    pathLayout->addWidget(path, 1);
    browse = new QPushButton { tr("Browse..."), pathRow };
    browse->setObjectName(QStringLiteral("debuggerBrowse"));
    pathLayout->addWidget(browse);
    QObject::connect(browse, &QPushButton::clicked, owner, [this]()
    {
        const QString p = QFileDialog::getOpenFileName(owner, tr("Select a debugger"), path->text());
        if (!p.isEmpty())
        {
            path->setText(p);
        }
    });

    nameLabel = new QLabel { tr("Name:"), detailsBox };
    pathLabel = new QLabel { tr("Path:"), detailsBox };
    typeLabel = new QLabel { tr("Type:"), detailsBox };
    abiLabel = new QLabel { tr("ABIs:"), detailsBox };
    versionLabel = new QLabel { tr("Version:"), detailsBox };
    dapLabel = new QLabel { tr("DAP adapter:"), detailsBox };
    workingDirectoryLabel = new QLabel { tr("Working directory:"), detailsBox };
    form->addRow(nameLabel, name);
    form->addRow(pathLabel, pathRow);
    form->addRow(typeLabel, type);
    form->addRow(abiLabel, abi);
    form->addRow(versionLabel, version);
    form->addRow(dapLabel, dap);
    form->addRow(workingDirectoryLabel, workingDirectory);

    detailsHint = new QLabel { tr("Automatically detected entries are read-only. Use Add to create a custom "
                                  "debugger entry that you can edit."),
                               detailsBox };
    detailsHint->setObjectName(QStringLiteral("debuggerDetailsHint"));
    detailsHint->setWordWrap(true);
    detailsHint->hide();
    form->addRow(detailsHint);

    note = new QLabel { tr("The list is machine-wide. The default debugger starts the DAP session unless "
                           "gusu/debug/adapter is set explicitly."),
                        owner };
    note->setWordWrap(true);
    QFont noteFont = note->font();
    noteFont.setItalic(true);
    note->setFont(noteFont);

    auto* layout = new QVBoxLayout { owner };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addWidget(debuginfod);
    layout->addLayout(defaultRow);
    layout->addLayout(treeRow, 1);
    layout->addWidget(detailsBox);
    layout->addWidget(note);

    QObject::connect(debuginfod, &QCheckBox::toggled, owner, [this](bool checked)
    {
        QSettings store = owner->settings();
        store.setValue(QStringLiteral("gusu/debug/useDebuginfod"), checked);
    });
    QObject::connect(defaultCombo, &QComboBox::currentIndexChanged, owner, [this](int)
    {
        if (updatingUi)
        {
            return;
        }
        SuDebuggerStore::setDefaultId(scope, defaultCombo->currentData().toString());
    });
    QObject::connect(tree, &QTreeWidget::currentItemChanged, owner, [this](QTreeWidgetItem* current, QTreeWidgetItem*)
    {
        showEntry(current ? current->data(0, EntryIndexRole).toInt() : -1);
    });
    QObject::connect(removeButton, &QPushButton::clicked, owner, [this]()
    {
        removeSelected();
    });
    QObject::connect(removeAllButton, &QPushButton::clicked, owner, [this]()
    {
        removeAll();
    });
    QObject::connect(redetectButton, &QPushButton::clicked, owner, [this]()
    {
        redetect();
    });
    QObject::connect(name, &QLineEdit::textChanged, owner, [this](const QString&)
    {
        updateEntryFromUi();
    });
    QObject::connect(path, &QLineEdit::textChanged, owner, [this](const QString&)
    {
        updateEntryFromUi();
    });
    QObject::connect(workingDirectory, &QLineEdit::textChanged, owner, [this](const QString&)
    {
        updateEntryFromUi();
    });
}

QString SuDebuggerPreferencesPagePrivate::newManualId() const
{
    return QStringLiteral("manual/%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
}

int SuDebuggerPreferencesPagePrivate::selectedEntryIndex() const
{
    QTreeWidgetItem* item = tree->currentItem();
    return item ? item->data(0, EntryIndexRole).toInt() : -1;
}

void SuDebuggerPreferencesPagePrivate::rebuildDefaultCombo()
{
    const QString selected = defaultCombo->currentData().toString().isEmpty() ? SuDebuggerStore::defaultId(scope) :
                                                                                defaultCombo->currentData().toString();
    const QSignalBlocker blocker { defaultCombo };
    defaultCombo->clear();
    defaultCombo->addItem(tr("No debugger (use gdb -i=dap)"), QString());
    for (const SuDebuggerEntry& entry : entries)
    {
        defaultCombo->addItem(entry.name, entry.id);
    }
    const int index = defaultCombo->findData(selected);
    if (index >= 0)
    {
        defaultCombo->setCurrentIndex(index);
    }
    else if (defaultCombo->count() > 1)
    {
        defaultCombo->setCurrentIndex(1);
    }
}

void SuDebuggerPreferencesPagePrivate::rebuildTree()
{
    const int selected = selectedEntryIndex();
    tree->clear();

    autoGroup = new QTreeWidgetItem { tree };
    autoGroup->setText(0, tr(AutoGroupLabel));
    autoGroup->setData(0, EntryIndexRole, -1);
    autoGroup->setFirstColumnSpanned(true);
    QFont groupFont = autoGroup->font(0);
    groupFont.setBold(true);
    autoGroup->setFont(0, groupFont);

    manualGroup = new QTreeWidgetItem { tree };
    manualGroup->setText(0, tr(ManualGroupLabel));
    manualGroup->setData(0, EntryIndexRole, -1);
    manualGroup->setFirstColumnSpanned(true);
    manualGroup->setFont(0, groupFont);

    QTreeWidgetItem* firstEntry = nullptr;
    for (int index = 0; index < entries.size(); ++index)
    {
        const SuDebuggerEntry& entry = entries.at(index);
        QTreeWidgetItem* parent = entry.source == QLatin1String("manual") ? manualGroup : autoGroup;
        auto* item = new QTreeWidgetItem { parent };
        item->setText(0, entry.name);
        item->setText(1, entry.path);
        item->setText(2, entry.type);
        item->setData(0, EntryIndexRole, index);
        if (!firstEntry)
        {
            firstEntry = item;
        }
    }

    tree->expandAll();
    rebuildDefaultCombo();

    if (selected >= 0 && selected < entries.size())
    {
        for (QTreeWidgetItemIterator it { tree }; *it; ++it)
        {
            if ((*it)->data(0, EntryIndexRole).toInt() == selected)
            {
                tree->setCurrentItem(*it);
                return;
            }
        }
    }
    tree->setCurrentItem(firstEntry);
    showEntry(firstEntry ? firstEntry->data(0, EntryIndexRole).toInt() : -1);
}

void SuDebuggerPreferencesPagePrivate::retranslateUi()
{
    debuginfod->setText(tr("Query debuginfod for system symbols (may slow startup)"));
    debuginfod->setToolTip(tr("Distributions export DEBUGINFOD_URLS. When the symbol server is slow or "
                              "unreachable, LLDB/GDB can wait a long time before the first stop. Leave this "
                              "off for fast startup; enable it when you need symbols for system libraries."));
    defaultLabel->setText(tr("Default debugger:"));
    tree->setHeaderLabels({ tr("Name"), tr("Path"), tr("Type") });
    addButton->setText(tr("Add"));
    removeButton->setText(tr("Remove"));
    removeAllButton->setText(tr("Remove All"));
    redetectButton->setText(tr("Re-detect"));
    detailsBox->setTitle(tr("Debugger details"));
    nameLabel->setText(tr("Name:"));
    pathLabel->setText(tr("Path:"));
    typeLabel->setText(tr("Type:"));
    abiLabel->setText(tr("ABIs:"));
    versionLabel->setText(tr("Version:"));
    dapLabel->setText(tr("DAP adapter:"));
    workingDirectoryLabel->setText(tr("Working directory:"));
    browse->setText(tr("Browse..."));
    detailsHint->setText(tr("Automatically detected entries are read-only. Use Add to create a custom "
                            "debugger entry that you can edit."));
    note->setText(tr("The list is machine-wide. The default debugger starts the DAP session unless "
                     "gusu/debug/adapter is set explicitly."));
    if (autoGroup)
    {
        autoGroup->setText(0, tr(AutoGroupLabel));
    }
    if (manualGroup)
    {
        manualGroup->setText(0, tr(ManualGroupLabel));
    }
    if (defaultCombo->count() > 0)
    {
        defaultCombo->setItemText(0, tr("No debugger (use gdb -i=dap)"));
    }
    showEntry(selectedEntryIndex());
}

void SuDebuggerPreferencesPagePrivate::showEntry(int index)
{
    const bool valid = index >= 0 && index < entries.size();
    updatingUi = true;
    const QSignalBlocker nameBlocker { name };
    const QSignalBlocker pathBlocker { path };
    const QSignalBlocker workingBlocker { workingDirectory };

    for (QWidget* widget :
         { static_cast<QWidget*>(name), static_cast<QWidget*>(path), static_cast<QWidget*>(workingDirectory) })
    {
        widget->setEnabled(valid);
    }
    if (browse)
    {
        browse->setEnabled(valid);
    }
    if (detailsHint)
    {
        detailsHint->hide();
    }

    if (!valid)
    {
        name->clear();
        path->clear();
        workingDirectory->clear();
        type->clear();
        abi->clear();
        version->clear();
        dap->clear();
        updatingUi = false;
        return;
    }

    const SuDebuggerEntry& entry = entries.at(index);
    const bool automatic = entry.source != QLatin1String("manual");
    for (QLineEdit* edit : { name, path, workingDirectory })
    {
        edit->setReadOnly(automatic);
    }
    if (browse)
    {
        browse->setEnabled(!automatic);
    }
    if (detailsHint)
    {
        detailsHint->setVisible(automatic);
    }

    name->setText(entry.name);
    path->setText(entry.path);
    workingDirectory->setText(entry.workingDirectory);
    type->setText(entry.type);
    abi->setText(entry.abi);
    version->setText(entry.version);
    dap->setText(
        entry.dapSupported ?
            tr("%1 %2").arg(entry.adapterProgram, entry.adapterArguments.join(QLatin1Char(' '))).trimmed() :
            tr("Not available (no lldb-dap)"));
    updatingUi = false;
}

void SuDebuggerPreferencesPagePrivate::updateEntryFromUi()
{
    if (updatingUi)
    {
        return;
    }
    const int index = selectedEntryIndex();
    if (index < 0 || index >= entries.size())
    {
        return;
    }

    SuDebuggerEntry& entry = entries[index];
    entry.name = name->text().trimmed();
    entry.path = path->text().trimmed();
    entry.workingDirectory = workingDirectory->text().trimmed();

    QTreeWidgetItem* item = tree->currentItem();
    if (item)
    {
        item->setText(0, entry.name);
        item->setText(1, entry.path);
    }
    writeSettings();
}

void SuDebuggerPreferencesPagePrivate::addManual(const SuDebuggerKind& kind)
{
    const QString p =
        QFileDialog::getOpenFileName(owner, tr("Select the %1 debugger").arg(kind.displayName), path->text());
    if (p.isEmpty())
    {
        return;
    }

    SuDebuggerEntry entry = SuDebuggerScanner::probe(p, kind);
    if (!entry.isValid())
    {
        QMessageBox::warning(owner, tr("Add debugger"),
                             tr("The selected file is not an executable debugger."));
        return;
    }

    entry.id = newManualId();
    entry.source = QStringLiteral("manual");
    entries.append(entry);
    rebuildTree();
    writeSettings();
}

void SuDebuggerPreferencesPagePrivate::removeSelected()
{
    const int index = selectedEntryIndex();
    if (index < 0 || index >= entries.size())
    {
        return;
    }
    entries.removeAt(index);
    rebuildTree();
    writeSettings();
}

void SuDebuggerPreferencesPagePrivate::removeAll()
{
    if (entries.isEmpty())
    {
        return;
    }
    if (QMessageBox::question(
            owner, tr("Remove All"),
            tr("Remove every debugger from the list? Debug sessions fall back to gdb -i=dap.")) !=
        QMessageBox::Yes)
    {
        return;
    }
    entries.clear();
    rebuildTree();
    writeSettings();
}

void SuDebuggerPreferencesPagePrivate::redetect()
{
    const QList<SuDebuggerEntry> detected = SuDebuggerScanner::scan(kinds);
    QList<SuDebuggerEntry> merged;
    QSet<QString> consumed;

    for (const SuDebuggerEntry& existing : std::as_const(entries))
    {
        if (existing.source == QLatin1String("manual"))
        {
            merged.append(existing);
            continue;
        }

        bool matched = false;
        for (const SuDebuggerEntry& candidate : detected)
        {
            if (candidate.id != existing.id)
            {
                continue;
            }
            SuDebuggerEntry updated = candidate;
            updated.name = existing.name;
            updated.workingDirectory = existing.workingDirectory;
            merged.append(updated);
            consumed.insert(candidate.id);
            matched = true;
            break;
        }
        if (!matched && QFileInfo::exists(existing.path))
        {
            merged.append(existing);
        }
    }

    for (const SuDebuggerEntry& candidate : detected)
    {
        if (!consumed.contains(candidate.id))
        {
            merged.append(candidate);
        }
    }

    entries = merged;
    rebuildTree();
    writeSettings();
}

void SuDebuggerPreferencesPagePrivate::writeSettings()
{
    SuDebuggerStore::setEntries(scope, entries);
    SuDebuggerStore::setDefaultId(scope, defaultCombo->currentData().toString());
}

QT_END_NAMESPACE
