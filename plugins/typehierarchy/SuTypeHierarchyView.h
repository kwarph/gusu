// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuTreeView.h"
#include "SuLanguageTypes.h"

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QVariantMap>

QT_BEGIN_NAMESPACE

class QAction;
class QLabel;
class QToolBar;
class SuLanguageService;
class SuTypeHierarchyModel;

/**
 * @class SuTypeHierarchyView
 * @brief The classic IDE-style type hierarchy panel.
 *
 * @details The view owns no document. An editor that has a language service publishes the
 * cursor position on SuTypeHierarchyTypes::RequestTopic; the view asks the language service for
 * the type at that position, collects every transitive supertype and subtype, and shows one
 * complete tree: the most distant base type at the top, the current type on the path below its
 * bases, and the current type's descendants below it. The tree is expanded after loading so the
 * whole hierarchy is visible at once.
 *
 * Rows navigate through SuEditorService::openFileRange() on activation, like every other
 * language navigation panel. Very large subtype trees are capped; the status line says so when
 * the display is truncated.
 */
class SuTypeHierarchyView : public SuTreeView
{
    Q_OBJECT

public:
    explicit SuTypeHierarchyView(QWidget* parent = nullptr);
    ~SuTypeHierarchyView() override;

    QToolBar* topRightToolBar() const override;

    /// Shows the complete hierarchy of the type at @p position in @p path. Public so tests can
    /// drive the view without a window topic.
    void showHierarchyAt(const QString& path, const SuTextPosition& position);

    SuTypeHierarchyModel* hierarchyModel() const;
    QString statusText() const;

public slots:
    /// Applies one RequestTopic payload (path plus zero-based line/character).
    void followRequest(const QVariantMap& payload);

protected:
    bool postSetupUi() override;
    void retranslateUi() override;

private:
    struct ChildRequest
    {
        QString key;
        bool supertypes { false };
    };

    enum class StatusKind
    {
        Hint,
        Resolving,
        NoService,
        NotAType,
        Loading,
        RequestFailed,
        Root
    };

    void ensureServiceConnections();
    void requestDirection(const SuTypeHierarchyItem& item, bool supertypes);
    void handleTypeHierarchyReady(SuLanguageService* service,
                                  quint64 token,
                                  const SuTypeHierarchyItem& item);
    void handleChildrenReady(quint64 token, const QList<SuTypeHierarchyItem>& items, bool supertypes);
    void handleRequestFailed(quint64 token, const QString& reason);
    void finalizeHierarchy();
    QList<QList<SuTypeHierarchyItem>> ancestorPaths(const SuTypeHierarchyItem& item,
                                                     QSet<QString> visiting) const;
    void addDescendants(const QModelIndex& parent,
                        const SuTypeHierarchyItem& item,
                        QSet<QString>& visited,
                        int& nodeCount);
    void navigateTo(const QModelIndex& index);
    void setStatus(StatusKind kind, const QString& detail = {});
    QString statusTextFor(StatusKind kind, const QString& detail) const;
    void updateActionsState();
    static QString keyOf(const SuTypeHierarchyItem& item);

    QToolBar* mToolBar { nullptr };
    QAction* mRefreshAction { nullptr };
    QLabel* mStatusLabel { nullptr };
    SuTypeHierarchyModel* mModel { nullptr };
    QPointer<SuLanguageService> mService;
    QSet<QObject*> mConnectedServices;
    QSet<quint64> mPrepareTokens;
    QHash<quint64, ChildRequest> mChildRequests;
    QHash<QString, QList<SuTypeHierarchyItem>> mSupers;
    QHash<QString, QList<SuTypeHierarchyItem>> mSubs;
    QHash<QString, SuTypeHierarchyItem> mTypes;
    QSet<QString> mVisitedSuper;
    QSet<QString> mVisitedSub;
    QString mQueryPath;
    SuTextPosition mQueryPosition;
    QString mRootKey;
    SuTypeHierarchyItem mRootItem;
    int mPendingCount { 0 };
    bool mTruncated { false };
    QString mStatus;
    StatusKind mStatusKind { StatusKind::Hint };
    QString mStatusDetail;
};

QT_END_NAMESPACE
