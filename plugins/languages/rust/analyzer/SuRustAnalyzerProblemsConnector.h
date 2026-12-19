// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLanguageTypes.h"

#include <QList>
#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

class SuLanguageService;

/**
 * @class SuRustAnalyzerProblemsConnector
 * @brief Writes rust-analyzer diagnostics into the process-wide Problems store.
 *
 * @details One owner per absolute path (`rust-analyzer/<path>`), so a publish replaces exactly
 * that file's records and a clear removes them. The connector also accepts diagnostics for
 * files the editor never opened: a workspace check reports them, and the Problems panel is the
 * only place they can surface. Clearing is driven by the service: it publishes an empty set for
 * every path it owns when a session stops.
 */
class SuRustAnalyzerProblemsConnector : public QObject
{
    Q_OBJECT
public:
    explicit SuRustAnalyzerProblemsConnector(SuLanguageService* service, QObject* parent = nullptr);

private:
    void publish(const QString& path, const QList<SuDiagnostic>& diagnostics);
    QString projectNameForPath(const QString& path) const;

    SuLanguageService* mService { nullptr };
};

QT_END_NAMESPACE
