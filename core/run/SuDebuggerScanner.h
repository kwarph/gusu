// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebuggerEntry.h"
#include "SuGlobal.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuDebuggerKind
 * @brief One debugger family a scope can detect (GDB, LLDB, ...).
 *
 * @details `executableNames` is what the page scans; `adapterProgramNames` is what the DAP
 * client starts when the kind is selected. GDB starts itself with `-i=dap`; LLDB needs the
 * separate `lldb-dap`/`lldb-vscode` binary. The scanner also accepts versioned adapter names
 * (`lldb-dap-18`, `lldb-vscode-14`), prefers the adapter matching the debugger's own version,
 * looks under `/usr/lib/llvm-<n>/bin`, and on macOS falls back to `xcrun -f`. A kind whose
 * adapter is missing is still listed but marked as not DAP-capable.
 */
struct GUSU_EXPORT SuDebuggerKind
{
    QString id;          ///< "gdb" / "lldb"
    QString displayName; ///< "GDB" / "LLDB"
    QStringList executableNames;
    QStringList adapterProgramNames;
    QStringList adapterArguments;
    QString versionArgument { QStringLiteral("--version") };
    int minimumDapVersion { 0 }; ///< GDB: 14. 0 means "no version gate".
};

/**
 * @struct SuDebuggerScanner
 * @brief Finds debuggers and fills SuDebuggerEntry values.
 */
struct GUSU_EXPORT SuDebuggerScanner
{
    /// The debugger families gusu supports today: GDB and LLDB. Both C/C++ and Rust use them.
    static QList<SuDebuggerKind> standardKinds();

    static QStringList findDebuggers(const SuDebuggerKind& kind);
    static SuDebuggerEntry probe(const QString& debugger, const SuDebuggerKind& kind);
    static QList<SuDebuggerEntry> scan(const QList<SuDebuggerKind>& kinds);

    /// The ABI of the machine running gusu, e.g. "x86-linux-generic-elf-64bit".
    static QString hostAbi();
};

QT_END_NAMESPACE
