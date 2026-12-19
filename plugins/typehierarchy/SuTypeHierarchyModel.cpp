// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTypeHierarchyModel.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwTreeItem.h>
#include <QIcon>

QT_BEGIN_NAMESPACE

class SuTypeHierarchyModel::Node : public QcwTreeItem
{
public:
    explicit Node(const SuTypeHierarchyItem& type) :
        mType { type }
    {
    }

    SuTypeHierarchyItem mType;
};

SuTypeHierarchyModel::SuTypeHierarchyModel(QObject* parent) :
    QcwTreeModel { parent }, mColumnLabels { tr("Type") }
{
}

void SuTypeHierarchyModel::clearTree()
{
    clearData();
}

QModelIndex SuTypeHierarchyModel::addItem(const SuTypeHierarchyItem& item, const QModelIndex& parent)
{
    if (parent.isValid() && parent.column() != 0)
    {
        return {};
    }

    QcwTreeItem* parentItem = QcwTreeModel::itemForIndex(parent);
    if (!parentItem)
    {
        return {};
    }

    const int row = parentItem->childCount();
    auto* node = new Node { item };
    beginInsertRows(parent, row, row);
    parentItem->addChild(node);
    endInsertRows();
    return index(row, 0, parent);
}

bool SuTypeHierarchyModel::itemForIndex(const QModelIndex& index, SuTypeHierarchyItem* item) const
{
    const Node* node = nodeForIndex(index);
    if (!node || !item)
    {
        return false;
    }
    *item = node->mType;
    return true;
}

QVariant SuTypeHierarchyModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() != 0)
    {
        return {};
    }
    const Node* node = nodeForIndex(index);
    if (!node)
    {
        return {};
    }

    switch (role)
    {
    case Qt::DisplayRole:
        return node->mType.name;
    case Qt::ToolTipRole:
    {
        QStringList parts;
        if (!node->mType.detail.isEmpty())
        {
            parts.append(node->mType.detail);
        }
        if (!node->mType.path.isEmpty())
        {
            parts.append(node->mType.path);
        }
        return parts.isEmpty() ? QVariant { node->mType.name } : QVariant { parts.join(QLatin1Char { '\n' }) };
    }
    case Qt::DecorationRole:
    {
        QLatin1String icon = SuIconNames::SymbolMisc;
        switch (node->mType.kind)
        {
        case 5: // Class
            icon = SuIconNames::SymbolClass;
            break;
        case 6: // Method
        case 9: // Constructor
        case 12: // Function
            icon = SuIconNames::SymbolMethod;
            break;
        case 10: // Enum
            icon = SuIconNames::SymbolEnum;
            break;
        case 11: // Interface
            icon = SuIconNames::SymbolInterface;
            break;
        case 23: // Struct
            icon = SuIconNames::SymbolStruct;
            break;
        default:
            break;
        }
        return SuIcons::icon(icon);
    }
    default:
        return {};
    }
}

QcwTreeItem* SuTypeHierarchyModel::createItem() const
{
    return new Node { SuTypeHierarchyItem {} };
}

const QStringList& SuTypeHierarchyModel::columnLabels() const
{
    return mColumnLabels;
}

void SuTypeHierarchyModel::clearExtraData()
{
}

SuTypeHierarchyModel::Node* SuTypeHierarchyModel::nodeForIndex(const QModelIndex& index) const
{
    if (!index.isValid())
    {
        return nullptr;
    }
    return static_cast<Node*>(QcwTreeModel::itemForIndex(index));
}

QT_END_NAMESPACE
