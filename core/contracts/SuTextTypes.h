// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QList>
#include <QMetaType>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuTextPosition
 * @brief A zero-based line and character position in one text document.
 *
 * @details The character offset counts UTF-16 code units, which is what QString and the
 * default language-server position encoding use. A consumer that turns a position into a
 * user-visible location adds one to both fields (SuProblem uses one-based lines and columns).
 *
 * The type is shared by the language-service results and by text search results; it lives in
 * the contract shelf rather than next to the LSP conversions because nothing about it is
 * language-server specific.
 */
struct SuTextPosition
{
    int line { 0 };
    int character { 0 };
};

/**
 * @struct SuRange
 * @brief A half-open range between two positions, in one text document.
 */
struct SuRange
{
    SuTextPosition start;
    SuTextPosition end;
};

/**
 * @struct SuTextEdit
 * @brief One replacement request in a text document, used by Replace in Files.
 *
 * @details The range is half-open and zero-based, like every search coordinate. @c expected is
 * the text the range is expected to hold right now; an editor or document refuses the edit when
 * the range has changed, so a stale search result cannot corrupt a file. An empty @c expected
 * with an empty range is a pure insertion (formatting uses it). @c replacement may be empty (a
 * deletion). All edits for one document are applied right-to-left in one undo step.
 */
struct SuTextEdit
{
    SuRange range;
    QString expected;
    QString replacement;
};

Q_DECLARE_METATYPE(SuTextPosition)
Q_DECLARE_METATYPE(SuRange)
Q_DECLARE_METATYPE(SuTextEdit)
Q_DECLARE_METATYPE(QList<SuTextEdit>)

QT_END_NAMESPACE
