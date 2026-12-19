// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppOutlineMetadata.h"

#include "SuCppTreeSitter.h"
#include "SuSyntaxTree.h"

#include <tree_sitter/api.h>

#include <QByteArray>
#include <QStringList>

QT_BEGIN_NAMESPACE

namespace
{
bool isClassNode(TSNode node)
{
    const char* type = ts_node_type(node);
    return type && (qstrcmp(type, "class_specifier") == 0 || qstrcmp(type, "struct_specifier") == 0 ||
                    qstrcmp(type, "union_specifier") == 0);
}

TSNode accessListChild(TSNode container)
{
    const uint32_t count = ts_node_named_child_count(container);
    for (uint32_t index = 0; index < count; ++index)
    {
        TSNode child = ts_node_named_child(container, index);
        if (qstrcmp(ts_node_type(child), "field_declaration_list") == 0)
        {
            return child;
        }
    }
    return {};
}

SuCppOutlineAccess accessFromSpecifier(TSNode node, const QByteArray& source)
{
    const QByteArray text = source
                                .mid(static_cast<int>(ts_node_start_byte(node)),
                                     static_cast<int>(ts_node_end_byte(node) - ts_node_start_byte(node)))
                                .trimmed();
    if (text.startsWith("public"))
    {
        return SuCppOutlineAccess::Public;
    }
    if (text.startsWith("protected"))
    {
        return SuCppOutlineAccess::Protected;
    }
    if (text.startsWith("private"))
    {
        return SuCppOutlineAccess::Private;
    }
    return SuCppOutlineAccess::Unknown;
}

TSNode deepestClassAt(TSNode node, uint32_t byteOffset)
{
    if (ts_node_is_null(node) || byteOffset < ts_node_start_byte(node) || byteOffset > ts_node_end_byte(node))
    {
        return {};
    }

    TSNode best = isClassNode(node) ? node : TSNode {};
    const uint32_t count = ts_node_child_count(node);
    for (uint32_t index = 0; index < count; ++index)
    {
        const TSNode child = ts_node_child(node, index);
        const TSNode candidate = deepestClassAt(child, byteOffset);
        if (!ts_node_is_null(candidate))
        {
            best = candidate;
        }
    }
    return best;
}

int skipQuoted(const QString& text, int index)
{
    const QChar quote = text.at(index);
    ++index;
    while (index < text.size())
    {
        const QChar ch = text.at(index);
        if (ch == QLatin1Char { '\\' })
        {
            index += 2;
            continue;
        }
        if (ch == quote)
        {
            return index + 1;
        }
        if (ch == QLatin1Char { '\n' } && quote != QLatin1Char { '`' })
        {
            return index;
        }
        ++index;
    }
    return index;
}

int skipCommentOrString(const QString& text, int index)
{
    if (index + 1 < text.size() && text.at(index) == QLatin1Char { '/' } && text.at(index + 1) == QLatin1Char { '/' })
    {
        while (index < text.size() && text.at(index) != QLatin1Char { '\n' })
        {
            ++index;
        }
        return index;
    }
    if (index + 1 < text.size() && text.at(index) == QLatin1Char { '/' } && text.at(index + 1) == QLatin1Char { '*' })
    {
        const int end = text.indexOf(QStringLiteral("*/"), index + 2);
        return end < 0 ? text.size() : end + 2;
    }
    if (text.at(index) == QLatin1Char { '"' } || text.at(index) == QLatin1Char { '\'' })
    {
        return skipQuoted(text, index);
    }
    return index;
}

bool isWordStart(QChar ch)
{
    return ch.isLetter() || ch == QLatin1Char { '_' };
}

bool isWordPart(QChar ch)
{
    return ch.isLetterOrNumber() || ch == QLatin1Char { '_' };
}

SuCppOutlineAccess defaultAccess(const QString& text, int classStart, int classKind)
{
    // clangd reports a struct as SymbolKind::Class, so the declaration keyword is the only
    // reliable source for the implicit access. Look at the last class/struct/union word at or
    // before the declaration start.
    const int from = qMax(0, classStart - 256);
    int index = from;
    QString lastKeyword;
    while (index < text.size() && index <= classStart + 16)
    {
        if (!isWordStart(text.at(index)))
        {
            ++index;
            continue;
        }
        const int start = index;
        while (index < text.size() && isWordPart(text.at(index)))
        {
            ++index;
        }
        const QString word = text.mid(start, index - start);
        if (word == QLatin1String { "class" } || word == QLatin1String { "struct" } ||
            word == QLatin1String { "union" })
        {
            lastKeyword = word;
        }
    }

    if (lastKeyword == QLatin1String { "class" })
    {
        return SuCppOutlineAccess::Private;
    }
    if (lastKeyword == QLatin1String { "struct" } || lastKeyword == QLatin1String { "union" })
    {
        return SuCppOutlineAccess::Public;
    }
    return classKind == 5 ? SuCppOutlineAccess::Private : SuCppOutlineAccess::Public;
}

int findBodyStart(const QString& text, int from)
{
    int index = qMax(0, from);
    while (index < text.size())
    {
        const int skipped = skipCommentOrString(text, index);
        if (skipped != index)
        {
            index = skipped;
            continue;
        }
        if (text.at(index) == QLatin1Char { '{' })
        {
            return index;
        }
        ++index;
    }
    return -1;
}

SuCppOutlineAccess scanBody(const QString& text, int bodyStart, int position, SuCppOutlineAccess access)
{
    int depth = 1;
    int index = bodyStart + 1;
    while (index < text.size() && index < position)
    {
        const int skipped = skipCommentOrString(text, index);
        if (skipped != index)
        {
            index = skipped;
            continue;
        }

        const QChar ch = text.at(index);
        if (ch == QLatin1Char { '{' })
        {
            ++depth;
            ++index;
            continue;
        }
        if (ch == QLatin1Char { '}' })
        {
            --depth;
            if (depth == 0)
            {
                return access;
            }
            ++index;
            continue;
        }
        if (ch == QLatin1Char { '#' })
        {
            while (index < text.size() && text.at(index) != QLatin1Char { '\n' })
            {
                ++index;
            }
            continue;
        }
        if (depth == 1 && isWordStart(ch))
        {
            const int start = index;
            while (index < text.size() && isWordPart(text.at(index)))
            {
                ++index;
            }
            const QString word = text.mid(start, index - start);
            if (word != QLatin1String { "public" } && word != QLatin1String { "protected" } &&
                word != QLatin1String { "private" })
            {
                continue;
            }

            int colon = index;
            while (colon < text.size() && text.at(colon).isSpace())
            {
                ++colon;
            }
            if (colon < text.size() && text.at(colon) == QLatin1Char { ':' })
            {
                access = word == QLatin1String { "public" }    ? SuCppOutlineAccess::Public :
                         word == QLatin1String { "protected" } ? SuCppOutlineAccess::Protected :
                                                                 SuCppOutlineAccess::Private;
                index = colon + 1;
            }
            continue;
        }
        ++index;
    }
    return access;
}

int skipBalanced(const QString& text, int index, QChar open, QChar close)
{
    int depth = 0;
    while (index < text.size())
    {
        const int skipped = skipCommentOrString(text, index);
        if (skipped != index)
        {
            index = skipped;
            continue;
        }

        const QChar ch = text.at(index);
        if (ch == open)
        {
            ++depth;
        }
        else if (ch == close)
        {
            --depth;
            if (depth <= 0)
            {
                return index + 1;
            }
        }
        ++index;
    }
    return text.size();
}

bool isClassKeyword(const QString& word)
{
    return word == QLatin1String { "class" } || word == QLatin1String { "struct" } || word == QLatin1String { "union" };
}

bool isClassNameNoise(const QString& word)
{
    return word == QLatin1String { "final" } || word == QLatin1String { "sealed" } ||
           word == QLatin1String { "alignas" } || word == QLatin1String { "__attribute__" } ||
           word == QLatin1String { "__declspec" } || word == QLatin1String { "export" };
}

void collectClasses(const QString& text, QList<SuCppOutlineClass>* classes)
{
    QString previousWord;
    int index = 0;
    while (index < text.size())
    {
        const int skipped = skipCommentOrString(text, index);
        if (skipped != index)
        {
            index = skipped;
            continue;
        }
        if (text.at(index) == QLatin1Char { '#' })
        {
            while (index < text.size() && text.at(index) != QLatin1Char { '\n' })
            {
                ++index;
            }
            continue;
        }
        if (!isWordStart(text.at(index)))
        {
            ++index;
            continue;
        }

        const int wordStart = index;
        while (index < text.size() && isWordPart(text.at(index)))
        {
            ++index;
        }
        const QString word = text.mid(wordStart, index - wordStart);
        if (!isClassKeyword(word) || previousWord == QLatin1String { "enum" })
        {
            previousWord = word;
            continue;
        }

        int cursor = index;
        QString name;
        int bodyStart = -1;
        bool terminated = false;
        bool templateArguments = false;
        while (cursor < text.size())
        {
            const int innerSkipped = skipCommentOrString(text, cursor);
            if (innerSkipped != cursor)
            {
                cursor = innerSkipped;
                continue;
            }
            const QChar ch = text.at(cursor);
            if (ch.isSpace())
            {
                ++cursor;
                continue;
            }
            if (ch == QLatin1Char { '{' })
            {
                bodyStart = cursor;
                break;
            }
            if (ch == QLatin1Char { ';' })
            {
                terminated = true;
                break;
            }
            if (ch == QLatin1Char { ':' })
            {
                bodyStart = findBodyStart(text, cursor);
                break;
            }
            if (ch == QLatin1Char { '<' })
            {
                templateArguments = true;
                cursor = skipBalanced(text, cursor, QLatin1Char { '<' }, QLatin1Char { '>' });
                continue;
            }
            if (ch == QLatin1Char { '>' })
            {
                // `template <class T>`: the class keyword is a template parameter, not a
                // declaration. A specialization (`class Foo<T>`) already consumed its '<'.
                if (!templateArguments)
                {
                    terminated = true;
                }
                break;
            }
            if (ch == QLatin1Char { '[' })
            {
                cursor = skipBalanced(text, cursor, QLatin1Char { '[' }, QLatin1Char { ']' });
                continue;
            }
            if (ch == QLatin1Char { '(' })
            {
                cursor = skipBalanced(text, cursor, QLatin1Char { '(' }, QLatin1Char { ')' });
                continue;
            }
            if (isWordStart(ch))
            {
                const int start = cursor;
                while (cursor < text.size() && isWordPart(text.at(cursor)))
                {
                    ++cursor;
                }
                const QString token = text.mid(start, cursor - start);
                if (!isClassNameNoise(token))
                {
                    name = token;
                }
                continue;
            }
            ++cursor;
        }

        if (!terminated && bodyStart < 0 && !name.isEmpty())
        {
            bodyStart = findBodyStart(text, cursor);
        }
        if (bodyStart >= 0 && !name.isEmpty())
        {
            SuCppOutlineClass info;
            info.name = name;
            info.start = wordStart;
            info.kind = word == QLatin1String { "class" } ? 5 : 23;
            classes->append(info);
            index = bodyStart + 1;
            previousWord.clear();
            continue;
        }

        index = qMax(index, cursor);
        previousWord = word;
    }
}

void collectMacros(TSNode node, const QByteArray& source, const SuSyntaxTree* tree, QList<SuCppOutlineMacro>* macros)
{
    if (ts_node_is_null(node))
    {
        return;
    }

    const char* type = ts_node_type(node);
    if (type && (qstrcmp(type, "preproc_def") == 0 || qstrcmp(type, "preproc_function_def") == 0))
    {
        const TSNode name = ts_node_child_by_field_name(node, "name", 4);
        if (!ts_node_is_null(name))
        {
            SuCppOutlineMacro macro;
            macro.name =
                QString::fromUtf8(source.mid(static_cast<int>(ts_node_start_byte(name)),
                                             static_cast<int>(ts_node_end_byte(name) - ts_node_start_byte(name))));
            macro.position = tree->utf16PositionFromByte(ts_node_start_byte(name));
            macro.highlightEnd = tree->utf16PositionFromByte(ts_node_end_byte(name));
            macro.rangeStart = tree->utf16PositionFromByte(ts_node_start_byte(node));
            macro.rangeEnd = tree->utf16PositionFromByte(ts_node_end_byte(node));
            if (!macro.name.isEmpty())
            {
                macros->append(macro);
            }
        }
    }

    const uint32_t count = ts_node_child_count(node);
    for (uint32_t index = 0; index < count; ++index)
    {
        collectMacros(ts_node_child(node, index), source, tree, macros);
    }
}
} // namespace

