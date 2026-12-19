// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QLatin1String>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppFileNaming
 * @brief Suffix and stem style for files created by File > New (C/C++).
 *
 * @details The preferences page and SuCppNewFile share this helper so the dialog preview and
 * the files on disk cannot drift. A user-typed suffix (`Foo.hpp`) always wins; the configured
 * suffix only applies to a bare stem. The style transforms the **file stem**, never the class
 * name: `MyClass` can become `my_class.cpp` while the declaration still says `MyClass`.
 */
struct SuCppFileNaming
{
    static constexpr QLatin1String HeaderSuffixKey { "gusu/cpp/fileNaming/headerSuffix" };
    static constexpr QLatin1String SourceSuffixKey { "gusu/cpp/fileNaming/sourceSuffix" };
    static constexpr QLatin1String StyleKey { "gusu/cpp/fileNaming/style" };

    static QLatin1String defaultHeaderSuffix();
    static QLatin1String defaultSourceSuffix();
    static QLatin1String defaultStyle();

    /// The configured suffix, or the default when the stored value is empty.
    static QString headerSuffix();
    static QString sourceSuffix();

    /// One of keep, lowercase, snake_case, camelCase, PascalCase.
    static QString style();

    /// The stable style ids, in display order.
    static QStringList styles();

    /// Transforms a file stem according to @p style; an unknown style keeps it unchanged.
    static QString styledStem(const QString& stem, const QString& style);
};

QT_END_NAMESPACE
