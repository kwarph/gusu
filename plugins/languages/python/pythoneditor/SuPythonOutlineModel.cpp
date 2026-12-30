// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonOutlineModel.h"

#include "SuDocument.h"
#include "SuDocumentSyntax.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuLanguageIds.h"
#include "SuPythonEditor.h"
#include "SuTextEditor.h"
#include "SuSyntaxTree.h"

#include <QTextDocument>
#include <QTimer>

#include <functional>

#include <tree_sitter/api.h>

QT_BEGIN_NAMESPACE

namespace
{
constexpr int RefreshDelayMs = 300;

QString nodeType(const TSNode node)
{
    return QString::fromLatin1(ts_node_type(node));
}

bool isNull(const TSNode node)
{
    return ts_node_is_null(node);
}

QIcon iconForSymbol(int kind)
{
    // LSP SymbolKind values.
    switch (kind)
    {
    case 2: // Module
    case 3: // Namespace
        return SuIcons::icon(SuIconNames::SymbolNamespace);
    case 5: // Class
        return SuIcons::icon(SuIconNames::SymbolClass);
    case 6:  // Method
    case 9:  // Constructor
    case 12: // Function
        return SuIcons::icon(SuIconNames::SymbolMethod);
    case 7: // Property
    case 8: // Field
        return SuIcons::icon(SuIconNames::SymbolField);
    case 13: // Variable
        return SuIcons::icon(SuIconNames::SymbolVariable);
    case 14: // Constant
        return SuIcons::icon(SuIconNames::SymbolConstant);
    default:
        return SuIcons::icon(SuIconNames::SymbolMisc);
    }
}
} // namespace

SuPythonOutlineModel::SuPythonOutlineModel(SuTextEditor* editor, QObject* parent) :
    SuLspOutlineModel { editor, QString { SuLanguageIds::Python }, parent }
{
    mRefreshTimer = new QTimer { this };
    mRefreshTimer->setSingleShot(true);
    mRefreshTimer->setInterval(RefreshDelayMs);
    connect(mRefreshTimer, &QTimer::timeout, this, &SuPythonOutlineModel::rebuildSyntax);
}

void SuPythonOutlineModel::refresh()
{
    if (!usesSemanticSymbols())
    {
        rebuildSyntax();
    }
    SuLspOutlineModel::refresh();
}

void SuPythonOutlineModel::documentChanged()
{
    if (isActive() && !usesSemanticSymbols())
    {
        mRefreshTimer->start();
    }
}

void SuPythonOutlineModel::clearSymbols()
{
    clearRows();
    if (isActive())
    {
        rebuildSyntax();
    }
}

bool SuPythonOutlineModel::keepsRowsOnFailure() const
{
    return true;
}

bool SuPythonOutlineModel::applySymbols(const QList<SuDocumentSymbol>& symbols)
{
    mRefreshTimer->stop();
    if (symbols.isEmpty())
    {
        return false;
    }

    clearRows();
    for (const SuDocumentSymbol& symbol : symbols)
    {
        addSymbol(symbol, QModelIndex {});
    }
    return true;
}

void SuPythonOutlineModel::addSymbol(const SuDocumentSymbol& symbol, const QModelIndex& parent)
{
    SuOutlineEntry entry;
    entry.name = symbol.name.isEmpty() ? tr("(anonymous)") : symbol.name;
    entry.display = entry.name;
    entry.detail = symbol.detail;
    entry.icon = iconForSymbol(symbol.kind);

    if (auto* textEditor = editor())
    {
        entry.position =
            textEditor->positionAt(symbol.selectionRange.start.line + 1, symbol.selectionRange.start.character + 1);
        entry.highlightEnd =
            textEditor->positionAt(symbol.selectionRange.end.line + 1, symbol.selectionRange.end.character + 1);
        entry.rangeStart = textEditor->positionAt(symbol.range.start.line + 1, symbol.range.start.character + 1);
        entry.rangeEnd = textEditor->positionAt(symbol.range.end.line + 1, symbol.range.end.character + 1);
    }

    const QModelIndex index = addEntry(entry, parent);
    for (const SuDocumentSymbol& child : symbol.children)
    {
        addSymbol(child, index);
    }
}

void SuPythonOutlineModel::rebuildSyntax()
{
    clearRows();

    auto* syntax = editor() ? editor()->documentSyntax() : nullptr;
    if (!syntax || !syntax->isAvailable() || !syntax->tree() || !syntax->tree()->tree())
    {
        return;
    }

    mText = editor()->text();
    const SuSyntaxTree* tree = syntax->tree();

    const auto start = [tree](const TSNode node)
    {
        return tree->utf16PositionFromByte(ts_node_start_byte(node));
    };
    const auto end = [tree](const TSNode node)
    {
        return tree->utf16PositionFromByte(ts_node_end_byte(node));
    };
    const auto nodeText = [this, &start, &end](const TSNode node)
    {
        const int first = start(node);
        const int last = end(node);
        return last > first ? mText.mid(first, last - first) : QString {};
    };

    std::function<void(TSNode, const QModelIndex&)> walk;
    walk = [&](const TSNode node, const QModelIndex& parentIndex)
    {
        if (isNull(node))
        {
            return;
        }
        const QString type = nodeType(node);
        if (type == QLatin1String("module") || type == QLatin1String("block"))
        {
            const uint32_t count = ts_node_named_child_count(node);
            for (uint32_t index = 0; index < count; ++index)
            {
                walk(ts_node_named_child(node, index), parentIndex);
            }
            return;
        }
        if (type == QLatin1String("decorated_definition"))
        {
            const TSNode definition = ts_node_child_by_field_name(node, "definition", 10);
            if (!isNull(definition))
            {
                walk(definition, parentIndex);
            }
            return;
        }
        if (type == QLatin1String("class_definition") || type == QLatin1String("function_definition"))
        {
            const TSNode nameNode = ts_node_child_by_field_name(node, "name", 4);
            if (isNull(nameNode))
            {
                return;
            }
            SuOutlineEntry entry;
            entry.name = nodeText(nameNode);
            entry.display = entry.name;
            entry.icon = SuIcons::icon(type == QLatin1String("class_definition") ? SuIconNames::SymbolClass :
                                                                                   SuIconNames::SymbolMethod);
            entry.position = start(nameNode);
            entry.rangeStart = start(node);
            entry.rangeEnd = end(node);
            entry.highlightEnd = end(nameNode);
            const QModelIndex row = addEntry(entry, parentIndex);
            const TSNode body = ts_node_child_by_field_name(node, "body", 4);
            if (!isNull(body))
            {
                walk(body, row);
            }
            return;
        }
    };

    walk(ts_tree_root_node(tree->tree()), QModelIndex());
}

QT_END_NAMESPACE
