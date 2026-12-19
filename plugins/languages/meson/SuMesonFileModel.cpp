// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMesonFileModel.h"

#include <QDir>
#include <QFileInfo>

QT_BEGIN_NAMESPACE

namespace
{

const QStringList& targetFunctions()
{
    static const QStringList functions = {
        QStringLiteral("executable"),   QStringLiteral("library"),         QStringLiteral("shared_library"),
        QStringLiteral("static_library"), QStringLiteral("both_libraries"), QStringLiteral("shared_module"),
    };
    return functions;
}

bool isWordChar(QChar c)
{
    return c.isLetterOrNumber() || c == QLatin1Char('_');
}

int skipString(const QString& text, int index)
{
    const QChar quote = text.at(index);
    for (int i = index + 1; i < text.size(); ++i)
    {
        if (text.at(i) == QLatin1Char('\\'))
        {
            ++i;
        }
        else if (text.at(i) == quote)
        {
            return i + 1;
        }
    }
    return text.size();
}

QString unquote(QString value)
{
    value.replace(QStringLiteral("\\'"), QStringLiteral("'"));
    value.replace(QStringLiteral("\\\""), QStringLiteral("\""));
    value.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    return value;
}

bool stringArg(const QString& text, int start, int end, SuMesonSource* source)
{
    while (start < end && text.at(start).isSpace())
    {
        ++start;
    }
    while (end > start && text.at(end - 1).isSpace())
    {
        --end;
    }
    if (end - start < 2)
    {
        return false;
    }
    const QChar quote = text.at(start);
    if ((quote != QLatin1Char('\'') && quote != QLatin1Char('"')) || text.at(end - 1) != quote)
    {
        return false;
    }
    source->start = start;
    source->end = end;
    source->valueStart = start + 1;
    source->valueEnd = end - 1;
    source->value = unquote(text.mid(start + 1, end - start - 2));
    return true;
}

bool isFilesCall(const QString& text, int start, int end, int* open)
{
    while (start < end && text.at(start).isSpace())
    {
        ++start;
    }
    if (!text.mid(start, 5).startsWith(QLatin1String("files")))
    {
        return false;
    }
    int i = start + 5;
    while (i < end && text.at(i).isSpace())
    {
        ++i;
    }
    if (i >= end || text.at(i) != QLatin1Char('('))
    {
        return false;
    }
    *open = i;
    return true;
}

void splitArguments(const QString& text, int open, int close, QList<QPair<int, int>>* ranges)
{
    int start = open + 1;
    int depth = 0;
    for (int i = start; i < close; ++i)
    {
        const QChar c = text.at(i);
        if (c == QLatin1Char('#'))
        {
            while (i < close && text.at(i) != QLatin1Char('\n'))
            {
                ++i;
            }
            continue;
        }
        if (c == QLatin1Char('\'') || c == QLatin1Char('"'))
        {
            i = skipString(text, i) - 1;
            continue;
        }
        if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{'))
        {
            ++depth;
        }
        else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}'))
        {
            --depth;
        }
        else if (c == QLatin1Char(',') && depth == 0)
        {
            ranges->append({ start, i });
            start = i + 1;
        }
    }
    if (start < close)
    {
        ranges->append({ start, close });
    }
}

} // namespace

SuMesonFileModel::SuMesonFileModel(QString text) :
    mText { std::move(text) }
{
    parse();
}

const QList<SuMesonSource>& SuMesonFileModel::sources() const
{
    static const QList<SuMesonSource> empty;
    return mTargets.size() == 1 ? mTargets.first().sources : empty;
}