SuCppOutlineMetadata::SuCppOutlineMetadata(const QString& text) :
    mOwned { std::make_unique<SuSyntaxTree>(suCppTreeSitterLanguage().language()) }, mTree { mOwned.get() }
{
    mText = text;
    mSource = text.toUtf8();
    if (!mTree->isAvailable() || !mOwned->reset(text) || !mTree->tree())
    {
        return;
    }
    collect();
}

SuCppOutlineMetadata::SuCppOutlineMetadata(const SuSyntaxTree* tree, const QString& text) :
    mTree { tree }
{
    mText = text;
    mSource = text.toUtf8();
    if (!isAvailable())
    {
        return;
    }
    collect();
}

SuCppOutlineMetadata::~SuCppOutlineMetadata() = default;

void SuCppOutlineMetadata::collect()
{
    collectClasses(mText, &mClasses);
    collectMacros(ts_tree_root_node(mTree->tree()), mSource, mTree, &mMacros);
}

bool SuCppOutlineMetadata::isAvailable() const
{
    return mTree && mTree->isAvailable() && mTree->tree();
}

const QString& SuCppOutlineMetadata::text() const
{
    return mText;
}

SuCppOutlineAccess SuCppOutlineMetadata::accessAt(int utf16Position) const
{
    if (!isAvailable())
    {
        return SuCppOutlineAccess::Unknown;
    }

    const uint32_t byteOffset = mTree->byteOffsetFromUtf16(utf16Position);
    const TSNode container = deepestClassAt(ts_tree_root_node(mTree->tree()), byteOffset);
    if (ts_node_is_null(container))
    {
        return SuCppOutlineAccess::Unknown;
    }

    const TSNode list = accessListChild(container);
    if (!ts_node_is_null(list))
    {
        SuCppOutlineAccess access = SuCppOutlineAccess::Unknown;
        const uint32_t count = ts_node_named_child_count(list);
        for (uint32_t index = 0; index < count; ++index)
        {
            const TSNode child = ts_node_named_child(list, index);
            if (qstrcmp(ts_node_type(child), "access_specifier") != 0)
            {
                continue;
            }
            if (ts_node_start_byte(child) > byteOffset)
            {
                break;
            }
            access = accessFromSpecifier(child, mSource);
        }
        if (access != SuCppOutlineAccess::Unknown)
        {
            return access;
        }
    }

    return qstrcmp(ts_node_type(container), "class_specifier") == 0 ? SuCppOutlineAccess::Private :
                                                                      SuCppOutlineAccess::Public;
}

