// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVariablesModel.h"

#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwTreeItem.h>

#include <QTimer>

namespace
{
/// True for the scopes the Variables view joins into its flat list. GDB's DAP also returns a
/// Globals scope (file statics and globals); mixing it into the locals is what made the view look
/// like it contained every symbol in the program. Unknown adapter-specific scopes (a return
/// value, for example) stay visible; only the explicit globals/registers hints are filtered.
bool isVariablesScope(const SuDebugScope& scope)
{
    const QString hint = scope.presentationHint.trimmed();
    if (hint.compare(QLatin1String("locals"), Qt::CaseInsensitive) == 0 ||
        hint.compare(QLatin1String("arguments"), Qt::CaseInsensitive) == 0)
    {
        return true;
    }
    if (hint.compare(QLatin1String("globals"), Qt::CaseInsensitive) == 0 ||
        hint.compare(QLatin1String("registers"), Qt::CaseInsensitive) == 0)
    {
        return false;
    }
    if (!hint.isEmpty())
    {
        return true;
    }
    // Older adapters have no presentationHint; keep their non-global scopes.
    return !scope.name.contains(QLatin1String("global"), Qt::CaseInsensitive) &&
           !scope.name.contains(QLatin1String("register"), Qt::CaseInsensitive);
}

class SuDebugVariablesItem : public QcwTreeItem
{
public:
    using QcwTreeItem::QcwTreeItem;

    int reference { 0 };
    QString rawName;
    QString name;
    QString value;
    QString type;
    bool placeholder { false };
    bool pointer { false };
};
} // namespace

QT_BEGIN_NAMESPACE

SuVariablesModel::SuVariablesModel(QObject* parent) :
    QcwTreeModel { parent }, mColumns { tr("Name"), tr("Value"), tr("Type") }
{
}

SuVariablesModel::~SuVariablesModel() = default;

QcwTreeItem* SuVariablesModel::createItem() const
{
    return new SuDebugVariablesItem;
}

const QStringList& SuVariablesModel::columnLabels() const
{
    return mColumns;
}

void SuVariablesModel::clearExtraData()
{
    mScopeReferences.clear();
}

void SuVariablesModel::setSession(SuDebugSession* session)
{
    if (mSession == session)
    {
        return;
    }
    for (const QMetaObject::Connection& connection : mConnections)
    {
        QObject::disconnect(connection);
    }
    mConnections.clear();

    mSession = session;
    mFrameKey.clear();
    if (mSession)
    {
        mConnections.push_back(QObject::connect(mSession, &SuDebugSession::scopesChanged, this, [this]()
        {
            handleScopesChanged();
        }));
        mConnections.push_back(QObject::connect(mSession, &SuDebugSession::variablesLoaded, this,
                                                [this](int reference, const QList<SuDebugVariable>&)
        {
            if (mScopeReferences.contains(reference))
            {
                mergeScope(reference);
            }
            else
            {
                rebuildChildren(reference);
            }
        }));
    }
    rebuild();
}

SuDebugSession* SuVariablesModel::session() const
{
    return mSession;
}

void SuVariablesModel::rebuild()
{
    emit aboutToRebuild();
    clearData();
    mFrameKey = currentFrameKey();
    if (!mSession)
    {
        emit rebuilt();
        return;
    }

    QList<SuDebugVariable> roots;
    QList<int> pending;
    for (const SuDebugScope& scope : mSession->scopes())
    {
        if (scope.registers || !isVariablesScope(scope))
        {
            continue;
        }
        mScopeReferences.append(scope.variablesReference);
        if (mSession->hasVariables(scope.variablesReference))
        {
            roots.append(mSession->variables(scope.variablesReference));
        }
        else
        {
            pending.append(scope.variablesReference);
        }
    }

    if (!roots.isEmpty())
    {
        beginInsertRows(QModelIndex(), 0, roots.size() - 1);
        for (const SuDebugVariable& variable : std::as_const(roots))
        {
            addVariable(rootItem(), variable);
        }
        endInsertRows();
    }

    for (const int reference : std::as_const(pending))
    {
        mSession->requestVariables(reference);
    }
    emit rebuilt();
}

void SuVariablesModel::handleScopesChanged()
{
    if (!mSession)
    {
        rebuild();
        return;
    }
    const QList<SuDebugScope> scopes = mSession->scopes();
    if (scopes.isEmpty())
    {
        // A stop/frame-selection transition clears the scopes briefly. Keep the rows and their
        // last values until the new scope data arrives instead of flashing an empty tree.
        return;
    }

    const QString key = currentFrameKey();
    if (key.isEmpty() || key != mFrameKey || rootItem()->childCount() == 0)
    {
        rebuild();
        return;
    }
    mergeScopes();
}

