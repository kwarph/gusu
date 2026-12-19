// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Rust tool chain scanning (rustup toolchain list) and the Rust Tool Chains page.

#include "SuCompilerScanner.h"
#include "SuCompilerStore.h"
#include "SuRustToolchainPreferencesPage.h"

#include <QApplication>
#include <QFile>
#include <QLabel>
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

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-rust-toolchain-preferences-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/toolchain/rust"));
        settings.sync();
    }

    QTemporaryDir toolDirectory;
    const QString rustcPath = toolDirectory.path() + QStringLiteral("/rustc");
    const QString rustupPath = toolDirectory.path() + QStringLiteral("/rustup");
    check(writeScript(rustcPath,
                      "case \"$1\" in\n"
                      "  -vV) printf 'rustc 1.83.0 (90b35a623 2024-11-26)\\n"
                      "binary: rustc\\nhost: x86_64-unknown-linux-gnu\\nrelease: 1.83.0\\n' ;;\n"
                      "esac\n"),
          QStringLiteral("the fake rustc is written"));
    check(writeScript(rustupPath,
                      "case \"$1\" in\n"
                      "  toolchain)\n"
                      "    [ \"$2\" = list ] && printf 'stable-x86_64-unknown-linux-gnu (default)\\n"
                      "1.83.0-x86_64-unknown-linux-gnu\\n' ;;\n"
                      "  which) echo '" +
                          rustcPath.toLatin1() +
                          "' ;;\n"
                          "  run) exec '" +
                          rustcPath.toLatin1() +
                          "' -vV ;;\n"
                          "esac\n"),
          QStringLiteral("the fake rustup is written"));

#ifndef Q_OS_WIN
    const QByteArray oldPath = qgetenv("PATH");
    qputenv("PATH", toolDirectory.path().toLocal8Bit() + ':' + oldPath);
#endif

    const QList<SuCompilerEntry> detected = SuCompilerScanner::scanRustup();
    check(detected.size() == 2, QStringLiteral("rustup toolchain list is scanned"));
    if (detected.size() == 2)
    {
        const SuCompilerEntry& stable = detected.first();
        check(stable.toolchainName == QStringLiteral("stable-x86_64-unknown-linux-gnu") &&
                  stable.cxxCompiler == rustcPath && stable.type == QStringLiteral("Rust"),
              QStringLiteral("a rustup toolchain records its name and rustc"));
        check(stable.version == QStringLiteral("1.83.0") &&
                  stable.targetTriple == QStringLiteral("x86_64-unknown-linux-gnu") &&
                  stable.abi == QStringLiteral("x86-linux-generic-elf-64bit"),
              QStringLiteral("rustc -vV supplies the release, host and ABI"));
    }

    // --- Page ----------------------------------------------------------------------------
    {
        SuRustToolchainPreferencesPage page { QStringLiteral("rust/build/toolchains") };
        page.loadSettings();
        auto* tree = page.findChild<QTreeWidget*>(QStringLiteral("rustToolchainTree"));
        check(tree != nullptr, QStringLiteral("the Rust Tool Chains page has its tree"));
        if (!tree)
        {
            return 1;
        }
        check(tree->topLevelItemCount() == 2 && tree->topLevelItem(0)->childCount() == 2,
              QStringLiteral("the detected toolchains are in the automatic group"));

        tree->setCurrentItem(tree->topLevelItem(0)->child(0));
        auto* name = page.findChild<QLineEdit*>(QStringLiteral("rustToolchainName"));
        auto* toolchain = page.findChild<QLineEdit*>(QStringLiteral("rustToolchainNameId"));
        auto* rustc = page.findChild<QLineEdit*>(QStringLiteral("rustToolchainRustc"));
        auto* host = page.findChild<QLabel*>(QStringLiteral("rustToolchainHost"));
        auto* detailsHint = page.findChild<QLabel*>(QStringLiteral("rustToolchainDetailsHint"));
        auto* browse = page.findChild<QPushButton*>(QStringLiteral("rustToolchainBrowse"));
        check(name && toolchain && rustc && host && detailsHint && browse,
              QStringLiteral("the details panel has its fields and hint"));
        if (name && toolchain && rustc && host && detailsHint && browse)
        {
            check(toolchain->text() == QStringLiteral("stable-x86_64-unknown-linux-gnu") &&
                      rustc->text() == rustcPath && host->text() == QStringLiteral("x86_64-unknown-linux-gnu"),
                  QStringLiteral("selecting a toolchain shows its details"));
            check(name->isReadOnly() && toolchain->isReadOnly() && rustc->isReadOnly() && !browse->isEnabled() &&
                      !detailsHint->isHidden(),
                  QStringLiteral("an automatically detected tool chain is read-only and explained"));
        }

        // A manual rustc survives Re-detect.
        SuCompilerEntry manual = SuCompilerScanner::probeRustc(rustcPath);
        manual.id = QStringLiteral("manual/rustc");
        manual.source = QStringLiteral("manual");
        manual.name = QStringLiteral("Manual rustc");
        QList<SuCompilerEntry> entries = SuCompilerStore::entries(QStringLiteral("rust"));
        entries.append(manual);
        SuCompilerStore::setEntries(QStringLiteral("rust"), entries);
        page.loadSettings();
        tree->setCurrentItem(tree->topLevelItem(1)->child(0));
        if (name && toolchain && rustc && detailsHint && browse)
        {
            check(!name->isReadOnly() && !toolchain->isReadOnly() && !rustc->isReadOnly() && browse->isEnabled() &&
                      detailsHint->isHidden(),
                  QStringLiteral("a manual rustc entry stays editable"));
            name->setText(QStringLiteral("Manual rustc 2"));
            check(SuCompilerStore::entry(QStringLiteral("rust"), QStringLiteral("manual/rustc")).name ==
                      QStringLiteral("Manual rustc 2"),
                  QStringLiteral("editing a manual rustc name persists immediately"));
        }
        auto* redetect = page.findChild<QPushButton*>(QStringLiteral("rustToolchainRedetect"));
        check(redetect != nullptr, QStringLiteral("the page has Re-detect"));
        if (redetect)
        {
            redetect->click();
            bool keptManual = false;
            for (const SuCompilerEntry& entry : SuCompilerStore::entries(QStringLiteral("rust")))
            {
                keptManual = keptManual || entry.id == QStringLiteral("manual/rustc");
            }
            check(keptManual, QStringLiteral("Re-detect keeps manual rustc entries"));
        }

        page.restoreDefaults();
        const QList<SuCompilerEntry> restored = SuCompilerStore::entries(QStringLiteral("rust"));
        check(restored.size() == 2 && restored.first().toolchainName.startsWith(QStringLiteral("stable")),
              QStringLiteral("Restore Defaults redetects the rustup toolchains"));
    }

#ifndef Q_OS_WIN
    qputenv("PATH", oldPath);
#endif

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/toolchain/rust"));
        settings.sync();
    }

    return failures == 0 ? 0 : 1;
}
