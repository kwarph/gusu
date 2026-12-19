// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QJsonObject;

/**
 * @struct SuDebuggerEntry
 * @brief One debugger the Debugger preferences page knows about.
 *
 * @details `path` is the debugger binary (gdb/lldb). `adapterProgram`/`adapterArguments` are
 * what the DAP client actually starts: GDB uses its own `-i=dap` interpreter, LLDB needs the
 * separate `lldb-dap` binary. A debugger that cannot speak DAP is still listed, but
 * dapSupported is false and starting a session with it reports a clear error.
 */
struct GUSU_EXPORT SuDebuggerEntry
{
    QString id;   ///< "auto/gdb/usr/bin/gdb" or "manual/<uuid>".
    QString name; ///< "System GDB at /usr/bin/gdb".
    QString path;
    QString type; ///< "GDB" / "LLDB".
    QString abi;
    QString version;
    QString workingDirectory;
    QString adapterProgram;
    QStringList adapterArguments;
    bool dapSupported { true };
    QString source; ///< "auto" / "manual".

    bool isValid() const
    {
        return !id.isEmpty() && !path.isEmpty();
    }

    QJsonObject toJson() const;
    static SuDebuggerEntry fromJson(const QJsonObject& object);
};

QList<SuDebuggerEntry> debuggerEntriesFromJson(const QString& json);
QString debuggerEntriesToJson(const QList<SuDebuggerEntry>& entries);

QT_END_NAMESPACE
