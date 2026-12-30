// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QMap>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuDebugAdapterConfig
 * @brief How to start the Debug Adapter Protocol adapter process.
 *
 * @details The default is GDB's built-in DAP interpreter (GDB 14+). The command is a program
 * plus argument list, never a shell string, so paths and arguments are not re-parsed. Settings
 * `gusu/debug/adapter` and `gusu/debug/adapterArguments` override it.
 */
struct SuDebugAdapterConfig
{
    QString program { QStringLiteral("gdb") };
    QStringList arguments { QStringLiteral("-i=dap"), QStringLiteral("-q") };
    QString workingDirectory;
    QMap<QString, QString> environment;
};

/**
 * @struct SuBreakpoint
 * @brief One source line breakpoint, owned by SuBreakpointManager.
 *
 * @details @c line is 1-based. @c condition and @c hitCondition are passed to the adapter
 * verbatim; an empty string means none. @c id is stable for the lifetime of the breakpoint.
 */
struct GUSU_EXPORT SuBreakpoint
{
    QString id;
    QString path;
    int line { 1 };
    QString condition;
    QString hitCondition;
    bool enabled { true };

    /**
     * @brief The source text of the anchored line when the breakpoint was placed or last
     *        refreshed.
     * @details Trimmed for storage. Live editor edits map the breakpoint with a text cursor, not
     * by searching this text, so an edit on the anchored line keeps the breakpoint on that line.
     * The snapshot is groundwork for reopening a file after changes outside the editor; it does
     * not participate in breakpoint resolution yet.
     */
    QString anchorText;
};

/**
 * @struct SuDebugLaunchRequest
 * @brief One launch or attach request sent to the adapter.
 */
struct SuDebugLaunchRequest
{
    enum class Mode
    {
        Launch,
        Attach
    };

    Mode mode { Mode::Launch };
    QString program;
    /// Interpreted languages: a module target launched instead of @c program
    /// (debugpy's DAP `module` field). Empty uses @c program.
    QString moduleName;
    QStringList arguments;
    QString workingDirectory;
    QMap<QString, QString> environment;
    /// DAP stopOnEntry: stop in the loader before main.
    bool stopOnEntry { false };
    /// Break at main() so a normal launch stops on the first user line; user breakpoints that
    /// run earlier (static initializers) still win because GDB hits the first one.
    bool stopAtMain { true };
    qint64 processId { 0 };
    /// Toolchain provider id ("cpp"/"rust") used to pick the default debugger page entry;
    /// empty means use the explicit gusu/debug/adapter settings or the built-in gdb default.
    QString adapterScope;
    /// A project's `debug/debugger` override: a SuDebuggerEntry id within adapterScope. Empty
    /// inherits the workspace default.
    QString debuggerId;
    /// Interpreted languages: the runtime that launches program (DAP launch's `python` field).
    QString interpreter;
    /// Direct DAP adapter for an interpreted target (for example the Python interpreter with
    /// `-m debugpy.adapter`). When set it wins over the debugger store.
    QString adapterProgram;
    QStringList adapterArguments;
};

QT_END_NAMESPACE
