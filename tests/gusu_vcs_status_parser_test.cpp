// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Git porcelain v2 parser, without a process or a repository.

#include "SuGitStatusParser.h"

#include <QByteArray>
#include <QDir>
#include <QString>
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

void appendRecord(QByteArray* output, const QByteArray& record)
{
    *output += record;
    *output += '\0';
}

const SuVcsFileStatus* findFile(const SuVcsRepositoryStatus& status, const QString& path)
{
    for (const SuVcsFileStatus& file : status.files)
    {
        if (file.path == path)
        {
            return &file;
        }
    }
    return nullptr;
}

void branchHeaders()
{
    QByteArray output;
    appendRecord(&output, "# branch.oid abc123");
    appendRecord(&output, "# branch.head main");
    appendRecord(&output, "# branch.upstream origin/main");
    appendRecord(&output, "# branch.ab +2 -3");
    appendRecord(&output, "1 .M N... 100644 100644 100644 aaa bbb a.cpp");
    appendRecord(&output, "? b.txt");

    const QString root = QDir::temp().filePath(QStringLiteral("gusu-vcs/parse"));
    const SuVcsRepositoryStatus status = SuGitStatusParser::parse(output, root);

    check(status.root == QDir::cleanPath(root), QStringLiteral("root is absolute and clean"));
    check(status.name == QStringLiteral("parse"), QStringLiteral("name is the root basename"));
    check(status.branch == QStringLiteral("main"), QStringLiteral("branch head is parsed"));
    check(status.head == QStringLiteral("abc123"), QStringLiteral("branch oid is parsed"));
    check(status.upstream == QStringLiteral("origin/main"), QStringLiteral("upstream is parsed"));
    check(!status.detached && !status.unborn, QStringLiteral("a normal branch is neither detached nor unborn"));
    check(status.ahead == 2 && status.behind == 3, QStringLiteral("ahead/behind are parsed with signs"));
    check(status.files.size() == 2, QStringLiteral("two file records are kept"));
    check(!status.truncated && status.error.isEmpty(), QStringLiteral("a complete parse is not truncated"));

    const SuVcsFileStatus* modified = findFile(status, QStringLiteral("a.cpp"));
    check(modified != nullptr, QStringLiteral("a.cpp is present"));
    if (modified)
    {
        check(modified->staged == SuVcsChangeKind::Untouched, QStringLiteral("a.cpp has no staged change"));
        check(modified->unstaged == SuVcsChangeKind::Modified, QStringLiteral("a.cpp is modified in the worktree"));
        check(modified->summary() == SuVcsSummaryStatus::Modified, QStringLiteral("a.cpp summary is Modified"));
    }

    const SuVcsFileStatus* untracked = findFile(status, QStringLiteral("b.txt"));
    check(untracked != nullptr, QStringLiteral("b.txt is present"));
    if (untracked)
    {
        check(untracked->unstaged == SuVcsChangeKind::Untracked, QStringLiteral("b.txt is untracked"));
        check(untracked->summary() == SuVcsSummaryStatus::New, QStringLiteral("b.txt summary is New"));
    }
}

void detachedAndUnborn()
{
    QByteArray detachedOutput;
    appendRecord(&detachedOutput, "# branch.oid deadbeef");
    appendRecord(&detachedOutput, "# branch.head (detached)");
    const SuVcsRepositoryStatus detached = SuGitStatusParser::parse(detachedOutput, QStringLiteral("/tmp/repo"));
    check(detached.detached, QStringLiteral("(detached) sets detached"));
    check(detached.branch.isEmpty(), QStringLiteral("detached has no branch name"));
    check(detached.head == QStringLiteral("deadbeef"), QStringLiteral("detached keeps the head oid"));
    check(!detached.unborn, QStringLiteral("detached is not unborn"));

    QByteArray unbornOutput;
    appendRecord(&unbornOutput, "# branch.oid (initial)");
    appendRecord(&unbornOutput, "# branch.head main");
    const SuVcsRepositoryStatus unborn = SuGitStatusParser::parse(unbornOutput, QStringLiteral("/tmp/repo"));
    check(unborn.unborn, QStringLiteral("(initial) sets unborn"));
    check(unborn.head.isEmpty(), QStringLiteral("unborn has no head"));
    check(unborn.branch == QStringLiteral("main"), QStringLiteral("unborn keeps the branch name"));
}

