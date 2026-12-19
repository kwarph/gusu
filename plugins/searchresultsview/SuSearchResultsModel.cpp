// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSearchResultsModel.h"

#include <QcwTreeItem.h>

#include <QHash>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{

bool startsBefore(const SuSearchMatch& left, const SuSearchMatch& right)
{
    if (left.range.start.line != right.range.start.line)
    {
        return left.range.start.line < right.range.start.line;
    }
    if (left.range.start.character != right.range.start.character)
    {
        return left.range.start.character < right.range.start.character;
    }
    if (left.range.end.line != right.range.end.line)
    {
        return left.range.end.line < right.range.end.line;
    }
    return left.range.end.character < right.range.end.character;
}

bool sameStart(const SuSearchMatch& left, const SuSearchMatch& right)
{
    return left.range.start.line == right.range.start.line && left.range.start.character == right.range.start.character;
}

} // namespace

class SuSearchResultsModelPrivate
{
public:
    struct Group
    {
        QString path;
        QString displayPath;
        QString label;
        QList<SuSearchMatch> matches;
    };

public:
    explicit SuSearchResultsModelPrivate(SuSearchResultsModel* interface);

    void insertMatchRows(int groupRow, int firstRow, int count);
    void refreshGroupLabel(int groupRow);
    static QList<SuSearchMatch> mergeMatches(const QList<SuSearchMatch>& existing,
                                             const QList<SuSearchMatch>& incoming,
                                             QList<int>* insertedRows,
                                             QList<int>* changedRows);

public:
    SuSearchResultsModel* owner;
    QList<Group> groups;
    QHash<QString, int> groupIndexByPath;
    int matchCount { 0 };
    QStringList columnLabels { SuSearchResultsModel::tr("Location") };
};

// -----------------------------------------------------------------------------

SuSearchResultsModel::SuSearchResultsModel(QObject* parent) :
    QcwTreeModel { parent }, impl { new SuSearchResultsModelPrivate { this } }
{
}

void SuSearchResultsModel::clearMatches()
{
    clearData();
}

void SuSearchResultsModel::appendMatches(const QList<SuSearchMatch>& matches)
{
    if (matches.isEmpty())
    {
        return;
    }

    // One group per file, in the order the file first appears in this batch. Grouping first
    // also collapses repeated paths inside one batch.
    QHash<QString, QList<SuSearchMatch>> incomingByPath;
    QStringList order;
    for (const SuSearchMatch& match : matches)
    {
        if (match.path.isEmpty())
        {
            continue;
        }

        auto incoming = incomingByPath.find(match.path);
        if (incoming == incomingByPath.end())
        {
            order.append(match.path);
            incomingByPath.insert(match.path, { match });
        }
        else
        {
            incoming->append(match);
        }
    }

    for (const QString& path : order)
    {
        const QList<SuSearchMatch> incoming = incomingByPath.value(path);
        const auto known = impl->groupIndexByPath.constFind(path);
        if (known == impl->groupIndexByPath.constEnd())
        {
            SuSearchResultsModelPrivate::Group group;
            group.path = path;
            for (const SuSearchMatch& match : incoming)
            {
                if (!match.displayPath.isEmpty())
                {
                    group.displayPath = match.displayPath;
                    break;
                }
            }

            QList<int> insertedRows;
            group.matches = impl->mergeMatches({}, incoming, &insertedRows, nullptr);
            if (group.matches.isEmpty())
            {
                continue;
            }

            const int groupRow = impl->groups.size();
            beginInsertRows(QModelIndex(), groupRow, groupRow);
            impl->groups.append(group);
            impl->groupIndexByPath.insert(path, groupRow);
            if (QcwTreeItem* root = rootItem())
            {
                root->insertChild(groupRow, createItem());
            }
            endInsertRows();

            impl->insertMatchRows(groupRow, 0, group.matches.size());
            impl->matchCount += group.matches.size();
            impl->refreshGroupLabel(groupRow);
            continue;
        }

        const int groupRow = known.value();
        auto& group = impl->groups[groupRow];
        if (group.displayPath.isEmpty())
        {
            for (const SuSearchMatch& match : incoming)
            {
                if (!match.displayPath.isEmpty())
                {
                    group.displayPath = match.displayPath;
                    break;
                }
            }
        }

        QList<int> insertedRows;
        QList<int> changedRows;
        group.matches = impl->mergeMatches(group.matches, incoming, &insertedRows, &changedRows);

        // Coalesce contiguous insertions so a batch announces one range per run.
        int runStart = -1;
        int previous = -1;
        for (int row : insertedRows)
        {
            if (runStart < 0)
            {
                runStart = row;
                previous = row;
            }
            else if (row == previous + 1)
            {
                previous = row;
            }
            else
            {
                impl->insertMatchRows(groupRow, runStart, previous - runStart + 1);
                runStart = row;
                previous = row;
            }
        }
        if (runStart >= 0)
        {
            impl->insertMatchRows(groupRow, runStart, previous - runStart + 1);
        }

        impl->matchCount += insertedRows.size();
        impl->refreshGroupLabel(groupRow);

        for (int row : changedRows)
        {
            const QModelIndex changed = index(row, 0, index(groupRow, 0));
            emit dataChanged(changed, changed, { Qt::DisplayRole, Qt::ToolTipRole });
        }
    }
}