void SuVariablesModel::mergeScopes()
{
    if (!mSession)
    {
        return;
    }

    QList<int> references;
    for (const SuDebugScope& scope : mSession->scopes())
    {
        if (scope.registers || !isVariablesScope(scope))
        {
            continue;
        }
        references.append(scope.variablesReference);
    }
    mScopeReferences = references;

    for (const int reference : std::as_const(references))
    {
        if (mSession->hasVariables(reference))
        {
            mergeVariables(rootItem(), mSession->variables(reference), false);
        }
        else
        {
            mSession->requestVariables(reference);
        }
    }
    pruneRoots();
}

void SuVariablesModel::mergeScope(int variablesReference)
{
    if (!mSession || !mScopeReferences.contains(variablesReference))
    {
        return;
    }
    mergeVariables(rootItem(), mSession->variables(variablesReference), false);
    pruneRoots();
}

void SuVariablesModel::pruneRoots()
{
    if (!mSession || mScopeReferences.isEmpty())
    {
        return;
    }

    // Only after every current scope has its variables list is the union authoritative: a local
    // that went out of scope is removed, while variables from another scope are not mistaken
    // for stale rows.
    QSet<QString> names;
    for (const int reference : std::as_const(mScopeReferences))
    {
        if (!mSession->hasVariables(reference))
        {
            return;
        }
        for (const SuDebugVariable& variable : mSession->variables(reference))
        {
            names.insert(variable.name);
        }
    }

    for (int row = rootItem()->childCount() - 1; row >= 0; --row)
    {
        const auto* item = static_cast<SuDebugVariablesItem*>(rootItem()->childAt(row));
        if (!item->placeholder && !names.contains(item->rawName))
        {
            removeRows(row, 1, QModelIndex());
        }
    }
}

QString SuVariablesModel::currentFrameKey() const
{
    if (!mSession || mSession->currentFrameId() < 0)
    {
        return {};
    }
    for (const SuDebugFrame& frame : mSession->frames())
    {
        if (frame.id == mSession->currentFrameId())
        {
            return QStringLiteral("%1|%2|%3").arg(mSession->currentThreadId()).arg(frame.name, frame.path);
        }
    }
    return {};
}

void SuVariablesModel::mergeVariables(QcwTreeItem* parent,
                                      const QList<SuDebugVariable>& variables,
                                      bool removeMissing)
{
    removePlaceholder(parent);

    QHash<QString, QcwTreeItem*> existing;
    for (int row = 0; row < parent->childCount(); ++row)
    {
        auto* item = static_cast<SuDebugVariablesItem*>(parent->childAt(row));
        if (!item->placeholder)
        {
            existing.insert(item->rawName, item);
        }
    }

    QSet<QString> seen;
    QList<SuDebugVariable> added;
    for (const SuDebugVariable& variable : variables)
    {
        if (seen.contains(variable.name))
        {
            continue;
        }
        seen.insert(variable.name);
        const auto found = existing.constFind(variable.name);
        if (found == existing.constEnd())
        {
            added.append(variable);
            continue;
        }
        updateVariable(found.value(), variable);
    }

    const QModelIndex parentIndex = indexFromItem(parent);
    if (removeMissing)
    {
        for (int row = parent->childCount() - 1; row >= 0; --row)
        {
            auto* item = static_cast<SuDebugVariablesItem*>(parent->childAt(row));
            if (!item->placeholder && !seen.contains(item->rawName))
            {
                removeRows(row, 1, parentIndex);
            }
        }
    }

    if (!added.isEmpty())
    {
        const int first = parent->childCount();
        beginInsertRows(parentIndex, first, first + added.size() - 1);
        for (const SuDebugVariable& variable : std::as_const(added))
        {
            addVariable(parent, variable);
        }
        endInsertRows();
    }

    for (int row = 0; row < parent->childCount(); ++row)
    {
        auto* item = static_cast<SuDebugVariablesItem*>(parent->childAt(row));
        if (!item->placeholder && item->reference > 0 && item->childCount() == 0)
        {
            ensurePlaceholder(item);
        }
    }
}

