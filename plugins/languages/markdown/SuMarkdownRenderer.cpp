// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuMarkdownRenderer.h"

#include <QByteArray>
#include <QHash>
#include <QRegularExpression>
#include <QTextDocumentFragment>

#include <md4c-html.h>

#include <algorithm>

namespace
{
struct HeadingSource
{
    int level { 1 };
    int textBeg { 0 };
    int textEnd { 0 };
    QString text;
    QString id;
};

void appendOutput(const MD_CHAR* data, MD_SIZE size, void* userdata)
{
    static_cast<QByteArray*>(userdata)->append(data, static_cast<qsizetype>(size));
}

void collectHeading(const MD_BLOCK_H_DETAIL* detail, unsigned index, void* userdata)
{
    auto* headings = static_cast<QList<HeadingSource>*>(userdata);
    if (index >= static_cast<unsigned>(headings->size()))
    {
        headings->resize(static_cast<qsizetype>(index) + 1);
    }
    HeadingSource& heading = (*headings)[index];
    heading.level = static_cast<int>(detail->level);
    heading.textBeg = static_cast<int>(detail->text_beg);
    heading.textEnd = static_cast<int>(detail->text_end);
}

constexpr unsigned kParserFlags = MD_DIALECT_GITHUB;

QString decodeHtmlEntities(const QString& input)
{
    QString out;
    out.reserve(input.size());
    qsizetype i = 0;
    while (i < input.size())
    {
        const QChar ch = input.at(i);
        if (ch != QLatin1Char('&'))
        {
            out.append(ch);
            ++i;
            continue;
        }
        const qsizetype semicolon = input.indexOf(QLatin1Char(';'), i + 1);
        if (semicolon < 0 || semicolon - i > 12)
        {
            out.append(ch);
            ++i;
            continue;
        }
        const QString token = input.mid(i + 1, semicolon - i - 1);
        bool decoded = true;
        QString replacement;
        if (token == QLatin1String("amp"))
        {
            replacement = QStringLiteral("&");
        }
        else if (token == QLatin1String("lt"))
        {
            replacement = QStringLiteral("<");
        }
        else if (token == QLatin1String("gt"))
        {
            replacement = QStringLiteral(">");
        }
        else if (token == QLatin1String("quot"))
        {
            replacement = QStringLiteral("\"");
        }
        else if (token == QLatin1String("apos") || token == QLatin1String("#39"))
        {
            replacement = QStringLiteral("'");
        }
        else if (token == QLatin1String("nbsp"))
        {
            replacement = QString(QChar::Nbsp);
        }
        else if (token.startsWith(QLatin1Char('#')))
        {
            bool ok = false;
            const uint codePoint = token.mid(1).startsWith(QLatin1Char('x'), Qt::CaseInsensitive) ?
                                       token.mid(2).toUInt(&ok, 16) :
                                       token.mid(1).toUInt(&ok, 10);
            if (ok && codePoint > 0 && codePoint <= 0x10FFFF)
            {
                replacement = QString::fromUcs4(reinterpret_cast<const char32_t*>(&codePoint), 1);
            }
            else
            {
                decoded = false;
            }
        }
        else
        {
            decoded = false;
        }
        if (decoded && !replacement.isEmpty())
        {
            out.append(replacement);
            i = semicolon + 1;
        }
        else if (decoded)
        {
            i = semicolon + 1;
        }
        else
        {
            out.append(ch);
            ++i;
        }
    }
    return out;
}

QString headingSlug(const QString& text)
{
    const QString lowered = text.trimmed().toLower();
    QString slug;
    slug.reserve(lowered.size());
    for (const QChar character : lowered)
    {
        if (character.isLetterOrNumber() || character == QLatin1Char('-') || character == QLatin1Char('_'))
        {
            slug.append(character);
        }
        else if (character.isSpace())
        {
            slug.append(QLatin1Char('-'));
        }
    }
    return slug;
}

// Applies heading ids to the HTML produced by md4c-html. Markdown headings carry the temporary
// data-md4c-heading attribute inserted by md4c-html's heading observer, which identifies the
// HeadingSource whose source offsets came from the same parse; that attribute is removed here.
QString applyHeadingIds(const QString& html, QList<HeadingSource>* sources)
{
    static const QRegularExpression headingExpression { QStringLiteral("<h([1-6])([^>]*)>(.*?)</h\\1>"),
                                                        QRegularExpression::DotMatchesEverythingOption |
                                                            QRegularExpression::CaseInsensitiveOption };
    static const QRegularExpression idExpression { QStringLiteral("(^|\\s)id\\s*="),
                                                   QRegularExpression::CaseInsensitiveOption };
    static const QRegularExpression idValueExpression {
        QStringLiteral("(?:^|\\s)id\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s>]+))"),
        QRegularExpression::CaseInsensitiveOption
    };
    static const QRegularExpression markerExpression { QStringLiteral("(?:^|\\s)data-md4c-heading\\s*=\\s*\"(\\d+)\""),
                                                       QRegularExpression::CaseInsensitiveOption };
    QHash<QString, int> slugCounts;
    QString out;
    out.reserve(html.size() + 64);
    qsizetype last = 0;
    QRegularExpressionMatchIterator iterator = headingExpression.globalMatch(html);
    while (iterator.hasNext())
    {
        const QRegularExpressionMatch match = iterator.next();
        out.append(html.mid(last, match.capturedStart() - last));
        last = match.capturedEnd();
        const QString level = match.captured(1);
        QString attributes = match.captured(2);
        const QString inner = match.captured(3);

        const QRegularExpressionMatch marker = markerExpression.match(attributes);
        const bool marked = marker.hasMatch();
        const int sourceIndex = marked ? marker.captured(1).toInt() : -1;
        if (marked)
        {
            attributes.remove(marker.capturedStart(), marker.capturedLength());
        }

        const QString plain = QTextDocumentFragment::fromHtml(inner).toPlainText();
        QString id;
        const bool hasExplicitId = idExpression.match(attributes).hasMatch();
        if (hasExplicitId)
        {
            const QRegularExpressionMatch valueMatch = idValueExpression.match(attributes);
            if (valueMatch.hasMatch())
            {
                id = valueMatch.captured(1) + valueMatch.captured(2) + valueMatch.captured(3);
            }
            out.append(QStringLiteral("<h%1%2>%3</h%1>").arg(level, attributes, inner));
        }
        else
        {
            const QString base = headingSlug(plain);
            if (base.isEmpty())
            {
                out.append(QStringLiteral("<h%1%2>%3</h%1>").arg(level, attributes, inner));
            }
            else
            {
                const int count = slugCounts.value(base, 0);
                slugCounts.insert(base, count + 1);
                id = count == 0 ? base : QStringLiteral("%1-%2").arg(base).arg(count);
                out.append(QStringLiteral("<h%1%2 id=\"%3\">%4</h%1>").arg(level, attributes, id, inner));
            }
        }

        if (marked && sourceIndex >= 0 && sourceIndex < sources->size())
        {
            HeadingSource& source = (*sources)[sourceIndex];
            source.text = plain;
            source.id = id;
        }
    }
    out.append(html.mid(last));
    return out;
}

QString wrapCodeBlocks(const QString& html, QStringList& codeBlocks)
{
    static const QRegularExpression codeExpression { QStringLiteral("<pre><code([^>]*)>(.*?)</code></pre>"),
                                                     QRegularExpression::DotMatchesEverythingOption };
    QString out;
    out.reserve(html.size() + 256);
    qsizetype last = 0;
    int index = 0;
    QRegularExpressionMatchIterator iterator = codeExpression.globalMatch(html);
    while (iterator.hasNext())
    {
        const QRegularExpressionMatch match = iterator.next();
        out.append(html.mid(last, match.capturedStart() - last));
        last = match.capturedEnd();
        const QString attributes = match.captured(1);
        const QString inner = match.captured(2);
        QString code = decodeHtmlEntities(inner);
        if (code.endsWith(QLatin1Char('\n')))
        {
            code.chop(1);
        }
        if (code.endsWith(QLatin1Char('\r')))
        {
            code.chop(1);
        }
        codeBlocks.append(code);
        out.append(QStringLiteral("<div class=\"gusu-code-block\"><a class=\"gusu-copy-code\" "
                                  "href=\"gusu-copy:%1\">Copy</a><pre><code%2>%3</code></pre></div>")
                       .arg(index)
                       .arg(attributes, inner));
        ++index;
    }
    out.append(html.mid(last));
    return out;
}

// Widening tables with auto layout are wider than the preview when a cell holds a long
// unbreakable token. Wrapping every table in its own horizontal scroller keeps those columns
// readable (the table keeps its content width) instead of clipping the right-hand columns.
QString wrapTables(const QString& html)
{
    static const QRegularExpression openExpression { QStringLiteral("<table(?=[\\s>])"),
                                                      QRegularExpression::CaseInsensitiveOption };
    static const QRegularExpression closeExpression { QStringLiteral("</table\\s*>"),
                                                      QRegularExpression::CaseInsensitiveOption };
    QString out = html;
    out.replace(openExpression, QStringLiteral("<div class=\"gusu-table-wrap\"><table"));
    out.replace(closeExpression, QStringLiteral("</table></div>"));
    return out;
}

// md4c reports UTF-8 byte offsets. The editor's positions are UTF-16 code units in the QString.
// Map each requested offset once by walking the UTF-8 encoding and counting the characters it
// decodes to (surrogate pairs are two UTF-16 units); heading offsets are UTF-8 boundaries.
QHash<int, int> mapUtf8Offsets(const QByteArray& utf8, const QList<int>& byteOffsets)
{
    QList<int> targets = byteOffsets;
    std::sort(targets.begin(), targets.end());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());

