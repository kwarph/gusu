// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuProblems.h"
#include "QcwTableModel.h"

#include <QHash>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuProblemsModel
 * @brief Shared table model backing every Problems view.
 *
 * @details The model is owned by SuProblemsViewCreator: one per process, shared by every Problems
 * view. The creator fills it from the service snapshot and applies revisioned change batches.
 * Views use it through their own QcwTableProxyModel, so sorting and filtering stay per view.
 *
 * Diagnostics from different owners can describe the same problem (a compiler error and the
 * language server's copy). The model keeps every record internally and, by default, shows one
 * row per (path, range, severity, code, message) group; the row follows the first owner that
 * reported it. Removing that owner's record moves the row to another owner in the group; removing
 * the last one removes the row. setMergeDuplicates(false) shows every record instead.
 */
class GUSU_EXPORT SuProblemsModel : public QcwTableModel
{
    Q_OBJECT
public:
    enum Column
    {
        Severity,
        Project,
        File,
        Line,
        ColumnNumber,
        Message,
        Code,
        Source,
        ColumnCount
    };

    explicit SuProblemsModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

    /// The visible record at @p row (the group's representative when merging is on).
    const SuProblem* problemAt(int row) const;

    /// The visible records, one per row.
    QList<SuProblem> problems() const;

    void setProblems(QList<SuProblem> problems);

    /// Applies one revisioned change batch from the service.
    void applyChange(const SuProblemsChange& change);

    /// Group identical diagnostics from different owners into one row (default true).
    void setMergeDuplicates(bool merge);
    bool mergeDuplicates() const;

signals:
    void mergeDuplicatesChanged(bool merge);

protected:
    void clearExtraData() override
    {
        mById.clear();
        mIdOrder.clear();
        mGroups.clear();
        mGroupRows.clear();
    }

private:
    struct Group
    {
        QString key;
        QStringList ids;
        SuProblem representative;
    };

    QString keyFor(const SuProblem& problem) const;
    void rebuildGroups();
    void insertIntoGroup(const SuProblem& problem);
    void removeFromGroup(const QString& id, const QString& key);
    void upsert(const SuProblem& problem);

    /// Every raw record by id; groups point into this map.
    QHash<QString, SuProblem> mById;
    /// Raw insertion order, used to keep the table stable across a merge toggle/rebuild.
    QStringList mIdOrder;
    QList<Group> mGroups;
    QHash<QString, int> mGroupRows;
    bool mMergeDuplicates { true };
};

QT_END_NAMESPACE
