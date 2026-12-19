// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuProjectFileOperations: rename/copy/move/remove against a temporary directory, with a
// recording sink standing in for the editor service.

#include "SuPathChangeSink.h"
#include "SuProjectFileOperations.h"
#include "SuProjectIncludeSync.h"
#include "SuProjectResourceSink.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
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

bool writeFile(const QString& path, const QByteArray& bytes)
{
    QDir {}.mkpath(QFileInfo { path }.absolutePath());
    QFile file { path };
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(bytes) == bytes.size();
}

class RecordingSink : public SuPathChangeSink
{
public:
    void prepareRemoval(const QStringList& paths, std::function<void(bool)> done) override
    {
        ++prepareCalls;
        prepared = paths;
        done(allow);
    }

    void pathsMoved(const QString& oldPath, const QString& newPath) override
    {
        moves.append(oldPath + QStringLiteral("->") + newPath);
    }

    void pathsRemoved(const QStringList& paths) override
    {
        removed = paths;
    }

    bool allow { true };
    int prepareCalls { 0 };
    QStringList prepared;
    QStringList moves;
    QStringList removed;
};

/// Records what the build-file synchronizer would receive. The contract is "files, with a
/// removed directory expanded before deletion".
class RecordingResourceSink : public SuProjectResourceSink
{
public:
    void pathsCreated(const QStringList& paths) override
    {
        created += paths;
    }

    void pathsMoved(const QString& oldPath, const QString& newPath) override
    {
        moves.append(oldPath + QStringLiteral("->") + newPath);
    }

    void pathsRemoved(const QStringList& paths) override
    {
        removed += paths;
    }

    QStringList created;
    QStringList moves;
    QStringList removed;
};

class RecordingIncludeSync : public SuProjectIncludeSync
{
public:
    void pathsMoved(const QString& oldPath, const QString& newPath) override
    {
        moves.append(oldPath + QStringLiteral("->") + newPath);
    }

    QStringList moves;
};