void SuMesonFileModel::parse()
{
    for (int i = 0; i < mText.size(); ++i)
    {
        const QChar c = mText.at(i);
        if (c == QLatin1Char('#'))
        {
            while (i < mText.size() && mText.at(i) != QLatin1Char('\n'))
            {
                ++i;
            }
            continue;
        }
        if (c == QLatin1Char('\'') || c == QLatin1Char('"'))
        {
            i = skipString(mText, i) - 1;
            continue;
        }
        if (!isWordChar(c) || c.isDigit())
        {
            continue;
        }
        int end = i;
        while (end < mText.size() && isWordChar(mText.at(end)))
        {
            ++end;
        }
        const QString word = mText.mid(i, end - i);
        int open = end;
        while (open < mText.size() && mText.at(open).isSpace())
        {
            ++open;
        }
        if (targetFunctions().contains(word) && open < mText.size() && mText.at(open) == QLatin1Char('('))
        {
            parseCall(open);
            // parseCall does not return the close; the outer scan skips the word and continues.
            i = end - 1;
        }
        else
        {
            i = end - 1;
        }
    }
    if (mTargets.size() > 1)
    {
        mError = QStringLiteral("meson.build contains more than one build target.");
    }
    else if (mTargets.isEmpty())
    {
        mError = QStringLiteral("meson.build contains no executable/library target.");
    }
}

void SuMesonFileModel::parseCall(int open)
{
    int depth = 0;
    int close = -1;
    for (int i = open; i < mText.size(); ++i)
    {
        const QChar c = mText.at(i);
        if (c == QLatin1Char('#'))
        {
            while (i < mText.size() && mText.at(i) != QLatin1Char('\n'))
            {
                ++i;
            }
            continue;
        }
        if (c == QLatin1Char('\'') || c == QLatin1Char('"'))
        {
            i = skipString(mText, i) - 1;
            continue;
        }
        if (c == QLatin1Char('('))
        {
            ++depth;
        }
        else if (c == QLatin1Char(')') && --depth == 0)
        {
            close = i;
            break;
        }
    }
    if (close < 0)
    {
        mError = QStringLiteral("meson.build has an unterminated target call.");
        return;
    }

    QList<QPair<int, int>> args;
    splitArguments(mText, open, close, &args);
    if (args.isEmpty())
    {
        return;
    }

    SuMesonTarget target;
    int commandStart = open - 1;
    while (commandStart >= 0 && isWordChar(mText.at(commandStart)))
    {
        --commandStart;
    }
    target.function = mText.mid(commandStart + 1, open - commandStart - 1).trimmed();

    SuMesonSource name;
    if (!stringArg(mText, args.first().first, args.first().second, &name))
    {
        mError = QStringLiteral("The build target name is not a string literal.");
        return;
    }
    target.name = name.value;
    target.nameEnd = name.end;
    target.insertAt = name.end;

    for (int index = 1; index < args.size(); ++index)
    {
        const int start = args.at(index).first;
        const int end = args.at(index).second;
        int trimmedStart = start;
        while (trimmedStart < end && mText.at(trimmedStart).isSpace())
        {
            ++trimmedStart;
        }
        int trimmedEnd = end;
        while (trimmedEnd > trimmedStart && mText.at(trimmedEnd - 1).isSpace())
        {
            --trimmedEnd;
        }
        if (trimmedStart >= trimmedEnd)
        {
            continue;
        }

        SuMesonSource source;
        if (stringArg(mText, trimmedStart, trimmedEnd, &source))
        {
            target.sources.append(source);
            target.insertAt = source.end;
            continue;
        }

        int filesOpen = -1;
        if (isFilesCall(mText, trimmedStart, trimmedEnd, &filesOpen))
        {
            int filesClose = trimmedEnd - 1;
            while (filesClose > filesOpen && mText.at(filesClose) != QLatin1Char(')'))
            {
                --filesClose;
            }
            QList<QPair<int, int>> fileArgs;
            splitArguments(mText, filesOpen, filesClose, &fileArgs);
            for (const auto& range : fileArgs)
            {
                SuMesonSource fileSource;
                if (stringArg(mText, range.first, range.second, &fileSource))
                {
                    fileSource.inFiles = true;
                    target.sources.append(fileSource);
                    target.insertAt = fileSource.end;
                }
                else
                {
                    target.dynamic = true;
                }
            }
            continue;
        }

        // A keyword argument (`install: true`, `sources: ...`) does not add a source, but a
        // positional variable/list does: refuse to guess around it.
        int colon = -1;
        int nested = 0;
        for (int i = trimmedStart; i < trimmedEnd; ++i)
        {
            const QChar c = mText.at(i);
            if (c == QLatin1Char('\'') || c == QLatin1Char('"'))
            {
                i = skipString(mText, i) - 1;
            }
            else if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{'))
            {
                ++nested;
            }
            else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}'))
            {
                --nested;
            }
            else if (c == QLatin1Char(':') && nested == 0)
            {
                colon = i;
                break;
            }
        }
        if (colon < 0)
        {
            target.dynamic = true;
        }
    }
    mTargets.append(target);
}

