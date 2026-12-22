// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTypeHierarchyView.h"

#include "SuTypeHierarchyModel.h"
#include "SuTypeHierarchyTypes.h"

#include "SuEditorService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuLanguageService.h"
#include "SuServices.h"
#include "SuToolBar.h"

#include <QcwFixedRowHeightItemDelegate.h>
#include <QcwTreeProxyModel.h>

#include <QAction>
#include <QLabel>
#include <QToolBar>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{
// A subtype hierarchy of a ubiquitous base class can be enormous. The tree keeps the first
// N types and every shown level still expands to what was fetched; the status line reports the
// truncation instead of freezing the view or sending unbounded requests.
constexpr int MaxHierarchyTypes = 5000;
constexpr int MaxHierarchyNodes = 5000;
} // namespace

SuTypeHierarchyView::SuTypeHierarchyView(QWidget* parent) :
    SuTreeView { parent }
{
    mToolBar = new SuToolBar { this };
    mToolBar->setObjectName(QStringLiteral("typeHierarchyToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    mRefreshAction = new QAction { tr("Refresh"), this };
    mRefreshAction->setObjectName(QStringLiteral("typeHierarchyRefresh"));
    mRefreshAction->setIcon(SuIcons::icon(SuIconNames::Refresh));
    mRefreshAction->setToolTip(tr("Refresh the type hierarchy"));
    mRefreshAction->setEnabled(false);
    mToolBar->addAction(mRefreshAction);

    connect(mRefreshAction, &QAction::triggered, this, [this]()
    {
        if (!mQueryPath.isEmpty())
        {
            showHierarchyAt(mQueryPath, mQueryPosition);
        }
    });

    subscribeWindowTopic(QString(SuTypeHierarchyTypes::RequestTopic), [this](const QVariantMap& payload)
    {
        followRequest(payload);
    });
}

SuTypeHierarchyView::~SuTypeHierarchyView() = default;

QToolBar* SuTypeHierarchyView::topRightToolBar() const
{
    return mToolBar;
}

bool SuTypeHierarchyView::postSetupUi()
{
    auto* view = internalView();
    if (!view)
    {
        return false;
    }

    mModel = qobject_cast<SuTypeHierarchyModel*>(sourceModel());
    if (!mModel)
    {
        return false;
    }

    view->setHeaderHidden(true);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->setItemDelegate(new QcwFixedRowHeightItemDelegate { view });

    connect(view, &QTreeView::activated, this, &SuTypeHierarchyView::navigateTo);

    mStatusLabel = new QLabel { this };
    mStatusLabel->setObjectName(QStringLiteral("typeHierarchyStatus"));
    mStatusLabel->setWordWrap(true);
    mStatusLabel->setContentsMargins(6, 3, 6, 3);
    mStatusLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout()->insertWidget(0, mStatusLabel);

    setStatus(StatusKind::Hint);
    updateActionsState();
    return true;
}

void SuTypeHierarchyView::retranslateUi()
{
    SuTreeView::retranslateUi();
    mRefreshAction->setText(tr("Refresh"));
    mRefreshAction->setToolTip(tr("Refresh the type hierarchy"));
    setStatus(mStatusKind, mStatusDetail);
    updateActionsState();
}

SuTypeHierarchyModel* SuTypeHierarchyView::hierarchyModel() const
{
    return mModel;
}

QString SuTypeHierarchyView::statusText() const
{
    return mStatus;
}

void SuTypeHierarchyView::followRequest(const QVariantMap& payload)
{
    const QString path = payload.value(QString(SuTypeHierarchyTypes::Path)).toString();
    if (path.isEmpty())
    {
        return;
    }
    SuTextPosition position;
    position.line = qMax(0, payload.value(QString(SuTypeHierarchyTypes::Line)).toInt());
    position.character = qMax(0, payload.value(QString(SuTypeHierarchyTypes::Character)).toInt());
    showHierarchyAt(path, position);
}

void SuTypeHierarchyView::showHierarchyAt(const QString& path, const SuTextPosition& position)
{
    mQueryPath = path;
    mQueryPosition = position;
    mRootItem = {};
    mRootKey.clear();
    mPrepareTokens.clear();
    mChildRequests.clear();
    mSupers.clear();
    mSubs.clear();
    mTypes.clear();
    mVisitedSuper.clear();
    mVisitedSub.clear();
    mPendingCount = 0;
    mTruncated = false;
    mService = nullptr;

    if (mModel)
    {
        mModel->clearTree();
    }
    updateActionsState();
    if (!mModel)
    {
        return;
    }
    setStatus(StatusKind::Resolving);
    mRefreshAction->setEnabled(false);

    ensureServiceConnections();
    int requested = 0;
    for (SuLanguageService* service : SuServices::all<SuLanguageService>())
    {
        if (!service || !service->isAvailable())
        {
            continue;
        }
        const quint64 token = service->requestTypeHierarchy(path, position);
        if (token != 0)
        {
            mPrepareTokens.insert(token);
            ++requested;
        }
    }
    if (requested == 0)
    {
        setStatus(StatusKind::NoService);
        updateActionsState();
    }
}

void SuTypeHierarchyView::ensureServiceConnections()
{
    for (SuLanguageService* service : SuServices::all<SuLanguageService>())
    {
        if (!service || mConnectedServices.contains(service))
        {
            continue;
        }
        mConnectedServices.insert(service);
        connect(service, &SuLanguageService::typeHierarchyReady, this,
                [this, service](quint64 token, const SuTypeHierarchyItem& item)
        {
            handleTypeHierarchyReady(service, token, item);
        });
        connect(service, &SuLanguageService::supertypesReady, this,
                [this](quint64 token, const QList<SuTypeHierarchyItem>& items)
        {
            handleChildrenReady(token, items, true);
        });
        connect(service, &SuLanguageService::subtypesReady, this,
                [this](quint64 token, const QList<SuTypeHierarchyItem>& items)
        {
            handleChildrenReady(token, items, false);
        });
        connect(service, &SuLanguageService::requestFailed, this, [this](quint64 token, const QString& reason)
        {
            handleRequestFailed(token, reason);
        });
    }
}

QString SuTypeHierarchyView::keyOf(const SuTypeHierarchyItem& item)
{
    return item.path + QLatin1Char { '|' } + item.name + QLatin1Char { '|' } +
           QString::number(item.selectionRange.start.line) + QLatin1Char { ':' } +
           QString::number(item.selectionRange.start.character) + QLatin1Char { '-' } +
           QString::number(item.selectionRange.end.line) + QLatin1Char { ':' } +
           QString::number(item.selectionRange.end.character);
}

void SuTypeHierarchyView::handleTypeHierarchyReady(SuLanguageService* service,
                                                   quint64 token,
                                                   const SuTypeHierarchyItem& item)
{
    if (!mPrepareTokens.remove(token))
    {
        return;
    }

    mPrepareTokens.clear();
    if (item.name.isEmpty())
    {
        if (mModel)
        {
            mModel->clearTree();
        }
        setStatus(StatusKind::NotAType);
        updateActionsState();
        return;
    }

    mService = service;
    mRootItem = item;
    mRootKey = keyOf(item);
    mChildRequests.clear();
    mSupers.clear();
    mSubs.clear();
    mTypes.clear();
    mVisitedSuper.clear();
    mVisitedSub.clear();
    mPendingCount = 0;
    mTruncated = false;
    mTypes.insert(mRootKey, item);
    if (mModel)
    {
        mModel->clearTree();
    }
    setStatus(StatusKind::Loading);
    updateActionsState();

    requestDirection(item, true);
    requestDirection(item, false);
    if (mPendingCount == 0)
    {
        finalizeHierarchy();
    }
}

void SuTypeHierarchyView::requestDirection(const SuTypeHierarchyItem& item, bool supertypes)
{
    if (!mService)
    {
        return;
    }
    const QString key = keyOf(item);
    if (supertypes ? mVisitedSuper.contains(key) : mVisitedSub.contains(key))
    {
        return;
    }
    if (!mTypes.contains(key))
    {
        if (mTypes.size() >= MaxHierarchyTypes)
        {
            mTruncated = true;
            return;
        }
        mTypes.insert(key, item);
    }
    if (supertypes)
    {
        mVisitedSuper.insert(key);
    }
    else
    {
        mVisitedSub.insert(key);
    }

    const quint64 token =
        supertypes ? mService->requestSupertypes(mQueryPath, item) : mService->requestSubtypes(mQueryPath, item);
    if (token == 0)
    {
        return;
    }
    ++mPendingCount;
    mChildRequests.insert(token, ChildRequest { key, supertypes });
}

void SuTypeHierarchyView::handleChildrenReady(quint64 token,
                                              const QList<SuTypeHierarchyItem>& items,
                                              bool supertypes)
{
    const auto pending = mChildRequests.find(token);
    if (pending == mChildRequests.end())
    {
        return;
    }
    const ChildRequest request = pending.value();
    mChildRequests.erase(pending);
    if (request.supertypes != supertypes)
    {
        --mPendingCount;
        if (mPendingCount == 0)
        {
            finalizeHierarchy();
        }
        return;
    }

    QList<SuTypeHierarchyItem> accepted;
    accepted.reserve(items.size());
    for (const SuTypeHierarchyItem& item : items)
    {
        const QString key = keyOf(item);
        if (!mTypes.contains(key))
        {
            if (mTypes.size() >= MaxHierarchyTypes)
            {
                mTruncated = true;
                continue;
            }
            mTypes.insert(key, item);
        }
        accepted.append(item);
    }

    if (supertypes)
    {
        mSupers.insert(request.key, accepted);
    }
    else
    {
        mSubs.insert(request.key, accepted);
    }

    for (const SuTypeHierarchyItem& item : accepted)
    {
        const QString key = keyOf(item);
        if (supertypes ? !mVisitedSuper.contains(key) : !mVisitedSub.contains(key))
        {
            requestDirection(item, supertypes);
        }
    }

    --mPendingCount;
    if (mPendingCount == 0)
    {
        finalizeHierarchy();
    }
}

void SuTypeHierarchyView::handleRequestFailed(quint64 token, const QString& reason)
{
    if (mPrepareTokens.remove(token))
    {
        if (mPrepareTokens.isEmpty())
        {
            setStatus(StatusKind::RequestFailed, reason);
            updateActionsState();
        }
        return;
    }
    const auto child = mChildRequests.find(token);
    if (child != mChildRequests.end())
    {
        const ChildRequest request = child.value();
        mChildRequests.erase(child);
        if (request.supertypes)
        {
            mSupers.insert(request.key, {});
        }
        else
        {
            mSubs.insert(request.key, {});
        }
        --mPendingCount;
        if (mPendingCount == 0)
        {
            finalizeHierarchy();
        }
    }
}

QList<QList<SuTypeHierarchyItem>>
SuTypeHierarchyView::ancestorPaths(const SuTypeHierarchyItem& item, QSet<QString> visiting) const
{
    const QString key = keyOf(item);
    if (visiting.contains(key))
    {
        return { { item } };
    }
    const auto supers = mSupers.constFind(key);
    if (supers == mSupers.cend() || supers->isEmpty())
    {
        return { { item } };
    }

    visiting.insert(key);
    QList<QList<SuTypeHierarchyItem>> paths;
    for (const SuTypeHierarchyItem& super : supers.value())
    {
        if (visiting.contains(keyOf(super)))
        {
            paths.append({ item });
            continue;
        }
        const QList<QList<SuTypeHierarchyItem>> superPaths = ancestorPaths(super, visiting);
        for (const QList<SuTypeHierarchyItem>& superPath : superPaths)
        {
            QList<SuTypeHierarchyItem> path;
            path.reserve(superPath.size() + 1);
            path.append(item);
            path.append(superPath);
            paths.append(path);
        }
    }
    if (paths.isEmpty())
    {
        paths.append({ item });
    }
    return paths;
}

void SuTypeHierarchyView::addDescendants(const QModelIndex& parent,
                                         const SuTypeHierarchyItem& item,
                                         QSet<QString>& visited,
                                         int& nodeCount)
{
    const auto subs = mSubs.constFind(keyOf(item));
    if (subs == mSubs.cend())
    {
        return;
    }
    for (const SuTypeHierarchyItem& child : subs.value())
    {
        const QString key = keyOf(child);
        if (visited.contains(key))
        {
            continue;
        }
        visited.insert(key);
        if (nodeCount >= MaxHierarchyNodes || !mModel)
        {
            mTruncated = true;
            return;
        }
        const QModelIndex index = mModel->addItem(child, parent);
        ++nodeCount;
        addDescendants(index, child, visited, nodeCount);
    }
}

void SuTypeHierarchyView::finalizeHierarchy()
{
    if (!mModel || mRootItem.name.isEmpty())
    {
        return;
    }

    mModel->clearTree();
    const QList<QList<SuTypeHierarchyItem>> paths = ancestorPaths(mRootItem, {});
    int nodeCount = 0;
    bool stopped = false;
    QModelIndex currentTypeRow;
    for (const QList<SuTypeHierarchyItem>& upPath : paths)
    {
        if (stopped)
        {
            break;
        }
        QList<SuTypeHierarchyItem> display = upPath;
        std::reverse(display.begin(), display.end());

        QModelIndex parent;
        for (int index = 0; index < display.size(); ++index)
        {
            if (nodeCount >= MaxHierarchyNodes)
            {
                mTruncated = true;
                stopped = true;
                break;
            }
            const QModelIndex row = mModel->addItem(display.at(index), parent);
            ++nodeCount;
            parent = row;
            if (!currentTypeRow.isValid() && keyOf(display.at(index)) == mRootKey)
            {
                currentTypeRow = row;
            }
            if (index + 1 == display.size())
            {
                QSet<QString> visited;
                for (const SuTypeHierarchyItem& ancestor : display)
                {
                    visited.insert(keyOf(ancestor));
                }
                addDescendants(parent, display.at(index), visited, nodeCount);
            }
        }
    }

    if (auto* view = internalView())
    {
        view->expandAll();
        if (currentTypeRow.isValid() && proxyModel())
        {
            const QModelIndex proxyIndex = proxyModel()->mapFromSource(currentTypeRow);
            if (proxyIndex.isValid())
            {
                view->setCurrentIndex(proxyIndex);
                view->scrollTo(proxyIndex);
            }
        }
    }
    setStatus(StatusKind::Root);
    updateActionsState();
}

void SuTypeHierarchyView::navigateTo(const QModelIndex& proxyIndex)
{
    if (!mModel || !proxyModel() || !proxyIndex.isValid())
    {
        return;
    }
    const QModelIndex sourceIndex = proxyModel()->mapToSource(proxyIndex);
    SuTypeHierarchyItem item;
    if (!mModel->itemForIndex(sourceIndex, &item) || item.path.isEmpty())
    {
        return;
    }

    auto* service = SuServices::get<SuEditorService>();
    if (!service)
    {
        return;
    }
    service->openFileRange(this,
                           item.path,
                           item.selectionRange.start.line + 1,
                           item.selectionRange.start.character + 1,
                           item.selectionRange.end.line + 1,
                           item.selectionRange.end.character + 1,
                           item.name);
}

QString SuTypeHierarchyView::statusTextFor(StatusKind kind, const QString& detail) const
{
    switch (kind)
    {
    case StatusKind::Hint:
        return tr("Place the cursor on a type and press F4 to open its type hierarchy.");
    case StatusKind::Resolving:
        return tr("Resolving type hierarchy...");
    case StatusKind::NoService:
        return tr("No language service is available for type hierarchy.");
    case StatusKind::NotAType:
        return tr("The symbol under the cursor is not a type.");
    case StatusKind::Loading:
        return tr("Loading type hierarchy...");
    case StatusKind::RequestFailed:
        return detail.isEmpty() ? tr("The type hierarchy request failed.") : detail;
    case StatusKind::Root:
        return mTruncated ? tr("%1 (hierarchy truncated)").arg(mRootItem.name) : mRootItem.name;
    }
    return {};
}

void SuTypeHierarchyView::setStatus(StatusKind kind, const QString& detail)
{
    mStatusKind = kind;
    mStatusDetail = detail;
    mStatus = statusTextFor(kind, detail);
    if (mStatusLabel)
    {
        mStatusLabel->setText(mStatus);
        mStatusLabel->setVisible(!mStatus.isEmpty());
    }
}

void SuTypeHierarchyView::updateActionsState()
{
    if (mRefreshAction)
    {
        mRefreshAction->setEnabled(!mQueryPath.isEmpty() && !mRootItem.name.isEmpty());
    }
}

QT_END_NAMESPACE
