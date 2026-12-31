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
 * Ruff and Black are external formatters (`SuPythonTool::locateFormatter()`). The selected
 * type checker feeds SuPythonLanguageService, and the interpreter itself runs debugpy.
 */
struct SuPythonToolSpec
{
    QString id;
    QString displayName;
    QString description;
    QStringList executableNames;
    QStringList arguments;
    QStringList formatArguments; ///< Subcommand/options that select formatting mode.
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
    static QString formatterId();
    static void setFormatterId(const QString& id);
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
    static QList<SuPythonToolSpec> formatters();
    static SuPythonToolSpec typeChecker(const QString& id);
    static SuPythonToolSpec formatter(const QString& id);
    static SuPythonToolSpec selectedTypeChecker();
    static SuPythonToolSpec selectedFormatter();

    /// Env -> PATH -> uvx, with an explicit configured executable winning first.
    static SuPythonToolLocation
    locate(const SuPythonToolSpec& spec, const SuInterpreterEntry& interpreter, const QString& projectDirectory = {});

    /**
     * @brief Finds the selected formatter, falling back to the other formatter when it is absent.
     * @details The returned arguments already include the formatter's stdin mode (Ruff needs
     * `format`); the caller appends `--stdin-filename <path> -`.
     */
    static SuPythonToolLocation locateFormatter(const SuInterpreterEntry& interpreter,
                                                const QString& projectDirectory = {});

    /// The DAP adapter command for the selected interpreter (`python -m debugpy.adapter`).
    static SuPythonToolLocation debugAdapter(const SuInterpreterEntry& interpreter);
};

QT_END_NAMESPACE
