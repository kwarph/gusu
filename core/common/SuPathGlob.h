// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QRegularExpression>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuPathGlob
 * @brief One slash-separated project-relative path glob.
 *
 * @details The syntax matches the Find in Files include/exclude fields: `*` matches within one
 * path segment, `**` crosses directories, `?` matches one character, and a pattern without a
 * slash matches the file name anywhere. A leading `/` anchors the pattern to the root; a
 * trailing `/` restricts it to directories. Matching is case-sensitive.
 */
class GUSU_EXPORT SuPathGlob
{
public:
    SuPathGlob() = default;

    /// Compiles @p raw; false with @p error for an empty or malformed pattern.
    static bool compile(const QString& raw, SuPathGlob* out, QString* error = nullptr);

    bool isValid() const;
    bool matches(const QString& relativePath, bool isDirectory = false) const;
    QString source() const;

private:
    QRegularExpression mExpression;
    bool mDirectoryOnly { false };
    bool mBasenameOnly { false };
    bool mCompiled { false };
    QString mSource;
};

QT_END_NAMESPACE
