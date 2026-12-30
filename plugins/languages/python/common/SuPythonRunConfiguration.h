// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QCoreApplication>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

class QJsonObject;
class SuProject;

/// What a Python run configuration starts.
enum class SuPythonRunTargetKind
{
    Script,
    Module
};

/**
 * @struct SuPythonRunConfiguration
 * @brief One saved Python run/debug configuration, PyCharm-style.
 *
 * @details A configuration names either a script path or a module, plus optional arguments,
 * working directory, environment and an interpreter override. The project setting
 * `run/python/configurations` stores the list as JSON. A configuration with an empty
 * @c interpreterId uses the project interpreter selected on the Python main toolbar.
 */
struct GUSU_EXPORT SuPythonRunConfiguration
{
    Q_DECLARE_TR_FUNCTIONS(SuPythonRunConfiguration)

public:
    QString id;
    QString name;
    SuPythonRunTargetKind kind { SuPythonRunTargetKind::Script };
    QString scriptPath;
    QString moduleName;
    QString interpreterId;
    QStringList arguments;
    QString workingDirectory;
    QMap<QString, QString> environment;

    bool isScript() const
    {
        return kind == SuPythonRunTargetKind::Script;
    }

    /// The path or module text shown in the Run menu and the configuration view.
    QString targetText() const;

    /// @p name when set, otherwise the target text.
    QString displayName() const;

    /// Checks that the target is present; script paths must exist on disk.
    bool isValid(QString* error = nullptr) const;

    QJsonObject toJson() const;
    static SuPythonRunConfiguration fromJson(const QJsonObject& object);
};

GUSU_EXPORT QList<SuPythonRunConfiguration> pythonRunConfigurationsFromJson(const QString& json);
GUSU_EXPORT QString pythonRunConfigurationsToJson(const QList<SuPythonRunConfiguration>& configurations);

/**
 * @struct SuPythonRunConfigurationStore
 * @brief Reads and writes the per-project Python run-configuration list.
 *
 * @details The list lives in the project's own INI under `run/python/configurations`, beside
 * the per-target launch configuration the shared C++/Rust Run uses. A configuration belongs to
 * one project, so it follows the project when the workspace is reopened.
 */
struct GUSU_EXPORT SuPythonRunConfigurationStore
{
    static QString settingsKey();

    static QList<SuPythonRunConfiguration> configurations(SuProject* project);
    static SuPythonRunConfiguration configuration(SuProject* project, const QString& id);

    /// Adds @p configuration, or replaces the entry with the same id. Assigns an id when empty.
    static bool put(SuProject* project, SuPythonRunConfiguration* configuration);

    static bool remove(SuProject* project, const QString& id);

    /// A fresh id for a new configuration.
    static QString newId();
};

QT_END_NAMESPACE
