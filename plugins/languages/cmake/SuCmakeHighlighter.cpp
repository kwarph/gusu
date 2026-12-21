// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeHighlighter.h"

#include <QSet>

QT_BEGIN_NAMESPACE

namespace
{

/// CMake's source-list and target vocabulary. CMake keywords are case-sensitive.
const QSet<QString>& cmakeKeywords()
{
    static const QSet<QString> keywords {
        QStringLiteral("PRIVATE"),
        QStringLiteral("PUBLIC"),
        QStringLiteral("INTERFACE"),
        QStringLiteral("FILE_SET"),
        QStringLiteral("TYPE"),
        QStringLiteral("HEADERS"),
        QStringLiteral("BASE_DIRS"),
        QStringLiteral("FILES"),
        QStringLiteral("DIRECTORY"),
        QStringLiteral("SHARED"),
        QStringLiteral("STATIC"),
        QStringLiteral("MODULE"),
        QStringLiteral("OBJECT"),
        QStringLiteral("ALIAS"),
        QStringLiteral("IMPORTED"),
        QStringLiteral("GLOBAL"),
        QStringLiteral("UNKNOWN"),
        QStringLiteral("WIN32"),
        QStringLiteral("MACOSX_BUNDLE"),
        QStringLiteral("EXCLUDE_FROM_ALL"),
        QStringLiteral("ON"),
        QStringLiteral("OFF"),
        QStringLiteral("TRUE"),
        QStringLiteral("FALSE"),
        QStringLiteral("AND"),
        QStringLiteral("NOT"),
        QStringLiteral("ALL"),
        QStringLiteral("IN"),
        QStringLiteral("STREQUAL"),
        QStringLiteral("EXISTS"),
        QStringLiteral("COMMAND"),
        QStringLiteral("TARGET"),
        QStringLiteral("VERSION"),
        QStringLiteral("LANGUAGES"),
        QStringLiteral("FORCE"),
        QStringLiteral("CACHE"),
        QStringLiteral("PROPERTY"),
        QStringLiteral("PROPERTIES"),
        QStringLiteral("COMPONENTS"),
        QStringLiteral("PATH"),
        QStringLiteral("CONFIG"),
        QStringLiteral("REQUIRED"),
        QStringLiteral("POST_BUILD"),
        QStringLiteral("STATUS"),
        QStringLiteral("FATAL_ERROR"),
        QStringLiteral("WARNING"),
        QStringLiteral("LISTS"),
        QStringLiteral("NAMESPACE"),
        QStringLiteral("DESTINATION"),
        QStringLiteral("FILE"),
        QStringLiteral("EXPORT"),
        QStringLiteral("TARGETS"),
        QStringLiteral("LIBRARY"),
        QStringLiteral("ARCHIVE"),
    };
    return keywords;
}

} // namespace

SuCmakeHighlighter::SuCmakeHighlighter(QTextDocument* document, SuDocumentSyntax* syntax) :
    SuTreeSitterHighlighter { document, syntax }
{
}

SuHighlightRole
SuCmakeHighlighter::refineCaptureRole(const QString& nodeType, const QString& text, SuHighlightRole role) const
{
    if (role != SuHighlightRole::Normal || nodeType != QLatin1String("unquoted_argument"))
    {
        return role;
    }
    return cmakeKeywords().contains(text) ? SuHighlightRole::Keyword : role;
}

QT_END_NAMESPACE