    QHash<int, int> mapping;
    qsizetype target = 0;
    auto record = [&](int byteOffset, int characterOffset)
    {
        while (target < targets.size() && targets.at(target) == byteOffset)
        {
            mapping.insert(byteOffset, characterOffset);
            ++target;
        }
    };

    const auto* data = reinterpret_cast<const unsigned char*>(utf8.constData());
    qsizetype byteOffset = 0;
    int characterOffset = 0;
    record(0, 0);
    while (byteOffset < utf8.size())
    {
        const unsigned char first = data[byteOffset];
        int length = 1;
        uint codePoint = first;
        if ((first & 0xE0) == 0xC0)
        {
            length = 2;
            codePoint = first & 0x1F;
        }
        else if ((first & 0xF0) == 0xE0)
        {
            length = 3;
            codePoint = first & 0x0F;
        }
        else if ((first & 0xF8) == 0xF0)
        {
            length = 4;
            codePoint = first & 0x07;
        }
        for (int i = 1; i < length && byteOffset + i < utf8.size(); ++i)
        {
            codePoint = (codePoint << 6) | (data[byteOffset + i] & 0x3F);
        }
        characterOffset += codePoint > 0xFFFF ? 2 : 1;
        byteOffset += length;
        record(static_cast<int>(byteOffset), characterOffset);
    }

