// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSqlHighlighter.h"

#include <QSet>
#include <QTextDocument>

QT_BEGIN_NAMESPACE

namespace
{

const QSet<QString>& keywords()
{
    static const QSet<QString> words {
        QStringLiteral("ADD"),          QStringLiteral("ALL"),         QStringLiteral("ALTER"),
        QStringLiteral("AND"),          QStringLiteral("ANY"),         QStringLiteral("AS"),
        QStringLiteral("ASC"),          QStringLiteral("BEGIN"),       QStringLiteral("BETWEEN"),
        QStringLiteral("BY"),           QStringLiteral("CASCADE"),     QStringLiteral("CASE"),
        QStringLiteral("CAST"),         QStringLiteral("CHECK"),       QStringLiteral("COLLATE"),
        QStringLiteral("COLUMN"),       QStringLiteral("COMMIT"),      QStringLiteral("CONFLICT"),
        QStringLiteral("CONSTRAINT"),   QStringLiteral("CREATE"),      QStringLiteral("CROSS"),
        QStringLiteral("CURRENT"),      QStringLiteral("DATABASE"),    QStringLiteral("DEFAULT"),
        QStringLiteral("DELETE"),       QStringLiteral("DESC"),        QStringLiteral("DISTINCT"),
        QStringLiteral("DO"),           QStringLiteral("DROP"),        QStringLiteral("ELSE"),
        QStringLiteral("END"),          QStringLiteral("EXCEPT"),      QStringLiteral("EXISTS"),
        QStringLiteral("EXPLAIN"),      QStringLiteral("FALSE"),       QStringLiteral("FETCH"),
        QStringLiteral("FILTER"),       QStringLiteral("FOREIGN"),     QStringLiteral("FROM"),
        QStringLiteral("FULL"),         QStringLiteral("FUNCTION"),    QStringLiteral("GENERATED"),
        QStringLiteral("GRANT"),        QStringLiteral("GROUP"),       QStringLiteral("HAVING"),
        QStringLiteral("IF"),           QStringLiteral("IN"),          QStringLiteral("INDEX"),
        QStringLiteral("INNER"),        QStringLiteral("INSERT"),      QStringLiteral("INTERSECT"),
        QStringLiteral("INTO"),         QStringLiteral("IS"),          QStringLiteral("JOIN"),
        QStringLiteral("KEY"),          QStringLiteral("LANGUAGE"),    QStringLiteral("LATERAL"),
        QStringLiteral("LEFT"),         QStringLiteral("LIKE"),        QStringLiteral("LIMIT"),
        QStringLiteral("MATERIALIZED"), QStringLiteral("NATURAL"),     QStringLiteral("NOT"),
        QStringLiteral("NULL"),         QStringLiteral("NULLS"),       QStringLiteral("OFFSET"),
        QStringLiteral("ON"),           QStringLiteral("ONLY"),        QStringLiteral("OR"),
        QStringLiteral("ORDER"),        QStringLiteral("OUTER"),       QStringLiteral("OVER"),
        QStringLiteral("PARTITION"),    QStringLiteral("PRIMARY"),     QStringLiteral("PROCEDURE"),
        QStringLiteral("RECURSIVE"),    QStringLiteral("REFERENCES"),  QStringLiteral("REFRESH"),
        QStringLiteral("RENAME"),       QStringLiteral("REPLACE"),     QStringLiteral("RESTRICT"),
        QStringLiteral("RETURNING"),    QStringLiteral("RETURNS"),     QStringLiteral("REVOKE"),
        QStringLiteral("RIGHT"),        QStringLiteral("ROLLBACK"),    QStringLiteral("ROW"),
        QStringLiteral("ROWS"),         QStringLiteral("SCHEMA"),      QStringLiteral("SELECT"),
        QStringLiteral("SEQUENCE"),     QStringLiteral("SET"),         QStringLiteral("TABLE"),
        QStringLiteral("TEMP"),         QStringLiteral("TEMPORARY"),   QStringLiteral("THEN"),
        QStringLiteral("TO"),           QStringLiteral("TRANSACTION"), QStringLiteral("TRIGGER"),
        QStringLiteral("TRUE"),         QStringLiteral("TRUNCATE"),    QStringLiteral("UNION"),
        QStringLiteral("UNIQUE"),       QStringLiteral("UPDATE"),      QStringLiteral("USING"),
        QStringLiteral("VACUUM"),       QStringLiteral("VALUES"),      QStringLiteral("VIEW"),
        QStringLiteral("WHEN"),         QStringLiteral("WHERE"),       QStringLiteral("WHILE"),
        QStringLiteral("WITH"),         QStringLiteral("WITHOUT"),     QStringLiteral("ZONE"),
    };
    return words;
}

const QSet<QString>& types()
{
    static const QSet<QString> names {
        QStringLiteral("BIGINT"),    QStringLiteral("BIGSERIAL"), QStringLiteral("BINARY"),
        QStringLiteral("BIT"),       QStringLiteral("BLOB"),      QStringLiteral("BOOL"),
        QStringLiteral("BOOLEAN"),   QStringLiteral("BYTEA"),     QStringLiteral("CHAR"),
        QStringLiteral("CHARACTER"), QStringLiteral("DATE"),      QStringLiteral("DATETIME"),
        QStringLiteral("DECIMAL"),   QStringLiteral("DOUBLE"),    QStringLiteral("FLOAT"),
        QStringLiteral("INET"),      QStringLiteral("INT"),       QStringLiteral("INTEGER"),
        QStringLiteral("INTERVAL"),  QStringLiteral("JSON"),      QStringLiteral("JSONB"),
        QStringLiteral("MONEY"),     QStringLiteral("NUMERIC"),   QStringLiteral("REAL"),
        QStringLiteral("SERIAL"),    QStringLiteral("SMALLINT"),  QStringLiteral("TEXT"),
        QStringLiteral("TIME"),      QStringLiteral("TIMESTAMP"), QStringLiteral("TIMESTAMPTZ"),
        QStringLiteral("TINYINT"),   QStringLiteral("UUID"),      QStringLiteral("VARBINARY"),
        QStringLiteral("VARCHAR"),
    };
    return names;
}

const QSet<QString>& functions()
{
    static const QSet<QString> names {
        QStringLiteral("ABS"),          QStringLiteral("AVG"),          QStringLiteral("CEIL"),
        QStringLiteral("COALESCE"),     QStringLiteral("CONCAT"),       QStringLiteral("COUNT"),
        QStringLiteral("CURRENT_DATE"), QStringLiteral("CURRENT_TIME"), QStringLiteral("CURRENT_TIMESTAMP"),
        QStringLiteral("DENSE_RANK"),   QStringLiteral("FLOOR"),        QStringLiteral("GREATEST"),
        QStringLiteral("JSON_AGG"),     QStringLiteral("JSONB_AGG"),    QStringLiteral("LAG"),
        QStringLiteral("LEAD"),         QStringLiteral("LEAST"),        QStringLiteral("LENGTH"),
        QStringLiteral("LOWER"),        QStringLiteral("LTRIM"),        QStringLiteral("MAX"),
        QStringLiteral("MIN"),          QStringLiteral("NOW"),          QStringLiteral("NULLIF"),
        QStringLiteral("RANK"),         QStringLiteral("ROUND"),        QStringLiteral("ROW_NUMBER"),
        QStringLiteral("RTRIM"),        QStringLiteral("SUBSTRING"),    QStringLiteral("SUM"),
        QStringLiteral("TRIM"),         QStringLiteral("UPPER"),
    };
    return names;
}

int quotedEnd(const QString& text, int quotePosition, QChar quote)
{
    int index = quotePosition + 1;
    while (index < text.size())
    {
        if (text.at(index) == quote)
        {
            if (index + 1 < text.size() && text.at(index + 1) == quote)
            {
                index += 2;
                continue;
            }
            return index + 1;
        }
        if (text.at(index) == QLatin1Char { '\\' })
        {
            index += 2;
            continue;
        }
        ++index;
    }
    return text.size();
}

int numberEnd(const QString& text, int start)
{
    int index = start;
    if (index < text.size() && text.at(index) == QLatin1Char { '-' })
    {
        ++index;
    }
    while (index < text.size() && text.at(index).isDigit())
    {
        ++index;
    }
    if (index < text.size() && text.at(index) == QLatin1Char { '.' })
    {
        ++index;
        while (index < text.size() && text.at(index).isDigit())
        {
            ++index;
        }
    }
    if (index < text.size() && (text.at(index) == QLatin1Char { 'e' } || text.at(index) == QLatin1Char { 'E' }))
    {
        const int exponentStart = index;
        ++index;
        if (index < text.size() && (text.at(index) == QLatin1Char { '+' } || text.at(index) == QLatin1Char { '-' }))
        {
            ++index;
        }
        const int digitsStart = index;
        while (index < text.size() && text.at(index).isDigit())
        {
            ++index;
        }
        if (digitsStart == index)
        {
            index = exponentStart;
        }
    }
    return index;
}

bool nextNonSpaceIsOpenParen(const QString& text, int position)
{
    while (position < text.size() && text.at(position).isSpace())
    {
        ++position;
    }
    return position < text.size() && text.at(position) == QLatin1Char { '(' };
}

} // namespace

