// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuInterpreterEntry.h"

#include <QList>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuPythonToolSpec
 * @brief One external Python tool, using PyCharm's Env -> PATH -> uvx lookup model.
 *
 * @details The type checkers are language servers: basedpyright, pyright, pyrefly and ty.
 * Ruff/Black descriptors reserve the formatter/linter model; the first version connects the
 * selected type checker to SuPythonLanguageService and uses the interpreter itself for
 * debugpy.
 */
struct SuPythonToolSpec
{
    QString id;
    QString displayName;
    QString description;
    QStringList executableNames;
    QStringList arguments;
    QString uvxPackage;
    QStringList uvxArguments;
    bool typeChecker { false };
    bool formatter { false };
};

/**
 * @struct SuPythonToolLocation
 * @brief A resolved tool command and where the lookup found it.
 */
struct SuPythonToolLocation
{
    QString program;
    QStringList arguments;
    QString source; ///< "configured" / "env" / "path" / "project" / "uvx".

    bool isValid() const
    {
        return !program.isEmpty();
    }
};

/**
 * @struct SuPythonToolSettings
 * @brief Python tool preferences stored under `gusu/python/tools/*`.
 */
struct SuPythonToolSettings
{
    static QString typeCheckerId();
    static void setTypeCheckerId(const QString& id);
    static QStringList extraArguments();
    static void setExtraArguments(const QStringList& arguments);
    static QString executableOverride(const QString& toolId);
    static void setExecutableOverride(const QString& toolId, const QString& path);
    static QString executableKey(const QString& toolId);
};

/**
 * @struct SuPythonTool
 * @brief Descriptors and lookup for Python language servers and auxiliary tools.
 */
struct SuPythonTool
{
    static QList<SuPythonToolSpec> all();
    static QList<SuPythonToolSpec> typeCheckers();
    static SuPythonToolSpec typeChecker(const QString& id);
    static SuPythonToolSpec selectedTypeChecker();

    /// Env -> PATH -> uvx, with an explicit configured executable winning first.
    static SuPythonToolLocation
    locate(const SuPythonToolSpec& spec, const SuInterpreterEntry& interpreter, const QString& projectDirectory = {});

    /// The DAP adapter command for the selected interpreter (`python -m debugpy.adapter`).
    static SuPythonToolLocation debugAdapter(const SuInterpreterEntry& interpreter);
};

QT_END_NAMESPACE
