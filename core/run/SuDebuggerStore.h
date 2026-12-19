// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebuggerEntry.h"
#include "SuGlobal.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuDebuggerStore
 * @brief The workspace-wide debugger list and default, one JSON list per scope.
 *
 * @details A scope is the toolchain provider id ("cpp", "rust"). The list is machine-level;
 * a project does not override it. The DAP client reads the default entry when
 * `gusu/debug/adapter` is not set explicitly.
 */
struct GUSU_EXPORT SuDebuggerStore
{
    /// `gusu/debug/<scope>/debuggers`.
    static QString entriesKey(const QString& scope);
    /// `gusu/debug/<scope>/default`.
    static QString defaultKey(const QString& scope);

    static QList<SuDebuggerEntry> entries(const QString& scope);
    static void setEntries(const QString& scope, const QList<SuDebuggerEntry>& entries);

    static SuDebuggerEntry entry(const QString& scope, const QString& id);
    static SuDebuggerEntry defaultEntry(const QString& scope);

    static QString defaultId(const QString& scope);
    static void setDefaultId(const QString& scope, const QString& id);
};

QT_END_NAMESPACE
