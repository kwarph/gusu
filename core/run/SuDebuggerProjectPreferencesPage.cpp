// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebuggerProjectPreferencesPage.h"

#include "SuDebuggerEntry.h"
#include "SuDebuggerScanner.h"
#include "SuDebuggerStore.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFont>
#include <QFormLayout>
#include <QLabel>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{
constexpr QLatin1String DebuggerKey { "debug/debugger" };
}

SuDebuggerProjectPreferencesPage::SuDebuggerProjectPreferencesPage(QString scope,
                                                                   QString group,
                                                                   QWidget* parent) :
    SuPreferencesPage { parent }, mScope { std::move(scope) }, mGroup { std::move(group) }
{
    mOverride = new QCheckBox { tr("Override the workspace default debugger for this project"), this };
    mOverride->setObjectName(QStringLiteral("projectDebuggerOverride"));

    mDebugger = new QComboBox { this };
    mDebugger->setObjectName(QStringLiteral("projectDebuggerCombo"));

    mInfo = new QLabel { this };
    mInfo->setObjectName(QStringLiteral("projectDebuggerInfo"));
    mInfo->setWordWrap(true);
    mInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);

    mNote = new QLabel { tr("The debugger list is shared by all projects and lives in Preferences > "
                            "C/C++/Rust > Build & Run > Debugger. This page only chooses which entry this "
                            "project uses."),
                         this };
    mNote->setWordWrap(true);
    QFont noteFont = mNote->font();
    noteFont.setItalic(true);
    mNote->setFont(noteFont);

    auto* form = new QFormLayout;
    form->addRow(mOverride);
    mDebuggerLabel = new QLabel { tr("Debugger:"), this };
    form->addRow(mDebuggerLabel, mDebugger);
    form->addRow(QString {}, mInfo);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(mNote);
    layout->addStretch(1);

    connect(mOverride, &QCheckBox::toggled, this, [this](bool checked)
    {
        // "Override" with the inherit item selected would store nothing and silently turn
        // itself off on the next load; pick the first concrete debugger instead.
        if (checked && mDebugger->currentData().toString().isEmpty() && mDebugger->count() > 1)
        {
            mDebugger->setCurrentIndex(1);
        }
        updateControls();
        writeSettings();
    });
    connect(mDebugger, &QComboBox::currentIndexChanged, this, [this](int)
    {
        updateControls();
        writeSettings();
    });
}

void SuDebuggerProjectPreferencesPage::retranslateUi()
{
    mOverride->setText(tr("Override the workspace default debugger for this project"));
    mDebuggerLabel->setText(tr("Debugger:"));
    mNote->setText(tr("The debugger list is shared by all projects and lives in Preferences > "
                      "C/C++/Rust > Build & Run > Debugger. This page only chooses which entry this "
                      "project uses."));
    if (mDebugger->count() > 0)
    {
        mDebugger->setItemText(0, tr("Use workspace default: %1").arg(workspaceDefaultLabel()));
    }
    updateControls();
}

QString SuDebuggerProjectPreferencesPage::settingsGroup() const
{
    return mGroup;
}

QString SuDebuggerProjectPreferencesPage::name() const
{
    return tr("Debugger");
}

bool SuDebuggerProjectPreferencesPage::matchesFilter(const QString& filterText) const
{
    QStringList terms { name(), tr("debugger"), tr("lldb"), tr("gdb"), mInfo->text() };
    return terms.join(QLatin1Char(' ')).contains(filterText, Qt::CaseInsensitive);
}

QString SuDebuggerProjectPreferencesPage::workspaceDefaultLabel() const
{
    const SuDebuggerEntry entry = SuDebuggerStore::defaultEntry(mScope);
    if (!entry.isValid())
    {
        return tr("gdb -i=dap (no debugger configured)");
    }
    return QStringLiteral("%1 — %2").arg(entry.name, entry.path);
}

void SuDebuggerProjectPreferencesPage::rebuildCombo(const QString& selectedId)
{
    const QSignalBlocker blocker { mDebugger };
    // Project Properties can be the first place the user looks for a debugger; populate the
    // machine-wide list here instead of requiring a visit to the workspace Debugger page first.
    QList<SuDebuggerEntry> entries = SuDebuggerStore::entries(mScope);
    if (entries.isEmpty())
    {
        entries = SuDebuggerScanner::scan(SuDebuggerScanner::standardKinds());
        if (!entries.isEmpty())
        {
            SuDebuggerStore::setEntries(mScope, entries);
        }
    }

    mDebugger->clear();
    mDebugger->addItem(tr("Use workspace default: %1").arg(workspaceDefaultLabel()), QString());
    for (const SuDebuggerEntry& entry : entries)
    {
        mDebugger->addItem(entry.name, entry.id);
    }
    if (!selectedId.isEmpty() && mDebugger->findData(selectedId) < 0)
    {
        mDebugger->addItem(selectedId, selectedId);
    }

    const int index = selectedId.isEmpty() ? 0 : mDebugger->findData(selectedId);
    mDebugger->setCurrentIndex(index < 0 ? 0 : index);
}

void SuDebuggerProjectPreferencesPage::updateControls()
{
    const bool overridden = mOverride->isChecked();
    mDebugger->setEnabled(overridden);

    const QString selectedId = mDebugger->currentData().toString();
    const SuDebuggerEntry selected = SuDebuggerStore::entry(mScope, selectedId);
    if (!overridden)
    {
        mInfo->setText(tr("Inherited from the workspace default: %1").arg(workspaceDefaultLabel()));
        return;
    }
    if (!selected.isValid())
    {
        mInfo->setText(tr("No debugger selected; the workspace default is used."));
        return;
    }

    QString info = tr("%1 (%2)").arg(selected.name, selected.type);
    if (!selected.version.isEmpty())
    {
        info += QLatin1Char('\n') + tr("Version: %1").arg(selected.version);
    }
    if (!selected.path.isEmpty())
    {
        info += QLatin1Char('\n') + tr("Path: %1").arg(selected.path);
    }
    if (!selected.dapSupported)
    {
        info += QLatin1Char('\n') + tr("This debugger has no DAP adapter and cannot be used.");
    }
    mInfo->setText(info);
}

void SuDebuggerProjectPreferencesPage::loadSettings()
{
    QSettings store = settings();
    const QString selectedId = store.value(DebuggerKey).toString();

    const QSignalBlocker overrideBlocker { mOverride };
    mOverride->setChecked(!selectedId.isEmpty());
    rebuildCombo(selectedId);
    updateControls();
}

void SuDebuggerProjectPreferencesPage::writeSettings()
{
    QSettings store = settings();
    if (!mOverride->isChecked())
    {
        store.remove(DebuggerKey);
        return;
    }

    const QString selectedId = mDebugger->currentData().toString();
    if (selectedId.isEmpty())
    {
        store.remove(DebuggerKey);
    }
    else
    {
        store.setValue(DebuggerKey, selectedId);
    }
}

void SuDebuggerProjectPreferencesPage::restoreDefaults()
{
    QSettings store = settings();
    store.remove(DebuggerKey);
    loadSettings();
}

QT_END_NAMESPACE
