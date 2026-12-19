// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

QT_BEGIN_NAMESPACE

/// The feature that owns one long-running child process.
enum class SuProcessKind
{
    Build,
    Run,
    Debug,
    LanguageServer,
    Other
};

enum class SuProcessState
{
    Running,
    Stopping
};

/**
 * @brief The display facts of one active gusu child process.
 *
 * @details The registry shows active processes only; finished entries are removed so the view
 * answers "what is running now". Short helper commands (tool scans, Git) are not registered.
 */
struct SuProcessInfo
{
    QString id;
    SuProcessKind kind { SuProcessKind::Other };
    QString label;
    QString program;
    QStringList arguments;
    QString workingDirectory;
    qint64 pid { 0 };
    QDateTime startedAt;
    QString originWindowId;
    SuProcessState state { SuProcessState::Running };
};

/**
 * @class SuProcessRegistry
 * @brief Process-wide active process list shared by Build, Run, Debug and language servers.
 *
 * @details Producers register after the child actually started and remove on finish/destruction.
 * The view and the status-bar indicators consume the signals; stop requests go back through
 * the callback captured by the producer, never through a guessed service.
 */
class GUSU_EXPORT SuProcessRegistry : public QObject
{
    Q_OBJECT
public:
    /// The process-wide registry; created on first use.
    static SuProcessRegistry* instance();

    using StopCallback = std::function<void(bool force)>;

    /// Adds @p info (a fresh id is generated when it is empty) and returns the id.
    QString addProcess(const SuProcessInfo& info, StopCallback stop);

    void removeProcess(const QString& id);
    void setState(const QString& id, SuProcessState state);

    /// Requests graceful (force=false) or immediate termination through the producer callback.
    void requestStop(const QString& id, bool force);

    /// Active processes ordered by start time.
    QList<SuProcessInfo> processes() const;

signals:
    void processAdded(const SuProcessInfo& info);
    void processChanged(const SuProcessInfo& info);
    void processRemoved(const QString& id);

private:
    struct Entry
    {
        SuProcessInfo info;
        StopCallback stop;
    };

    explicit SuProcessRegistry(QObject* parent = nullptr);

    QList<Entry> mEntries;
};

QT_END_NAMESPACE
