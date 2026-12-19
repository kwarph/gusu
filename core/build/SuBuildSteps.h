// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildTypes.h"
#include "SuGlobal.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @brief The step lists of a configuration that never customized one.
 * @details One enabled System step in every list (configure/build/install/clean), so a project
 * builds exactly as it did before steps existed. Disabling a System step is how a user replaces
 * that action's build-system command.
 */
GUSU_EXPORT SuBuildSteps suDefaultBuildSteps();

/**
 * @brief Parses the project setting written by suBuildStepsToJson().
 * @details Empty or invalid JSON yields the default lists. The first gusu format was a bare
 * array for the build list; an array is read as `build` and the other lists keep their default,
 * so data written before the four-list model keeps working. A missing key means "use the
 * default" for that list.
 */
GUSU_EXPORT SuBuildSteps suBuildStepsFromJson(const QString& json);

/// Serializes @p steps for the project setting `build/configuration/<id>/steps`.
GUSU_EXPORT QString suBuildStepsToJson(const SuBuildSteps& steps);

/// The list that runs for @p action (Rebuild shares the build list).
GUSU_EXPORT QList<SuBuildStep>& suStepsForAction(SuBuildSteps& steps, SuBuildAction action);
GUSU_EXPORT const QList<SuBuildStep>& suStepsForAction(const SuBuildSteps& steps, SuBuildAction action);

/// One human-readable line for a step: the program and arguments, or "Build" for a System step.
GUSU_EXPORT QString suBuildStepSummary(const SuBuildStep& step);

QT_END_NAMESPACE