QString SuMesonFileModel::withSourceAdded(const QString& relativePath) const
{
    if (mTargets.size() != 1 || mTargets.first().dynamic)
    {
        return {};
    }
    const SuMesonTarget& target = mTargets.first();

    // One added file per line. Reuse the indentation of the source argument line; on a
    // single-line call indent one level past the call.
    const int lineStart = mText.lastIndexOf(QLatin1Char('\n'), target.insertAt - 1) + 1;
    const QString beforeInsert = mText.mid(lineStart, target.insertAt - lineStart);
    QString indent;
    for (const QChar c : beforeInsert)
    {
        if (c == QLatin1Char(' ') || c == QLatin1Char('\t'))
        {
            indent.append(c);
        }
        else
        {
            break;
        }
    }
    if (beforeInsert.trimmed().startsWith(target.function))
    {
        indent.append(QStringLiteral("  "));
    }

    QString escaped = relativePath;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('\''), QStringLiteral("\\'"));

    QString text = mText;
    text.insert(target.insertAt, QStringLiteral(",\n%1'%2'").arg(indent, escaped));
    return text;
}

QString SuMesonFileModel::withSourceRemoved(const SuMesonSource& source) const
{
    if (mTargets.size() != 1 || mTargets.first().dynamic || mTargets.first().sources.size() <= 1)
    {
        return {};
    }
    int start = source.start;
    int end = source.end;
    while (start > 0 && mText.at(start - 1).isSpace())
    {
        --start;
    }
    if (start > 0 && mText.at(start - 1) == QLatin1Char(','))
    {
        --start;
        while (start > 0 && mText.at(start - 1).isSpace())
        {
            --start;
        }
    }
    else
    {
        while (end < mText.size() && mText.at(end).isSpace())
        {
            ++end;
        }
        if (end < mText.size() && mText.at(end) == QLatin1Char(','))
        {
            ++end;
        }
    }
    QString text = mText;
    text.remove(start, end - start);
    return text;
}

QString SuMesonFileModel::withSourceReplaced(const SuMesonSource& source, const QString& relativePath) const
{
    QString text = mText;
    text.replace(source.valueStart, source.valueEnd - source.valueStart, relativePath);
    return text;
}

const SuMesonSource* SuMesonFileModel::sourceFor(const QString& normalizedPath) const
{
    for (const SuMesonSource& source : sources())
    {
        if (normalizePath(source.value) == normalizedPath)
        {
            return &source;
        }
    }
    return nullptr;
}

bool SuMesonFileModel::isSourcePath(const QString& path)
{
    static const QStringList suffixes = {
        QStringLiteral("c"),   QStringLiteral("cc"),  QStringLiteral("cpp"), QStringLiteral("cxx"),
        QStringLiteral("c++"), QStringLiteral("h"),   QStringLiteral("hh"),  QStringLiteral("hpp"),
        QStringLiteral("hxx"), QStringLiteral("h++"), QStringLiteral("inl"), QStringLiteral("ipp"),
        QStringLiteral("tpp"),
    };
    return suffixes.contains(QFileInfo { path }.suffix().toLower());
}

QString SuMesonFileModel::normalizePath(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return QDir::cleanPath(path);
}

QT_END_NAMESPACE
