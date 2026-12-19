// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppFileNaming.h"

#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

namespace
{

/// Splits @p text into words on non-alphanumerics and camel/Pascal boundaries.
QStringList wordsOf(const QString& text)
{
    QStringList words;
    QString current;

    const auto flush = [&words, &current]()
    {
        if (!current.isEmpty())
        {
            words.append(current);
            current.clear();
        }
    };

    for (int index = 0; index < text.size(); ++index)
    {
        const QChar character = text.at(index);
        if (!character.isLetterOrNumber())
        {
            flush();
            continue;
        }

        if (character.isUpper() && !current.isEmpty())
        {
            const QChar previous = text.at(index - 1);
            const bool previousLowerOrDigit = previous.isLower() || previous.isDigit();
            // Split "MyClass" (lower -> upper) and "HTTPServer" (acronym -> word), but keep
            // a run such as "HTTPServer" as HTTP + Server rather than H + T + T + P ...
            const bool acronymEnds = previous.isUpper() && index + 1 < text.size() && text.at(index + 1).isLower();
            if (previousLowerOrDigit || acronymEnds)
            {
                flush();
            }
        }

        current += character;
    }
    flush();
    return words;
}

QString capitalized(const QString& word)
{
    if (word.isEmpty())
    {
        return {};
    }
    QString result = word;
    result[0] = result.at(0).toUpper();
    return result;
}

} // namespace

QLatin1String SuCppFileNaming::defaultHeaderSuffix()
{
    return QLatin1String(".h");
}

QLatin1String SuCppFileNaming::defaultSourceSuffix()
{
    return QLatin1String(".cpp");
}

QLatin1String SuCppFileNaming::defaultStyle()
{
    return QLatin1String("keep");
}

QString SuCppFileNaming::headerSuffix()
{
    const QString stored = QcwSettings::get().value(HeaderSuffixKey).toString().trimmed();
    return stored.isEmpty() ? QString { defaultHeaderSuffix() } : stored;
}

QString SuCppFileNaming::sourceSuffix()
{
    const QString stored = QcwSettings::get().value(SourceSuffixKey).toString().trimmed();
    return stored.isEmpty() ? QString { defaultSourceSuffix() } : stored;
}

QString SuCppFileNaming::style()
{
    const QString stored = QcwSettings::get().value(StyleKey).toString().trimmed();
    return stored.isEmpty() ? QString { defaultStyle() } : stored;
}

QStringList SuCppFileNaming::styles()
{
    return { QStringLiteral("keep"), QStringLiteral("lowercase"), QStringLiteral("snake_case"),
             QStringLiteral("camelCase"), QStringLiteral("PascalCase") };
}

QString SuCppFileNaming::styledStem(const QString& stem, const QString& style)
{
    if (style == QLatin1String("keep") || stem.isEmpty())
    {
        return stem;
    }
    if (style == QLatin1String("lowercase"))
    {
        return stem.toLower();
    }

    const QStringList words = wordsOf(stem);
    if (words.isEmpty())
    {
        return stem;
    }

    if (style == QLatin1String("snake_case"))
    {
        QStringList lowered;
        for (const QString& word : words)
        {
            lowered.append(word.toLower());
        }
        return lowered.join(QLatin1Char('_'));
    }

    if (style == QLatin1String("camelCase"))
    {
        QString result;
        for (int index = 0; index < words.size(); ++index)
        {
            const QString& word = words.at(index);
            result += index == 0 ? word.toLower() : capitalized(word.toLower());
        }
        return result;
    }

    if (style == QLatin1String("PascalCase"))
    {
        QString result;
        for (const QString& word : words)
        {
            result += capitalized(word.toLower());
        }
        return result;
    }

    return stem;
}

QT_END_NAMESPACE