void SuVariablesModel::updateVariable(QcwTreeItem* treeItem, const SuDebugVariable& variable)
{
    auto* item = static_cast<SuDebugVariablesItem*>(treeItem);
    const bool pointer = SuDebugSession::isPointerType(variable.type);
    const QString name = pointer && !variable.name.startsWith(QLatin1Char('*'))
                             ? QStringLiteral("*") + variable.name
                             : variable.name;
    const QString type = SuDebugSession::isIndirectType(variable.type)
                             ? SuDebugSession::targetType(variable.type)
                             : variable.type;

    bool changed = false;
    if (item->rawName != variable.name)
    {
        item->rawName = variable.name;
        changed = true;
    }
    if (item->name != name)
    {
        item->name = name;
        changed = true;
    }
    if (item->value != variable.value)
    {
        item->value = variable.value;
        changed = true;
    }
    if (item->type != type)
    {
        item->type = type;
        changed = true;
    }
    if (item->pointer != pointer)
    {
        item->pointer = pointer;
        changed = true;
    }

    if (item->reference != variable.variablesReference)
    {
        const int previous = item->reference;
        item->reference = variable.variablesReference;
        changed = true;
        const bool hasLoadedChildren =
            item->childCount() > 0 &&
            !static_cast<const SuDebugVariablesItem*>(item->childAt(0))->placeholder;
        if (previous != item->reference)
        {
            if (item->reference <= 0)
            {
                if (item->childCount() > 0)
                {
                    removeRows(0, item->childCount(), indexFromItem(item));
                }
            }
            else if (hasLoadedChildren)
            {
                // The reference changed with the stop. Keep the old children visible until the
                // new list arrives, then merge it in place; this is what avoids a tree rebuild.
                // A lone placeholder is left for the next expand, so collapsed branches stay
                // lazy across stops.
                const int reference = item->reference;
                SuDebugSession* session = mSession;
                QTimer::singleShot(0, this, [this, session, reference]()
                {
                    if (mSession && mSession == session)
                    {
                        mSession->requestVariables(reference);
                    }
                });
            }
        }
    }

    if (changed)
    {
        const QModelIndex index = indexFromItem(item);
        emit dataChanged(index, index.siblingAtColumn(2),
                         { Qt::DisplayRole, NameRole, ValueRole, TypeRole, ReferenceRole });
    }
    if (item->reference > 0 && item->childCount() == 0)
    {
        ensurePlaceholder(item);
    }
}

void SuVariablesModel::removePlaceholder(QcwTreeItem* parent)
{
    const QModelIndex parentIndex = indexFromItem(parent);
    for (int row = parent->childCount() - 1; row >= 0; --row)
    {
        const auto* item = static_cast<SuDebugVariablesItem*>(parent->childAt(row));
        if (item->placeholder)
        {
            removeRows(row, 1, parentIndex);
        }
    }
}

void SuVariablesModel::ensurePlaceholder(QcwTreeItem* parent)
{
    if (parent->childCount() > 0)
    {
        return;
    }
    const QModelIndex parentIndex = indexFromItem(parent);
    beginInsertRows(parentIndex, 0, 0);
    auto* placeholder = new SuDebugVariablesItem;
    placeholder->placeholder = true;
    parent->addChild(placeholder);
    endInsertRows();
}

void SuVariablesModel::addVariable(QcwTreeItem* parent, const SuDebugVariable& variable)
{
    auto* item = new SuDebugVariablesItem;
    item->reference = variable.variablesReference;
    item->rawName = variable.name;
    item->pointer = SuDebugSession::isPointerType(variable.type);
    // Dereference pointers in place: `this` becomes `*this`, `ptr` becomes `*ptr`. Expanding the
    // row then shows the target's fields directly (the session collapses GDB's `value` wrapper).
    item->name = item->pointer && !variable.name.startsWith(QLatin1Char('*'))
                     ? QStringLiteral("*") + variable.name
                     : variable.name;
    item->value = variable.value;
    // The row names the target, not the indirection: `*this`/`entry` has the pointee type.
    item->type = SuDebugSession::isIndirectType(variable.type) ? SuDebugSession::targetType(variable.type)
                                                               : variable.type;
    parent->addChild(item);

    if (item->reference <= 0)
    {
        return;
    }
    if (mSession && mSession->hasVariables(item->reference))
    {
        for (const SuDebugVariable& child : mSession->variables(item->reference))
        {
            addVariable(item, child);
        }
        return;
    }

    // Expander for children that have not been requested yet; the view requests them on expand.
    auto* placeholder = new SuDebugVariablesItem;
    placeholder->placeholder = true;
    item->addChild(placeholder);
}

