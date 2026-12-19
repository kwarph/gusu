// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProblemsModel.h"

#include "SuIcons.h"
#include "SuProblemVisuals.h"

#include <QDir>
#include <QIcon>

QT_BEGIN_NAMESPACE

namespace
{

QString severityText(SuProblemSeverity severity)
{
    switch (severity)
    {
    case SuProblemSeverity::Info:
        return QStringLiteral("Info");
    case SuProblemSeverity::Note:
        return QStringLiteral("Note");
    case SuProblemSeverity::Warning:
        return QStringLiteral("Warning");
    case SuProblemSeverity::Error:
        return QStringLiteral("Error");
    }
    return {};
}

/// The File cell shows the path inside its project: the Project column already names the
/// project, so repeating the project directory adds noise. The full path stays in the tooltip.
/// SuProjectCreator keeps a project's name and its directory name equal, so the closest path
/// segment carrying that name marks the project root.
QString fileDisplayPath(const SuProblem& problem)
{
    const QString path = QDir::cleanPath(QDir::fromNativeSeparators(problem.path));
    if (problem.projectName.isEmpty())
    {
        return QDir::toNativeSeparators(path);
    }

    const QStringList parts = path.split(QLatin1Char('/'));
    for (qsizetype index = parts.size() - 2; index >= 0; --index)
    {
        if (parts.at(index) == problem.projectName)
        {
            return QDir::toNativeSeparators(parts.mid(index + 1).join(QLatin1Char('/')));
        }
    }
    return QDir::toNativeSeparators(path);
}

} // namespace

SuProblemsModel::SuProblemsModel(QObject* parent) :
    QcwTableModel { parent }
{
    resetColumns({ tr("Severity"), tr("Project"), tr("File"), tr("Line"), tr("Column"), tr("Message"), tr("Code"),
                   tr("Source") },
                 { QcwTableDataType::String, QcwTableDataType::String, QcwTableDataType::String, QcwTableDataType::Int,
                   QcwTableDataType::Int, QcwTableDataType::String, QcwTableDataType::String, QcwTableDataType::String });
}

int SuProblemsModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : mGroups.size();
}

QVariant SuProblemsModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= mGroups.size() || index.column() >= ColumnCount)
    {
        return {};
    }

    const SuProblem& problem = mGroups.at(index.row()).representative;
    const int col = index.column();

    switch (role)
    {
    case Qt::DisplayRole:
        switch (col)
        {
        case Severity:
            return severityText(problem.severity);
        case File:
            return fileDisplayPath(problem);
        case Line:
            return problem.line > 0 ? QString::number(problem.line) : QString {};
        case ColumnNumber:
            return problem.column > 0 ? QString::number(problem.column) : QString {};
        case Message:
            return problem.message;
        case Code:
            return problem.code;
        case Source:
            return problem.source;
        case Project:
            return problem.projectName;
        default:
            break;
        }
        break;
    case Qt::EditRole:
        switch (col)
        {
        case Line:
            return problem.line;
        case ColumnNumber:
            return problem.column;
        default:
            return data(index, Qt::DisplayRole);
        }
    case Qt::ToolTipRole:
        switch (col)
        {
        case Message:
            return problem.message;
        case File:
            return problem.path;
        }
        break;
    case Qt::DecorationRole:
        if (col == Severity)
        {
            return SuIcons::icon(SuProblemVisuals::iconName(problem.severity),
                                 SuProblemVisuals::color(problem.severity));
        }
        break;
    case Qt::ForegroundRole:
        // Only the severity cell carries the fixed color. Tinting File/Line/Message made a
        // whole row of red text hard to read, especially in the dark theme; the icon plus the
        // colored severity word are enough.
        if (col == Severity)
        {
            return SuProblemVisuals::color(problem.severity);
        }
        break;
    case Qt::TextAlignmentRole:
        if (col == Line || col == ColumnNumber)
        {
            return static_cast<int>(Qt::AlignRight | Qt::AlignVCenter);
        }
        return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
    case Qt::UserRole:
        return problem.id;
    default:
        break;
    }

    return {};
}

