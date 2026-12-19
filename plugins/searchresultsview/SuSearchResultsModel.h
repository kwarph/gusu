// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuSearchTypes.h"

#include <QcwTreeModel.h>

#include <QHash>
#include <QList>
#include <QStringList>

QT_BEGIN_NAMESPACE

class SuSearchResultsModelPrivate;

/**
 * @struct SuSearchResultsRoles
 * @brief The item roles SuSearchResultsModel answers for a match row.
 *
 * @details A file group row answers PathRole (the file path) and the display/tooltip roles;
 * a match row answers all four. The line and character stay zero-based document coordinates;
 * the view adds one for the label and for navigation. The roles exist for the tests and other
 * views, not for a proxy model.
 */
struct SuSearchResultsRoles
{
    enum Role
    {
        /// QString: the absolute file path, on a group row and on a match row.
        PathRole = Qt::UserRole + 1,

        /// int: the zero-based line of the match start; invalid on a group row.
        LineRole,

        /// int: the zero-based UTF-16 character of the match start; invalid on a group row.
        CharacterRole,

        /// QString: the complete text of the match's first line; empty when unknown.
        LineTextRole,

        /// int: the match start inside LineTextRole, clamped to that line.
        MatchStartRole,

        /// int: the highlighted length inside LineTextRole; 0 when the line text is unknown.
        MatchLengthRole
    };
};

/**
 * @class SuSearchResultsModel
 * @brief The grouped rows of the Search Results panel.
 *
 * @details The model owns the presentation rules of a result: one group row per file in the
 * order the file's first match appears, matches sorted by line/character inside a group,
 * duplicate `(path, line, character)` hits collapsed, and a group label built from the
 * producer's display path (a project-qualified relative path) with the absolute path as the
 * group tooltip. The service and the producer never group, sort or count: this is the view
 * layer (services-design P4).
 *
 * Rows are one column. A group row is a top-level row with children; a match row has none.
 * The tree items carry no data of their own; the model answers from its group list by row.
 */
class GUSU_EXPORT SuSearchResultsModel : public QcwTreeModel
{
    Q_OBJECT
public:
    explicit SuSearchResultsModel(QObject* parent = nullptr);
    ~SuSearchResultsModel();

    /// Replaces every row with @p matches grouped by file.
    void setMatches(const QList<SuSearchMatch>& matches);

    /**
     * @brief Clears every row so a streaming result can start from empty.
     * @details The model is empty afterwards; appendMatches() adds the batches of one search.
     */
    void clearMatches();

    /**
     * @brief Merges @p matches into the current tree without resetting it.
     * @details Find in Files streams batches here. New files append as new group rows in
     * first-seen order; existing groups keep their order and their rows. Inside a group the
     * matches stay sorted by `(line, character, endLine, endCharacter)` and a duplicate start
     * `(path, line, character)` is dropped. Group labels/counts are refreshed once per affected
     * group, and only the inserted rows are announced (no model reset).
     */
    void appendMatches(const QList<SuSearchMatch>& matches);

    /// The number of distinct matches currently shown.
    int matchCount() const;

    /// The number of file groups currently shown.
    int fileCount() const;

    /// True when @p index names a file group row rather than a match row.
    bool isGroup(const QModelIndex& index) const;

    /// Reads the match @p index names; false for a group row or an invalid index.
    bool matchAt(const QModelIndex& index, SuSearchMatch* match) const;

    /// Every match in model order (groups in first-seen order, matches sorted per group).
    /// SuSearchResultApplier rewrites from this snapshot; the view never edits files itself.
    QList<SuSearchMatch> allMatches() const;

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    SuSearchResultsModelPrivate* impl;

    friend class SuSearchResultsModelPrivate;
    struct Group
    {
        QString path;
        QString displayPath;
        QString label;
        QList<SuSearchMatch> matches;
    };

    void insertMatchRows(int groupRow, int firstRow, int count);
    void refreshGroupLabel(int groupRow);
    static QList<SuSearchMatch> mergeMatches(const QList<SuSearchMatch>& existing,
                                             const QList<SuSearchMatch>& incoming,
                                             QList<int>* insertedRows,
                                             QList<int>* changedRows);

    QList<Group> mGroups;
    QHash<QString, int> mGroupIndexByPath;
    int mMatchCount { 0 };
    QStringList mColumnLabels;
};

QT_END_NAMESPACE
