// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QIcon>
#include <QLatin1String>
#include <QObject>
#include <QString>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuOutlineRoles
 * @brief The item roles every Outline source model answers for its rows.
 *
 * @details SuOutlineModel fills them from the SuOutlineEntry it was given, and
 * SuOutlineProxyModel reads them: a row is hidden by a filter through FilterKeyRole, and the
 * cursor is mapped onto a row through RangeStartRole/RangeEndRole. PositionRole is the offset
 * the Outline reveals when the user activates the row, which is not the same as the start of
 * the covered range: a document symbol's range may begin at its leading comment.
 *
 * The offsets are zero-based QTextDocument character offsets, like the selection topic's
 * position. A role whose value is unknown is answered with an invalid QVariant, so a model can
 * leave PositionRole unset and the row simply does not navigate.
 *
 * @note These roles are the contract between a language model and the generic proxy model.
 */
struct SuOutlineRoles
{
    enum Role
    {
        /// QString: the settingKey of the filter item that controls this row; empty = always shown.
        FilterKeyRole = Qt::UserRole + 1,

        /// int: the document offset to reveal when the row is activated.
        PositionRole,

        /// int: the first document offset the row covers, used for cursor following.
        RangeStartRole,

        /// int: the last document offset the row covers, used for cursor following.
        RangeEndRole,

        /// int: the document offset where the symbol's own name ends; navigation highlights
        /// PositionRole..HighlightEndRole. Invalid when the language has no precise end.
        HighlightEndRole,

        /// QStringList: every filter key that must be enabled for this row. The kind key is
        /// included; a row may also carry access-specifier or language-specific keys.
        FilterKeysRole
    };
};

/**
 * @struct SuOutlineEntry
 * @brief One row a language-specific Outline model adds to SuOutlineModel.
 *
 * @details The entry carries presentation (name, detail, icon) and the three offsets the
 * generic proxy needs. @c filterKey is the settingKey of the SuOutlineFilterItem that shows or
 * hides rows of this kind; rows with an empty key are always visible. The offsets default to
 * -1, which the model reports as an invalid role value.
 */
struct SuOutlineEntry
{
    /// The symbol name; also the fallback row text.
    QString name;

    /// The row text when it differs from @c name — the type or signature a language adds
    /// ("width() const : int", "mListView : QListView *"). Empty means "show the name".
    QString display;

    /// The raw type/detail the language model received. Not shown in the UI: the row tooltip
    /// repeats @c display so an elided signature can be read in full.
    QString detail;
    QIcon icon;
    QLatin1String filterKey;

    /// Extra filter keys beyond @c filterKey (for example a private-member filter). A row is
    /// hidden when any of its keys is disabled.
    QStringList filterKeys;
    int position { -1 };
    int rangeStart { -1 };
    int rangeEnd { -1 };

    /// The end of the symbol's own name/selection range, for the navigation highlight; -1 when
    /// the language model does not provide it. @c rangeStart/@c rangeEnd cover the hit range
    /// (comments included) and are not a good highlight: they would paint whole doc comments.
    int highlightEnd { -1 };
};

QT_END_NAMESPACE
