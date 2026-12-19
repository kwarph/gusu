// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuMakefile
 * @brief A deliberately small read-only Makefile model for the Make adapter.
 *
 * @details Plain Make has no build graph API. This reader covers what a best-effort adapter can
 * use without evaluating the file: simple variable assignments (`=`, `:=`, `?=`, `+=`) with
 * `$(VAR)`/`${VAR}` expansion, explicit rule targets (for Build Target/clean/install detection)
 * and the usual output variables (`TARGET`, `PROGRAMS`, ...). Conditionals, functions, pattern
 * rules and included makefiles are not evaluated; callers must treat missing results as "the
 * Makefile decides", not as an error.
 */
class SuMakefile
{
public:
    /// Finds `GNUmakefile`, `Makefile` or `makefile` in @p directory. @p configuredName is used
    /// verbatim when non-empty (relative names resolve against @p directory).
    static QString locate(const QString& directory, const QString& configuredName = {});

    explicit SuMakefile(QString path = {});

    bool isValid() const;
    QString path() const;
    QString directory() const;

    /// Explicit rule targets, in file order, excluding pattern/special targets.
    QStringList targets() const;
    bool hasTarget(const QString& name) const;

    /// The first ordinary target (GNU make's default goal), or empty.
    QString defaultGoal() const;

    /// Expanded values of the usual output variables, split into tokens. These are names as
    /// written in the Makefile, not yet checked against the filesystem.
    QStringList outputCandidates() const;

private:
    void parse(const QString& path);
    QString expanded(const QString& value) const;

    QString mPath;
    QHash<QString, QString> mVariables;
    QStringList mTargets;
    QString mDefaultGoal;
};

QT_END_NAMESPACE
