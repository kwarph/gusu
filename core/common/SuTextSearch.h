// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QChar>
#include <QLatin1Char>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @brief The word-character rule shared by the find bar and Find in Files.
 *
 * @details A "whole word" match must not be adjacent to a letter, a digit or an underscore.
 * The rule lives here so the console find bar and the file scanner cannot drift apart; it is
 * Unicode-aware through QChar::isLetterOrNumber().
 */
namespace SuTextSearch
{

inline bool isWordCharacter(QChar character)
{
    return character.isLetterOrNumber() || character == QLatin1Char { '_' };
}

/// True when @p text is a C/C++-style identifier: a letter or `_`, then word characters.
inline bool isIdentifier(const QString& text)
{
    if (text.isEmpty())
    {
        return false;
    }

    const QChar first = text.at(0);
    if (!first.isLetter() && first != QLatin1Char { '_' })
    {
        return false;
    }

    for (QChar character : text)
    {
        if (!isWordCharacter(character))
        {
            return false;
        }
    }
    return true;
}

/// True when text.mid(start, length) is bounded by non-word characters or the line edges.
inline bool isWholeWord(const QString& text, int start, int length)
{
    if (start < 0 || length < 0 || start + length > text.size())
    {
        return false;
    }

    const bool leftOk = start == 0 || !isWordCharacter(text.at(start - 1));
    const bool rightOk = start + length >= text.size() || !isWordCharacter(text.at(start + length));
    return leftOk && rightOk;
}

} // namespace SuTextSearch

QT_END_NAMESPACE
