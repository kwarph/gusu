// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSqlOutlineModel.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuLanguageIds.h"
#include "SuTextEditor.h"

QT_BEGIN_NAMESPACE

namespace
{

QIcon iconForSymbol(int kind)
{
    switch (kind)
    {
    case 5: // Class (table)
        return SuIcons::icon(SuIconNames::SymbolClass);
    case 11: // Interface (view)
        return SuIcons::icon(SuIconNames::SymbolInterface);
    case 7: // Property (index)
    case 8: // Field (column)
        return SuIcons::icon(SuIconNames::SymbolField);
    case 12: // Function
        return SuIcons::icon(SuIconNames::SymbolMethod);
    case 13: // Variable (other create_* object)
        return SuIcons::icon(SuIconNames::SymbolVariable);
    default:
        return SuIcons::icon(SuIconNames::SymbolMisc);
    }
}

} // namespace

SuSqlOutlineModel::SuSqlOutlineModel(SuTextEditor* editor, QObject* parent) :
    SuLspOutlineModel { editor, QString { SuLanguageIds::Sql }, parent }
{
}

bool SuSqlOutlineModel::applySymbols(const QList<SuDocumentSymbol>& symbols)
{
    clearRows();
    for (const SuDocumentSymbol& symbol : symbols)
    {
        addSymbol(symbol, QModelIndex {});
    }
    return true;
}

bool SuSqlOutlineModel::keepsRowsOnFailure() const
{
    return true;
}

void SuSqlOutlineModel::addSymbol(const SuDocumentSymbol& symbol, const QModelIndex& parent)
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

QT_END_NAMESPACE