void SuVariablesModel::appendVariables(QcwTreeItem* parent, const QList<SuDebugVariable>& variables, bool announce)
{
    if (variables.isEmpty())
    {
        return;
    }
    const QModelIndex parentIndex = indexFromItem(parent);
    if (announce)
    {
        beginInsertRows(parentIndex, 0, variables.size() - 1);
    }
    for (const SuDebugVariable& variable : variables)
    {
        addVariable(parent, variable);
    }
    if (announce)
    {
        endInsertRows();
    }
}

void SuVariablesModel::rebuildChildren(int variablesReference)
{
    if (!mSession || variablesReference <= 0)
    {
        return;
    }
    const QList<SuDebugVariable> variables = mSession->variables(variablesReference);
    const SuDebugVariable target = mSession->dereferencedVariable(variablesReference);
    for (QcwTreeItem* item : itemsForReference(variablesReference))
    {
        auto* variablesItem = static_cast<SuDebugVariablesItem*>(item);
        if (variablesItem->pointer && !target.name.isEmpty())
        {
            // The row is the old GDB `value` child, not the pointer: take its value/type and
            // drop the pointer marker now that its target is known.
            variablesItem->value = target.value;
            variablesItem->type = target.type;
            variablesItem->pointer = false;
            const QModelIndex index = indexFromItem(item);
            emit dataChanged(index.siblingAtColumn(1), index.siblingAtColumn(2),
                             { Qt::DisplayRole, ValueRole, TypeRole });
        }
        // Merge by name so an expanded branch keeps its rows, selection and scroll position;
        // only changed values repaint.
        mergeVariables(item, variables, true);
    }
}

QList<QcwTreeItem*> SuVariablesModel::itemsForReference(int variablesReference) const
{
    QList<QcwTreeItem*> matches;
    collectItems(rootItem(), variablesReference, &matches);
    return matches;
}

void SuVariablesModel::collectItems(QcwTreeItem* parent,
                                         int variablesReference,
                                         QList<QcwTreeItem*>* matches) const
{
    for (int row = 0; row < parent->childCount(); ++row)
    {
        auto* item = static_cast<SuDebugVariablesItem*>(parent->childAt(row));
        if (item->placeholder)
        {
            continue;
        }
        if (item->reference == variablesReference)
        {
            matches->append(item);
        }
        collectItems(item, variablesReference, matches);
    }
}

QVariant SuVariablesModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid())
    {
        return {};
    }
    const auto* item = static_cast<const SuDebugVariablesItem*>(itemForIndex(index));
    if (!item)
    {
        return {};
    }
    if (item->placeholder)
    {
        return role == Qt::DisplayRole && index.column() == 0 ? tr("Loading...") : QVariant {};
    }

    switch (role)
    {
    case NameRole:
        return item->name;
    case ValueRole:
        return item->value;
    case TypeRole:
        return item->type;
    case ReferenceRole:
        return item->reference;

    case Qt::DisplayRole:
        switch (index.column())
        {
        case 0:
            return item->name;
        case 1:
            return QString { item->value }.replace(QLatin1Char { '\n' }, QLatin1Char { ' ' });
        case 2:
            return item->type;
        default:
            return {};
        }

    case Qt::DecorationRole:
        return index.column() == 0 ? SuIcons::icon(SuIconNames::SymbolVariable) : QVariant {};

    case Qt::ToolTipRole:
        if (index.column() == 1 && !item->type.isEmpty())
        {
            return QStringLiteral("%1 : %2").arg(item->value, item->type);
        }
        if (index.column() == 2)
        {
            return item->type;
        }
        return {};

    default:
        return {};
    }
}

Qt::ItemFlags SuVariablesModel::flags(const QModelIndex& index) const
{
    if (!index.isValid())
    {
        return Qt::NoItemFlags;
    }
    const auto* item = static_cast<const SuDebugVariablesItem*>(itemForIndex(index));
    if (!item || item->placeholder)
    {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

QModelIndex SuVariablesModel::indexForName(const QString& name) const
{
    QList<QcwTreeItem*> stack;
    for (int row = 0; row < rootItem()->childCount(); ++row)
    {
        stack.append(rootItem()->childAt(row));
    }
    while (!stack.isEmpty())
    {
        auto* item = static_cast<SuDebugVariablesItem*>(stack.takeFirst());
        if (!item->placeholder && item->name == name)
        {
            return indexFromItem(item);
        }
        for (int row = 0; row < item->childCount(); ++row)
        {
            stack.append(item->childAt(row));
        }
    }
    return {};
}

QT_END_NAMESPACE
