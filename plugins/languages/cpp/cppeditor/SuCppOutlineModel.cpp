// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLanguageIds.h"
#include "SuCppOutlineModel.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include "SuCppEditor.h"
#include "SuCppOutlineDisplay.h"
#include "SuCppOutlineFilters.h"
#include "SuCppOutlineHeaderCache.h"
#include "SuCppOutlineMetadata.h"
#include "SuCppTreeSitter.h"
#include "SuDocumentSyntax.h"
#include "SuLanguageService.h"
#include "SuServices.h"
#include "SuSyntaxTree.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QIcon>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>

#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int RefreshDelayMs = 250;

bool isAccessControlledKind(int kind)
{
    switch (kind)
    {
    case 6:  // Method
    case 7:  // Property
    case 8:  // Field
    case 9:  // Constructor
    case 12: // Function (some servers report class methods as Function)
    case 13: // Variable
    case 14: // Constant
    case 25: // Operator
        return true;
    default:
        return false;
    }
}

QStringList includeNames(const QString& text)
{
    QStringList names;
    const QStringList lines = text.split(QLatin1Char { '\n' });
    for (const QString& line : lines)
    {
        const QString trimmed = line.trimmed();
        if (!trimmed.startsWith(QLatin1Char { '#' }))
        {
            continue;
        }

        int index = 1;
        while (index < trimmed.size() && trimmed.at(index).isSpace())
        {
            ++index;
        }
        if (!trimmed.mid(index).startsWith(QLatin1String { "include" }))
        {
            continue;
        }
        index += 7;
        while (index < trimmed.size() && trimmed.at(index).isSpace())
        {
            ++index;
        }
        if (index >= trimmed.size())
        {
            continue;
        }

        const QChar open = trimmed.at(index);
        const QChar close = open == QLatin1Char { '<' } ? QLatin1Char { '>' } : QLatin1Char { '"' };
        if (open != QLatin1Char { '<' } && open != QLatin1Char { '"' })
        {
            continue;
        }
        const int end = trimmed.indexOf(close, index + 1);
        if (end > index + 1)
        {
            names.append(trimmed.mid(index + 1, end - index - 1));
        }
    }
    return names;
}

QString resolveInclude(const QString& fromPath, const QString& name)
{
    const QFileInfo direct { name };
    if (direct.isAbsolute() && direct.isFile())
    {
        return direct.canonicalFilePath();
    }

    QDir directory = QFileInfo { fromPath }.absoluteDir();
    for (int depth = 0; depth < 4; ++depth)
    {
        const QStringList candidates { directory.filePath(name), directory.filePath(QStringLiteral("include/") + name),
                                       directory.filePath(QStringLiteral("src/") + name) };
        for (const QString& candidate : candidates)
        {
            const QFileInfo info { candidate };
            if (info.isFile())
            {
                return info.canonicalFilePath();
            }
        }
        if (!directory.cdUp())
        {
            break;
        }
    }
    return {};
}

/// Resolves the class declaration for an out-of-line symbol such as `Widget::show()`.
/// The declaration usually lives in a directly included header; the current file is searched
/// first, then a bounded set of resolved `#include` files.
class SuCppOutlineClassIndex
{
public:
    SuCppOutlineClassIndex(const QString& sourcePath,
                           const QString& sourceText,
                           const SuCppOutlineMetadata& current,
                           SuCppOutlineHeaderCache* headers) :
        mSourcePath { sourcePath }, mSourceText { sourceText }, mCurrent { current }, mHeaders { headers }
    {
    }

    SuCppOutlineAccess accessFor(const QString& qualifiedName)
    {
        const QString key = qualifiedName;
        if (mCache.contains(key))
        {
            return mCache.value(key);
        }

        const QStringList parts = qualifiedName.split(QStringLiteral("::"));
        if (parts.size() < 2)
        {
            mCache.insert(key, SuCppOutlineAccess::Unknown);
            return SuCppOutlineAccess::Unknown;
        }
        const QString member = parts.constLast();
        const QString className = parts.at(parts.size() - 2);

        SuCppOutlineAccess access = findAccess(className, member);
        if (access == SuCppOutlineAccess::Unknown && !mLoadedIncludes)
        {
            loadIncludes();
            access = findAccess(className, member);
        }
        mCache.insert(key, access);
        return access;
    }

private:
    static SuCppOutlineAccess
    findIn(const SuCppOutlineMetadata& source, const QString& className, const QString& member)
    {
        for (const SuCppOutlineClass& info : source.classes())
        {
            if (info.name == className)
            {
                const SuCppOutlineAccess access = source.accessForMember(info, member);
                if (access != SuCppOutlineAccess::Unknown)
                {
                    return access;
                }
            }
        }
        return SuCppOutlineAccess::Unknown;
    }