void changeCodes()
{
    QByteArray output;
    appendRecord(&output, "1 A. N... 100644 100644 100644 aaa bbb added.cpp");
    appendRecord(&output, "1 .D N... 100644 100644 100644 aaa bbb deleted-worktree.cpp");
    appendRecord(&output, "1 T. N... 100644 100644 100644 aaa bbb type.cpp");
    appendRecord(&output, "1 MM N... 100644 100644 100644 aaa bbb both.cpp");
    appendRecord(&output, "1 .M N... 100644 100644 100644 aaa bbb modified.cpp");

    const SuVcsRepositoryStatus status = SuGitStatusParser::parse(output, QStringLiteral("/tmp/repo"));
    check(status.files.size() == 5, QStringLiteral("all ordinary records are kept"));

    const SuVcsFileStatus* added = findFile(status, QStringLiteral("added.cpp"));
    check(added && added->staged == SuVcsChangeKind::Added && added->unstaged == SuVcsChangeKind::Untouched,
          QStringLiteral("A. maps to staged Added"));
    check(added && added->summary() == SuVcsSummaryStatus::New, QStringLiteral("A. summary is New"));

    const SuVcsFileStatus* deleted = findFile(status, QStringLiteral("deleted-worktree.cpp"));
    check(deleted && deleted->unstaged == SuVcsChangeKind::Deleted, QStringLiteral(".D maps to unstaged Deleted"));
    check(deleted && deleted->summary() == SuVcsSummaryStatus::Deleted, QStringLiteral(".D summary is Deleted"));

    const SuVcsFileStatus* type = findFile(status, QStringLiteral("type.cpp"));
    check(type && type->staged == SuVcsChangeKind::TypeChanged, QStringLiteral("T. maps to TypeChanged"));
    check(type && type->summary() == SuVcsSummaryStatus::Modified, QStringLiteral("type change summary is Modified"));

    const SuVcsFileStatus* both = findFile(status, QStringLiteral("both.cpp"));
    check(both && both->staged == SuVcsChangeKind::Modified && both->unstaged == SuVcsChangeKind::Modified,
          QStringLiteral("MM maps both sides to Modified"));
    check(both && both->summary() == SuVcsSummaryStatus::Modified, QStringLiteral("MM summary is Modified"));

    const SuVcsFileStatus* modified = findFile(status, QStringLiteral("modified.cpp"));
    check(modified && modified->staged == SuVcsChangeKind::Untouched && modified->unstaged == SuVcsChangeKind::Modified,
          QStringLiteral(".M maps to unstaged Modified"));
    check(modified && modified->summary() == SuVcsSummaryStatus::Modified, QStringLiteral(".M summary is Modified"));
}

void renamesAndCopies()
{
    QByteArray output;
    appendRecord(&output, "2 R. N... 100644 100644 100644 aaa bbb R100 new name.cpp");
    appendRecord(&output, "old name.cpp");
    appendRecord(&output, "2 C. N... 100644 100644 100644 aaa bbb C075 copy.cpp");
    appendRecord(&output, "copy source.cpp");

    const SuVcsRepositoryStatus status = SuGitStatusParser::parse(output, QStringLiteral("/tmp/repo"));
    check(status.files.size() == 2, QStringLiteral("each rename/copy is one file record"));
    check(findFile(status, QStringLiteral("old name.cpp")) == nullptr,
          QStringLiteral("the rename source is not a separate record"));
    check(findFile(status, QStringLiteral("copy source.cpp")) == nullptr,
          QStringLiteral("the copy source is not a separate record"));

    const SuVcsFileStatus* renamed = findFile(status, QStringLiteral("new name.cpp"));
    check(renamed != nullptr, QStringLiteral("the rename destination keeps its spaces"));
    if (renamed)
    {
        check(renamed->staged == SuVcsChangeKind::Renamed, QStringLiteral("R. maps to staged Renamed"));
        check(renamed->originalPath == QStringLiteral("old name.cpp"), QStringLiteral("the rename source is stored"));
        check(renamed->summary() == SuVcsSummaryStatus::Renamed, QStringLiteral("rename summary is Renamed"));
    }

    const SuVcsFileStatus* copied = findFile(status, QStringLiteral("copy.cpp"));
    check(copied != nullptr, QStringLiteral("the copy destination is present"));
    if (copied)
    {
        check(copied->staged == SuVcsChangeKind::Copied, QStringLiteral("C. maps to staged Copied"));
        check(copied->originalPath == QStringLiteral("copy source.cpp"), QStringLiteral("the copy source is stored"));
        check(copied->summary() == SuVcsSummaryStatus::Renamed, QStringLiteral("copy summary is Renamed"));
    }
}