SuSearchResultsModel::~SuSearchResultsModel()
{
    delete impl;
}

void SuSearchResultsModel::setMatches(const QList<SuSearchMatch>& matches)
{
    clearData();

    QHash<QString, int> groupIndexByPath;
    for (const SuSearchMatch& match : matches)
    {
        if (match.path.isEmpty())
        {
            continue;
        }

        int groupIndex = 0;
        const auto existing = groupIndexByPath.constFind(match.path);
        if (existing == groupIndexByPath.constEnd())
        {
            groupIndex = impl->groups.size();
            groupIndexByPath.insert(match.path, groupIndex);
            SuSearchResultsModelPrivate::Group group;
            group.path = match.path;
            group.displayPath = match.displayPath;
            impl->groups.append(group);
        }
        else
        {
            groupIndex = existing.value();
            if (impl->groups[groupIndex].displayPath.isEmpty() && !match.displayPath.isEmpty())
            {
                impl->groups[groupIndex].displayPath = match.displayPath;
            }
        }

        impl->groups[groupIndex].matches.append(match);
    }

    // The group label is the producer's display path (normally project-qualified relative),
    // with the absolute path as a fallback. It is unique by construction, so two files that
    // share a name stay distinguishable. Each group is sorted and deduplicated here.
    for (auto& group : impl->groups)
    {
        std::sort(group.matches.begin(), group.matches.end(), startsBefore);

        QList<SuSearchMatch> distinct;
        for (const SuSearchMatch& match : group.matches)
        {
            if (!distinct.isEmpty() && sameStart(distinct.last(), match))
            {
                continue;
            }
            distinct.append(match);
        }
        group.matches = distinct;
    }

    impl->groupIndexByPath.clear();
    for (int row = 0; row < impl->groups.size(); ++row)
    {
        auto& group = impl->groups[row];
        const QString name = group.displayPath.isEmpty() ? group.path : group.displayPath;
        group.label = QStringLiteral("%1 (%2)").arg(name).arg(group.matches.size());
        impl->matchCount += group.matches.size();
        impl->groupIndexByPath.insert(group.path, row);
    }

    // mGroups is complete before the rows become visible, so data() never sees a row without
    // its group.
    for (int row = 0; row < impl->groups.size(); ++row)
    {
        insertRows(row, 1);
        const int count = impl->groups.at(row).matches.size();
        if (count > 0)
        {
            insertRows(0, count, index(row, 0));
        }
    }
}

int SuSearchResultsModel::matchCount() const
{
    return impl->matchCount;
}

int SuSearchResultsModel::fileCount() const
{
    return impl->groups.size();
}

QList<SuSearchMatch> SuSearchResultsModel::allMatches() const
{
    QList<SuSearchMatch> result;
    result.reserve(impl->matchCount);
    for (const SuSearchResultsModelPrivate::Group& group : impl->groups)
    {
        result.append(group.matches);
    }
    return result;
}

bool SuSearchResultsModel::isGroup(const QModelIndex& index) const
{
    return index.isValid() && !index.parent().isValid() && index.row() >= 0 && index.row() < impl->groups.size();
}

bool SuSearchResultsModel::matchAt(const QModelIndex& index, SuSearchMatch* match) const
{
    if (!index.isValid() || !index.parent().isValid() || !match)
    {
        return false;
    }

    const int groupRow = index.parent().row();
    if (groupRow < 0 || groupRow >= impl->groups.size())
    {
        return false;
    }

    const auto& group = impl->groups.at(groupRow);
    if (index.row() < 0 || index.row() >= group.matches.size())
    {
        return false;
    }

    *match = group.matches.at(index.row());
    return true;
}

