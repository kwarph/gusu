// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Debugger scanning, the JSON/default store and the Debugger page.

#include "SuDebuggerEntry.h"
#include "SuDebuggerPreferencesPage.h"
#include "SuDebuggerProjectPreferencesPage.h"
#include "SuDebuggerScanner.h"
#include "SuDebuggerStore.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QMenu>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QcwSettings.h>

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

bool writeScript(const QString& path, const QByteArray& body)
{
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    file.write("#!/bin/sh\n");
    file.write(body);
    file.close();
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup |
                        QFile::ReadOther);
    return true;
}

SuDebuggerKind gdbKind()
{
    SuDebuggerKind gdb;
    gdb.id = QStringLiteral("gdb");
    gdb.displayName = QStringLiteral("GDB");
    gdb.executableNames = { QStringLiteral("gdb") };
    gdb.adapterProgramNames = { QStringLiteral("gdb") };
    gdb.adapterArguments = { QStringLiteral("-i=dap"), QStringLiteral("-q") };
    gdb.minimumDapVersion = 14;
    return gdb;
}

SuDebuggerKind lldbKind()
{
    SuDebuggerKind lldb;
    lldb.id = QStringLiteral("lldb");
    lldb.displayName = QStringLiteral("LLDB");
    lldb.executableNames = { QStringLiteral("lldb") };
    lldb.adapterProgramNames = { QStringLiteral("lldb-dap") };
    return lldb;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-debugger-preferences-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/debug"));
        settings.sync();
    }

    QTemporaryDir toolDirectory;
    const QString gdbPath = toolDirectory.path() + QStringLiteral("/gdb");
    const QString lldbPath = toolDirectory.path() + QStringLiteral("/lldb");
    const QString lldbDapPath = toolDirectory.path() + QStringLiteral("/lldb-dap");
    check(writeScript(gdbPath, "echo 'GNU gdb (GDB) 15.0.50'\n"), QStringLiteral("the fake gdb is written"));
    check(writeScript(lldbPath, "echo 'lldb version 18.1.0'\n"), QStringLiteral("the fake lldb is written"));
    check(writeScript(lldbDapPath, "echo 'lldb-dap 18.1.0'\n"), QStringLiteral("the fake lldb-dap is written"));

#ifndef Q_OS_WIN
    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", toolDirectory.path().toLocal8Bit() + ':' + oldPath);
