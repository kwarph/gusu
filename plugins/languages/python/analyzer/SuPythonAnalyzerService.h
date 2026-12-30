// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuLspSessionService.h"
#include "SuPythonTool.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuPythonAnalyzerService
 * @brief The Python language-server policy on top of SuLspSessionService.
 *
 * @details The selected type checker (basedpyright by default) is resolved with PyCharm's
 * Env -> PATH -> uvx lookup using the project's selected Python interpreter. The service passes
 * that interpreter to the server through `workspace/configuration` (`python.pythonPath`) and
 * uses the same interpreter for diagnostics, navigation and refactoring requests.
 */
class SuPythonAnalyzerService : public SuLspSessionService
{
    Q_OBJECT
public:
    explicit SuPythonAnalyzerService(QObject* parent = nullptr);
    ~SuPythonAnalyzerService() override = default;

    bool isAvailable() const override;

protected:
    QString serverId() const override;
    QString serverExecutable() const override;
    QString serverExecutableForRoot(const SuLspRoot& root) const override;
    QStringList serverArguments(const SuLspRoot& root) const override;
    bool discoverRoot(const QString& path,
                      const QString& contextPath,
                      const QList<SuLspProject>& projects,
                      SuLspRoot* root) const override;
    QString languageIdForPath(const QString& path) const override;
    void extendInitializeParams(QJsonObject& params, const SuLspRoot& root) const override;
    QJsonValue configurationForSection(const QString& section, const SuLspRoot& root) const override;
    bool acceptsDiagnosticsForClosedPath(const QString& path, const SuLspRoot& root) const override;
    bool handleServerRequestExtra(const QString& method, const QJsonObject& params, QJsonValue* result) override;

private:
    SuInterpreterEntry interpreterForRoot(const SuLspRoot& root) const;
    SuPythonToolLocation toolForRoot(const SuLspRoot& root) const;
};

QT_END_NAMESPACE