QVariant SuSearchResultsModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() != 0)
    {
        return {};
    }

    if (!index.parent().isValid())
    {
        if (index.row() < 0 || index.row() >= impl->groups.size())
        {
            return {};
        }

        const auto& group = impl->groups.at(index.row());
        switch (role)
        {
        case Qt::DisplayRole:
            return group.label;
        case Qt::ToolTipRole:
            return group.path;
        case SuSearchResultsRoles::PathRole:
            return group.path;
        default:
            return {};
        }
    }

    SuSearchMatch match;
    if (!matchAt(index, &match))
    {
        return {};
    }

    const QString location =
        QStringLiteral("%1:%2").arg(match.range.start.line + 1).arg(match.range.start.character + 1);

    switch (role)
    {
    case Qt::DisplayRole:
        return match.lineText.isEmpty() ? location : location + QStringLiteral("  ") + match.lineText;
    case Qt::ToolTipRole:
        return match.lineText.isEmpty() ? QVariant { match.path } : QVariant { match.lineText };
    case SuSearchResultsRoles::PathRole:
        return match.path;
    case SuSearchResultsRoles::LineRole:
        return match.range.start.line;
    case SuSearchResultsRoles::CharacterRole:
        return match.range.start.character;
    case SuSearchResultsRoles::LineTextRole:
        return match.lineText;
    case SuSearchResultsRoles::MatchStartRole:
    {
        if (match.lineText.isEmpty())
        {
            return {};
        }
        return qBound(0, match.range.start.character, match.lineText.size());
    }
    case SuSearchResultsRoles::MatchLengthRole:
    {
        if (match.lineText.isEmpty())
        {
            return {};
        }

        const int start = qBound(0, match.range.start.character, match.lineText.size());
        const int endCharacter =
            match.range.end.line == match.range.start.line ? match.range.end.character : match.lineText.size();
        return qBound(0, endCharacter - start, match.lineText.size() - start);
    }
    default:
        return {};
    }
}

QcwTreeItem* SuSearchResultsModel::createItem() const
{
    return new QcwTreeItem;
}

const QStringList& SuSearchResultsModel::columnLabels() const
{
    return impl->columnLabels;
}

void SuSearchResultsModel::clearExtraData()
{
    impl->groups.clear();
    impl->groupIndexByPath.clear();
    impl->matchCount = 0;
}

// -----------------------------------------------------------------------------

SuSearchResultsModelPrivate::SuSearchResultsModelPrivate(SuSearchResultsModel* interface) :
    owner { interface }
{
}

void SuSearchResultsModelPrivate::insertMatchRows(int groupRow, int firstRow, int count)
{
    if (count <= 0 || groupRow < 0 || groupRow >= groups.size())
    {
        return;
    }

    const QModelIndex groupIndex = owner->index(groupRow, 0);
    owner->beginInsertRows(groupIndex, firstRow, firstRow + count - 1);
    QcwTreeItem* parentItem = owner->itemForIndex(groupIndex);
    if (parentItem)
    {
        for (int offset = 0; offset < count; ++offset)
        {
            parentItem->insertChild(firstRow + offset, owner->createItem());
        }
    }
    owner->endInsertRows();
}

void SuSearchResultsModelPrivate::refreshGroupLabel(int groupRow)
{
    if (groupRow < 0 || groupRow >= groups.size())
    {
        return;
    }

    Group& group = groups[groupRow];
    const QString name = group.displayPath.isEmpty() ? group.path : group.displayPath;
    const QString label = QStringLiteral("%1 (%2)").arg(name).arg(group.matches.size());
    if (group.label == label)
    {
        return;
    }

    group.label = label;
    emit owner->dataChanged(owner->index(groupRow, 0), owner->index(groupRow, 0), { Qt::DisplayRole });
}

QList<SuSearchMatch> SuSearchResultsModelPrivate::mergeMatches(const QList<SuSearchMatch>& existing,
                                                               const QList<SuSearchMatch>& incoming,
                                                               QList<int>* insertedRows,
                                                               QList<int>* changedRows)
{
    QList<SuSearchMatch> sortedIncoming = incoming;
    std::sort(sortedIncoming.begin(), sortedIncoming.end(), startsBefore);

    QList<SuSearchMatch> merged;
    merged.reserve(existing.size() + sortedIncoming.size());

    int existingIndex = 0;
    int incomingIndex = 0;
    while (existingIndex < existing.size() || incomingIndex < sortedIncoming.size())
    {
        const bool takeExisting = incomingIndex >= sortedIncoming.size() ||
                                  (existingIndex < existing.size() &&
                                   (sameStart(existing.at(existingIndex), sortedIncoming.at(incomingIndex)) ||
                                    startsBefore(existing.at(existingIndex), sortedIncoming.at(incomingIndex))));

        const SuSearchMatch candidate = takeExisting ? existing.at(existingIndex) : sortedIncoming.at(incomingIndex);
        const bool isNew = !takeExisting;
        if (takeExisting)
        {
            ++existingIndex;
        }
        else
        {
            ++incomingIndex;
        }

        if (!merged.isEmpty() && sameStart(merged.last(), candidate))
        {
            SuSearchMatch& kept = merged.last();
            bool changed = false;
            if (kept.lineText.isEmpty() && !candidate.lineText.isEmpty())
            {
                kept.lineText = candidate.lineText;
                changed = true;
            }
            if (kept.displayPath.isEmpty() && !candidate.displayPath.isEmpty())
            {
                kept.displayPath = candidate.displayPath;
                changed = true;
            }
            if (changed && changedRows)
            {
                changedRows->append(merged.size() - 1);
            }
            continue;
        }

        merged.append(candidate);
        if (isNew && insertedRows)
        {
            insertedRows->append(merged.size() - 1);
        }
    }

    return merged;
}

QT_END_NAMESPACE
