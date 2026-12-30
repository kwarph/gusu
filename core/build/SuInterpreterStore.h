// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuInterpreterEntry.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuInterpreterStore
 * @brief The workspace-wide interpreter list, stored as one JSON value per provider.
 *
 * @details The list is machine-level information, so it is always read from QcwSettings, never
 * from a project's sparse INI. A build system stores only the selected entry id in its own
 * options (`build/<systemId>/defaultToolchain`). Python is the first provider; the store and
 * entry model are shared by other interpreted languages.
 */
struct GUSU_EXPORT SuInterpreterStore
{
    /// `gusu/toolchain/<providerId>/interpreters`.
    static QString entriesKey(const QString& providerId);

    static QList<SuInterpreterEntry> entries(const QString& providerId);
    static void setEntries(const QString& providerId, const QList<SuInterpreterEntry>& entries);

    /// The entry with @p id, or an invalid entry when it is gone.
    static SuInterpreterEntry entry(const QString& providerId, const QString& id);
};

QT_END_NAMESPACE