#endif

    const QList<SuDebuggerEntry> detected = SuDebuggerScanner::scan({ gdbKind(), lldbKind() });
    bool foundFakeGdb = false;
    bool foundFakeLldb = false;
    for (const SuDebuggerEntry& entry : detected)
    {
        foundFakeGdb = foundFakeGdb || entry.path == gdbPath;
        foundFakeLldb = foundFakeLldb || entry.path == lldbPath;
    }
    check(foundFakeGdb && foundFakeLldb, QStringLiteral("the scanner finds both debuggers"));

    bool gdbOk = false;
    bool lldbOk = false;
    for (const SuDebuggerEntry& entry : detected)
    {
        if (entry.type == QStringLiteral("GDB"))
        {
            gdbOk = gdbOk || (entry.path == gdbPath && entry.adapterProgram == gdbPath &&
                              entry.dapSupported &&
                              entry.adapterArguments ==
                                  QStringList { QStringLiteral("-i=dap"), QStringLiteral("-q") } &&
                              entry.version.contains(QStringLiteral("15.0.50")));
        }
        if (entry.type == QStringLiteral("LLDB"))
        {
            lldbOk = lldbOk || (entry.path == lldbPath && entry.adapterProgram == lldbDapPath &&
                                entry.dapSupported);
        }
    }
    check(gdbOk, QStringLiteral("GDB 15 advertises its DAP interpreter"));
    check(lldbOk, QStringLiteral("LLDB pairs with lldb-dap"));

    // A GDB below 14 has no DAP interpreter.
    const QString oldGdb = toolDirectory.path() + QStringLiteral("/gdb-old");
    check(writeScript(oldGdb, "echo 'GNU gdb (GDB) 12.1'\n"), QStringLiteral("the old gdb is written"));
    const SuDebuggerEntry oldEntry = SuDebuggerScanner::probe(oldGdb, gdbKind());
    check(!oldEntry.dapSupported, QStringLiteral("GDB before 14 is listed but not DAP-capable"));

    // Ubuntu/Debian install versioned adapters (lldb-dap-18) instead of a plain lldb-dap.
    QTemporaryDir versionedDirectory;
    const QString versionedLldb = versionedDirectory.path() + QStringLiteral("/lldb-18");
    const QString versionedDap18 = versionedDirectory.path() + QStringLiteral("/lldb-dap-18");
    const QString versionedDap19 = versionedDirectory.path() + QStringLiteral("/lldb-dap-19");
    check(writeScript(versionedLldb, "echo 'lldb version 18.1.8'\n") &&
              writeScript(versionedDap18, "echo 'lldb-dap 18.1.8'\n") &&
              writeScript(versionedDap19, "echo 'lldb-dap 19.1.0'\n"),
          QStringLiteral("the versioned lldb/lldb-dap fakes are written"));
    const SuDebuggerEntry versioned = SuDebuggerScanner::probe(versionedLldb, lldbKind());
    check(versioned.dapSupported && versioned.adapterProgram == versionedDap18,
          QStringLiteral("lldb-18 pairs with lldb-dap-18 rather than the newer lldb-dap-19"));

    // LLVM 17 and older only ship lldb-vscode.
    QTemporaryDir vscodeDirectory;
    const QString vscodeLldb = vscodeDirectory.path() + QStringLiteral("/lldb-14");
    const QString vscode14 = vscodeDirectory.path() + QStringLiteral("/lldb-vscode-14");
    check(writeScript(vscodeLldb, "echo 'lldb version 14.0.6'\n") &&
              writeScript(vscode14, "echo 'lldb-vscode 14.0.6'\n"),
          QStringLiteral("the lldb-vscode fake is written"));
    SuDebuggerKind vscodeKind = lldbKind();
    vscodeKind.adapterProgramNames = { QStringLiteral("lldb-vscode") };
    const SuDebuggerEntry vscode = SuDebuggerScanner::probe(vscodeLldb, vscodeKind);
    check(vscode.dapSupported && vscode.adapterProgram == vscode14,
          QStringLiteral("a versioned lldb-vscode adapter is found"));

    // A missing lldb-dap makes LLDB unusable for DAP.
    QTemporaryDir lonelyDirectory;
    const QString lonelyLldb = lonelyDirectory.path() + QStringLiteral("/lldb");
    check(writeScript(lonelyLldb, "echo 'lldb version 18.1.0'\n"),
          QStringLiteral("the lldb-only fake is written"));
    SuDebuggerKind lonelyKind = lldbKind();
    lonelyKind.adapterProgramNames = { QStringLiteral("missing-lldb-dap") };
    const SuDebuggerEntry lonely = SuDebuggerScanner::probe(lonelyLldb, lonelyKind);
    check(!lonely.dapSupported, QStringLiteral("LLDB without lldb-dap is not DAP-capable"));

    // --- Store ---------------------------------------------------------------------------
    {
        SuDebuggerEntry manual = detected.first();
        manual.id = QStringLiteral("manual/test");
        manual.source = QStringLiteral("manual");
        manual.name = QStringLiteral("My debugger");
        SuDebuggerStore::setEntries(QStringLiteral("cpp"), { detected.first(), manual });
        SuDebuggerStore::setDefaultId(QStringLiteral("cpp"), manual.id);
        check(SuDebuggerStore::entries(QStringLiteral("cpp")).size() == 2,
              QStringLiteral("the debugger store round-trips the list"));
        check(SuDebuggerStore::defaultEntry(QStringLiteral("cpp")).id == manual.id,
              QStringLiteral("the default id selects the entry"));
    }

    // --- Page ----------------------------------------------------------------------------
    {
        SuDebuggerPreferencesPage page { QStringLiteral("cpp"),
                                         { gdbKind(), lldbKind() },
                                         QStringLiteral("cpp/build/debugger") };
        page.loadSettings();
        auto* defaultCombo = page.findChild<QComboBox*>(QStringLiteral("debuggerDefault"));
        auto* tree = page.findChild<QTreeWidget*>(QStringLiteral("debuggerTree"));
        check(defaultCombo && tree, QStringLiteral("the Debugger page has its default combo and tree"));
        if (!defaultCombo || !tree)
        {
            return 1;
        }

        auto* debuginfod = page.findChild<QCheckBox*>(QStringLiteral("debuggerDebuginfod"));
        check(debuginfod && !debuginfod->isChecked(),
              QStringLiteral("debuginfod is off by default for fast adapter startup"));
        if (debuginfod)
        {
            debuginfod->setChecked(true);
            check(QSettings {}.value(QStringLiteral("gusu/debug/useDebuginfod"), false).toBool(),
                  QStringLiteral("the Debugger page stores the debuginfod opt-in"));
            debuginfod->setChecked(false);
            check(!QSettings {}.value(QStringLiteral("gusu/debug/useDebuginfod"), true).toBool(),
                  QStringLiteral("the Debugger page stores the debuginfod opt-out"));
        }

        check(defaultCombo->count() == 3 && defaultCombo->currentData().toString() == QStringLiteral("manual/test"),
              QStringLiteral("the default combo lists every debugger and selects the stored default"));
        check(tree->topLevelItemCount() == 2 && tree->topLevelItem(0)->childCount() == 1 &&
                  tree->topLevelItem(1)->childCount() == 1,
              QStringLiteral("detected and manual debuggers are grouped"));

        tree->setCurrentItem(tree->topLevelItem(0)->child(0));
        auto* addButton = page.findChild<QPushButton*>(QStringLiteral("debuggerAdd"));
        check(addButton && addButton->menu() && addButton->menu()->actions().size() == 2,
              QStringLiteral("the Add control is a QPushButton with its kind menu"));
        auto* name = page.findChild<QLineEdit*>(QStringLiteral("debuggerName"));
        auto* path = page.findChild<QLineEdit*>(QStringLiteral("debuggerPath"));
        auto* working = page.findChild<QLineEdit*>(QStringLiteral("debuggerWorkingDirectory"));
        auto* dap = page.findChild<QLabel*>(QStringLiteral("debuggerDap"));
        auto* browse = page.findChild<QPushButton*>(QStringLiteral("debuggerBrowse"));
        auto* detailsHint = page.findChild<QLabel*>(QStringLiteral("debuggerDetailsHint"));
        check(name && path && working && dap && browse && detailsHint,
              QStringLiteral("selecting a debugger shows its details and hint"));
        if (name && path && working && dap && browse && detailsHint)
        {
            check(name->text().startsWith(QStringLiteral("System GDB")) && name->isReadOnly() && path->isReadOnly() &&
                      working->isReadOnly() && !browse->isEnabled() && !detailsHint->isHidden(),
                  QStringLiteral("an automatically detected debugger is read-only and explained"));
        }

        tree->setCurrentItem(tree->topLevelItem(1)->child(0));
        if (name && path && working && browse && detailsHint)
        {
            check(!name->isReadOnly() && !path->isReadOnly() && !working->isReadOnly() && browse->isEnabled() &&
                      detailsHint->isHidden(),
                  QStringLiteral("a manual debugger stays editable"));
            name->setText(QStringLiteral("My debugger 2"));
            check(SuDebuggerStore::entry(QStringLiteral("cpp"), QStringLiteral("manual/test")).name ==
                      QStringLiteral("My debugger 2"),
                  QStringLiteral("editing a manual debugger name persists immediately"));
        }

        auto* redetect = page.findChild<QPushButton*>(QStringLiteral("debuggerRedetect"));
        check(redetect != nullptr, QStringLiteral("the page has Re-detect"));
        if (redetect)
        {
            redetect->click();
            bool keptManual = false;
            for (const SuDebuggerEntry& entry : SuDebuggerStore::entries(QStringLiteral("cpp")))
            {
                keptManual = keptManual || entry.id == QStringLiteral("manual/test");
            }
            check(keptManual, QStringLiteral("Re-detect keeps manual entries"));
        }

        page.restoreDefaults();
        const QList<SuDebuggerEntry> restored = SuDebuggerStore::entries(QStringLiteral("cpp"));
        bool restoredGdb = false;
        bool restoredLldb = false;
        for (const SuDebuggerEntry& entry : restored)
        {
            restoredGdb = restoredGdb || entry.path == gdbPath;
            restoredLldb = restoredLldb || entry.path == lldbPath;
        }
        check(restoredGdb && restoredLldb &&
                  !SuDebuggerStore::defaultId(QStringLiteral("cpp")).isEmpty(),
              QStringLiteral("Restore Defaults redetects and picks a default"));
        check(!QSettings {}.contains(QStringLiteral("gusu/debug/useDebuginfod")),
              QStringLiteral("Restore Defaults removes the debuginfod override"));
    }

    // --- Project Properties page --------------------------------------------------------
    {
        QTemporaryDir projectDirectory;
        const QString settingsPath = projectDirectory.path() + QStringLiteral("/GusuProject.ini");
        SuDebuggerProjectPreferencesPage projectPage { QStringLiteral("cpp"),
                                                        QStringLiteral("cpp/build/debugger") };
        projectPage.setSettingsProvider([settingsPath]()
        {
            return QSettings { settingsPath, QSettings::IniFormat };
        });
        projectPage.loadSettings();

        auto* overrideBox = projectPage.findChild<QCheckBox*>(QStringLiteral("projectDebuggerOverride"));
        auto* combo = projectPage.findChild<QComboBox*>(QStringLiteral("projectDebuggerCombo"));
        check(overrideBox && combo, QStringLiteral("the project Debugger page has its controls"));
        if (overrideBox && combo)
        {
            check(!overrideBox->isChecked() && !combo->isEnabled(),
                  QStringLiteral("the project page inherits the workspace default by default"));

            overrideBox->setChecked(true);
            check(combo->isEnabled() && !combo->currentData().toString().isEmpty(),
                  QStringLiteral("enabling the override selects a concrete debugger"));
            {
                const QSettings projectSettings { settingsPath, QSettings::IniFormat };
                check(projectSettings.value(QStringLiteral("debug/debugger")).toString() ==
                          combo->currentData().toString(),
                      QStringLiteral("the project page writes debug/debugger"));
            }

            projectPage.restoreDefaults();
            {
                const QSettings projectSettings { settingsPath, QSettings::IniFormat };
                check(!projectSettings.contains(QStringLiteral("debug/debugger")) && !overrideBox->isChecked(),
                      QStringLiteral("the project page Restore Defaults removes the override"));
            }
        }
    }

#ifndef Q_OS_WIN
    qputenv("PATH", oldPath);
#endif

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/debug"));
        settings.sync();
    }

    return failures == 0 ? 0 : 1;
}