void conflicts()
{
    QByteArray output;
    appendRecord(&output, "u UU N... 100644 100644 100644 100644 aaa bbb ccc conflict.cpp");

    const SuVcsRepositoryStatus status = SuGitStatusParser::parse(output, QStringLiteral("/tmp/repo"));
    check(status.files.size() == 1, QStringLiteral("an unmerged record is kept"));
    const SuVcsFileStatus* conflict = findFile(status, QStringLiteral("conflict.cpp"));
    check(conflict != nullptr, QStringLiteral("the conflict path is present"));
    if (conflict)
    {
        check(conflict->conflict, QStringLiteral("u sets the conflict flag"));
        check(conflict->staged == SuVcsChangeKind::Unmerged, QStringLiteral("u sets the staged side to Unmerged"));
        check(conflict->unstaged == SuVcsChangeKind::Unmerged, QStringLiteral("u sets the unstaged side to Unmerged"));
        check(conflict->summary() == SuVcsSummaryStatus::Conflicted, QStringLiteral("conflict summary is Conflicted"));
    }
}

void untrackedAndIgnored()
{
    QByteArray output;
    appendRecord(&output, "? dir with space/");
    appendRecord(&output, "?  leading space.txt");
    appendRecord(&output, "? file  with  spaces.txt");
    appendRecord(&output, "? trailing space ");
    appendRecord(&output, "! ignored.log");

    const SuVcsRepositoryStatus status = SuGitStatusParser::parse(output, QStringLiteral("/tmp/repo"));
    check(status.files.size() == 4, QStringLiteral("ignored entries are skipped"));

    const SuVcsFileStatus* directory = findFile(status, QStringLiteral("dir with space"));
    check(directory != nullptr, QStringLiteral("an untracked directory keeps its spaces and loses the slash"));
    if (directory)
    {
        check(directory->directory, QStringLiteral("an untracked directory is marked as a directory"));
        check(directory->unstaged == SuVcsChangeKind::Untracked, QStringLiteral("the directory is untracked"));
        check(directory->summary() == SuVcsSummaryStatus::New, QStringLiteral("the directory summary is New"));
    }

    check(findFile(status, QStringLiteral(" leading space.txt")) != nullptr,
          QStringLiteral("a leading space in a path is preserved"));
    check(findFile(status, QStringLiteral("file  with  spaces.txt")) != nullptr,
          QStringLiteral("repeated spaces in a path are preserved"));
    check(findFile(status, QStringLiteral("trailing space ")) != nullptr,
          QStringLiteral("a trailing space in a path is preserved"));
    check(findFile(status, QStringLiteral("ignored.log")) == nullptr, QStringLiteral("ignored.log is absent"));
}

void submoduleAndUnicode()
{
    QByteArray output;
    appendRecord(&output, "1 .M S.M. 160000 160000 160000 aaa bbb submodule");
    QByteArray unicodeRecord = "1 .M N... 100644 100644 100644 aaa bbb ";
    unicodeRecord += QStringLiteral("café ünicode.cpp").toUtf8();
    appendRecord(&output, unicodeRecord);

    const SuVcsRepositoryStatus status = SuGitStatusParser::parse(output, QStringLiteral("/tmp/repo"));
    const SuVcsFileStatus* submodule = findFile(status, QStringLiteral("submodule"));
    check(submodule != nullptr, QStringLiteral("the submodule record is present"));
    check(submodule && submodule->submodule, QStringLiteral("an S sub field marks a submodule"));
    check(submodule && submodule->summary() == SuVcsSummaryStatus::Modified,
          QStringLiteral("a modified submodule has a Modified summary"));
    check(findFile(status, QStringLiteral("café ünicode.cpp")) != nullptr,
          QStringLiteral("a non-ASCII path is decoded"));
}

