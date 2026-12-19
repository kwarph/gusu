// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustOutlineModel.h"

#include "SuDocument.h"
#include "SuDocumentSyntax.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuLanguageIds.h"
#include "SuRustEditor.h"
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
} // namespace

namespace
{
QIcon iconForSymbol(int kind)
{
    // LSP SymbolKind values; keep the Rust vocabulary close to the syntax-tree rows.
    switch (kind)
    {
    case 2: // Module
    case 3: // Namespace
        return SuIcons::icon(SuIconNames::SymbolNamespace);
    case 5: // Class
        return SuIcons::icon(SuIconNames::SymbolClass);
    case 10: // Enum
        return SuIcons::icon(SuIconNames::SymbolEnum);
    case 11: // Interface (trait)
        return SuIcons::icon(SuIconNames::SymbolInterface);
    case 22: // Struct
        return SuIcons::icon(SuIconNames::SymbolStruct);
    case 23: // EnumMember
        return SuIcons::icon(SuIconNames::SymbolEnumMember);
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

SuRustOutlineModel::SuRustOutlineModel(SuTextEditor* editor, QObject* parent) :
    SuLspOutlineModel { editor, QString { SuLanguageIds::Rust }, parent }
{
    mRefreshTimer = new QTimer { this };
    mRefreshTimer->setSingleShot(true);
    mRefreshTimer->setInterval(RefreshDelayMs);
    connect(mRefreshTimer, &QTimer::timeout, this, &SuRustOutlineModel::rebuildSyntax);
}

void SuRustOutlineModel::refresh()
{
    // Syntax rows are cheap and show a tree immediately on first attach; once a semantic answer
    // is shown, keep it while the new request runs instead of flashing back to syntax rows.
    if (!usesSemanticSymbols())
    {
        rebuildSyntax();
    }
    SuLspOutlineModel::refresh();
}

void SuRustOutlineModel::documentChanged()
{
    // Same reason: a pending request may return the same fingerprint and be skipped, so do not
    // replace semantic rows with syntax rows before that answer arrives.
    if (isActive() && !usesSemanticSymbols())
    {
        mRefreshTimer->start();
    }
}

void SuRustOutlineModel::clearSymbols()
{
    clearRows();
    if (isActive())
    {
        rebuildSyntax();
    }
}

bool SuRustOutlineModel::keepsRowsOnFailure() const
{
    return true;
}

bool SuRustOutlineModel::applySymbols(const QList<SuDocumentSymbol>& symbols)
{
    // A semantic answer wins over the pending syntax refresh; without that, the syntax timer
    // would replace the LSP tree shortly after it arrived.
    mRefreshTimer->stop();

    if (symbols.isEmpty())
    {
        // The syntax rows are already on screen (or semantic rows are being kept); an empty
        // answer while the server is still indexing must not replace them with a fallback.
        return false;
    }

    clearRows();
    for (const SuDocumentSymbol& symbol : symbols)
    {
        addSymbol(symbol, QModelIndex {});
    }
    return true;
}

void SuRustOutlineModel::addSymbol(const SuDocumentSymbol& symbol, const QModelIndex& parent)
{
    SuOutlineEntry entry;
    entry.name = symbol.name.isEmpty() ? tr("(anonymous)") : symbol.name;
    entry.display = entry.name;
    entry.detail = symbol.detail;
    entry.icon = iconForSymbol(symbol.kind);

    if (auto* textEditor = editor())
    {
        entry.position = textEditor->positionAt(symbol.selectionRange.start.line + 1,
                                                symbol.selectionRange.start.character + 1);
        entry.highlightEnd = textEditor->positionAt(symbol.selectionRange.end.line + 1,
                                                    symbol.selectionRange.end.character + 1);
        entry.rangeStart = textEditor->positionAt(symbol.range.start.line + 1, symbol.range.start.character + 1);
        entry.rangeEnd = textEditor->positionAt(symbol.range.end.line + 1, symbol.range.end.character + 1);
    }

    const QModelIndex index = addEntry(entry, parent);
    for (const SuDocumentSymbol& child : symbol.children)
    {
        addSymbol(child, index);
    }
}

void SuRustOutlineModel::rebuildSyntax()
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

    const auto icon = [](QLatin1String name)
    {
        return SuIcons::icon(name);
    };

    const auto addItem = [&](const TSNode node,
                             const TSNode nameNode,
                             const QString& label,
                             const QIcon& symbolIcon,
                             const QModelIndex& parentIndex)
    {
        SuOutlineEntry entry;
        entry.name = label;
        entry.icon = symbolIcon;
        entry.position = isNull(nameNode) ? start(node) : start(nameNode);
        entry.rangeStart = start(node);
        entry.rangeEnd = end(node);
        entry.highlightEnd = isNull(nameNode) ? -1 : end(nameNode);
        return addEntry(entry, parentIndex);
    };

    const auto listChild = [](const TSNode node, const char* type)
    {
        const uint32_t count = ts_node_named_child_count(node);
        for (uint32_t index = 0; index < count; ++index)
        {
            const TSNode child = ts_node_named_child(node, index);
            if (nodeType(child) == QLatin1String(type))
            {
                return child;
            }
        }
        return TSNode {};
    };

    std::function<void(TSNode, const QModelIndex&, bool)> walk;
    walk = [&](const TSNode node, const QModelIndex& parentIndex, bool recovering)
    {
        const QString type = nodeType(node);
        if (type == QLatin1String("source_file") || type == QLatin1String("declaration_list"))
        {
            const uint32_t count = ts_node_named_child_count(node);
            for (uint32_t index = 0; index < count; ++index)
            {
                walk(ts_node_named_child(node, index), parentIndex, recovering);
            }
            return;
        }

        TSNode nameNode = ts_node_child_by_field_name(node, "name", 4);
        if (type == QLatin1String("impl_item"))
        {
            const TSNode traitNode = ts_node_child_by_field_name(node, "trait", 5);
            const TSNode typeNode = ts_node_child_by_field_name(node, "type", 4);
            QString label = QStringLiteral("impl ");
            if (!isNull(traitNode))
            {
                label += nodeText(traitNode).simplified() + QStringLiteral(" for ");
            }
            label += isNull(typeNode) ? nodeText(node).simplified() : nodeText(typeNode).simplified();
            const QModelIndex row = addItem(node, isNull(typeNode) ? TSNode {} : typeNode, label,
                                            icon(SuIconNames::SymbolClass), parentIndex);
            const TSNode body = listChild(node, "declaration_list");
            if (!isNull(body))
            {
                walk(body, row, recovering);
            }
            return;
        }

        if (type == QLatin1String("mod_item") || type == QLatin1String("trait_item"))
        {
            if (isNull(nameNode))
            {
                return;
            }
            const QLatin1String symbolIcon = type == QLatin1String("mod_item") ? SuIconNames::SymbolNamespace :
                                                                                SuIconNames::SymbolInterface;
            const QModelIndex row = addItem(node, nameNode, nodeText(nameNode), icon(symbolIcon), parentIndex);
            const TSNode body = listChild(node, "declaration_list");
            if (!isNull(body))
            {
                walk(body, row, recovering);
            }
            return;
        }

        if (type == QLatin1String("struct_item") || type == QLatin1String("union_item") ||
            type == QLatin1String("enum_item"))
        {
            if (isNull(nameNode))
            {
                return;
            }
            const bool isEnum = type == QLatin1String("enum_item");
            const QLatin1String symbolIcon =
                isEnum ? SuIconNames::SymbolEnum : SuIconNames::SymbolStruct;
            const QModelIndex row = addItem(node, nameNode, nodeText(nameNode), icon(symbolIcon), parentIndex);
            const TSNode body = listChild(node, isEnum ? "enum_variant_list" : "field_declaration_list");
            if (!isNull(body))
            {
                walk(body, row, recovering);
            }
            return;
        }

        if (type == QLatin1String("field_declaration_list") || type == QLatin1String("enum_variant_list"))
        {
            const uint32_t count = ts_node_named_child_count(node);
            for (uint32_t index = 0; index < count; ++index)
            {
                const TSNode child = ts_node_named_child(node, index);
                const QString childType = nodeType(child);

                // A field list also contains named comments and attributes. They are not
                // symbols: treating the first named child as a fallback name turned a
                // `/// doc` line into a bogus "/" Outline row.
                if (childType != QLatin1String("field_declaration") && childType != QLatin1String("enum_variant"))
                {
                    continue;
                }

                const TSNode childName = ts_node_child_by_field_name(child, "name", 4);
                if (isNull(childName))
                {
                    continue;
                }

                addItem(child, childName, nodeText(childName),
                        icon(childType == QLatin1String("enum_variant") ? SuIconNames::SymbolEnumMember :
                                                                          SuIconNames::SymbolField),
                        parentIndex);
            }
            return;
        }

        if (type == QLatin1String("function_item") || type == QLatin1String("function_signature_item"))
        {
            if (isNull(nameNode))
            {
                return;
            }
            addItem(node, nameNode, nodeText(nameNode), icon(SuIconNames::SymbolMethod), parentIndex);
            return;
        }

        if (type == QLatin1String("const_item") || type == QLatin1String("static_item"))
        {
            if (isNull(nameNode))
            {
                return;
            }
            addItem(node, nameNode, nodeText(nameNode), icon(SuIconNames::SymbolConstant), parentIndex);
            return;
        }

        if (type == QLatin1String("type_item") || type == QLatin1String("type_alias"))
        {
            if (isNull(nameNode))
            {
                return;
            }
            addItem(node, nameNode, nodeText(nameNode), icon(SuIconNames::SymbolClass), parentIndex);
            return;
        }

        if (type == QLatin1String("macro_definition"))
        {
            if (isNull(nameNode))
            {
                return;
            }
            SuOutlineEntry entry;
            entry.name = nodeText(nameNode);
            entry.display = QStringLiteral("macro_rules! %1").arg(entry.name);
            entry.icon = icon(SuIconNames::SymbolMisc);
            entry.position = start(nameNode);
            entry.rangeStart = start(node);
            entry.rangeEnd = end(node);
            entry.highlightEnd = end(nameNode);
            addEntry(entry, parentIndex);
            return;
        }

        // Parse recovery: syntax the grammar does not know yet (for example the Rust 2.0
        // `macro` definitions in core's marker.rs) can turn the whole file, or a top-level
        // chunk, into an ERROR node, with real items several wrapper levels down
        // (`ERROR > unary_expression > unsafe_block > block > struct_item`). Keep descending
        // while recovering so those items still reach the Outline; a normal parse never enters
        // this path, so function and macro bodies stay out of the tree.
        if (type == QLatin1String("ERROR") || recovering)
        {
            const uint32_t count = ts_node_named_child_count(node);
            for (uint32_t index = 0; index < count; ++index)
            {
                walk(ts_node_named_child(node, index), parentIndex, true);
            }
        }
    };

    walk(ts_tree_root_node(tree->tree()), QModelIndex(), false);
}

QT_END_NAMESPACE
