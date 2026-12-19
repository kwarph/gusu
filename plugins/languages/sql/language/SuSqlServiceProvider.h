// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPlugin.h>
#include <QcwPluginTemplate.h>

#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuSqlServiceProvider
 * @brief Registers the built-in project-local SQL language service under the `sql` key.
 *
 * @details A language plugin, not an IDE profile plugin: any SQL editor consumes the service
 * through SuLanguageIds::Sql. The service is in-process, so it needs no executable discovery,
 * no session handshake and no Problems connector.
 */
class SuSqlServiceProvider : public QcwPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwPlugin" FILE "gssqllanguage.json")
    QCW_PLUGIN_INTERFACE

public:
    QString category() const override;

protected:
    void doRegisterContributions() override;
};

QT_END_NAMESPACE
