// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuDebugTypes.h"
#include "SuGlobal.h"
#include "SuInterpreterEntry.h"
#include "SuPythonRunConfiguration.h"
#include "SuRunTypes.h"

#include <QCoreApplication>
#include <QString>

QT_BEGIN_NAMESPACE

class QWidget;
class SuProject;
class SuTextEditor;

/**
 * @struct SuPythonExecution
 * @brief Resolves a Python target and starts it through the shared Run/Debug services.
 *
 * @details This is the single place that turns a Python run configuration into a
 * SuRunRequest or SuDebugLaunchRequest. The editor's Run/Debug actions, the profile's Run menu
 * and the run-configuration view all call it, so the selected interpreter and the debug adapter
 * are decided identically everywhere.
 */
struct GUSU_EXPORT SuPythonExecution
{
    Q_DECLARE_TR_FUNCTIONS(SuPythonExecution)

public:
    /// The project override, the project interpreter, or the first discovered interpreter.
    static SuInterpreterEntry
    resolveInterpreter(const SuProject* project, const QString& interpreterId, const QString& projectDirectory);

    /// Builds the process request for @p configuration.
    static SuRunRequest
    runRequest(SuProject* project, const SuPythonRunConfiguration& configuration, QString* error = nullptr);

    /// Builds the DAP launch request for @p configuration (debugpy with the selected interpreter).
    static SuDebugLaunchRequest
    debugRequest(SuProject* project, const SuPythonRunConfiguration& configuration, QString* error = nullptr);

    /// Starts a saved or temporary configuration through SuRunService.
    static QString startRun(QWidget* origin,
                            SuProject* project,
                            const SuPythonRunConfiguration& configuration,
                            QString* error = nullptr);

    /// Starts a saved or temporary configuration through SuDebugService.
    static bool startDebug(QWidget* origin,
                           SuProject* project,
                           const SuPythonRunConfiguration& configuration,
                           QString* error = nullptr);

    /**
     * @brief Runs or debugs @p editor's current file.
     * @details Saves a modified buffer first, resolves the containing project and uses the
     *          project's selected interpreter. Snapshots and files without a path are refused.
     */
    static bool runEditorFile(QWidget* origin, SuTextEditor* editor, bool debug, QString* error = nullptr);
};

QT_END_NAMESPACE