Qt::ItemFlags SuProblemsModel::flags(const QModelIndex& index) const
{
    Q_UNUSED(index);
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

const SuProblem* SuProblemsModel::problemAt(int row) const
{
    if (row < 0 || row >= mGroups.size())
    {
        return nullptr;
    }
    return &mGroups.at(row).representative;
}

QList<SuProblem> SuProblemsModel::problems() const
{
    QList<SuProblem> result;
    result.reserve(mGroups.size());
    for (const Group& group : mGroups)
    {
        result.append(group.representative);
    }
    return result;
}

QString SuProblemsModel::keyFor(const SuProblem& problem) const
{
    if (!mMergeDuplicates)
    {
        return problem.id;
    }

    // Project-level diagnostics have no path; keep them apart by project name instead of
    // merging every project's identical message into one row.
    QString path = QDir::cleanPath(problem.path);
    if (path.isEmpty())
    {
        path = problem.projectName;
    }

    // The editable source/owner is deliberately not part of the key: build and clangd can report
    // the same diagnostic with different sources.
    return QStringList { path,
                         QString::number(problem.line),
                         QString::number(problem.column),
                         QString::number(problem.endLine),
                         QString::number(problem.endColumn),
                         QString::number(static_cast<int>(problem.severity)),
                         problem.code,
                         problem.message }
        .join(QChar(0x1f));
}

void SuProblemsModel::setProblems(QList<SuProblem> problems)
{
    beginResetModel();
    clearExtraData();
    for (const SuProblem& problem : problems)
    {
        if (problem.id.isEmpty() || mById.contains(problem.id))
        {
            continue;
        }
        mById.insert(problem.id, problem);
        mIdOrder.append(problem.id);
    }
    rebuildGroups();
    endResetModel();
}

void SuProblemsModel::applyChange(const SuProblemsChange& change)
{
    for (const QString& id : change.removedIds)
    {
        auto it = mById.find(id);
        if (it == mById.end())
        {
            continue;
        }
        const QString key = keyFor(it.value());
        mById.erase(it);
        mIdOrder.removeAll(id);
        removeFromGroup(id, key);
    }

    for (const SuProblem& problem : change.updated)
    {
        upsert(problem);
    }

    for (const SuProblem& problem : change.added)
    {
        upsert(problem);
    }
}

void SuProblemsModel::setMergeDuplicates(bool merge)
{
    if (mMergeDuplicates == merge)
    {
        return;
    }

    beginResetModel();
    mMergeDuplicates = merge;
    rebuildGroups();
    endResetModel();
    emit mergeDuplicatesChanged(merge);
}

bool SuProblemsModel::mergeDuplicates() const
{
    return mMergeDuplicates;
}

void SuProblemsModel::rebuildGroups()
{
    mGroups.clear();
    mGroupRows.clear();

    for (const QString& id : mIdOrder)
    {
        const SuProblem& problem = mById[id];
        const QString key = keyFor(problem);
        const int row = mGroupRows.value(key, -1);
        if (row < 0)
        {
            Group group;
            group.key = key;
            group.ids.append(id);
            group.representative = problem;
            mGroupRows.insert(key, mGroups.size());
            mGroups.append(group);
        }
        else
        {
            mGroups[row].ids.append(id);
        }
    }
}

void SuProblemsModel::insertIntoGroup(const SuProblem& problem)
{
    const QString key = keyFor(problem);
    const int row = mGroupRows.value(key, -1);
    if (row >= 0)
    {
        Group& group = mGroups[row];
        if (!group.ids.contains(problem.id))
        {
            group.ids.append(problem.id);
        }
        if (group.representative.id.isEmpty())
        {
            group.representative = problem;
            emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
        }
        return;
    }

    Group group;
    group.key = key;
    group.ids.append(problem.id);
    group.representative = problem;

    beginInsertRows(QModelIndex {}, mGroups.size(), mGroups.size());
    mGroupRows.insert(key, mGroups.size());
    mGroups.append(group);
    endInsertRows();
}

void SuProblemsModel::removeFromGroup(const QString& id, const QString& key)
{
    const int row = mGroupRows.value(key, -1);
    if (row < 0 || row >= mGroups.size())
    {
        return;
    }

    Group& group = mGroups[row];
    group.ids.removeAll(id);
    if (group.ids.isEmpty())
    {
        beginRemoveRows(QModelIndex {}, row, row);
        mGroups.removeAt(row);
        mGroupRows.remove(key);
        for (int index = row; index < mGroups.size(); ++index)
        {
            mGroupRows[mGroups[index].key] = index;
        }
        endRemoveRows();
        return;
    }

    if (group.representative.id == id)
    {
        group.representative = mById.value(group.ids.first());
        emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
    }
}

void SuProblemsModel::upsert(const SuProblem& problem)
{
    if (problem.id.isEmpty())
    {
        return;
    }

    auto it = mById.find(problem.id);
    if (it == mById.end())
    {
        mById.insert(problem.id, problem);
        mIdOrder.append(problem.id);
        insertIntoGroup(problem);
        return;
    }

    const QString oldKey = keyFor(it.value());
    const QString newKey = keyFor(problem);
    if (oldKey == newKey)
    {
        it.value() = problem;
        const int row = mGroupRows.value(newKey, -1);
        if (row >= 0 && mGroups[row].representative.id == problem.id)
        {
            mGroups[row].representative = problem;
            emit dataChanged(index(row, 0), index(row, ColumnCount - 1));
        }
        return;
    }

    removeFromGroup(problem.id, oldKey);
    it.value() = problem;
    insertIntoGroup(problem);
}

QT_END_NAMESPACE
