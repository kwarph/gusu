// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppTreeSitter.h"

#include <QFile>
#include <QPair>
#include <QVector>

#include <cctype>

extern "C" const TSLanguage* tree_sitter_cpp(void);

QT_BEGIN_NAMESPACE

namespace
{
using ByteRange = QPair<quint32, quint32>;

bool isWordByte(unsigned char byte)
{
    return std::isalnum(byte) != 0 || byte == '_';
}

bool hasWordBoundaries(const QByteArray& source, int position, int length)
{
    const bool before = position == 0 || !isWordByte(static_cast<unsigned char>(source.at(position - 1)));
    const bool after =
        position + length >= source.size() || !isWordByte(static_cast<unsigned char>(source.at(position + length)));
    return before && after;
}

QByteArray spaces(int length)
{
    return QByteArray(length, ' ');
}

void replaceToken(QByteArray& source, const char* token, const QByteArray& replacement, QVector<ByteRange>& ranges)
{
    const QByteArray needle { token };
    for (int position = source.indexOf(needle); position >= 0;
         position = source.indexOf(needle, position + needle.size()))
    {
        if (!hasWordBoundaries(source, position, needle.size()))
        {
            continue;
        }

        ranges.append({ static_cast<quint32>(position), static_cast<quint32>(position + needle.size()) });
        source.replace(position, needle.size(), replacement);
    }
}

/**
 * Neutralizes Qt's module export macros (Q_CORE_EXPORT, Q_GUI_EXPORT, ...). The grammar treats
 * an unknown macro between `class` and the class name as a function declarator, which turns
 * `class Q_CORE_EXPORT QString { friend class ::tst_QString; }` into a function definition and
 * mis-parses every declaration in its body. Replacing the macro with spaces keeps byte offsets
 * stable and lets the class/friend nodes parse normally; the original token is still painted as
 * a macro through @p ranges.
 */
void replaceExportMacros(QByteArray& source, QVector<ByteRange>& ranges)
{
    int position = 0;
    while (position < source.size())
    {
        if (source.at(position) != 'Q' ||
            (position > 0 && isWordByte(static_cast<unsigned char>(source.at(position - 1)))))
        {
            ++position;
            continue;
        }

        int end = position + 1;
        while (end < source.size() && isWordByte(static_cast<unsigned char>(source.at(end))))
        {
            ++end;
        }

        const QByteArray token = source.mid(position, end - position);
        if (token.startsWith("Q_") && token.endsWith("_EXPORT") && token.size() > 9)
        {
            ranges.append({ static_cast<quint32>(position), static_cast<quint32>(end) });
            source.replace(position, token.size(), spaces(token.size()));
        }
        position = end;
    }
}

void recordMacroLikeIdentifiers(QByteArray& source, QVector<ByteRange>& ranges)
{
    int position = 0;
    while (position < source.size())
    {
        const unsigned char byte = static_cast<unsigned char>(source.at(position));
        if (byte < 'A' || byte > 'Z')
        {
            ++position;
            continue;
        }

        int end = position + 1;
        while (end < source.size())
        {
            const unsigned char part = static_cast<unsigned char>(source.at(end));
            if ((part >= 'A' && part <= 'Z') || (part >= '0' && part <= '9') || part == '_')
            {
                ++end;
                continue;
            }
            break;
        }

        // A single-letter template parameter such as T or A is an identifier, not a macro.
        if (end - position >= 2 && hasWordBoundaries(source, position, end - position))
        {
            ranges.append({ static_cast<quint32>(position), static_cast<quint32>(end) });
        }
        position = end;
    }
}

void replaceAccessSection(QByteArray& source, const char* text, int macroStart, QVector<ByteRange>& ranges)
{
    const QByteArray needle { text };
    for (int position = source.indexOf(needle); position >= 0;
         position = source.indexOf(needle, position + needle.size()))
    {
        if (!hasWordBoundaries(source, position, needle.size()))
        {
            continue;
        }

        if (macroStart <= 0 || needle.at(macroStart - 1) != ' ')
        {
            continue;
        }

        QByteArray replacement = needle.left(macroStart - 1);
        replacement.append(':');
        replacement.append(spaces(needle.size() - replacement.size()));
        ranges.append({ static_cast<quint32>(position + macroStart), static_cast<quint32>(position + needle.size()) });
        source.replace(position, needle.size(), replacement);
    }
}

void normalizeSlots(QByteArray& source, QVector<ByteRange>& ranges)
{
    const QByteArray needle { "slots:" };
    for (int position = source.indexOf(needle); position >= 0;
         position = source.indexOf(needle, position + needle.size()))
    {
        if (!hasWordBoundaries(source, position, needle.size()))
        {
            continue;
        }

        const int next = position + needle.size();
        if (next >= source.size() || !std::isspace(static_cast<unsigned char>(source.at(next))))
        {
            continue;
        }

        // public: plus the following whitespace keeps the byte count identical.
        QByteArray replacement { "public:" };
        replacement.append(source.at(next));
        ranges.append({ static_cast<quint32>(position), static_cast<quint32>(next) });
        source.replace(position, replacement.size(), replacement);
    }
}

QByteArray queryText(const QString& resource)
{
    QFile file { resource };
    if (!file.open(QIODevice::ReadOnly))
    {
        // The session reports the missing query when a consumer asks for it; parsing itself
        // still works, which is what the Outline metadata needs.
        return {};
    }
    return file.readAll();
}
} // namespace

