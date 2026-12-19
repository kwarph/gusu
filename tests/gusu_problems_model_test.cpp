// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The Problems view model: snapshot loading and applying revisioned change batches.

#include "SuIcons.h"
#include "SuProblemVisuals.h"
#include "SuProblemsModel.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QIcon>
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

SuProblem makeProblem(const QString& id, const QString& message)
{
    SuProblem problem;
    problem.id = id;
    problem.path = QStringLiteral("/tmp/a.cpp");
    problem.line = 5;
    problem.column = 2;
    problem.message = message;
    problem.severity = SuProblemSeverity::Error;
    return problem;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    SuProblemsModel model;
    check(model.columnCount() == SuProblemsModel::ColumnCount, QStringLiteral("model exposes the fixed columns"));

    model.setProblems({ makeProblem(QStringLiteral("a"), QStringLiteral("first")),
                        makeProblem(QStringLiteral("b"), QStringLiteral("second")) });
    check(model.rowCount() == 2, QStringLiteral("setProblems loads the snapshot"));
    check(model.problemAt(0) && model.problemAt(0)->message == QStringLiteral("first"),
          QStringLiteral("snapshot order is preserved"));

    const QModelIndex severityIndex = model.index(0, SuProblemsModel::Severity);
    const QVariant decoration = severityIndex.data(Qt::DecorationRole);
    check(decoration.canConvert<QIcon>() && !qvariant_cast<QIcon>(decoration).isNull(),
          QStringLiteral("the Severity cell carries a codicon decoration"));
    check(severityIndex.data(Qt::ForegroundRole).value<QColor>() == SuProblemVisuals::color(SuProblemSeverity::Error),
          QStringLiteral("the Severity cell uses the fixed error color"));
    check(!model.index(0, SuProblemsModel::Message).data(Qt::ForegroundRole).isValid(),
          QStringLiteral("the Message column keeps the normal text color"));

    // The File column drops the project directory and keeps the rest of the path; the tooltip
    // still carries the navigation path.
    SuProblemsModel paths;
    SuProblem projectFile = makeProblem(QStringLiteral("project-file"), QStringLiteral("in project"));
    projectFile.projectName = QStringLiteral("gusu");
    projectFile.path = QStringLiteral("/tmp/gusu/core/common/SuService.h");
    paths.setProblems({ projectFile });
    check(paths.index(0, SuProblemsModel::File).data().toString() ==
              QDir::toNativeSeparators(QStringLiteral("core/common/SuService.h")),
          QStringLiteral("the File column shows the path relative to the project"));
    check(paths.index(0, SuProblemsModel::File).data(Qt::ToolTipRole).toString() == projectFile.path,
          QStringLiteral("the File tooltip keeps the full path"));

    SuProblem outsideProject = makeProblem(QStringLiteral("outside-project"), QStringLiteral("outside project"));
    outsideProject.projectName = QStringLiteral("gusu");
    outsideProject.path = QStringLiteral("/tmp/elsewhere/main.cpp");
    paths.setProblems({ outsideProject });
    check(paths.index(0, SuProblemsModel::File).data().toString() ==
              QDir::toNativeSeparators(outsideProject.path),
          QStringLiteral("a path outside the project keeps its full form"));

    SuProblem noProject = makeProblem(QStringLiteral("no-project"), QStringLiteral("no project"));
    noProject.path = QStringLiteral("/tmp/a.cpp");
    paths.setProblems({ noProject });
    check(paths.index(0, SuProblemsModel::File).data().toString() == QDir::toNativeSeparators(noProject.path),
          QStringLiteral("a problem without a project keeps its full path"));

    SuProblemsModel styled;
    SuProblem styledError = makeProblem(QStringLiteral("styled-error"), QStringLiteral("error"));
    styledError.severity = SuProblemSeverity::Error;
    SuProblem styledWarning = makeProblem(QStringLiteral("styled-warning"), QStringLiteral("warning"));
    styledWarning.severity = SuProblemSeverity::Warning;
    SuProblem styledInfo = makeProblem(QStringLiteral("styled-info"), QStringLiteral("info"));
    styledInfo.severity = SuProblemSeverity::Info;
    SuProblem styledNote = makeProblem(QStringLiteral("styled-note"), QStringLiteral("note"));
    styledNote.severity = SuProblemSeverity::Note;
    styled.setProblems({ styledError, styledWarning, styledInfo, styledNote });
    for (int row = 0; row < styled.rowCount(); ++row)
    {
        const SuProblem* problem = styled.problemAt(row);
        check(problem != nullptr, QStringLiteral("each styled row keeps its record"));
        if (!problem)
        {
            continue;
        }

        const QModelIndex index = styled.index(row, SuProblemsModel::Severity);
        const QColor expected = SuProblemVisuals::color(problem->severity);
        check(index.data(Qt::ForegroundRole).value<QColor>() == expected,
              QStringLiteral("each severity uses its fixed color"));
        const QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
        check(!icon.isNull() &&
                  icon.cacheKey() == SuIcons::icon(SuProblemVisuals::iconName(problem->severity), expected).cacheKey(),
              QStringLiteral("each severity uses its fixed codicon"));
    }

    SuProblemsChange change;
    change.removedIds = { QStringLiteral("a") };
    model.applyChange(change);
    check(model.rowCount() == 1, QStringLiteral("change removes a record"));
    check(model.problemAt(0) && model.problemAt(0)->id == QStringLiteral("b"), QStringLiteral("remaining record is b"));

    change = {};
    change.updated = { makeProblem(QStringLiteral("b"), QStringLiteral("second-changed")) };
    model.applyChange(change);
    check(model.rowCount() == 1, QStringLiteral("update does not change the row count"));
    check(model.data(model.index(0, SuProblemsModel::Message)).toString() == QStringLiteral("second-changed"),
          QStringLiteral("update replaces the visible fields"));

    change = {};
    change.added = { makeProblem(QStringLiteral("c"), QStringLiteral("third")) };
    model.applyChange(change);
    check(model.rowCount() == 2, QStringLiteral("change adds a record"));
    check(model.problemAt(1) && model.problemAt(1)->id == QStringLiteral("c"),
          QStringLiteral("added record is appended"));

    change = {};
    model.applyChange(change);
    check(model.rowCount() == 2, QStringLiteral("empty change is a no-op"));

    change = {};
    change.updated = { makeProblem(QStringLiteral("missing"), QStringLiteral("recovered")) };
    model.applyChange(change);
    check(model.rowCount() == 3, QStringLiteral("unknown update id is appended instead of lost"));

    model.setProblems({ makeProblem(QStringLiteral("z"), QStringLiteral("only")) });
    check(model.rowCount() == 1 && model.problemAt(0)->id == QStringLiteral("z"),
          QStringLiteral("a new snapshot replaces the model content"));

    // Cross-owner duplicates: same path/range/severity/code/message, different owner/source.
    SuProblemsModel dedup;
    SuProblem buildCopy = makeProblem(QStringLiteral("dup-build"), QStringLiteral("duplicate"));
    buildCopy.ownerId = QStringLiteral("build/p/1");
    buildCopy.source = QStringLiteral("compiler");
    SuProblem clangdCopy = makeProblem(QStringLiteral("dup-clangd"), QStringLiteral("duplicate"));
    clangdCopy.ownerId = QStringLiteral("clangd/a.cpp");
    clangdCopy.source = QStringLiteral("language server");
    dedup.setProblems({ buildCopy, clangdCopy });
    check(dedup.rowCount() == 1, QStringLiteral("identical build and clangd diagnostics share one row"));
    check(dedup.problemAt(0)->source == QStringLiteral("compiler"),
          QStringLiteral("the first owner represents the merged row"));

    SuProblem thirdCopy = makeProblem(QStringLiteral("dup-third"), QStringLiteral("duplicate"));
    thirdCopy.ownerId = QStringLiteral("editor/a.cpp");
    change = {};
    change.added = { thirdCopy };
    dedup.applyChange(change);
    check(dedup.rowCount() == 1, QStringLiteral("adding another duplicate keeps one row"));

    change = {};
    change.removedIds = { QStringLiteral("dup-build") };
    dedup.applyChange(change);
    check(dedup.rowCount() == 1 && dedup.problemAt(0)->id == QStringLiteral("dup-clangd"),
          QStringLiteral("removing the representative moves the row to the next owner"));

    change = {};
    change.removedIds = { QStringLiteral("dup-clangd") };
    dedup.applyChange(change);
    check(dedup.rowCount() == 1 && dedup.problemAt(0)->id == QStringLiteral("dup-third"),
          QStringLiteral("the last duplicate remains until its own owner removes it"));

    change = {};
    change.removedIds = { QStringLiteral("dup-third") };
    dedup.applyChange(change);
    check(dedup.rowCount() == 0, QStringLiteral("removing the last duplicate removes the row"));

    dedup.setProblems({ buildCopy, clangdCopy });
    dedup.setMergeDuplicates(false);
    check(dedup.rowCount() == 2, QStringLiteral("turning duplicate merging off shows every record"));
    dedup.setMergeDuplicates(true);
    check(dedup.rowCount() == 1, QStringLiteral("turning duplicate merging back on groups the records"));

    SuProblem otherSeverity = clangdCopy;
    otherSeverity.id = QStringLiteral("dup-warning");
    otherSeverity.severity = SuProblemSeverity::Warning;
    dedup.setProblems({ buildCopy, otherSeverity });
    check(dedup.rowCount() == 2, QStringLiteral("different severities stay separate rows"));

    SuProblem otherProject = makeProblem(QStringLiteral("project-a"), QStringLiteral("project diagnostic"));
    otherProject.path.clear();
    otherProject.projectName = QStringLiteral("project-a");
    SuProblem anotherProject = otherProject;
    anotherProject.id = QStringLiteral("project-b");
    anotherProject.projectName = QStringLiteral("project-b");
    dedup.setProblems({ otherProject, anotherProject });
    check(dedup.rowCount() == 2, QStringLiteral("path-less diagnostics from different projects stay separate"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