void malformedRecords()
{
    QByteArray output;
    appendRecord(&output, "x nonsense");
    appendRecord(&output, "1 .M");
    appendRecord(&output, "2 R. N... 100644 100644 100644 aaa bbb R100");
    appendRecord(&output, "u UU N... 100644");
    appendRecord(&output, "1 .M N... 100644 100644 100644 aaa bbb valid.cpp");

    const SuVcsRepositoryStatus status = SuGitStatusParser::parse(output, QStringLiteral("/tmp/repo"));
    check(status.files.size() == 1, QStringLiteral("malformed records are skipped without losing later records"));
    check(findFile(status, QStringLiteral("valid.cpp")) != nullptr, QStringLiteral("the valid record survives"));
    check(!status.truncated, QStringLiteral("malformed records do not mark the snapshot truncated"));
}

void incompleteOutput()
{
    QByteArray output;
    appendRecord(&output, "? complete.txt");
    output += "? partial.txt"; // no terminating NUL: the process died or the cap cut the record

    const SuVcsRepositoryStatus status = SuGitStatusParser::parse(output, QStringLiteral("/tmp/repo"));
    check(status.truncated, QStringLiteral("a missing final NUL marks the snapshot truncated"));
    check(status.files.size() == 1, QStringLiteral("the incomplete trailing record is dropped"));
    check(findFile(status, QStringLiteral("complete.txt")) != nullptr, QStringLiteral("the complete prefix is kept"));
}

void caps()
{
    QByteArray three;
    appendRecord(&three, "? one.txt");
    appendRecord(&three, "? two.txt");
    appendRecord(&three, "? three.txt");

    SuGitStatusParser::Limits recordLimit;
    recordLimit.maxRecords = 2;
    const SuVcsRepositoryStatus limited = SuGitStatusParser::parse(three, QStringLiteral("/tmp/repo"), recordLimit);
    check(limited.files.size() == 2, QStringLiteral("maxRecords stops at two files"));
    check(limited.truncated, QStringLiteral("a third file marks maxRecords as truncated"));

    QByteArray two;
    appendRecord(&two, "? one.txt");
    appendRecord(&two, "? two.txt");
    const SuVcsRepositoryStatus exact = SuGitStatusParser::parse(two, QStringLiteral("/tmp/repo"), recordLimit);
    check(exact.files.size() == 2, QStringLiteral("exactly maxRecords keeps both files"));
    check(!exact.truncated, QStringLiteral("exactly maxRecords is not truncated"));

    QByteArray bytes;
    const QByteArray firstRecord = "? first.txt";
    appendRecord(&bytes, firstRecord);
    appendRecord(&bytes, "? second.txt");

    SuGitStatusParser::Limits byteLimit;
    byteLimit.maxBytes = firstRecord.size() + 1; // the first record and its NUL, not the second
    const SuVcsRepositoryStatus cut = SuGitStatusParser::parse(bytes, QStringLiteral("/tmp/repo"), byteLimit);
    check(cut.files.size() == 1, QStringLiteral("maxBytes keeps the complete first record"));
    check(cut.truncated, QStringLiteral("maxBytes marks the snapshot truncated"));

    SuGitStatusParser::Limits midRecordLimit;
    midRecordLimit.maxBytes = bytes.size() - 5; // cuts inside the second record
    const SuVcsRepositoryStatus midCut = SuGitStatusParser::parse(bytes, QStringLiteral("/tmp/repo"), midRecordLimit);
    check(midCut.files.size() == 1, QStringLiteral("a cut inside a record drops only that record"));
    check(midCut.truncated, QStringLiteral("a mid-record cut marks the snapshot truncated"));
}