SuCppOutlineAccess SuCppOutlineMetadata::accessAt(int utf16Position, int classStart, int classKind) const
{
    if (utf16Position < 0 || classStart < 0 || utf16Position < classStart)
    {
        return SuCppOutlineAccess::Unknown;
    }

    const int bodyStart = findBodyStart(mText, classStart);
    if (bodyStart < 0 || utf16Position <= bodyStart)
    {
        return classKind == 5 || classKind == 11 || classKind == 23 ? defaultAccess(mText, classStart, classKind) :
                                                                      SuCppOutlineAccess::Unknown;
    }

    return scanBody(mText, bodyStart, utf16Position, defaultAccess(mText, classStart, classKind));
}

const QList<SuCppOutlineClass>& SuCppOutlineMetadata::classes() const
{
    return mClasses;
}

SuCppOutlineAccess SuCppOutlineMetadata::accessForMember(const SuCppOutlineClass& classInfo,
                                                         const QString& memberName) const
{
    if (classInfo.start < 0 || memberName.isEmpty())
    {
        return SuCppOutlineAccess::Unknown;
    }

    const int bodyStart = findBodyStart(mText, classInfo.start);
    if (bodyStart < 0)
    {
        return SuCppOutlineAccess::Unknown;
    }

    const QString lookup = memberName.startsWith(QLatin1Char { '~' }) ? memberName.mid(1) : memberName;
    SuCppOutlineAccess access = defaultAccess(mText, classInfo.start, classInfo.kind);
    int depth = 1;
    int index = bodyStart + 1;
    while (index < mText.size())
    {
        const int skipped = skipCommentOrString(mText, index);
        if (skipped != index)
        {
            index = skipped;
            continue;
        }

        const QChar ch = mText.at(index);
        if (ch == QLatin1Char { '{' })
        {
            ++depth;
            ++index;
            continue;
        }
        if (ch == QLatin1Char { '}' })
        {
            --depth;
            if (depth == 0)
            {
                return SuCppOutlineAccess::Unknown;
            }
            ++index;
            continue;
        }
        if (ch == QLatin1Char { '#' })
        {
            while (index < mText.size() && mText.at(index) != QLatin1Char { '\n' })
            {
                ++index;
            }
            continue;
        }
        if (depth != 1 || !isWordStart(ch))
        {
            ++index;
            continue;
        }

        const int start = index;
        while (index < mText.size() && isWordPart(mText.at(index)))
        {
            ++index;
        }
        const QString word = mText.mid(start, index - start);
        if (word == lookup)
        {
            return access;
        }
        if (word == QLatin1String { "public" } || word == QLatin1String { "protected" } ||
            word == QLatin1String { "private" })
        {
            int colon = index;
            while (colon < mText.size() && mText.at(colon).isSpace())
            {
                ++colon;
            }
            if (colon < mText.size() && mText.at(colon) == QLatin1Char { ':' })
            {
                access = word == QLatin1String { "public" }    ? SuCppOutlineAccess::Public :
                         word == QLatin1String { "protected" } ? SuCppOutlineAccess::Protected :
                                                                 SuCppOutlineAccess::Private;
                index = colon + 1;
            }
        }
    }

    return SuCppOutlineAccess::Unknown;
}

const QList<SuCppOutlineMacro>& SuCppOutlineMetadata::macros() const
{
    return mMacros;
}

QString SuCppOutlineMetadata::fingerprint() const
{
    QString result;
    for (const SuCppOutlineMacro& macro : mMacros)
    {
        result += macro.name;
        result += QLatin1Char(':');
        result += QString::number(macro.position);
        result += QLatin1Char(':');
        result += QString::number(macro.highlightEnd);
        result += QLatin1Char(':');
        result += QString::number(macro.rangeEnd);
        result += QLatin1Char('|');
    }
    return result;
}

QT_END_NAMESPACE