QString joined(const QStringList& values)
{
    return values.join(QLatin1Char { ',' });
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-project-file-operations-test"));

    QTemporaryDir directory;
    if (!directory.isValid())
    {
        QTextStream { stderr } << "FAIL: cannot create a temporary directory\n";
        return 1;
    }

    const QString root = directory.path();
    const QString file = root + QStringLiteral("/file.txt");
    check(writeFile(file, QByteArray { "hello" }), QStringLiteral("the fixture file is written"));

    RecordingSink sink;
    SuProjectFileOperations operations { &sink };
    RecordingIncludeSync includeSync;
    operations.setIncludeSync(&includeSync);

    // --- Rename ---------------------------------------------------------------------------
    QString error;
    check(operations.rename(file, QStringLiteral("renamed.txt"), &error),
          QStringLiteral("rename succeeds: %1").arg(error));
    const QString renamed = root + QStringLiteral("/renamed.txt");
    check(QFileInfo::exists(renamed) && !QFileInfo::exists(file), QStringLiteral("rename moves the file on disk"));
    check(joined(sink.moves) == file + QStringLiteral("->") + renamed,
          QStringLiteral("rename reports exactly one move: %1").arg(joined(sink.moves)));
    check(joined(includeSync.moves) == file + QStringLiteral("->") + renamed,
          QStringLiteral("rename also reports the move to the include synchronizer: %1")
              .arg(joined(includeSync.moves)));

    check(!operations.rename(renamed, QStringLiteral("bad/name"), &error),
          QStringLiteral("a name with a separator is rejected"));
    check(QFileInfo::exists(renamed), QStringLiteral("a rejected rename leaves the file alone"));

    check(writeFile(root + QStringLiteral("/taken.txt"), QByteArray { "x" }),
          QStringLiteral("the collision fixture exists"));
    check(!operations.rename(renamed, QStringLiteral("taken.txt"), &error),
          QStringLiteral("renaming onto an existing name is rejected"));

    // --- Copy and move --------------------------------------------------------------------
    const QString sub = root + QStringLiteral("/sub");
    QDir {}.mkpath(sub);
    check(operations.copy(root + QStringLiteral("/taken.txt"), sub + QStringLiteral("/copied.txt"), &error),
          QStringLiteral("copy writes the target: %1").arg(error));
    check(QFileInfo::exists(sub + QStringLiteral("/copied.txt")), QStringLiteral("the copy exists on disk"));

    sink.moves.clear();
    check(operations.move(renamed, sub + QStringLiteral("/moved.txt"), &error),
          QStringLiteral("move succeeds: %1").arg(error));
    check(QFileInfo::exists(sub + QStringLiteral("/moved.txt")) && !QFileInfo::exists(renamed),
          QStringLiteral("move relocates the file"));
    check(joined(sink.moves) == renamed + QStringLiteral("->") + sub + QStringLiteral("/moved.txt"),
          QStringLiteral("move reports the new path"));
    check(includeSync.moves.size() == 2 &&
              includeSync.moves.last() == renamed + QStringLiteral("->") + sub + QStringLiteral("/moved.txt"),
          QStringLiteral("move also reports the move to the include synchronizer"));

    check(!operations.move(sub + QStringLiteral("/moved.txt"), root + QStringLiteral("/sub"), &error),
          QStringLiteral("moving onto an existing directory is rejected"));

    // --- Remove with a consenting sink ----------------------------------------------------
    sink.prepared.clear();
    sink.removed.clear();
    bool removalDone = false;
    bool removalResult = false;
    operations.remove({ sub }, [&](bool removed)
    {
        removalDone = true;
        removalResult = removed;
    });
    check(removalDone && removalResult, QStringLiteral("removal completes and reports success"));
    check(sink.prepareCalls == 1, QStringLiteral("removal asks the sink before the disk changes"));
    check(sink.prepared == QStringList { sub }, QStringLiteral("the sink is asked about the selected path"));
    check(!QFileInfo::exists(sub), QStringLiteral("the directory is gone"));
    check(sink.removed == QStringList { sub }, QStringLiteral("the removal is reported to the sink"));

    // --- Remove vetoed by the sink --------------------------------------------------------
    const QString keep = root + QStringLiteral("/keep.txt");
    check(writeFile(keep, QByteArray { "keep" }), QStringLiteral("the veto fixture is written"));
    sink.allow = false;
    sink.removed.clear();
    removalDone = false;
    removalResult = true;
    operations.remove({ keep }, [&](bool removed)
    {
        removalDone = true;
        removalResult = removed;
    });
    check(removalDone && !removalResult, QStringLiteral("a vetoed removal reports failure"));
    check(QFileInfo::exists(keep), QStringLiteral("a vetoed removal leaves the disk alone"));
    check(sink.removed.isEmpty(), QStringLiteral("a vetoed removal is not reported as removed"));

    // --- Create file and directory --------------------------------------------------------
    check(operations.createDirectory(root, QStringLiteral("created"), &error),
          QStringLiteral("a directory is created: %1").arg(error));
    const QString created = root + QStringLiteral("/created");
    check(QFileInfo { created }.isDir(), QStringLiteral("the directory exists on disk"));
    check(!operations.createDirectory(root, QStringLiteral("created"), &error),
          QStringLiteral("creating an existing directory is refused"));

    check(operations.createFile(created, QStringLiteral("new.txt"), &error),
          QStringLiteral("a file is created: %1").arg(error));
    check(QFileInfo { created + QStringLiteral("/new.txt") }.isFile(), QStringLiteral("the file exists on disk"));
    check(!operations.createFile(created, QStringLiteral("bad/name"), &error),
          QStringLiteral("a file name with a separator is refused"));

    // --- A partially failed removal still reports the paths that were really removed ------
    {
        const QString lockedDir = root + QStringLiteral("/locked");
        check(QDir {}.mkpath(lockedDir), QStringLiteral("the partial-removal directory exists"));
        const QString lockedFile = lockedDir + QStringLiteral("/held.txt");
        const QString removableFile = root + QStringLiteral("/removable.txt");
        check(writeFile(lockedFile, QByteArray { "held" }) &&
                  writeFile(removableFile, QByteArray { "remove" }),
              QStringLiteral("the partial-removal fixtures are written"));
        const auto lockedPermissions = QFileDevice::ReadOwner | QFileDevice::ExeOwner;
        QFile::setPermissions(lockedDir, lockedPermissions);
        if (!QFileInfo { lockedDir }.isWritable())
        {
            sink.allow = true;
            sink.removed.clear();
            bool partialRemovalDone = false;
            bool partialRemovalAllowed = true;
            operations.remove({ lockedFile, removableFile }, [&](bool removed)
            {
                partialRemovalDone = true;
                partialRemovalAllowed = removed;
            });
            check(partialRemovalDone && !partialRemovalAllowed,
                  QStringLiteral("a partial removal reports failure"));
            check(QFileInfo::exists(lockedFile) && !QFileInfo::exists(removableFile),
                  QStringLiteral("the removable path is gone while the locked path remains"));
            check(sink.removed == QStringList { removableFile },
                  QStringLiteral("the sink is told only about the path that was really removed"));
        }
        QFile::setPermissions(lockedDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QDir { lockedDir }.removeRecursively();
    }

    // --- The resource sink: files, and a removed directory expanded ------------------------
    RecordingResourceSink resources;
    operations.setResourceSink(&resources);
    check(operations.resourceSink() == &resources, QStringLiteral("the resource sink is installed"));

    const QString resourcesRoot = root + QStringLiteral("/resources");
    check(QDir {}.mkpath(resourcesRoot), QStringLiteral("the resource fixture directory exists"));

    check(operations.createFile(resourcesRoot, QStringLiteral("one.cpp"), &error),
          QStringLiteral("a source file is created"));
    check(resources.created == QStringList { resourcesRoot + QStringLiteral("/one.cpp") },
          QStringLiteral("a created file is reported to the resource sink"));

    check(operations.copy(resourcesRoot + QStringLiteral("/one.cpp"),
                          resourcesRoot + QStringLiteral("/two.cpp"), &error),
          QStringLiteral("the source is copied"));
    check(resources.created.last() == resourcesRoot + QStringLiteral("/two.cpp"),
          QStringLiteral("a copy is reported as created"));

    // A copied directory reports the files, not the directory.
    const QString resourcesCopy = root + QStringLiteral("/resources-copy");
    check(operations.copy(resourcesRoot, resourcesCopy, &error),
          QStringLiteral("the directory is copied: %1").arg(error));
    check(resources.created.contains(resourcesCopy + QStringLiteral("/one.cpp")) &&
              resources.created.contains(resourcesCopy + QStringLiteral("/two.cpp")) &&
              !resources.created.contains(resourcesCopy),
          QStringLiteral("a copied directory reports its files"));

    check(operations.rename(resourcesRoot + QStringLiteral("/one.cpp"), QStringLiteral("renamed.cpp"), &error),
          QStringLiteral("the source is renamed"));
    check(resources.moves.last() == resourcesRoot + QStringLiteral("/one.cpp->") + resourcesRoot +
                                         QStringLiteral("/renamed.cpp"),
          QStringLiteral("a rename is reported to the resource sink"));

    // Removing the directory reports every file inside it, captured before the deletion.
    sink.allow = true;
    resources.removed.clear();
    bool resourceRemovalDone = false;
    operations.remove({ resourcesRoot }, [&](bool removed)
    {
        resourceRemovalDone = removed;
    });
    check(resourceRemovalDone, QStringLiteral("the directory removal finishes"));
    check(resources.removed.contains(resourcesRoot + QStringLiteral("/renamed.cpp")) &&
              resources.removed.contains(resourcesRoot + QStringLiteral("/two.cpp")) &&
              !resources.removed.contains(resourcesRoot),
          QStringLiteral("a removed directory reports its files, captured before deletion"));

    // --- No sink --------------------------------------------------------------------------
    SuProjectFileOperations plain;
    check(plain.rename(keep, QStringLiteral("kept.txt"), &error), QStringLiteral("operations work without a sink"));
    check(QFileInfo::exists(root + QStringLiteral("/kept.txt")), QStringLiteral("the file was renamed"));

    return failures == 0 ? 0 : 1;
}
