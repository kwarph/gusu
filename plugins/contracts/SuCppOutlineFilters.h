// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuOutlineFilterItem.h"

#include <QCoreApplication>
#include <QLatin1String>

#include <QIcon>
#include <QLatin1String>
#include <QList>

QT_BEGIN_NAMESPACE

/**
 * @struct SuCppOutlineFilters
 * @brief The C/C++ Outline filters and the symbol kinds each one covers.
 *
 * @details The settings keys follow the language grouping of the settings store:
 * <tt>gusu/cpp/outline/&lt;name&gt;</tt>. The symbol kinds are LSP SymbolKind values, which is
 * what SuDocumentSymbol carries; a kind that matches no filter is always shown, so a symbol kind
 * the mapping does not know yet never disappears from the Outline. The access and macro filters
 * are extra keys attached by SuCppOutlineModel from tree-sitter metadata; a row is hidden when
 * any of its keys is disabled.
 *
 * @note The keys are written into QcwSettings and must stay stable.
 */
struct SuCppOutlineFilters
{
    static constexpr QLatin1String NamespacesKey { "gusu/cpp/outline/namespaces" };
    static constexpr QLatin1String ClassesKey { "gusu/cpp/outline/classes" };
    static constexpr QLatin1String EnumsKey { "gusu/cpp/outline/enums" };
    static constexpr QLatin1String FunctionsKey { "gusu/cpp/outline/functions" };
    static constexpr QLatin1String VariablesKey { "gusu/cpp/outline/variables" };
    static constexpr QLatin1String PrivateMembersKey { "gusu/cpp/outline/privateMembers" };
    static constexpr QLatin1String ProtectedMembersKey { "gusu/cpp/outline/protectedMembers" };
    static constexpr QLatin1String MacrosKey { "gusu/cpp/outline/macros" };

    /// The filters in dialog order.
    static QList<SuOutlineFilterItem> items();

    /// The filter covering the LSP SymbolKind @p kind, or nullptr for a kind that is always
    /// shown. The item also supplies the row's icon.
    static const SuOutlineFilterItem* itemForKind(int kind);
};

namespace
{
// LSP SymbolKind values reported by clangd's documentSymbol answer.
constexpr int ModuleKind = 2;
constexpr int NamespaceKind = 3;
constexpr int PackageKind = 4;
constexpr int ClassKind = 5;
constexpr int MethodKind = 6;
constexpr int PropertyKind = 7;
constexpr int FieldKind = 8;
constexpr int ConstructorKind = 9;
constexpr int EnumKind = 10;
constexpr int InterfaceKind = 11;
constexpr int FunctionKind = 12;
constexpr int VariableKind = 13;
constexpr int ConstantKind = 14;
constexpr int EnumMemberKind = 22;
constexpr int StructKind = 23;
constexpr int OperatorKind = 25;

inline QLatin1String keyForKind(int kind)
{
    switch (kind)
    {
    case ModuleKind:
    case NamespaceKind:
    case PackageKind:
        return SuCppOutlineFilters::NamespacesKey;

    case ClassKind:
    case InterfaceKind:
    case StructKind:
        return SuCppOutlineFilters::ClassesKey;

    case EnumKind:
    case EnumMemberKind:
        return SuCppOutlineFilters::EnumsKey;

    case MethodKind:
    case ConstructorKind:
    case FunctionKind:
    case OperatorKind:
        return SuCppOutlineFilters::FunctionsKey;

    case PropertyKind:
    case FieldKind:
    case VariableKind:
    case ConstantKind:
        return SuCppOutlineFilters::VariablesKey;

    default:
        return {};
    }
}

inline QList<SuOutlineFilterItem> buildItems()
{
    // The icons are bundled codicons, so the dialog looks the same on every platform.
    const auto item = [](QLatin1String key, const QString& name, QLatin1String iconName)
    {
        SuOutlineFilterItem result;
        result.name = name;
        result.settingKey = key;
        result.icon = SuIcons::icon(iconName);
        return result;
    };

    return {
        item(SuCppOutlineFilters::NamespacesKey, QCoreApplication::translate("SuCppOutlineFilters", "Namespaces"),
             SuIconNames::SymbolNamespace),
        item(SuCppOutlineFilters::ClassesKey, QCoreApplication::translate("SuCppOutlineFilters", "Classes and structs"),
             SuIconNames::SymbolClass),
        item(SuCppOutlineFilters::EnumsKey, QCoreApplication::translate("SuCppOutlineFilters", "Enums"),
             SuIconNames::SymbolEnum),
        item(SuCppOutlineFilters::FunctionsKey,
             QCoreApplication::translate("SuCppOutlineFilters", "Functions and methods"), SuIconNames::SymbolMethod),
        item(SuCppOutlineFilters::VariablesKey,
             QCoreApplication::translate("SuCppOutlineFilters", "Variables and fields"), SuIconNames::SymbolVariable),
        item(SuCppOutlineFilters::PrivateMembersKey,
             QCoreApplication::translate("SuCppOutlineFilters", "Private members"), SuIconNames::AccessPrivate),
        item(SuCppOutlineFilters::ProtectedMembersKey,
             QCoreApplication::translate("SuCppOutlineFilters", "Protected members"), SuIconNames::AccessProtected),
        item(SuCppOutlineFilters::MacrosKey, QCoreApplication::translate("SuCppOutlineFilters", "Macros"),
             SuIconNames::SymbolMisc),
    };
}

inline const QList<SuOutlineFilterItem>& allItems()
{
    static const QList<SuOutlineFilterItem> all = buildItems();
    return all;
}
} // namespace

inline QList<SuOutlineFilterItem> SuCppOutlineFilters::items()
{
    return allItems();
}

inline const SuOutlineFilterItem* SuCppOutlineFilters::itemForKind(int kind)
{
    const QLatin1String key = keyForKind(kind);
    if (key.isEmpty())
    {
        return nullptr;
    }

    for (const SuOutlineFilterItem& item : allItems())
    {
        if (item.settingKey == key)
        {
            return &item;
        }
    }

    return nullptr;
}

QT_END_NAMESPACE
