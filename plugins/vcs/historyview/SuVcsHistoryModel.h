// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuVcsTypes.h"

#include <QcwTableModel.h>

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuVcsHistoryRoles
 * @brief The extra item roles the history table answers.
 *
 * @details The display role carries the text of each column (the short id in the Id column).
 * The full ids, the refs the id delegate paints and the complete commit text shown in the id
 * cell's tooltip live in separate roles so no consumer has to parse the display text.
 */
struct SuVcsHistoryRoles
{
    enum Role
    {
        /// QString: the full object id of the commit in the row.
        CommitIdRole = Qt::UserRole + 1,

        /// QStringList: the display-ready refs pointing at the commit (see SuVcsCommitEntry::refs).
        RefsRole,

        /// QString: the full commit details text (hash, author, committer, parents, refs, message).
        DetailsRole,

        /// int: the row in the model, so a column can be traced back to its entry.
        EntryIndexRole
    };
};

/**
 * @class SuVcsHistoryModel
 * @brief The commit rows of the History view.
 *
 * @details The model owns the log entries the view received and answers the six columns of the
 * commit table (Id, Message, Author, Authored Date, Committer, Committed Date). The Id column's
 * display text stays the short hash, so sorting and accessibility do not depend on the ref-pill
 * delegate; the full id, the refs and the commit details are exposed through
 * SuVcsHistoryRoles.
 *
 * The view replaces the whole list on a first page and appends the new ids of a next page, so
 * the model provides both operations. setCommitEntries() resets the model, appendCommitEntries()
 * inserts only ids not already present and reports how many rows it added.
 */
class SuVcsHistoryModel : public QcwTableModel
{
    Q_OBJECT
public:
    enum Column
    {
        Id,
        Message,
        Author,
        AuthoredDate,
        Committer,
        CommitDate,
        ColumnCount
    };

    explicit SuVcsHistoryModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    /// Replaces every row with @p entries and resets the model.
    void setCommitEntries(const QList<SuVcsCommitEntry>& entries);

    /**
     * @brief Appends the entries whose id is not in the model yet.
     * @return The number of rows that were added.
     * @details A next page can repeat a commit when a new commit shifted the offset; the
     *          duplicate is dropped, so the table never lists one id twice.
     */
    int appendCommitEntries(const QList<SuVcsCommitEntry>& entries);

    /// Drops every row.
    void clearCommitEntries();

    /// The entry at @p row, or nullptr outside the model.
    const SuVcsCommitEntry* entryAt(int row) const;

    /// The row of @p commitId (the full id), or -1 when the model does not list it.
    int rowOfCommit(const QString& commitId) const;

    /// Number of commit rows.
    int count() const;

    /// The details text of @p row (SuVcsHistoryRoles::DetailsRole), or an empty string.
    QString detailsText(int row) const;

private:
    QList<SuVcsCommitEntry> mEntries;
};

QT_END_NAMESPACE