    SuCppOutlineAccess findAccess(const QString& className, const QString& member) const
    {
        if (const SuCppOutlineAccess access = findIn(mCurrent, className, member);
            access != SuCppOutlineAccess::Unknown)
        {
            return access;
        }
        for (const SuCppOutlineHeaderCache::MetadataPtr& header : mHeaderMetadata)
        {
            if (const SuCppOutlineAccess access = findIn(*header, className, member);
                access != SuCppOutlineAccess::Unknown)
            {
                return access;
            }
        }
        return SuCppOutlineAccess::Unknown;
    }

    void loadIncludes()
    {
        mLoadedIncludes = true;
        if (mSourcePath.isEmpty() || !mHeaders)
        {
            return;
        }

        QStringList pending = includeNames(mSourceText);
        QSet<QString> visited { QFileInfo { mSourcePath }.canonicalFilePath() };
        for (int depth = 0; depth < 2 && !pending.isEmpty() && mHeaderMetadata.size() < 12; ++depth)
        {
            QStringList next;
            for (const QString& include : pending)
            {
                const QString path = resolveInclude(mSourcePath, include);
                if (path.isEmpty())
                {
                    continue;
                }

                // The cache is keyed by canonical path too, so two spellings of one include do
                // not parse the header twice.
                const QFileInfo info { path };
                const QString canonical = info.canonicalFilePath();
                const QString key = canonical.isEmpty() ? path : canonical;
                if (visited.contains(key))
                {
                    continue;
                }
                visited.insert(key);

                const SuCppOutlineHeaderCache::MetadataPtr metadata = mHeaders->metadataFor(key);
                if (!metadata)
                {
                    continue;
                }

                next.append(includeNames(metadata->text()));
                mHeaderMetadata.append(metadata);
                if (mHeaderMetadata.size() >= 12)
                {
                    break;
                }
            }
            pending = next;
        }
    }

    QString mSourcePath;
    QString mSourceText;
    const SuCppOutlineMetadata& mCurrent;
    SuCppOutlineHeaderCache* mHeaders { nullptr };
    QList<SuCppOutlineHeaderCache::MetadataPtr> mHeaderMetadata;
    QHash<QString, SuCppOutlineAccess> mCache;
    bool mLoadedIncludes { false };
};

QString lineText(const QTextDocument* document, int line)
{
    if (!document)
    {
        return {};
    }

    const QTextBlock block = document->findBlockByNumber(line);
    return block.isValid() ? block.text() : QString {};
}

// A document-symbol range starts at the declaration. IDEs normally let a cursor in the
// immediately preceding comment select the declaration too, so extend the hit range over a
// contiguous comment block. A blank line separates a file header from the first symbol and is
// therefore not crossed.
int leadingCommentStartLine(const QTextDocument* document, int declarationLine)
{
    int first = declarationLine;
    int line = declarationLine - 1;
    while (line >= 0)
    {
        const QString text = lineText(document, line).trimmed();
        if (text.isEmpty())
        {
            break;
        }

        if (text.startsWith(QStringLiteral("//")))
        {
            first = line;
            --line;
            continue;
        }

        const bool blockCommentLine = text.startsWith(QStringLiteral("/*")) || text.startsWith(QLatin1Char { '*' }) ||
                                      text.endsWith(QStringLiteral("*/"));
        if (!blockCommentLine)
        {
            break;
        }

        int blockStart = line;
        bool openingFound = false;
        while (blockStart >= 0)
        {
            const QString blockText = lineText(document, blockStart).trimmed();
            if (blockText.contains(QStringLiteral("/*")))
            {
                // A comment that follows code on its opening line is a trailing comment, not
                // the declaration's doc comment.
                if (!blockText.startsWith(QStringLiteral("/*")))
                {
                    return first;
                }

                first = blockStart;
                line = blockStart - 1;
                openingFound = true;
                break;
            }
            --blockStart;
        }

        if (!openingFound)
        {
            break;
        }
    }

    return first;
}
} // namespace

SuCppOutlineModel::SuCppOutlineModel(SuCppEditor* editor, QObject* parent) :
    SuLspOutlineModel { editor, QString { SuLanguageIds::Cpp }, parent }
{
}