void summaryPrecedence()
{
    SuVcsFileStatus file;

    file.staged = SuVcsChangeKind::Added;
    file.unstaged = SuVcsChangeKind::Modified;
    check(file.summary() == SuVcsSummaryStatus::New, QStringLiteral("AM is New"));

    file.staged = SuVcsChangeKind::Renamed;
    file.unstaged = SuVcsChangeKind::Modified;
    check(file.summary() == SuVcsSummaryStatus::Renamed, QStringLiteral("RM is Renamed"));

    file.staged = SuVcsChangeKind::Modified;
    file.unstaged = SuVcsChangeKind::Deleted;
    check(file.summary() == SuVcsSummaryStatus::Deleted, QStringLiteral("MD is Deleted"));

    file.staged = SuVcsChangeKind::Added;
    file.unstaged = SuVcsChangeKind::Deleted;
    check(file.summary() == SuVcsSummaryStatus::Deleted, QStringLiteral("AD is Deleted"));

    file.staged = SuVcsChangeKind::Untouched;
    file.unstaged = SuVcsChangeKind::Untracked;
    check(file.summary() == SuVcsSummaryStatus::New, QStringLiteral("untracked is New"));

    file.staged = SuVcsChangeKind::Modified;
    file.unstaged = SuVcsChangeKind::Untouched;
    check(file.summary() == SuVcsSummaryStatus::Modified, QStringLiteral("staged modified is Modified"));

    file.staged = SuVcsChangeKind::Untouched;
    file.unstaged = SuVcsChangeKind::Untouched;
    check(file.summary() == SuVcsSummaryStatus::Untouched, QStringLiteral("untouched is Untouched"));

    file.staged = SuVcsChangeKind::Unmerged;
    file.conflict = true;
    check(file.summary() == SuVcsSummaryStatus::Conflicted, QStringLiteral("unmerged is Conflicted"));
}

void emptyAndNormalizedRoot()
{
    const SuVcsRepositoryStatus empty =
        SuGitStatusParser::parse({}, QDir::temp().filePath(QStringLiteral("repo/../repo")));
    check(empty.files.isEmpty(), QStringLiteral("empty output has no files"));
    check(!empty.truncated, QStringLiteral("empty output is not truncated"));
    check(empty.root == QDir::cleanPath(QDir::temp().filePath(QStringLiteral("repo"))),
          QStringLiteral("the root is cleaned"));
    check(empty.name == QStringLiteral("repo"), QStringLiteral("the name is the cleaned root basename"));
    check(empty.branch.isEmpty() && empty.head.isEmpty(), QStringLiteral("no headers means no branch fields"));
}

void branchDeltaSigns()
{
    QByteArray output;
    appendRecord(&output, "# branch.ab +12 -0");
    const SuVcsRepositoryStatus positive = SuGitStatusParser::parse(output, QStringLiteral("/tmp/repo"));
    check(positive.ahead == 12 && positive.behind == 0, QStringLiteral("+12 -0 is ahead 12, behind 0"));

    QByteArray negative;
    appendRecord(&negative, "# branch.ab +0 -7");
    const SuVcsRepositoryStatus behind = SuGitStatusParser::parse(negative, QStringLiteral("/tmp/repo"));
    check(behind.ahead == 0 && behind.behind == 7, QStringLiteral("+0 -7 is ahead 0, behind 7"));

    QByteArray malformed;
    appendRecord(&malformed, "# branch.ab nope garbage");
    const SuVcsRepositoryStatus invalid = SuGitStatusParser::parse(malformed, QStringLiteral("/tmp/repo"));
    check(invalid.ahead == 0 && invalid.behind == 0, QStringLiteral("malformed ahead/behind stays zero"));
}

} // namespace

int main()
{
    branchHeaders();
    detachedAndUnborn();
    changeCodes();
    renamesAndCopies();
    conflicts();
    untrackedAndIgnored();
    submoduleAndUnicode();
    malformedRecords();
    incompleteOutput();
    caps();
    summaryPrecedence();
    emptyAndNormalizedRoot();
    branchDeltaSigns();

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
