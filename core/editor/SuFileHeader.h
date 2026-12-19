// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextTemplate.h"

#include <QDate>
#include <QFileInfo>
#include <QHash>
#include <QLatin1String>
#include <QString>
#include <QStringList>
#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

/**
 * @struct SuFileHeader
 * @brief The optional license/file header prepended to newly created files.
 *
 * @details The header is expanded with the same `${placeholder}` engine as the new-file
 * templates. SuCppNewFile applies it for C/C++ files; other language creators can call prepend()
 * with the same project/file context. An empty stored template means "use the
 * built-in default"; the feature is off unless `gusu/cpp/fileHeader/enabled` is true.
 */
struct SuFileHeader
{
    static constexpr QLatin1String EnabledKey { "gusu/cpp/fileHeader/enabled" };
    static constexpr QLatin1String TemplateKey { "gusu/cpp/fileHeader/template" };

    static QString defaultTemplate()
    {
        return QStringLiteral("// Copyright (C) ${year} ${user}\n");
    }

    static bool enabled()
    {
        return QcwSettings::get().value(EnabledKey, false).toBool();
    }

    /// The effective template: the user's non-empty override, else the built-in default.
    static QString templateText()
    {
        const QString stored = QcwSettings::get().value(TemplateKey).toString();
        return stored.isEmpty() ? defaultTemplate() : stored;
    }

    /**
     * @brief Expands the header for @p fileName in @p projectName.
     * @return The header with a trailing newline, or empty when the feature is off.
     */
    static QString expand(const QString& projectName, const QString& fileName)
    {
        if (!enabled())
        {
            return {};
        }

        QHash<QString, QString> values;
        values.insert(QStringLiteral("year"), QString::number(QDate::currentDate().year()));
        QString user = qEnvironmentVariable("USER");
        if (user.isEmpty())
        {
            user = qEnvironmentVariable("USERNAME");
        }
        values.insert(QStringLiteral("user"), user);
        values.insert(QStringLiteral("project"), projectName);
        values.insert(QStringLiteral("filename"), fileName);
        values.insert(QStringLiteral("name"), QFileInfo { fileName }.completeBaseName());

        QString header = SuTextTemplate::expand(templateText(), values);
        if (!header.isEmpty() && !header.endsWith(QLatin1Char('\n')))
        {
            header += QLatin1Char('\n');
        }
        return header;
    }

    /// Expands the header and prepends it, with one blank line, to @p content.
    static QString prepend(const QString& content, const QString& projectName, const QString& fileName)
    {
        const QString header = expand(projectName, fileName);
        if (header.isEmpty())
        {
            return content;
        }
        if (content.isEmpty())
        {
            return header;
        }
        return header + QLatin1Char('\n') + content;
    }

    /// The placeholders the header template may use, for the preferences page.
    static QStringList placeholderNames()
    {
        return { QStringLiteral("year"), QStringLiteral("user"), QStringLiteral("project"), QStringLiteral("name"),
                 QStringLiteral("filename") };
    }
};

QT_END_NAMESPACE
