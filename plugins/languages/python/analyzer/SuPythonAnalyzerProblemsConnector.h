// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLanguageTypes.h"

#include <QObject>
#include <QString>

QT_BEGIN_NAMESPACE

class SuLanguageService;
struct SuDiagnostic;

/// Writes Python language-server diagnostics into the shared Problems store.
class SuPythonAnalyzerProblemsConnector : public QObject
{
    Q_OBJECT
public:
    explicit SuPythonAnalyzerProblemsConnector(SuLanguageService* service, QObject* parent = nullptr);

private:
    void publish(const QString& path, const QList<SuDiagnostic>& diagnostics);
    QString projectNameForPath(const QString& path) const;

    SuLanguageService* mService { nullptr };
};

QT_END_NAMESPACE
