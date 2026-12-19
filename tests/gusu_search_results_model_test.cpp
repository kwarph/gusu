// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuSearchResultsModel: file grouping, per-file ordering, duplicate collapsing, counts and the
// labels the Search Results panel shows.

#include "SuSearchResultsModel.h"

#include <QAbstractItemModel>
#include <QApplication>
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

SuSearchMatch
match(const QString& path, int line, int character, const QString& lineText = {}, const QString& displayPath = {})
{
    SuSearchMatch result;
    result.path = path;
    result.range = { { line, character }, { line, character + 1 } };
    result.lineText = lineText;
    result.displayPath = displayPath;
    return result;
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-search-results-model-test"));

    SuSearchResultsModel model;
    check(model.matchCount() == 0 && model.fileCount() == 0 && model.rowCount() == 0,
          QStringLiteral("an empty model has no rows"));

    model.setMatches({});
    check(model.rowCount() == 0 && model.matchCount() == 0, QStringLiteral("an empty result stays empty"));

    const QString alpha = QStringLiteral("/project/src/alpha.cpp");
    const QString beta = QStringLiteral("/project/src/beta.cpp");
    const QString gamma = QStringLiteral("/project/src/gamma.cpp");

    model.setMatches({
        match(beta, 5, 2, QStringLiteral("return beta;"), QStringLiteral("gusu/src/beta.cpp")),
        match(alpha, 1, 4),
        match(beta, 1, 4),
        match(beta, 1, 2),
        match(beta, 1, 4), // duplicate of the previous beta hit
        match(alpha, 0, 0),
        match(QString {}, 0, 0), // ignored: no path
        match(gamma, 2, 0, {}, QStringLiteral("gusu/src/gamma.cpp")),
    });

    check(model.fileCount() == 3, QStringLiteral("three files make three groups"));
    check(model.matchCount() == 6, QStringLiteral("the duplicate hit is collapsed and the empty path is ignored"));
    check(model.rowCount() == 3, QStringLiteral("one top-level row per file"));

    // Files are grouped in first-seen order: beta, alpha, gamma.
    const QModelIndex betaGroup = model.index(0, 0);
    const QModelIndex alphaGroup = model.index(1, 0);
    const QModelIndex gammaGroup = model.index(2, 0);
    check(model.isGroup(betaGroup) && !model.isGroup(model.index(0, 0, betaGroup)),
          QStringLiteral("a top-level row is a group and its child is a match"));
    check(model.data(betaGroup, Qt::DisplayRole).toString() == QStringLiteral("gusu/src/beta.cpp (3)"),
          QStringLiteral("the group label is the producer's display path and the count"));
    check(model.data(betaGroup, Qt::ToolTipRole).toString() == beta,
          QStringLiteral("the group tooltip is the absolute path"));
    check(model.data(betaGroup, SuSearchResultsRoles::PathRole).toString() == beta,
          QStringLiteral("the group answers its path"));

    check(model.rowCount(betaGroup) == 3, QStringLiteral("the beta group has three matches"));
    const QModelIndex betaFirst = model.index(0, 0, betaGroup);
    const QModelIndex betaSecond = model.index(1, 0, betaGroup);
    check(model.data(betaFirst, Qt::DisplayRole).toString() == QStringLiteral("2:3"),
          QStringLiteral("a match row without line text shows one-based coordinates"));
    check(model.data(betaSecond, Qt::DisplayRole).toString() == QStringLiteral("2:5"),
          QStringLiteral("matches are sorted by line and column inside a group"));
    check(model.data(model.index(2, 0, betaGroup), Qt::DisplayRole).toString() == QStringLiteral("6:3  return beta;"),
          QStringLiteral("a match row appends the complete source line"));

    SuSearchMatch read;
    check(model.matchAt(betaSecond, &read) && read.range.start.line == 1 && read.range.start.character == 4,
          QStringLiteral("matchAt reads the row's match"));
    check(model.data(betaSecond, SuSearchResultsRoles::LineRole).toInt() == 1 &&
              model.data(betaSecond, SuSearchResultsRoles::CharacterRole).toInt() == 4,
          QStringLiteral("the line and character roles stay zero-based"));
    check(!model.matchAt(betaGroup, &read), QStringLiteral("a group row has no match"));
    check(model.data(betaGroup, SuSearchResultsRoles::LineRole).isValid() == false,
          QStringLiteral("a group row answers no line role"));

    check(model.data(alphaGroup, Qt::DisplayRole).toString() == alpha + QStringLiteral(" (2)"),
          QStringLiteral("a group without a display path falls back to the absolute path"));

    // The line text becomes the tooltip; without one the tooltip is the path.
    SuSearchResultsModel textModel;
    textModel.setMatches({ match(alpha, 3, 1, QStringLiteral("return value;")), match(beta, 0, 0) });
    const QModelIndex textGroup = textModel.index(0, 0);
    check(textModel.data(textModel.index(0, 0, textGroup), Qt::ToolTipRole).toString() ==
              QStringLiteral("return value;"),
          QStringLiteral("the line text is the match tooltip"));
    check(textModel.data(textModel.index(0, 0, textModel.index(1, 0)), Qt::ToolTipRole).toString() == beta,
          QStringLiteral("a match without line text falls back to its path"));

    // Without a producer display path, the absolute path keeps same-named files apart.
    SuSearchResultsModel sameNameModel;
    sameNameModel.setMatches(
        { match(QStringLiteral("/one/utils.cpp"), 0, 0), match(QStringLiteral("/two/utils.cpp"), 0, 0) });
    check(sameNameModel.data(sameNameModel.index(0, 0), Qt::DisplayRole).toString() ==
              QStringLiteral("/one/utils.cpp (1)"),
          QStringLiteral("a duplicate file name uses the full path"));
    check(sameNameModel.data(sameNameModel.index(1, 0), Qt::DisplayRole).toString() ==
              QStringLiteral("/two/utils.cpp (1)"),
          QStringLiteral("both duplicates use their full paths"));

    // The match offsets inside the line drive the delegate's highlight.
    SuSearchResultsModel offsetModel;
    offsetModel.setMatches({ match(alpha, 3, 1, QStringLiteral("return value;")) });
    const QModelIndex offsetRow = offsetModel.index(0, 0, offsetModel.index(0, 0));
    check(offsetModel.data(offsetRow, SuSearchResultsRoles::LineTextRole).toString() == QStringLiteral("return value;"),
          QStringLiteral("the line text role carries the full line"));
    check(offsetModel.data(offsetRow, SuSearchResultsRoles::MatchStartRole).toInt() == 1 &&
              offsetModel.data(offsetRow, SuSearchResultsRoles::MatchLengthRole).toInt() == 1,
          QStringLiteral("the match offset and length are relative to the line"));

    // Replacing a result rebuilds the tree instead of appending to it.
    model.setMatches({ match(gamma, 7, 0) });
    check(model.fileCount() == 1 && model.matchCount() == 1 && model.rowCount() == 1,
          QStringLiteral("a second result replaces the first"));

    model.setMatches({});
    check(model.rowCount() == 0 && model.matchCount() == 0 && model.fileCount() == 0,
          QStringLiteral("an empty replacement clears the tree"));

    // Streaming: clearMatches() + appendMatches() merge batches without resetting the model.
    SuSearchResultsModel stream;
    int resets = 0;
    int insertions = 0;
    QObject::connect(&stream, &QAbstractItemModel::modelReset, [&resets]()
    {
        ++resets;
    });
    QObject::connect(&stream, &QAbstractItemModel::rowsInserted, [&insertions](const QModelIndex&, int, int)
    {
        ++insertions;
    });

    stream.clearMatches();
    check(stream.rowCount() == 0 && stream.matchCount() == 0, QStringLiteral("clearMatches empties the stream"));
    const int resetsAfterClear = resets;

    stream.appendMatches({
        match(beta, 5, 2, QStringLiteral("return beta;"), QStringLiteral("gusu/src/beta.cpp")),
        match(alpha, 2, 0, QStringLiteral("alpha"), QStringLiteral("gusu/src/alpha.cpp")),
        match(beta, 1, 4, QStringLiteral("beta one"), QStringLiteral("gusu/src/beta.cpp")),
    });
    check(stream.fileCount() == 2 && stream.matchCount() == 3 && stream.rowCount() == 2,
          QStringLiteral("the first batch builds two groups and three rows"));
    check(resets == resetsAfterClear, QStringLiteral("appending does not reset the model"));
    check(insertions > 0, QStringLiteral("appending announces inserted rows"));

    stream.appendMatches({
        match(beta, 1, 4, QStringLiteral("duplicate")), // same start: dropped
        match(beta, 0, 0, QStringLiteral("beta zero")),
        match(gamma, 3, 0, QStringLiteral("gamma"), QStringLiteral("gusu/src/gamma.cpp")),
        match(QString {}, 9, 9), // ignored
    });
    check(stream.fileCount() == 3 && stream.matchCount() == 5 && stream.rowCount() == 3,
          QStringLiteral("the second batch merges and adds one group"));
    check(stream.matchCount() == 5 && stream.fileCount() == 3,
          QStringLiteral("duplicates and empty paths do not change the counts"));
    check(resets == resetsAfterClear, QStringLiteral("the second batch does not reset the model either"));

    const QModelIndex streamBetaGroup = stream.index(0, 0);
    const QModelIndex streamAlphaGroup = stream.index(1, 0);
    const QModelIndex streamGammaGroup = stream.index(2, 0);
    check(stream.data(streamBetaGroup, Qt::DisplayRole).toString() == QStringLiteral("gusu/src/beta.cpp (3)"),
          QStringLiteral("an existing group's label follows its growing count"));
    check(stream.data(streamGammaGroup, Qt::DisplayRole).toString() == QStringLiteral("gusu/src/gamma.cpp (1)"),
          QStringLiteral("a new group gets its own label"));
    check(stream.data(streamAlphaGroup, Qt::DisplayRole).toString() == QStringLiteral("gusu/src/alpha.cpp (1)"),
          QStringLiteral("the first-seen group order is kept"));
    check(stream.rowCount(streamBetaGroup) == 3 &&
              stream.data(stream.index(0, 0, streamBetaGroup), SuSearchResultsRoles::LineRole).toInt() == 0 &&
              stream.data(stream.index(1, 0, streamBetaGroup), SuSearchResultsRoles::LineRole).toInt() == 1 &&
              stream.data(stream.index(2, 0, streamBetaGroup), SuSearchResultsRoles::LineRole).toInt() == 5,
          QStringLiteral("out-of-order appends keep a group sorted by line"));
    check(stream.data(stream.index(1, 0, streamBetaGroup), Qt::DisplayRole).toString() ==
              QStringLiteral("2:5  beta one"),
          QStringLiteral("the kept duplicate row is the first one and keeps its line text"));

    // A later duplicate can fill a missing line text without creating a second row.
    SuSearchResultsModel enrich;
    enrich.appendMatches({ match(alpha, 1, 0) });
    enrich.appendMatches({ match(alpha, 1, 0, QStringLiteral("late text")) });
    check(enrich.matchCount() == 1 && enrich.rowCount() == 1 &&
              enrich.data(enrich.index(0, 0, enrich.index(0, 0)), SuSearchResultsRoles::LineTextRole).toString() ==
                  QStringLiteral("late text"),
          QStringLiteral("a duplicate with new line text enriches the existing row"));

    stream.clearMatches();
    check(stream.rowCount() == 0 && stream.matchCount() == 0 && stream.fileCount() == 0,
          QStringLiteral("clearMatches resets the streaming tree"));

    return failures == 0 ? 0 : 1;
}
