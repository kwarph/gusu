// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QMap>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

class SuProject;

/**
 * @struct SuLaunchConfiguration
 * @brief The run/debug settings one executable target shares.
 *
 * @details The reference IDE keeps a launch configuration per target; gusu keeps the arguments,
 * working directory and environment in the project's own INI so Run and Debug read the same
 * values. Debugger-only switches (stop at main, stop on entry, adapter) stay in the debug
 * dialog's QSettings entry, because they do not describe how the program is launched.
 *
 * Keys (project INI, no `gusu/` prefix): `run/<target>/arguments` (string list),
 * `run/<target>/workingDirectory`, `run/<target>/environment` (KEY=VALUE lines). An empty
 * target name uses the shared `run/default/` entry; a missing entry is an empty configuration.
 */
struct GUSU_EXPORT SuLaunchConfiguration
{
    QStringList arguments;
    /// Empty means the project directory.
    QString workingDirectory;
    QMap<QString, QString> environment;

    /// Reads the configuration of @p targetName from @p project, or an empty one.
    static SuLaunchConfiguration load(SuProject* project, const QString& targetName);

    /// Writes this configuration for @p targetName; false when the project INI is not writable.
    bool save(SuProject* project, const QString& targetName) const;
};

/// Splits one quoted argument line (double quotes and backslash escapes, like QProcess::splitCommand).
GUSU_EXPORT QStringList suSplitArguments(const QString& text);

/// Joins arguments into the quoted line the dialogs show.
GUSU_EXPORT QString suJoinArguments(const QStringList& arguments);

/// The text form of an environment map (one KEY=VALUE per line), as stored in the INI.
GUSU_EXPORT QString suEnvironmentText(const QMap<QString, QString>& environment);

/// Parses suEnvironmentText(); false for a line without '='.
GUSU_EXPORT bool suParseEnvironmentText(const QString& text, QMap<QString, QString>* environment);

QT_END_NAMESPACE