const SuTreeSitterLanguage& suCppTreeSitterLanguage()
{
    static const SuTreeSitterLanguage language = []
    {
        SuTreeSitterLanguage cpp;
        cpp.id = QStringLiteral("cpp");
        cpp.grammarFn = &tree_sitter_cpp;
        cpp.sourceNormalizer = &suCppSourceNormalizer;
        cpp.lineCommentPrefix = QStringLiteral("//");
        cpp.foldFallback = SuTreeSitterLanguage::FoldFallback::Braces;
        cpp.foldPreprocessor = true;
        cpp.queries.insert(QStringLiteral("highlights"),
                           queryText(QStringLiteral(":/gusu/treesitter/cpp/highlights.scm")));
        cpp.queries.insert(QStringLiteral("folds"), queryText(QStringLiteral(":/gusu/treesitter/cpp/folds.scm")));
        // The default capture vocabulary covers the tree-sitter names; C++ only needs the spots
        // where the editor role differs from the capture's lexical meaning.
        cpp.captureRoles.insert(QStringLiteral("variable.builtin"), SuHighlightRole::Builtin);
        cpp.captureRoles.insert(QStringLiteral("type.builtin"), SuHighlightRole::Builtin);
        cpp.captureRoles.insert(QStringLiteral("function.macro"), SuHighlightRole::Macro);
        cpp.captureRoles.insert(QStringLiteral("keyword.operator"), SuHighlightRole::Operator);
        // The C++ highlighter refines qualified names and error-recovered keywords by text.
        cpp.refineCaptureRoles = true;
        return cpp;
    }();
    return language;
}

QVector<QPair<quint32, quint32>> suCppSourceNormalizer(QByteArray& source)
{
    QVector<QPair<quint32, quint32>> ranges;

    replaceToken(source, "GUSU_EXPORT", spaces(11), ranges);
    replaceToken(source, "Q_OBJECT", spaces(8), ranges);
    replaceToken(source, "Q_GADGET", spaces(8), ranges);
    replaceToken(source, "Q_NAMESPACE", spaces(11), ranges);
    replaceToken(source, "Q_NAMESPACE_EXPORT", spaces(18), ranges);
    replaceToken(source, "QT_BEGIN_NAMESPACE", spaces(18), ranges);
    replaceToken(source, "QT_END_NAMESPACE", spaces(16), ranges);
    // An access section keeps its access keyword; only signals:/slots: becomes a macro.
    replaceAccessSection(source, "protected Q_SIGNALS:", 10, ranges);
    replaceAccessSection(source, "private Q_SIGNALS:", 8, ranges);
    replaceAccessSection(source, "public Q_SIGNALS:", 7, ranges);
    replaceAccessSection(source, "protected Q_SLOTS:", 10, ranges);
    replaceAccessSection(source, "private Q_SLOTS:", 8, ranges);
    replaceAccessSection(source, "public Q_SLOTS:", 7, ranges);
    replaceAccessSection(source, "protected signals:", 10, ranges);
    replaceAccessSection(source, "private signals:", 8, ranges);
    replaceAccessSection(source, "public signals:", 7, ranges);
    replaceAccessSection(source, "protected slots:", 10, ranges);
    replaceAccessSection(source, "private slots:", 8, ranges);
    replaceAccessSection(source, "public slots:", 7, ranges);
    replaceToken(source, "Q_SIGNALS:", QByteArrayLiteral("public:   "), ranges);
    replaceToken(source, "Q_SLOTS:", QByteArrayLiteral("public: "), ranges);
    replaceToken(source, "signals:", QByteArrayLiteral("public: "), ranges);
    replaceToken(source, "Q_SIGNAL", spaces(8), ranges);
    replaceToken(source, "Q_SLOT", spaces(6), ranges);
    replaceToken(source, "Q_INVOKABLE", spaces(11), ranges);
    replaceToken(source, "Q_REQUIRED_RESULT", spaces(17), ranges);
    replaceToken(source, "Q_DECL_OVERRIDE", spaces(15), ranges);
    replaceToken(source, "Q_DECL_FINAL", spaces(12), ranges);
    replaceToken(source, "Q_DECL_EXPORT", spaces(13), ranges);
    replaceToken(source, "Q_DECL_IMPORT", spaces(13), ranges);
    replaceExportMacros(source, ranges);
    replaceToken(source, "Q_EMIT", spaces(6), ranges);
    replaceToken(source, "emit", spaces(4), ranges);
    normalizeSlots(source, ranges);

    // Tokens the grammar leaves as plain identifiers (MAX_SIZE, Q_UNUSED, ...) still read as
    // macros, matching the lexical fallback. Comments and strings win through the highlighter's
    // role priority, so a macro name written in prose or a literal is not recolored.
    recordMacroLikeIdentifiers(source, ranges);
    return ranges;
}

QT_END_NAMESPACE
