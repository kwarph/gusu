// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QDateTime>
#include <QMap>
#include <QMetaType>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

enum class SuRunStream
{
    Stdout,
    Stderr
};

enum class SuRunState
{
    Starting,
    Running,
    Stopping,
    Finished
};

/**
 * @brief One execution request: an executable plus the environment it should run in.
 *
 * @details The request is independent of build and console lifetimes. `projectDirectory` is
 * used for the default working directory; `workingDirectory` overrides it. Arguments are passed
 * verbatim, without a shell.
 */
struct SuRunRequest
{
    QString projectName;
    QString projectDirectory;
    QString targetName;
    QString executablePath;
    QString configurationId;
    QString configurationLabel;
    QString buildDirectory;
    QString workingDirectory;
    QStringList arguments;
    QMap<QString, QString> environment;
};

/// The immutable facts of a started run, emitted before any output.
struct SuRunInfo
{
    QString runId;
    QString originWindowId;
    QString projectName;
    QString targetName;
    QString executablePath;
    QString configurationId;
    QString configurationLabel;
    QString workingDirectory;
    QStringList arguments;
    QMap<QString, QString> environment;
    QDateTime startedAt;
};

struct SuRunOutput
{
    QString runId;
    SuRunStream stream { SuRunStream::Stdout };
    QString text;
    qint64 sequence { 0 };
    QDateTime timestamp;
};

struct SuRunResult
{
    QString runId;
    QString projectName;
    QString executablePath;
    int exitCode { 0 };
    bool crashed { false };
    bool canceled { false };
    qint64 durationMs { 0 };
    QString message;
};

Q_DECLARE_METATYPE(SuRunStream)
Q_DECLARE_METATYPE(SuRunState)
Q_DECLARE_METATYPE(SuRunRequest)
Q_DECLARE_METATYPE(SuRunInfo)
Q_DECLARE_METATYPE(SuRunOutput)
Q_DECLARE_METATYPE(SuRunResult)

QT_END_NAMESPACE
