// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTextTypes.h"

#include <QLatin1String>

#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuSearchTopics
 * @brief The window topic the Search Results panel publishes for the open editor.
 *
 * @details The panel is the only owner of a search session, and an editor may not depend on the
 * panel or on the search service. The panel therefore republishes the matches of the file the
 * user is looking at whenever the result set or the current editor changes; the editor marks
 * them without knowing what a search is (the same seam `SuSelectionKeys` uses).
 *
 * The payload carries @c path (absolute) and @c ranges: a QVariantList of
 * `[startLine, startColumn, endLine, endColumn]` quadruples, all **1-based** like the navigation
 * contract, empty when the file has no matches. The topic is window-scoped.
 */
struct SuSearchTopics
{
    static constexpr QLatin1String Matches { "win/gusu/search/matches" };

    /// Payload key: the absolute path the ranges belong to.
    static constexpr QLatin1String Path { "path" };

    /// Payload key: QVariantList of 1-based `[startLine, startColumn, endLine, endColumn]`.
    static constexpr QLatin1String Ranges { "ranges" };
};

/**
 * @struct SuSearchMatch
 * @brief One hit of a search, in the target document's coordinates.
 *
 * @details @c path is absolute and clean but not canonicalized, matching SuLocation and
 * SuProblem. @c range stays zero-based; the panel adds one when it shows a line/column and
 * when it navigates.
 *
 * @c displayPath and @c lineText are presentation hints the producer fills because only it
 * knows the search scope and has the file text at hand:
 * - @c displayPath is the path the panel shows for the file, normally
 *   `<projectName>/<path inside the project>`; empty means "show the absolute path". The
 *   absolute path stays the row's tooltip and the navigation path either way.
 * - @c lineText is the complete text of the hit's first line (without the newline); empty when
 *   the producer has no text for it, in which case the row shows only `line:column`. The panel
 *   highlights `range` inside this line.
 */
struct SuSearchMatch
{
    QString path;
    SuRange range;
    QString displayPath;
    QString lineText;
    /// For a regex search, the captured texts (index 0 is the whole match). Empty for a
    /// literal search; Replace in Files uses it to expand `$1`-style replacements.
    QStringList captures;
};

/**
 * @enum SuSearchTransform
 * @brief The optional rewrite the results panel offers for the matches it shows.
 *
 * @details None is a plain result. Rename shows a "Rename to:" field pre-filled with the
 * current symbol; Replace shows a "Replace with:" field. Either way the entered text is applied
 * to every match through SuSearchResultApplier.
 */
enum class SuSearchTransform
{
    None,
    Rename,
    Replace
};

/**
 * @struct SuSearchOptions
 * @brief Presentation and rewrite instructions carried by a search result.
 *
 * @details The producer knows the language and the search mode; the panel only draws the row.
 * @c subject pre-fills the rewrite field (a rename starts with the current symbol; a replace
 * starts empty). @c valuePattern is an optional QRegularExpression the entered text must match
 * — a rename supplies the identifier rule of its language, a replace leaves it empty.
 * @c regex means the matches carry capture groups, so the entered replacement expands `$1`.
 */
struct SuSearchOptions
{
    SuSearchTransform transform { SuSearchTransform::None };
    QString subject;
    QString valuePattern;
    bool regex { false };
};

/**
 * @struct SuSearchResult
 * @brief One point-in-time search result, grouped by nothing: the panel groups it.
 *
 * @details Find References is one kind of search and Find in Files is another; both hand the
 * same shape to SuSearchResultsService. @c title is the translated base title, for example
 * "References: alpha" or "Find in Files: TODO"; the panel appends the match count. A result
 * is an immutable snapshot: editing afterwards does not refresh it. @c options turns the
 * result into a Rename or Replace operation whose field the panel shows.
 */
struct SuSearchResult
{
    QString title;
    QList<SuSearchMatch> matches;
    SuSearchOptions options;
};

/**
 * @struct SuSearchEnd
 * @brief The final status of one streaming search session.
 *
 * @details A producer that uses the streaming half of SuSearchResultsService reports how the
 * session ended. The panel uses this to finish its status line; it never queries the producer.
 * @c skippedFiles counts files the engine deliberately did not search (binary, too large,
 * unreadable, invalid UTF-8). @c truncated is true when the producer stopped at its match
 * limit. @c message is a translated detail for Reason::Failed and is empty otherwise.
 */
struct SuSearchEnd
{
    enum class Reason
    {
        Completed,
        Cancelled,
        Failed
    };

    Reason reason { Reason::Completed };
    int skippedFiles { 0 };
    bool truncated { false };
    QString message;
};

Q_DECLARE_METATYPE(SuSearchMatch)
Q_DECLARE_METATYPE(SuSearchResult)
Q_DECLARE_METATYPE(SuSearchEnd)
Q_DECLARE_METATYPE(SuSearchTransform)
Q_DECLARE_METATYPE(SuSearchOptions)
Q_DECLARE_METATYPE(QList<SuSearchMatch>)

QT_END_NAMESPACE
