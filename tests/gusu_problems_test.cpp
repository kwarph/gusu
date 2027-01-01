// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Problems store: owner isolation, deduplication, revisioned change batches and queries.

#include "SuProblemManager.h"

#include <QCoreApplication>
#include <QTextStream>

#include <algorithm>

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

SuProblem makeProblem(const QString& id,
                      const QString& message,
                      const QString& path = QStringLiteral("/tmp/a.cpp"),
                      const QString& project = QStringLiteral("p"))
{
    SuProblem problem;
    problem.id = id;
    problem.path = path;
    problem.line = 3;
    problem.column = 7;
    problem.message = message;
    problem.projectName = project;
    problem.severity = SuProblemSeverity::Warning;
    return problem;
}

const SuProblem* findById(const QList<SuProblem>& problems, const QString& id)
{
    const auto it = std::find_if(problems.cbegin(), problems.cend(), [&id](const SuProblem& problem)
    {
        return problem.id.endsWith(QStringLiteral("|") + id);
    });
    return it == problems.cend() ? nullptr : &*it;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    SuProblemManager service;
    int events = 0;
    int added = 0;
    int updated = 0;
    int removed = 0;
    quint64 lastRevision = 0;
    QObject::connect(&service, &SuProblemManager::changed, [&](const SuProblemsChange& change)
    {
        ++events;
        check(change.revision == lastRevision + 1, QStringLiteral("revision is contiguous at %1").arg(change.revision));
        lastRevision = change.revision;
        added += change.added.size();
        updated += change.updated.size();
        removed += change.removedIds.size();
    });

    service.addProblems(QStringLiteral("build/p/1"),
                        { makeProblem(QStringLiteral("a"), QStringLiteral("one")),
                          makeProblem(QStringLiteral("b"), QStringLiteral("two")) });
    check(events == 1 && added == 2 && service.problemCount() == 2, QStringLiteral("add stores two records"));
    check(service.revision() == 1, QStringLiteral("first transaction has revision 1"));
    check(service.snapshot().revision == 1 && service.snapshot().problems.size() == 2,
          QStringLiteral("snapshot carries records and revision"));

    service.addProblems(QStringLiteral("build/p/1"),
                        { makeProblem(QStringLiteral("a"), QStringLiteral("one")),
                          makeProblem(QStringLiteral("b"), QStringLiteral("two")) });
    check(events == 1, QStringLiteral("identical add emits nothing"));

    service.addProblems(QStringLiteral("build/p/1"), { makeProblem(QStringLiteral("a"), QStringLiteral("one-changed")) });
    check(events == 2 && updated == 1, QStringLiteral("same id with new fields is updated"));
    // Keep the snapshot alive while a pointer into its problem list is in use.
    const SuProblemsSnapshot snapshot = service.snapshot();
    const SuProblem* changed = findById(snapshot.problems, QStringLiteral("a"));
    check(changed && changed->message == QStringLiteral("one-changed"), QStringLiteral("updated record is stored"));

    service.replaceProblems(QStringLiteral("build/p/1"), { makeProblem(QStringLiteral("a"), QStringLiteral("one-changed")) });
    check(events == 3 && removed == 1 && service.problemCount() == 1,
          QStringLiteral("replace removes records absent from the new set"));

    service.replaceProblems(QStringLiteral("build/p/1"), { makeProblem(QStringLiteral("a"), QStringLiteral("one-changed")) });
    check(events == 3, QStringLiteral("unchanged replace emits nothing"));

    service.addProblems(QStringLiteral("clangd/document"), { makeProblem(QStringLiteral("c"), QStringLiteral("other")) });
    check(service.problemCount() == 2, QStringLiteral("a second owner adds its own record"));
    service.removeProblems(QStringLiteral("build/p/1"));
    check(service.problemCount() == 1, QStringLiteral("removing one owner keeps the other"));
    check(service.problemsForFile(QStringLiteral("/tmp/a.cpp")).size() == 1,
          QStringLiteral("file query follows the remaining owner"));

    service.addProblems(QStringLiteral("build/p/2"), { makeProblem(QStringLiteral("d"), QStringLiteral("second build")) });
    service.addProblems(QStringLiteral("build/q/1"),
                        { makeProblem(QStringLiteral("e"), QStringLiteral("other project"), QStringLiteral("/tmp/e.cpp")) });
    const int beforeStrip = events;
    service.removeBuildProblems(QStringLiteral("p"));
    check(events == beforeStrip + 1, QStringLiteral("removeBuildProblems emits one transaction"));
    check(findById(service.snapshot().problems, QStringLiteral("e")) != nullptr,
          QStringLiteral("removeBuildProblems keeps other projects"));

    service.clearFile(QStringLiteral("/tmp/a.cpp"));
    check(service.problemCount() == 1, QStringLiteral("clearFile removes matching paths"));

    service.addProblems(QStringLiteral("other/project"),
                        { makeProblem(QStringLiteral("f"), QStringLiteral("p-record"), QStringLiteral("/tmp/f.cpp"),
                                      QStringLiteral("project-a")),
                          makeProblem(QStringLiteral("g"), QStringLiteral("q-record"), QStringLiteral("/tmp/g.cpp"),
                                      QStringLiteral("project-b")) });
    service.clearProject(QStringLiteral("project-a"));
    check(service.problemCount() == 2, QStringLiteral("clearProject removes only that project"));
    check(service.counts(QStringLiteral("project-b")) == QPair<int, int> { 0, 1 },
          QStringLiteral("counts filters by project"));

    const int beforeClear = events;
    service.clearAll();
    check(events == beforeClear + 1 && service.problemCount() == 0, QStringLiteral("clearAll empties the store"));
    service.clearAll();
    check(events == beforeClear + 1, QStringLiteral("empty clearAll emits nothing"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