bool SuCppOutlineModel::applySymbols(const QList<SuDocumentSymbol>& symbols)
{
    const QString sourceText = editor() ? editor()->text() : QString {};

    // The current document already has a tree in its syntax session; borrow it instead of parsing
    // the text a second time. A session that is unavailable or behind the buffer falls back to a
    // local parse, which is what happened before the session existed.
    const SuSyntaxTree* sharedTree = nullptr;
    if (auto* syntax = editor() ? editor()->documentSyntax() : nullptr; syntax && syntax->isAvailable())
    {
        const SuSyntaxTree* tree = syntax->tree();
        if (tree && tree->tree() && tree->text() == sourceText)
        {
            sharedTree = tree;
        }
    }

    std::unique_ptr<SuSyntaxTree> fallbackTree;
    if (!sharedTree)
    {
        fallbackTree = std::make_unique<SuSyntaxTree>(suCppTreeSitterLanguage().language());
        fallbackTree->reset(sourceText);
        sharedTree = fallbackTree.get();
    }

    const SuCppOutlineMetadata metadata { sharedTree, sourceText };
    SuCppOutlineClassIndex classIndex { path(), sourceText, metadata, &mHeaderCache };
    const OutOfLineAccessResolver outOfLineAccess = [&classIndex](const QString& name)
    {
        return classIndex.accessFor(name);
    };
    populate(symbols, metadata, outOfLineAccess);
    return true;
}

QString SuCppOutlineModel::fingerprintFor(const QList<SuDocumentSymbol>& symbols) const
{
    const QString sourceText = editor() ? editor()->text() : QString {};

    const SuSyntaxTree* sharedTree = nullptr;
    if (auto* syntax = editor() ? editor()->documentSyntax() : nullptr; syntax && syntax->isAvailable())
    {
        const SuSyntaxTree* tree = syntax->tree();
        if (tree && tree->tree() && tree->text() == sourceText)
        {
            sharedTree = tree;
        }
    }

    std::unique_ptr<SuSyntaxTree> fallbackTree;
    if (!sharedTree)
    {
        fallbackTree = std::make_unique<SuSyntaxTree>(suCppTreeSitterLanguage().language());
        fallbackTree->reset(sourceText);
        sharedTree = fallbackTree.get();
    }

    const SuCppOutlineMetadata metadata { sharedTree, sourceText };
    SuCppOutlineClassIndex classIndex { path(), sourceText, metadata, &mHeaderCache };
    const OutOfLineAccessResolver outOfLineAccess = [&classIndex](const QString& name)
    {
        return classIndex.accessFor(name);
    };
    return fingerprint(symbols, metadata, outOfLineAccess);
}

void SuCppOutlineModel::populate(const QList<SuDocumentSymbol>& symbols,
                                 const SuCppOutlineMetadata& metadata,
                                 const OutOfLineAccessResolver& outOfLineAccess)
{
    clearRows();
    for (const SuDocumentSymbol& symbol : symbols)
    {
        addSymbol(QModelIndex {}, symbol, metadata, nullptr, outOfLineAccess);
    }
    addMacroRows(metadata);

}

QModelIndex SuCppOutlineModel::addSymbol(const QModelIndex& parent,
                                         const SuDocumentSymbol& symbol,
                                         const SuCppOutlineMetadata& metadata,
                                         const SuDocumentSymbol* classScope,
                                         const OutOfLineAccessResolver& outOfLineAccess)
{
    const SuOutlineFilterItem* filter = SuCppOutlineFilters::itemForKind(symbol.kind);

    SuOutlineEntry entry;
    entry.name = symbol.name.isEmpty() ? tr("(anonymous)") : symbol.name;
    entry.display = SuCppOutlineDisplay::text(symbol.kind, entry.name, symbol.detail);
    entry.detail = symbol.detail;
    if (filter)
    {
        entry.icon = filter->icon;
        entry.filterKey = filter->settingKey;
    }

    if (editor())
    {
        entry.position =
            editor()->positionAt(symbol.selectionRange.start.line + 1, symbol.selectionRange.start.character + 1);
        entry.highlightEnd =
            editor()->positionAt(symbol.selectionRange.end.line + 1, symbol.selectionRange.end.character + 1);

        const int hitLine = leadingCommentStartLine(editor()->document(), symbol.range.start.line);
        const int hitCharacter = hitLine == symbol.range.start.line ? symbol.range.start.character : 0;
        entry.rangeStart = editor()->positionAt(hitLine + 1, hitCharacter + 1);
        entry.rangeEnd = editor()->positionAt(symbol.range.end.line + 1, symbol.range.end.character + 1);
    }

    // Access control is meaningful for members (methods, fields, nested values), not for
    // namespace-level declarations. In-class children know their class node; an out-of-line
    // definition (`Widget::show`) is resolved through the class index.
    SuCppOutlineAccess access = SuCppOutlineAccess::Unknown;
    if (isAccessControlledKind(symbol.kind))
    {
        if (classScope && editor())
        {
            const int classStart =
                editor()->positionAt(classScope->range.start.line + 1, classScope->range.start.character + 1);
            access = entry.position >= 0 ? metadata.accessAt(entry.position, classStart, classScope->kind) :
                                           SuCppOutlineAccess::Unknown;
        }
        else if (symbol.name.contains(QStringLiteral("::")))
        {
            access = outOfLineAccess(symbol.name);
        }
    }
    switch (access)
    {
    case SuCppOutlineAccess::Private:
        entry.filterKeys.append(SuCppOutlineFilters::PrivateMembersKey);
        break;
    case SuCppOutlineAccess::Protected:
        entry.filterKeys.append(SuCppOutlineFilters::ProtectedMembersKey);
        break;
    default:
        break;
    }

    const QModelIndex index = addEntry(entry, parent);
    const SuDocumentSymbol* childScope = symbol.kind == 5 || symbol.kind == 11 || symbol.kind == 23 ? &symbol : nullptr;
    for (const SuDocumentSymbol& child : symbol.children)
    {
        addSymbol(index, child, metadata, childScope, outOfLineAccess);
    }

    return index;
}

