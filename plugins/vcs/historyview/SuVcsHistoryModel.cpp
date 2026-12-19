// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsHistoryModel.h"

#include <QDateTime>
#include <QFont>
#include <QFontDatabase>
#include <QSet>

#include <utility>

QT_BEGIN_NAMESPACE

namespace
{

QString shortObjectId(const QString& id)
{
    return id.left(8);
}

QString formatDate(const QDateTime& utc, bool withSeconds)
{
    if (!utc.isValid())
    {
        return SuVcsHistoryModel::tr("unknown");
    }
    const QDateTime local = utc.toLocalTime();
    return local.toString(withSeconds ? QStringLiteral("yyyy-MM-dd HH:mm:ss") : QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString fixedPitchHtml(const QString& text)
{
    // The old History details pane used the fixed font the diff viewers use; the tooltip is
    // rich text so it can keep that font (and the label alignment the spaces produce). The text
    // is escaped first: a commit body may contain '<' or '&'.
    static const QString family = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    return QStringLiteral("<pre style=\"font-family:'%1'; margin:0;\">%2</pre>")
        .arg(family.toHtmlEscaped(), text.toHtmlEscaped());
}

QString buildCommitDetails(const SuVcsCommitEntry& entry)
{
    constexpr QLatin1Char LF { '\n' };

    QString parents;
    for (const QString& parent : entry.parents)
    {
        if (!parents.isEmpty())
        {
            parents += QLatin1Char { ' ' };
        }
        parents += shortObjectId(parent);
    }
    if (parents.isEmpty())
    {
        parents = SuVcsHistoryModel::tr("(root commit)");
    }

    const QString refs = entry.refs.isEmpty() ? SuVcsHistoryModel::tr("(none)") : entry.refs.join(QStringLiteral(", "));

    QString text;
    text += SuVcsHistoryModel::tr("commit %1").arg(entry.id) + LF;
    text += SuVcsHistoryModel::tr("Author:     %1 <%2>").arg(entry.author, entry.authorEmail) + LF;
    text += SuVcsHistoryModel::tr("AuthorDate: %1").arg(formatDate(entry.authorDate, true)) + LF;
    text += SuVcsHistoryModel::tr("Committer:  %1 <%2>").arg(entry.committer, entry.committerEmail) + LF;
    text += SuVcsHistoryModel::tr("CommitDate: %1").arg(formatDate(entry.committerDate, true)) + LF;
    text += SuVcsHistoryModel::tr("Parents:    %1").arg(parents) + LF;
    text += SuVcsHistoryModel::tr("Branches:   %1").arg(refs) + LF;
    text += LF;
    text += entry.subject + LF;
    const QString body = entry.body.trimmed();
    if (!body.isEmpty())
    {
        text += LF;
        text += body + LF;
    }
    return text;
}

} // namespace

SuVcsHistoryModel::SuVcsHistoryModel(QObject* parent) :
    QcwTableModel { parent }
{
    resetColumns({ tr("Id"), tr("Message"), tr("Author"), tr("Authored Date"), tr("Committer"), tr("Commit Date") },
                 { QcwTableDataType::String, QcwTableDataType::String, QcwTableDataType::String,
                   QcwTableDataType::String, QcwTableDataType::String, QcwTableDataType::String });
}

int SuVcsHistoryModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : mEntries.size();
}

QVariant SuVcsHistoryModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= mEntries.size() || index.column() < 0 ||
        index.column() >= ColumnCount)
    {
        return {};
    }

    const int row = index.row();
    const int col = index.column();
    const SuVcsCommitEntry& entry = mEntries.at(row);

    switch (role)
    {
    case Qt::DisplayRole:
    case Qt::EditRole:
        switch (col)
        {
        case Id:
            return entry.shortId.isEmpty() ? shortObjectId(entry.id) : entry.shortId;
        case Message:
            return entry.subject;
        case Author:
            return entry.author;
        case AuthoredDate:
            return formatDate(entry.authorDate, false);
        case Committer:
            return entry.committer;
        case CommitDate:
            return formatDate(entry.committerDate, false);
        default:
            break;
        }
        break;
    case Qt::ToolTipRole:
        switch (col)
        {
        case Id:
            // The History view has no separate details pane: the complete commit text is the
            // id cell's fixed-pitch tooltip, and Copy Commit Details puts the same text on the
            // clipboard.
            return fixedPitchHtml(buildCommitDetails(entry));
        case Message:
            return entry.subject;
        case Author:
            return entry.authorEmail;
        case AuthoredDate:
            return formatDate(entry.authorDate, true);
        case Committer:
            return entry.committerEmail;
        case CommitDate:
            return formatDate(entry.committerDate, true);
        default:
            break;
        }
        break;
    case SuVcsHistoryRoles::CommitIdRole:
        return entry.id;
    case SuVcsHistoryRoles::RefsRole:
        return entry.refs;
    case SuVcsHistoryRoles::DetailsRole:
        return buildCommitDetails(entry);
    case SuVcsHistoryRoles::EntryIndexRole:
        return row;
    case Qt::TextAlignmentRole:
        if (col == AuthoredDate || col == CommitDate)
        {
            return Qt::AlignCenter;
        }
        break;
    default:
        break;
    }

    return {};
}

QVariant SuVcsHistoryModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
    {
        switch (section)
        {
        case Id:
            return tr("Id");
        case Message:
            return tr("Message");
        case Author:
            return tr("Author");
        case AuthoredDate:
            return tr("Authored Date");
        case Committer:
            return tr("Committer");
        case CommitDate:
            return tr("Commit Date");
        default:
            break;
        }
    }
    return QcwTableModel::headerData(section, orientation, role);
}

void SuVcsHistoryModel::setCommitEntries(const QList<SuVcsCommitEntry>& entries)
{
    beginResetModel();
    mEntries = entries;
    endResetModel();
}

int SuVcsHistoryModel::appendCommitEntries(const QList<SuVcsCommitEntry>& entries)
{
    QSet<QString> known;
    known.reserve(mEntries.size() + entries.size());
    for (const SuVcsCommitEntry& entry : std::as_const(mEntries))
    {
        known.insert(entry.id);
    }

    QList<SuVcsCommitEntry> added;
    for (const SuVcsCommitEntry& entry : entries)
    {
        if (!known.contains(entry.id))
        {
            added.append(entry);
            known.insert(entry.id);
        }
    }

    if (added.isEmpty())
    {
        return 0;
    }

    const int first = mEntries.size();
    beginInsertRows(QModelIndex {}, first, first + added.size() - 1);
    mEntries.append(added);
    endInsertRows();
    return added.size();
}

void SuVcsHistoryModel::clearCommitEntries()
{
    if (mEntries.isEmpty())
    {
        return;
    }
    beginResetModel();
    mEntries.clear();
    endResetModel();
}

const SuVcsCommitEntry* SuVcsHistoryModel::entryAt(int row) const
{
    if (row < 0 || row >= mEntries.size())
    {
        return nullptr;
    }
    return &mEntries.at(row);
}

int SuVcsHistoryModel::rowOfCommit(const QString& commitId) const
{
    if (commitId.isEmpty())
    {
        return -1;
    }
    for (int row = 0; row < mEntries.size(); ++row)
    {
        if (mEntries.at(row).id == commitId)
        {
            return row;
        }
    }
    return -1;
}

int SuVcsHistoryModel::count() const
{
    return mEntries.size();
}

QString SuVcsHistoryModel::detailsText(int row) const
{
    const SuVcsCommitEntry* entry = entryAt(row);
    return entry ? buildCommitDetails(*entry) : QString {};
}

QT_END_NAMESPACE
