// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuVcsChangesModel: grouping, counts, roles, ordering and the in-place update contract.

#include "SuVcsChangesModel.h"
#include "SuVcsStatusColors.h"

#include <QAbstractItemModel>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QPersistentModelIndex>
#include <QString>
#include <QStringList>
#include <QTextStream>

namespace
{

int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

SuVcsFileStatus file(const QString& path,
                     SuVcsChangeKind staged = SuVcsChangeKind::Untouched,
                     SuVcsChangeKind unstaged = SuVcsChangeKind::Untouched,
                     const QString& originalPath = {},
                     bool conflict = false,
                     bool directory = false)
{
    SuVcsFileStatus status;
    status.path = path;
    status.originalPath = originalPath;
    status.staged = staged;
    status.unstaged = unstaged;
    status.conflict = conflict;
    status.directory = directory;
    return status;
}

SuVcsRepositoryStatus status(const QString& root, const QString& name, const QList<SuVcsFileStatus>& files = {})
{
    SuVcsRepositoryStatus value;
    value.root = root;
    value.name = name;
    value.metadataDir = QDir { root }.filePath(QStringLiteral(".git"));
    value.branch = QStringLiteral("main");
    value.head = QStringLiteral("0123456789abcdef");
    value.files = files;
    return value;
}

QModelIndex repositoryIndex(const SuVcsChangesModel& model, const QString& root)
{
    for (int row = 0; row < model.rowCount(); ++row)
    {
        const QModelIndex index = model.index(row, 0);
        if (QDir::cleanPath(index.data(SuVcsChangesRoles::RepositoryRootRole).toString()) == QDir::cleanPath(root))
        {
            return index;
        }
    }
    return {};
}

int groupRow(const SuVcsChangesModel& model, const QModelIndex& repository, SuVcsChangesArea area)
{
    for (int row = 0; row < model.rowCount(repository); ++row)
    {
        const QModelIndex index = model.index(row, 0, repository);
        if (index.data(SuVcsChangesRoles::IsGroupRole).toBool() &&
            index.data(SuVcsChangesRoles::AreaRole).toInt() == int(area))
        {
            return row;
        }
    }
    return -1;
}

QModelIndex groupIndex(const SuVcsChangesModel& model, const QModelIndex& repository, SuVcsChangesArea area)
{
    const int row = groupRow(model, repository, area);
    return row >= 0 ? model.index(row, 0, repository) : QModelIndex {};
}

QStringList fileDisplays(const SuVcsChangesModel& model, const QModelIndex& group)
{
    QStringList result;
    for (int row = 0; row < model.rowCount(group); ++row)
    {
        result.append(model.index(row, 0, group).data(Qt::DisplayRole).toString());
    }
    return result;
}

bool hasFile(const SuVcsChangesModel& model, const QModelIndex& group, const QString& suffix)
{
    for (const QString& display : fileDisplays(model, group))
    {
        if (display.endsWith(suffix))
        {
            return true;
        }
    }
    return false;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-changes-model-test"));

    const QString root = QDir { QStringLiteral("/work/gusu") }.absolutePath();
    const QString otherRoot = QDir { QStringLiteral("/work/other") }.absolutePath();

    SuVcsChangesModel model;
    int resets = 0;
    QObject::connect(&model, &QAbstractItemModel::modelReset, &model, [&resets]()
    {
        ++resets;
    });

    // --- Grouping, counts and roles -------------------------------------------------------
    SuVcsRepositoryStatus snapshot = status(root, QStringLiteral("gusu"));
    snapshot.ahead = 2;
    snapshot.behind = 1;
    snapshot.files = {
        file(QStringLiteral("src/main.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified),
        file(QStringLiteral("src/new.cpp"), SuVcsChangeKind::Added),
        file(QStringLiteral("src/both.cpp"), SuVcsChangeKind::Modified, SuVcsChangeKind::Modified),
        file(QStringLiteral("src/renamed.cpp"), SuVcsChangeKind::Renamed, SuVcsChangeKind::Untouched,
             QStringLiteral("src/old.cpp")),
        file(QStringLiteral("build-untracked"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Untracked, {}, false,
             true),
        file(QStringLiteral("src/merge.cpp"), SuVcsChangeKind::Unmerged, SuVcsChangeKind::Unmerged, {}, true),
        file(QStringLiteral("src/deleted.cpp"), SuVcsChangeKind::Deleted),
    };
    model.setStatus(snapshot);

    check(model.repositoryCount() == 1, QStringLiteral("one repository row is shown"));
    check(model.changeCount() == 6, QStringLiteral("six unique non-conflict files are counted"));
    check(model.conflictCount() == 1, QStringLiteral("one conflict is counted"));
    check(model.errorCount() == 0 && model.truncatedCount() == 0,
          QStringLiteral("a clean snapshot has no error or truncation note"));

    const QModelIndex repository = repositoryIndex(model, root);
    check(repository.isValid(), QStringLiteral("the repository row is reachable"));
    check(repository.data(Qt::DisplayRole).toString() == QStringLiteral("gusu — main ↑2 ↓1"),
          QStringLiteral("the repository row shows name, branch, ahead and behind"));
    check(repository.data(SuVcsChangesRoles::RepositoryRootRole).toString() == root,
          QStringLiteral("the repository row carries its root"));
    check(!repository.data(SuVcsChangesRoles::IsGroupRole).toBool(),
          QStringLiteral("a repository row is not a group row"));
    check(model.operationSummary().isEmpty(), QStringLiteral("a clean repository has no operation summary"));

    snapshot.operation = SuVcsOperation::Merge;
    model.setStatus(snapshot);
    check(repository.data(Qt::DisplayRole).toString() ==
              QStringLiteral("gusu — main ↑2 ↓1 · Merge in progress"),
          QStringLiteral("the repository row shows the merge state; got: %1")
              .arg(repository.data(Qt::DisplayRole).toString()));
    check(repository.data(SuVcsChangesRoles::ToolTipRole)
              .toString()
              .contains(QStringLiteral("Operation: Merge in progress")),
          QStringLiteral("the repository tooltip explains the operation"));
    check(model.operationSummary() == QStringLiteral("Merge in progress"),
          QStringLiteral("the model summarizes the active operation"));
    snapshot.operation = SuVcsOperation::None;
    model.setStatus(snapshot);
    check(model.operationSummary().isEmpty() &&
              repository.data(Qt::DisplayRole).toString() == QStringLiteral("gusu — main ↑2 ↓1"),
          QStringLiteral("finishing the operation removes the banner"));

    const QModelIndex conflicts = groupIndex(model, repository, SuVcsChangesArea::Conflict);
    const QModelIndex staged = groupIndex(model, repository, SuVcsChangesArea::Staged);
    const QModelIndex changes = groupIndex(model, repository, SuVcsChangesArea::Unstaged);
    check(conflicts.isValid() && staged.isValid() && changes.isValid(), QStringLiteral("all three groups are present"));
    check(groupRow(model, repository, SuVcsChangesArea::Conflict) == 0 &&
              groupRow(model, repository, SuVcsChangesArea::Staged) == 1 &&
              groupRow(model, repository, SuVcsChangesArea::Unstaged) == 2,
          QStringLiteral("the groups keep the fixed conflict/staged/changes order"));

    check(conflicts.data(Qt::DisplayRole).toString() == QStringLiteral("Merge Conflicts (1)"),
          QStringLiteral("the conflict group shows its label and count"));
    check(staged.data(Qt::DisplayRole).toString() == QStringLiteral("Staged Changes (4)"),
          QStringLiteral("the staged group shows its label and count"));
    check(changes.data(Qt::DisplayRole).toString() == QStringLiteral("Changes (3)"),
          QStringLiteral("the changes group shows its label and count"));
    check(conflicts.data(SuVcsChangesRoles::IsGroupRole).toBool(), QStringLiteral("a group row reports IsGroupRole"));
    check(conflicts.data(SuVcsChangesRoles::AreaRole).toInt() == int(SuVcsChangesArea::Conflict),
          QStringLiteral("the conflict group reports its area"));

    const QStringList conflictRows = fileDisplays(model, conflicts);
    check(conflictRows.size() == 1 && conflictRows.first() == QStringLiteral("!  src/merge.cpp"),
          QStringLiteral("the conflicted file appears once in the conflict group"));
    check(!hasFile(model, staged, QStringLiteral("src/merge.cpp")),
          QStringLiteral("a conflicted file does not appear in the staged group"));
    check(!hasFile(model, changes, QStringLiteral("src/merge.cpp")),
          QStringLiteral("a conflicted file does not appear in the changes group"));

    check(fileDisplays(model, staged) ==
              QStringList { QStringLiteral("M  src/both.cpp"), QStringLiteral("D  src/deleted.cpp"),
                            QStringLiteral("A  src/new.cpp"), QStringLiteral("R  src/renamed.cpp") },
          QStringLiteral("the staged group is sorted by path with its letters"));
    check(fileDisplays(model, changes) == QStringList { QStringLiteral("U  build-untracked/"),
                                                        QStringLiteral("M  src/both.cpp"),
                                                        QStringLiteral("M  src/main.cpp") },
          QStringLiteral("the changes group is sorted and keeps the untracked directory slash"));
    check(hasFile(model, staged, QStringLiteral("src/both.cpp")) &&
              hasFile(model, changes, QStringLiteral("src/both.cpp")),
          QStringLiteral("a file with both sides appears in both groups"));

    const QModelIndex renamed = model.index(3, 0, staged);
    check(renamed.data(SuVcsChangesRoles::PathRole).toString() ==
              QDir { root }.absoluteFilePath(QStringLiteral("src/renamed.cpp")),
          QStringLiteral("a file row carries its absolute path"));
    check(renamed.data(SuVcsChangesRoles::OriginalPathRole).toString() ==
              QDir { root }.absoluteFilePath(QStringLiteral("src/old.cpp")),
          QStringLiteral("a renamed file row carries its absolute original path"));
    check(renamed.data(SuVcsChangesRoles::StatusRole).toInt() == int(SuVcsChangeKind::Renamed),
          QStringLiteral("a file row reports the kind it displays"));
    check(renamed.data(Qt::ForegroundRole).value<QColor>() == SuVcsStatusColors::accent(SuVcsSummaryStatus::Renamed),
          QStringLiteral("a renamed row uses the shared VCS accent"));
    check(renamed.data(SuVcsChangesRoles::ToolTipRole).toString().contains(QStringLiteral("Original:")) &&
              renamed.data(SuVcsChangesRoles::ToolTipRole).toString().contains(QStringLiteral("Branch: main")),
          QStringLiteral("the file tooltip names the original path and branch"));
    check(renamed.data(SuVcsChangesRoles::AreaRole).toInt() == int(SuVcsChangesArea::Staged),
          QStringLiteral("a file row reports its area"));

    const QModelIndex mainFile = model.index(2, 0, changes);
    check(mainFile.data(Qt::DisplayRole).toString() == QStringLiteral("M  src/main.cpp"),
          QStringLiteral("an unstaged modification shows M"));
    check(mainFile.data(Qt::ForegroundRole).value<QColor>() == SuVcsStatusColors::accent(SuVcsSummaryStatus::Modified),
          QStringLiteral("a modified row uses the shared VCS accent"));
    check(model.index(0, 0, conflicts).data(Qt::ForegroundRole).value<QColor>() ==
              SuVcsStatusColors::accent(SuVcsSummaryStatus::Conflicted),
          QStringLiteral("a conflict row uses the shared conflict accent"));
    check(model.index(0, 0, changes).data(Qt::ForegroundRole).value<QColor>() ==
              SuVcsStatusColors::accent(SuVcsSummaryStatus::New),
          QStringLiteral("an untracked directory row uses the shared new-file accent"));

    // --- In-place update keeps row identity and expansion ---------------------------------
    resets = 0;
    const QPersistentModelIndex persistentRepository = repository;
    const QPersistentModelIndex persistentChanges = changes;
    const QPersistentModelIndex persistentMain = mainFile;

    SuVcsRepositoryStatus updated = snapshot;
    updated.files = {
        file(QStringLiteral("src/main.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Deleted),
        file(QStringLiteral("src/new.cpp"), SuVcsChangeKind::Added),
        file(QStringLiteral("src/both.cpp"), SuVcsChangeKind::Modified, SuVcsChangeKind::Modified),
        file(QStringLiteral("src/renamed.cpp"), SuVcsChangeKind::Renamed, SuVcsChangeKind::Untouched,
             QStringLiteral("src/old.cpp")),
        file(QStringLiteral("build-untracked"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Untracked, {}, false,
             true),
        file(QStringLiteral("src/merge.cpp"), SuVcsChangeKind::Unmerged, SuVcsChangeKind::Unmerged, {}, true),
        file(QStringLiteral("src/deleted.cpp"), SuVcsChangeKind::Deleted),
        file(QStringLiteral("src/added.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Untracked),
    };
    model.setStatus(updated);

    check(resets == 0, QStringLiteral("an update does not reset the model"));
    check(persistentRepository.isValid() && persistentChanges.isValid() && persistentMain.isValid(),
          QStringLiteral("the repository, group and unchanged file keep their identity"));
    check(persistentChanges.data(Qt::DisplayRole).toString() == QStringLiteral("Changes (4)"),
          QStringLiteral("the group count follows the file set without replacing the group row"));
    check(persistentMain.data(Qt::DisplayRole).toString() == QStringLiteral("D  src/main.cpp"),
          QStringLiteral("the changed file row updates in place"));
    check(hasFile(model, persistentChanges, QStringLiteral("src/added.cpp")),
          QStringLiteral("a new file is inserted into the existing group"));
    check(model.changeCount() == 7, QStringLiteral("the unique change count follows the update"));

    // --- A clean snapshot hides the repository row ----------------------------------------
    model.setRepositories({ SuVcsRepository {
        root, QDir { root }.filePath(QStringLiteral(".git")), QStringLiteral("gusu"), { QStringLiteral("gusu") } } });
    model.setStatus(status(root, QStringLiteral("gusu")));
    check(model.repositoryCount() == 0, QStringLiteral("a clean repository has no row"));
    check(model.knownRepositoryCount() == 1, QStringLiteral("a clean repository stays known"));
    check(!persistentRepository.isValid(), QStringLiteral("the removed row's persistent index dies"));

    // --- A mapping-only change relabels the surviving row in place ------------------------
    model.setStatus(snapshot);
    model.setRepositories({ SuVcsRepository {
        root, QDir { root }.filePath(QStringLiteral(".git")), QStringLiteral("renamed-project"), {} } });
    check(
        model.repositoryCount() == 1 &&
            repositoryIndex(model, root).data(Qt::DisplayRole).toString().startsWith(QStringLiteral("renamed-project")),
        QStringLiteral("a mapping-only repositoriesChanged updates the label in place"));

    model.setRepositories(
        { SuVcsRepository { root, QDir { root }.filePath(QStringLiteral(".git")), QStringLiteral("gusu"), {} } });
    model.setStatus(snapshot);

    // --- Unrelated repository updates keep the other rows ---------------------------------
    model.setStatus(
        status(otherRoot, QStringLiteral("other"),
               { file(QStringLiteral("other.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified) }));
    check(model.repositoryCount() == 2, QStringLiteral("two repositories are shown"));
    check(repositoryIndex(model, root).data(Qt::DisplayRole).toString().startsWith(QStringLiteral("gusu")),
          QStringLiteral("the repositories are ordered by name"));
    check(repositoryIndex(model, otherRoot).data(Qt::DisplayRole).toString().startsWith(QStringLiteral("other")),
          QStringLiteral("the second repository follows"));

    const QPersistentModelIndex otherGroup =
        groupIndex(model, repositoryIndex(model, otherRoot), SuVcsChangesArea::Unstaged);
    model.setStatus(snapshot);
    check(otherGroup.isValid(), QStringLiteral("updating one repository keeps the other repository's rows"));

    // --- Repository removal and ordering ---------------------------------------------------
    model.removeRepository(otherRoot);
    check(model.repositoryCount() == 1 && !repositoryIndex(model, otherRoot).isValid(),
          QStringLiteral("removeRepository drops the group and its rows"));
    check(model.knownRepositoryCount() == 1, QStringLiteral("removeRepository forgets the root"));

    SuVcsChangesModel ordered;
    ordered.setStatus(status(QStringLiteral("/work/zeta"), QStringLiteral("zeta"),
                             { file(QStringLiteral("B.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified) }));
    ordered.setStatus(status(QStringLiteral("/work/Alpha"), QStringLiteral("Alpha"),
                             { file(QStringLiteral("a.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified) }));
    check(ordered.rowCount() == 2 &&
              ordered.index(0, 0).data(Qt::DisplayRole).toString().startsWith(QStringLiteral("Alpha")) &&
              ordered.index(1, 0).data(Qt::DisplayRole).toString().startsWith(QStringLiteral("zeta")),
          QStringLiteral("repositories are ordered case-insensitively by name"));

    const QModelIndex alpha = ordered.index(0, 0);
    const QModelIndex alphaChanges = groupIndex(ordered, alpha, SuVcsChangesArea::Unstaged);
    ordered.setStatus(status(QStringLiteral("/work/Alpha"), QStringLiteral("Alpha"),
                             { file(QStringLiteral("B.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified) }));
    check(fileDisplays(ordered, alphaChanges).first().endsWith(QStringLiteral("B.cpp")),
          QStringLiteral("file order is stable across an update"));

    // --- Error and truncated notes ---------------------------------------------------------
    SuVcsChangesModel notes;
    SuVcsRepositoryStatus failed =
        status(QStringLiteral("/work/broken"), QStringLiteral("broken"),
               { file(QStringLiteral("x.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified) });
    failed.error = QStringLiteral("fatal: a bad thing\nsecond line");
    failed.truncated = true;
    notes.setStatus(failed);
    check(notes.errorCount() == 1 && notes.truncatedCount() == 1,
          QStringLiteral("an error and a truncated snapshot are counted"));
    const QModelIndex broken = notes.index(0, 0);
    check(notes.rowCount(broken) == 3, QStringLiteral("the error and truncation notes precede the group"));
    check(notes.index(0, 0, broken).data(Qt::DisplayRole).toString() == QStringLiteral("Error: fatal: a bad thing"),
          QStringLiteral("the error note shows the first line"));
    check(notes.index(0, 0, broken)
              .data(SuVcsChangesRoles::ToolTipRole)
              .toString()
              .contains(QStringLiteral("second line")),
          QStringLiteral("the error note tooltip keeps the full text"));
    check(notes.index(1, 0, broken).data(Qt::DisplayRole).toString().startsWith(QStringLiteral("Status truncated")),
          QStringLiteral("the truncation note follows the error note"));
    check(notes.index(2, 0, broken).data(SuVcsChangesRoles::AreaRole).toInt() == int(SuVcsChangesArea::Unstaged),
          QStringLiteral("the group follows the notes"));

    SuVcsRepositoryStatus recovered =
        status(QStringLiteral("/work/broken"), QStringLiteral("broken"),
               { file(QStringLiteral("x.cpp"), SuVcsChangeKind::Untouched, SuVcsChangeKind::Modified) });
    notes.setStatus(recovered);
    check(notes.errorCount() == 0 && notes.truncatedCount() == 0 && notes.rowCount(notes.index(0, 0)) == 1,
          QStringLiteral("clearing the error and truncation removes both notes"));

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