SuSqlHighlighter::SuSqlHighlighter(QTextDocument* document) :
    SuHighlighter { document }
{
}

void SuSqlHighlighter::highlightBlock(const QString& text)
{
    scanBlock(text, formatsBlock(currentBlock().blockNumber()));
    SuHighlighter::highlightBlock(text);
}

void SuSqlHighlighter::scanBlock(const QString& text, bool formatRoles)
{
    int index = 0;
    while (index < text.size())
    {
        const QChar character = text.at(index);
        if (character.isSpace())
        {
            ++index;
            continue;
        }

        if (character == QLatin1Char { '-' } && index + 1 < text.size() && text.at(index + 1) == QLatin1Char { '-' })
        {
            if (formatRoles)
            {
                setRoleFormat(index, text.size() - index, SuHighlightRole::Comment);
            }
            return;
        }
        if (character == QLatin1Char { '/' } && index + 1 < text.size() && text.at(index + 1) == QLatin1Char { '*' })
        {
            const int close = text.indexOf(QStringLiteral("*/"), index + 2);
            if (close < 0)
            {
                if (formatRoles)
                {
                    setRoleFormat(index, text.size() - index, SuHighlightRole::Comment);
                }
                return;
            }
            if (formatRoles)
            {
                setRoleFormat(index, close + 2 - index, SuHighlightRole::Comment);
            }
            index = close + 2;
            continue;
        }
        if (character == QLatin1Char { '\'' } || character == QLatin1Char { '"' } || character == QLatin1Char { '`' })
        {
            const int end = quotedEnd(text, index, character);
            if (formatRoles)
            {
                setRoleFormat(index, end - index, SuHighlightRole::String);
            }
            index = end;
            continue;
        }
        if (character == QLatin1Char { '-' } && index + 1 < text.size() && text.at(index + 1).isDigit())
        {
            const int end = numberEnd(text, index);
            if (formatRoles)
            {
                setRoleFormat(index, end - index, SuHighlightRole::Number);
            }
            index = end;
            continue;
        }
        if (character.isDigit())
        {
            const int end = numberEnd(text, index);
            if (formatRoles)
            {
                setRoleFormat(index, end - index, SuHighlightRole::Number);
            }
            index = end;
            continue;
        }
        if (character.isLetter() || character == QLatin1Char { '_' })
        {
            int end = index + 1;
            while (end < text.size() && (text.at(end).isLetterOrNumber() || text.at(end) == QLatin1Char { '_' } ||
                                         text.at(end) == QLatin1Char { '$' }))
            {
                ++end;
            }
            const QString token = text.mid(index, end - index);
            const QString upper = token.toUpper();
            if (formatRoles)
            {
                if (keywords().contains(upper))
                {
                    setRoleFormat(index, end - index, SuHighlightRole::Keyword);
                }
                else if (types().contains(upper))
                {
                    setRoleFormat(index, end - index, SuHighlightRole::Type);
                }
                else if (functions().contains(upper))
                {
                    setRoleFormat(index, end - index, SuHighlightRole::Function);
                }
                else if (nextNonSpaceIsOpenParen(text, end))
                {
                    setRoleFormat(index, end - index, SuHighlightRole::Function);
                }
            }
            index = end;
            continue;
        }
        ++index;
    }
}

QT_END_NAMESPACE
