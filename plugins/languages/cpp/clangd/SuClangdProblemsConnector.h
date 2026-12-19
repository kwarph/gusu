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
 * @class SuClangdProblemsConnector
 * @brief Writes the language service's diagnostics into the process Problems store.
 *
 * @details This is the connector described by the service design: the language service
 * forwards facts, and the connector owns the translation and the owner id. The service
 * itself never touches SuProblemManager or knows that Problems exists.
 *
 * The owner id is per document (`clangd/<absolute path>`), so a publish replaces exactly one
 * document's records and a closed document can be cleared without touching build diagnostics
 * or another document. A project name is attached when the file is inside a project, which
 * lets the existing project-removal cleanup cover these records too.
 */
class SuClangdProblemsConnector : public QObject
{
    Q_OBJECT
public:
    explicit SuClangdProblemsConnector(SuLanguageService* service, QObject* parent = nullptr);

private:
    void publish(const QString& path, const QList<SuDiagnostic>& diagnostics);
    QString projectNameForPath(const QString& path) const;

private:
    SuLanguageService* mService { nullptr };
};

QT_END_NAMESPACE
