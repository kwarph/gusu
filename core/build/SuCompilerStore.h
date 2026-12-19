// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuCompilerEntry.h"
#include "SuGlobal.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCompilerStore
 * @brief The workspace-wide compiler list, stored as one JSON value per provider.
 *
 * @details The list is machine-level information, so it is always read from QcwSettings (the
 * workspace defaults), never from a project's sparse INI. A build system stores only the
 * selected entry id in its own options (`build/<systemId>/defaultToolchain`).
 */
struct GUSU_EXPORT SuCompilerStore
{
    /// `gusu/toolchain/<providerId>/entries`.
    static QString entriesKey(const QString& providerId);

    static QList<SuCompilerEntry> entries(const QString& providerId);
    static void setEntries(const QString& providerId, const QList<SuCompilerEntry>& entries);

    /// The entry with @p id, or an invalid entry when it is gone.
    static SuCompilerEntry entry(const QString& providerId, const QString& id);
};

QT_END_NAMESPACE