void SuCppOutlineModel::addMacroRows(const SuCppOutlineMetadata& metadata)
{
    for (const SuCppOutlineMacro& macro : metadata.macros())
    {
        SuOutlineEntry entry;
        entry.name = macro.name;
        entry.display = QStringLiteral("#define %1").arg(macro.name);
        if (editor() && editor()->document())
        {
            const QTextBlock block = editor()->document()->findBlock(macro.position);
            entry.detail = block.isValid() ? block.text().trimmed() : QString {};
        }
        entry.icon = SuIcons::icon(SuIconNames::SymbolMisc);
        entry.filterKey = SuCppOutlineFilters::MacrosKey;
        entry.position = macro.position;
        entry.rangeStart = macro.rangeStart;
        entry.rangeEnd = macro.rangeEnd;
        entry.highlightEnd = macro.highlightEnd;
        addEntry(entry);
    }
}

QString SuCppOutlineModel::fingerprint(const QList<SuDocumentSymbol>& symbols,
                                       const SuCppOutlineMetadata& metadata,
                                       const OutOfLineAccessResolver& outOfLineAccess) const
{
    QString result;
    const std::function<void(const QList<SuDocumentSymbol>&, const SuDocumentSymbol*)> append =
        [&](const QList<SuDocumentSymbol>& list, const SuDocumentSymbol* classScope)
    {
        for (const SuDocumentSymbol& symbol : list)
        {
            result += QString::number(symbol.kind);
            result += QLatin1Char(':');
            result += symbol.name;
            result += QLatin1Char('|');
            result += QString::number(symbol.range.start.line);
            result += QLatin1Char(',');
            result += QString::number(symbol.range.start.character);
            result += QLatin1Char(',');
            result += QString::number(symbol.range.end.line);
            result += QLatin1Char(',');
            result += QString::number(symbol.range.end.character);
            result += QLatin1Char('|');
            result += QString::number(symbol.selectionRange.start.line);
            result += QLatin1Char(',');
            result += QString::number(symbol.selectionRange.start.character);
            SuCppOutlineAccess access = SuCppOutlineAccess::Unknown;
            if (isAccessControlledKind(symbol.kind))
            {
                if (classScope && editor())
                {
                    const int position = editor()->positionAt(symbol.selectionRange.start.line + 1,
                                                             symbol.selectionRange.start.character + 1);
                    const int classStart =
                        editor()->positionAt(classScope->range.start.line + 1, classScope->range.start.character + 1);
                    access = metadata.accessAt(position, classStart, classScope->kind);
                }
                else if (symbol.name.contains(QStringLiteral("::")))
                {
                    access = outOfLineAccess(symbol.name);
                }
            }
            result += QLatin1Char('@');
            result += QString::number(static_cast<int>(access));
            result += QLatin1Char('{');
            append(symbol.children, symbol.kind == 5 || symbol.kind == 11 || symbol.kind == 23 ? &symbol : nullptr);
            result += QLatin1Char('}');
        }
    };

    append(symbols, nullptr);
    result += QLatin1String { "M:" };
    result += metadata.fingerprint();
    return result;
}

QT_END_NAMESPACE