    // Defensive fallback: md4c offsets should always land on a UTF-8 boundary, but if a future
    // change makes one fall inside a sequence, convert the prefix instead of dropping it.
    for (const int wanted : targets)
    {
        if (!mapping.contains(wanted))
        {
            const QByteArray prefix = utf8.left(qBound(0, wanted, static_cast<int>(utf8.size())));
            mapping.insert(wanted, QString::fromUtf8(prefix).size());
        }
    }
    return mapping;
}

int lineStartForPosition(const QString& text, int position)
{
    int lineStart = qBound(0, position, static_cast<int>(text.size()));
    while (lineStart > 0 && text.at(lineStart - 1) != QLatin1Char('\n') && text.at(lineStart - 1) != QLatin1Char('\r'))
    {
        --lineStart;
    }
    return lineStart;
}
} // namespace

SuMarkdownRenderer::Result SuMarkdownRenderer::render(const QString& markdown)
{
    QString parseText = markdown;
    int sourceOffsetShift = 0;
    if (!parseText.isEmpty() && parseText.at(0).unicode() == 0xFEFF)
    {
        // md4c-html would skip a UTF-8 BOM; strip it here so the byte offsets reported by md4c
        // can be mapped back to the original QString. The BOM is one UTF-16 code unit.
        parseText.remove(0, 1);
        sourceOffsetShift = 1;
    }
    const QByteArray input = parseText.toUtf8();

    QByteArray output;
    output.reserve(input.size() + input.size() / 4);
    QList<HeadingSource> sources;
    md_html_ex(input.constData(), static_cast<MD_SIZE>(input.size()), appendOutput, &output, kParserFlags, 0,
               collectHeading, &sources);

    Result result;
    result.html = QString::fromUtf8(output);
    result.html = applyHeadingIds(result.html, &sources);
    result.html = wrapCodeBlocks(result.html, result.codeBlocks);
    result.html = wrapTables(result.html);

    QList<int> byteOffsets;
    byteOffsets.reserve(sources.size() * 2);
    for (const HeadingSource& source : sources)
    {
        byteOffsets.append(source.textBeg);
        byteOffsets.append(source.textEnd);
    }
    const QHash<int, int> mapping = mapUtf8Offsets(input, byteOffsets);

    auto mapOffset = [&](int byteOffset) -> int
    {
        const auto found = mapping.constFind(byteOffset);
        if (found != mapping.constEnd())
        {
            return found.value() + sourceOffsetShift;
        }
        const QByteArray prefix = input.left(qBound(0, byteOffset, static_cast<int>(input.size())));
        return static_cast<int>(QString::fromUtf8(prefix).size()) + sourceOffsetShift;
    };

    result.headings.reserve(sources.size());
    for (const HeadingSource& source : sources)
    {
        Heading heading;
        heading.level = source.level;
        heading.text = source.text;
        heading.id = source.id;
        heading.position = mapOffset(source.textBeg);
        heading.textEnd = mapOffset(source.textEnd);
        heading.lineStart = lineStartForPosition(markdown, heading.position);
        result.headings.append(heading);
    }
    return result;
}

QString SuMarkdownRenderer::toHtml(const QString& markdown)
{
    return render(markdown).html;
}
