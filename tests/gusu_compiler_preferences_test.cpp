// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Compiler scanning, the JSON store and the Tool Chains page: detection, ABI derivation,
// details editing, Re-detect keeping manual entries and Restore Defaults.

#include "SuCompilerEntry.h"
#include "SuCompilerPreferencesPage.h"
#include "SuCompilerScanner.h"
#include "SuCompilerStore.h"

#include <QApplication>
#include <QCheckBox>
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

SuCompilerKind gccKind()
{
    SuCompilerKind gcc;
    gcc.id = QStringLiteral("gcc");
    gcc.displayName = QStringLiteral("GCC");
    gcc.cCompilerNames = { QStringLiteral("gcc") };
    gcc.cxxCompilerNames = { QStringLiteral("g++") };
    return gcc;
}

QTreeWidgetItem* groupItem(QTreeWidget* tree, int row)
{
    return tree->topLevelItem(row);
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-compiler-preferences-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/toolchain"));
        settings.sync();
    }

    // --- ABI derivation ------------------------------------------------------------------
    check(SuCompilerScanner::abiForTarget(QStringLiteral("x86_64-linux-gnu")) ==
              QStringLiteral("x86-linux-generic-elf-64bit"),
          QStringLiteral("a 64-bit Linux triple becomes an elf ABI"));
    check(SuCompilerScanner::abiForTarget(QStringLiteral("i686-linux-gnu")) ==
              QStringLiteral("x86-linux-generic-elf-32bit"),
          QStringLiteral("an i686 triple is 32-bit x86"));
    check(SuCompilerScanner::abiForTarget(QStringLiteral("x86_64-w64-mingw32")) ==
              QStringLiteral("x86-windows-generic-pe-64bit"),
          QStringLiteral("a MinGW triple is a Windows PE ABI"));
    check(SuCompilerScanner::abiForTarget(QStringLiteral("aarch64-linux-gnu")) ==
              QStringLiteral("arm-linux-generic-elf-64bit"),
          QStringLiteral("aarch64 is the arm 64-bit ABI"));

    // --- Fake compiler and scanning ------------------------------------------------------
    QTemporaryDir toolDirectory;
    const QString gccPath = toolDirectory.path() + QStringLiteral("/gcc");
    const QString gxxPath = toolDirectory.path() + QStringLiteral("/g++");
    check(writeScript(gccPath, "echo 'gcc (GCC) 13.2.0'\n"), QStringLiteral("the fake C compiler is written"));
    check(writeScript(gxxPath,
                      "case \"$1\" in\n"
                      "  --version) echo 'g++ (GCC) 13.2.0' ;;\n"
                      "  -dumpmachine) echo 'x86_64-linux-gnu' ;;\n"
                      "esac\n"),
          QStringLiteral("the fake C++ compiler is written"));

#ifndef Q_OS_WIN
    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", toolDirectory.path().toLocal8Bit() + ':' + oldPath);
