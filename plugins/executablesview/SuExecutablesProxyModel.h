// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwTreeProxyModel.h>

QT_BEGIN_NAMESPACE

/**
 * @class SuExecutablesProxyModel
 * @brief Hides test artifacts unless the user enables Show Tests.
 *
 * @details Test rows live in the shared model so the catalog stays complete; this per-view
 * proxy decides whether they are visible. The hard gate also hides a configuration or project
 * that would otherwise be an empty group once its only test rows are hidden.
 */
class SuExecutablesProxyModel : public QcwTreeProxyModel
{
    Q_OBJECT
public:
    explicit SuExecutablesProxyModel(QObject* parent = nullptr);

    bool showTests() const;
    void setShowTests(bool show);

    void setSourceModel(QAbstractItemModel* model) override;

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
    bool isRowExcluded(const QModelIndex& sourceIndex) const override;
    bool matchesAdditionalConditions(const QModelIndex& sourceIndex, const QString& filterText) const override;

private:
    bool hasVisibleChild(const QModelIndex& sourceIndex) const;
    void refilter();

    bool mShowTests { false };
    QList<QMetaObject::Connection> mModelConnections;
};

QT_END_NAMESPACE
