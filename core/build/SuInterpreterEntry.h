// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

class QJsonObject;

/**
 * @struct SuInterpreterEntry
 * @brief One interpreted-language runtime the user can pick for a project.
 *
 * @details This is the interpreted-language counterpart of SuCompilerEntry. Python is the first
 * producer: it records the interpreter executable, the environment root and the environment
 * kind (system, virtualenv, conda, pipenv, poetry, uv, hatch). The list is machine-wide and
 * lives in workspace settings; a project stores only the selected entry id.
 */
struct GUSU_EXPORT SuInterpreterEntry
{
    QString id;              ///< "auto/venv/..." or "manual/<uuid>".
    QString name;            ///< "Virtualenv at /path/.venv".
    QString kind;            ///< "System" / "Virtualenv" / "Conda" / "Pipenv" / "Poetry" / "uv" / "Hatch".
    QString executable;      ///< The interpreter executable.
    QString environmentPath; ///< Environment root; sys.prefix for a system interpreter.
    QString baseExecutable;  ///< The base interpreter of a virtual environment, when known.
    QString version;
    QString abi;
    QString source; ///< "auto" / "manual".

    bool isValid() const
    {
        return !id.isEmpty() && !executable.isEmpty();
    }

    QJsonObject toJson() const;
    static SuInterpreterEntry fromJson(const QJsonObject& object);
};

/// JSON array <-> entry list, used by SuInterpreterStore and language preferences.
GUSU_EXPORT QList<SuInterpreterEntry> interpreterEntriesFromJson(const QString& json);
GUSU_EXPORT QString interpreterEntriesToJson(const QList<SuInterpreterEntry>& entries);

QT_END_NAMESPACE