#endif

    const QStringList found = SuCompilerScanner::findCompilers(gccKind());
    check(found.contains(gxxPath), QStringLiteral("the scanner finds the C++ compiler"));

    const SuCompilerEntry probed = SuCompilerScanner::probe(gxxPath, gccKind());
    check(probed.isValid() && probed.cCompiler == gccPath && probed.cxxCompiler == gxxPath,
          QStringLiteral("probing pairs the C and C++ compilers"));
    check(probed.version.contains(QStringLiteral("13.2.0")),
          QStringLiteral("probing records the compiler version"));
    check(probed.targetTriple == QStringLiteral("x86_64-linux-gnu") &&
              probed.abi == QStringLiteral("x86-linux-generic-elf-64bit"),
          QStringLiteral("probing records the target triple and ABI"));
    check(probed.id.startsWith(QStringLiteral("auto/gcc/")) && probed.source == QStringLiteral("auto"),
          QStringLiteral("a detected compiler gets an auto id"));

    // --- Store ---------------------------------------------------------------------------
    {
        SuCompilerEntry manual = probed;
        manual.id = QStringLiteral("manual/test");
        manual.source = QStringLiteral("manual");
        manual.name = QStringLiteral("My compiler");
        SuCompilerStore::setEntries(QStringLiteral("cpp"), { probed, manual });
        const QList<SuCompilerEntry> stored = SuCompilerStore::entries(QStringLiteral("cpp"));
        check(stored.size() == 2 && stored.at(1).name == QStringLiteral("My compiler") &&
                  stored.at(1).source == QStringLiteral("manual"),
              QStringLiteral("the JSON store round-trips the list"));
        check(SuCompilerStore::entry(QStringLiteral("cpp"), probed.id).cxxCompiler == gxxPath,
              QStringLiteral("the store finds an entry by id"));
        check(!SuCompilerStore::entry(QStringLiteral("cpp"), QStringLiteral("missing")).isValid(),
              QStringLiteral("a missing id resolves to an invalid entry"));
    }

    // --- Page ----------------------------------------------------------------------------
    SuToolchainDescriptor descriptor;
    descriptor.id = QStringLiteral("cpp");
    descriptor.displayName = QStringLiteral("C/C++");
    descriptor.compilerKinds = { gccKind() };

    {
        SuCompilerPreferencesPage page { descriptor, QStringLiteral("cpp/build/toolchains") };
        page.loadSettings();
        auto* tree = page.findChild<QTreeWidget*>(QStringLiteral("toolchainTree"));
        check(tree != nullptr, QStringLiteral("the Tool Chains page has its tree"));
        if (!tree)
        {
            return 1;
        }

        check(tree->topLevelItemCount() == 2 && groupItem(tree, 0)->text(0) == QStringLiteral("Automatically Managed") &&
                  groupItem(tree, 1)->text(0) == QStringLiteral("Manual"),
              QStringLiteral("the tree has the automatic and manual groups"));
        check(groupItem(tree, 0)->childCount() == 1 && groupItem(tree, 1)->childCount() == 1,
              QStringLiteral("the stored entries appear in their groups"));

        QTreeWidgetItem* autoEntry = groupItem(tree, 0)->child(0);
        tree->setCurrentItem(autoEntry);
        auto* addButton = page.findChild<QPushButton*>(QStringLiteral("toolchainAdd"));
        check(addButton && addButton->menu() && addButton->menu()->actions().size() == 1,
              QStringLiteral("the Add control is a QPushButton with its kind menu"));
        auto* name = page.findChild<QLineEdit*>(QStringLiteral("toolchainName"));
        auto* cxx = page.findChild<QLineEdit*>(QStringLiteral("toolchainCxxCompiler"));
        auto* abi = page.findChild<QLabel*>(QStringLiteral("toolchainAbi"));
        auto* cxxManual = page.findChild<QCheckBox*>(QStringLiteral("toolchainProvideCxx"));
        auto* detailsHint = page.findChild<QLabel*>(QStringLiteral("toolchainDetailsHint"));
        auto* browseC = page.findChild<QPushButton*>(QStringLiteral("toolchainBrowse_toolchainCCompiler"));
        check(name && cxx && abi && cxxManual && detailsHint && browseC,
              QStringLiteral("the details panel has its fields and hint"));
        if (name && cxx && abi && cxxManual && detailsHint && browseC)
        {
            check(name->text().startsWith(QStringLiteral("GCC")) && cxx->text() == gxxPath &&
                      abi->text() == QStringLiteral("x86-linux-generic-elf-64bit") && cxxManual->isChecked(),
                  QStringLiteral("selecting an entry shows its details"));
            check(name->isReadOnly() && cxx->isReadOnly() && !cxxManual->isEnabled() && !browseC->isEnabled() &&
                      !detailsHint->isHidden(),
                  QStringLiteral("an automatically detected entry is read-only and explained"));
        }

        QTreeWidgetItem* manualEntry = groupItem(tree, 1)->child(0);
        tree->setCurrentItem(manualEntry);
        if (name && cxx && cxxManual && detailsHint && browseC)
        {
            check(!name->isReadOnly() && !cxx->isReadOnly() && cxxManual->isEnabled() && browseC->isEnabled() &&
                      detailsHint->isHidden(),
                  QStringLiteral("a manual entry stays editable"));
            name->setText(QStringLiteral("My compiler 2"));
            check(SuCompilerStore::entry(QStringLiteral("cpp"), QStringLiteral("manual/test")).name ==
                      QStringLiteral("My compiler 2"),
                  QStringLiteral("editing a manual name persists immediately"));
        }

        auto* redetect = page.findChild<QPushButton*>(QStringLiteral("toolchainRedetect"));
        check(redetect != nullptr, QStringLiteral("the page has Re-detect"));
        if (redetect)
        {
            redetect->click();
            const QList<SuCompilerEntry> after = SuCompilerStore::entries(QStringLiteral("cpp"));
            bool keptManual = false;
            bool foundAuto = false;
            for (const SuCompilerEntry& entry : after)
            {
                keptManual = keptManual || (entry.source == QStringLiteral("manual") &&
                                             entry.name == QStringLiteral("My compiler 2"));
                foundAuto = foundAuto || entry.source == QStringLiteral("auto");
            }
            check(keptManual && foundAuto, QStringLiteral("Re-detect keeps manual entries and refreshes auto ones"));
        }

        page.restoreDefaults();
        const QList<SuCompilerEntry> restored = SuCompilerStore::entries(QStringLiteral("cpp"));
        bool hasFakeCompiler = false;
        bool allAuto = true;
        for (const SuCompilerEntry& entry : restored)
        {
            hasFakeCompiler = hasFakeCompiler || entry.cxxCompiler == gxxPath;
            allAuto = allAuto && entry.source == QStringLiteral("auto");
        }
        check(hasFakeCompiler && allAuto,
              QStringLiteral("Restore Defaults clears the list and redetects"));
    }

#ifndef Q_OS_WIN
    qputenv("PATH", oldPath);
#endif

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/toolchain"));
        settings.sync();
    }

    return failures == 0 ? 0 : 1;
}
