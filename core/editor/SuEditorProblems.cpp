// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorProblems.h"

#include "SuDocument.h"
#include "SuEditorSettings.h"
#include "SuEditorTheme.h"
#include "SuProblemManager.h"
#include "SuProblemVisuals.h"
#include "SuTextViewer.h"

#include <QHash>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QToolTip>
#include <QVector>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{

const QString ProblemsOwner = QStringLiteral("problems");
constexpr int MaxTooltipEntries = 5;
constexpr int MaxRenderedRanges = 2000;
constexpr int RemapDelayMs = 150;
constexpr int UndoStaleAlpha = 160;

int severityRank(SuProblemSeverity severity)
{
    switch (severity)
    {
    case SuProblemSeverity::Error:
        return 4;
    case SuProblemSeverity::Warning:
        return 3;
    case SuProblemSeverity::Info:
        return 2;
    case SuProblemSeverity::Note:
        return 1;
    }
    return 0;
}

QString severityName(SuProblemSeverity severity)
{
    switch (severity)
    {
    case SuProblemSeverity::Error:
        return QStringLiteral("Error");
    case SuProblemSeverity::Warning:
        return QStringLiteral("Warning");
    case SuProblemSeverity::Info:
        return QStringLiteral("Info");
    case SuProblemSeverity::Note:
        return QStringLiteral("Note");
    }
    return QStringLiteral("Info");
}

bool isWordCharacter(QChar character)
{
    return character.isLetterOrNumber() || character == QLatin1Char { '_' };
}

bool isInformation(SuProblemSeverity severity)
{
    return severity == SuProblemSeverity::Info || severity == SuProblemSeverity::Note;
}

SuProblemSeverity maxSeverity(SuProblemSeverity lhs, SuProblemSeverity rhs)
{
    return severityRank(lhs) >= severityRank(rhs) ? lhs : rhs;
}

SuOverviewKind overviewKindForSeverity(SuProblemSeverity severity)
{
    switch (severity)
    {
    case SuProblemSeverity::Error:
        return SuOverviewKind::Error;
    case SuProblemSeverity::Warning:
        return SuOverviewKind::Warning;
    case SuProblemSeverity::Info:
        return SuOverviewKind::Info;
    case SuProblemSeverity::Note:
        return SuOverviewKind::Note;
    }
    return SuOverviewKind::Note;
}

} // namespace

// -----------------------------------------------------------------------------

class SuEditorProblemsPrivate
{
public:
    struct Mapped
    {
        SuProblem problem;
        int start { 0 };
        int end { 0 };
        int block { -1 };
        bool mapped { false };
        bool fullLine { false };
        bool stale { false };
    };

    struct Group
    {
        int start { 0 };
        int end { 0 };
        int block { -1 };
        bool fullLine { false };
        SuProblemSeverity severity { SuProblemSeverity::Info };
        bool stale { true };
        QList<SuProblem> records;
    };

    struct DrawRange
    {
        int start { 0 };
        int end { 0 };
        SuProblemSeverity severity { SuProblemSeverity::Info };
        bool stale { true };
    };

    SuEditorProblemsPrivate(SuEditorProblems* owner,
                            SuDocument* document,
                            SuTextViewer* viewer,
                            SuProblemManager* store);
    ~SuEditorProblemsPrivate();

    void bind();
    void rebindPath();
    void markAllUntrusted();
    void pruneUntrusted();
    void scheduleRemap();
    void handleTextChanged();
    void handleStoreChange(const SuProblemsChange& change);
    void rebuild();
    void applyPresentation();
    void mapRecords();
    void applyDecorations();
    void applyGutterMarks();
    void applyOverviewMarks();
    void recount();
    Mapped mapRecord(const SuProblem& problem) const;
    bool isStale(const SuProblem& problem) const;
    QTextDocument* textDocument() const;
    QList<const Group*> groupsAt(int position) const;
    QString htmlForGroups(const QList<const Group*>& groups) const;

public:
    SuEditorProblems* owner { nullptr };
    SuDocument* document { nullptr };
    SuTextViewer* viewer { nullptr };
    SuProblemManager* store { nullptr };

    QString path;
    quint64 storeRevision { 0 };
    QHash<QString, SuProblem> records;
    QSet<QString> untrustedOwners;
    QVector<Group> groups;
    QTimer remapTimer;
    bool storeRebuildPending { false };

    int errors { 0 };
    int warnings { 0 };
    int infos { 0 };
    int notes { 0 };
    int stale { 0 };
    int unmapped { 0 };
    int hidden { 0 };
    QHash<QString, int> sources;

    bool showInline { true };
    bool showGutter { true };
    bool highlightErrorLines { false };
    bool showInformation { false };
};

SuEditorProblemsPrivate::SuEditorProblemsPrivate(SuEditorProblems* owner,
                                                 SuDocument* document,
                                                 SuTextViewer* viewer,
                                                 SuProblemManager* store) :
    owner { owner }, document { document }, viewer { viewer }, store { store }
{
    remapTimer.setSingleShot(true);
    remapTimer.setInterval(RemapDelayMs);
    QObject::connect(&remapTimer, &QTimer::timeout, owner, [this]()
    {
        rebuild();
    });

    if (store)
    {
        QObject::connect(store, &SuProblemManager::changed, owner, [this](const SuProblemsChange& change)
        {
            handleStoreChange(change);
        });
    }

    if (document)
    {
        QObject::connect(document, &SuDocument::pathChanged, owner, [this](const QString&)
        {
            rebindPath();
        });
        QObject::connect(document, &SuDocument::modifiedChanged, owner, [this](bool modified)
        {
            if (modified)
            {
                markAllUntrusted();
                applyPresentation();
                scheduleRemap();
            }
        });
    }

    if (viewer)
    {
        QObject::connect(viewer, &SuTextViewer::textChanged, owner, [this]()
        {
            handleTextChanged();
        });
        QObject::connect(viewer, &SuTextViewer::paletteChanged, owner, [this]()
        {
            // A theme switch only changes the diagnostic colors; the mapped ranges are still
            // valid, so repaint the existing groups instead of remapping every record.
            applyPresentation();
        });
        viewer->setDiagnosticsColumnVisible(true);
        viewer->addToolTipHandler(ProblemsOwner, 100,
                                  [this](const QPoint& viewportPosition, const QPoint& globalPosition)
        {
            if (!this->viewer)
            {
                return false;
            }
            const QString html = this->owner->toolTipHtmlAt(this->viewer->positionAt(viewportPosition));
            if (html.isEmpty())
            {
                return false;
            }
            QToolTip::showText(globalPosition, html, this->viewer->viewportWidget());
            return true;
        });
    }

    const SuEditorSettings display = SuEditorSettings::load();
    showInline = display.problemsInline;
    showGutter = display.problemGutter;
    highlightErrorLines = display.problemLines;
    showInformation = display.informationProblems;
    if (viewer)
    {
        viewer->setDiagnosticsColumnVisible(showGutter);
    }

    bind();
}

SuEditorProblemsPrivate::~SuEditorProblemsPrivate()
{
    remapTimer.stop();
    if (viewer)
    {
        viewer->removeToolTipHandler(ProblemsOwner);
        viewer->clearDecorations(ProblemsOwner);
        viewer->clearGutterMarks(ProblemsOwner);
        viewer->clearOverviewMarks(ProblemsOwner);
    }
}

void SuEditorProblemsPrivate::bind()
{
    rebindPath();
}

void SuEditorProblemsPrivate::rebindPath()
{
    path = document ? document->path() : QString {};
    records.clear();
    untrustedOwners.clear();
    groups.clear();
    storeRevision = store ? store->revision() : 0;
    if (store && !path.isEmpty())
    {
        const QList<SuProblem> initial = store->problemsForFile(path);
        for (const SuProblem& problem : initial)
        {
            records.insert(problem.id, problem);
        }
    }

    // The path signal precedes the text replacement on SuDocument::load, so clear now and map
    // after the load has finished. A Save As already has its text and still settles in one turn.
    remapTimer.stop();
    if (viewer)
    {
        viewer->clearDecorations(ProblemsOwner);
        viewer->clearGutterMarks(ProblemsOwner);
        viewer->clearOverviewMarks(ProblemsOwner);
    }

    QTimer::singleShot(0, owner, [this]()
    {
        rebuild();
    });
}

void SuEditorProblemsPrivate::markAllUntrusted()
{
    for (auto it = records.cbegin(); it != records.cend(); ++it)
    {
        untrustedOwners.insert(it->ownerId);
    }
}

void SuEditorProblemsPrivate::pruneUntrusted()
{
    QSet<QString> owners;
    for (auto it = records.cbegin(); it != records.cend(); ++it)
    {
        owners.insert(it->ownerId);
    }
    QSet<QString> pruned;
    for (const QString& ownerId : untrustedOwners)
    {
        if (owners.contains(ownerId))
        {
            pruned.insert(ownerId);
        }
    }
    untrustedOwners = pruned;
}

void SuEditorProblemsPrivate::scheduleRemap()
{
    remapTimer.start();
}

void SuEditorProblemsPrivate::handleTextChanged()
{
    if (!document)
    {
        return;
    }

    if (document->isModified())
    {
        // Keep the current anchors visible but mark them stale immediately; the debounced pass
        // re-maps them once typing settles. The next store batch from an owner restores it.
        markAllUntrusted();
        applyPresentation();
        scheduleRemap();
        return;
    }

    // A clean load/reload replaced the text; positions may have changed but the records are not
    // necessarily stale (a reload is not a user edit).
    remapTimer.stop();
    rebuild();
}

void SuEditorProblemsPrivate::handleStoreChange(const SuProblemsChange& change)
{
    if (!store)
    {
        return;
    }

    if (change.revision != storeRevision + 1)
    {
        // A missed event: the store is authoritative, re-read this path instead of applying a
        // batch whose base we no longer know.
        storeRevision = change.revision;
        owner->refreshFromStore();
        return;
    }
    storeRevision = change.revision;

    bool touched = false;
    for (const QString& id : change.removedIds)
    {
        const auto it = records.find(id);
        if (it == records.end())
        {
            continue;
        }
        untrustedOwners.remove(it->ownerId);
        records.erase(it);
        touched = true;
    }

    const auto applyRecord = [this, &touched](const SuProblem& problem)
    {
        const auto existing = records.find(problem.id);
        if (problem.path == path)
        {
            records.insert(problem.id, problem);
            untrustedOwners.remove(problem.ownerId);
            touched = true;
        }
        else if (existing != records.end())
        {
            records.erase(existing);
            touched = true;
        }
    };

    for (const SuProblem& problem : change.updated)
    {
        applyRecord(problem);
    }
    for (const SuProblem& problem : change.added)
    {
        applyRecord(problem);
    }

    if (touched)
    {
        remapTimer.stop();
        pruneUntrusted();
        // A build publishes one record per transaction; coalescing the rebuild to the end of the
        // current event-loop turn keeps a large build from rebuilding the document once per
        // diagnostic. The status label and decorations settle at the same point as before.
        if (!storeRebuildPending)
        {
            storeRebuildPending = true;
            QTimer::singleShot(0, owner, [this]()
            {
                storeRebuildPending = false;
                rebuild();
            });
        }
    }
}

void SuEditorProblemsPrivate::rebuild()
{
    mapRecords();
    applyPresentation();
}

void SuEditorProblemsPrivate::applyPresentation()
{
    for (Group& group : groups)
    {
        group.stale = true;
        for (const SuProblem& problem : group.records)
        {
            if (!isStale(problem))
            {
                group.stale = false;
                break;
            }
        }
    }

    recount();
    applyDecorations();
    applyGutterMarks();
    applyOverviewMarks();
    owner->notifyChanged();
}

QTextDocument* SuEditorProblemsPrivate::textDocument() const
{
    return document ? document->document() : nullptr;
}

bool SuEditorProblemsPrivate::isStale(const SuProblem& problem) const
{
    return untrustedOwners.contains(problem.ownerId);
}

SuEditorProblemsPrivate::Mapped SuEditorProblemsPrivate::mapRecord(const SuProblem& problem) const
{
    Mapped mapped;
    mapped.problem = problem;

    QTextDocument* doc = textDocument();
    if (!doc || path.isEmpty())
    {
        return mapped;
    }

    const int line = qMax(1, problem.line);
    const QTextBlock block = doc->findBlockByNumber(line - 1);
    if (!block.isValid())
    {
        return mapped;
    }

    const QString lineText = block.text();
    const int lineLength = lineText.size();
    const int startColumn = qBound(0, qMax(1, problem.column) - 1, lineLength);
    int start = block.position() + startColumn;
    int end = start;

    if (problem.endLine > line)
    {
        const QTextBlock endBlock = doc->findBlockByNumber(problem.endLine - 1);
        if (endBlock.isValid())
        {
            const int endColumn = qBound(0, qMax(1, problem.endColumn) - 1, endBlock.text().size());
            end = endBlock.position() + endColumn;
        }
    }
    else if (problem.endColumn > problem.column)
    {
        end = block.position() + qBound(0, problem.endColumn - 1, lineLength);
    }

    const int lastPosition = qMax(0, doc->characterCount() - 1);
    start = qMin(start, lastPosition);
    end = qMin(end, lastPosition);

    if (end <= start)
    {
        // No usable producer range (build diagnostics usually only carry a start position):
        // underline the word at the position, otherwise one character, otherwise the line.
        if (startColumn < lineLength && isWordCharacter(lineText.at(startColumn)))
        {
            int wordEnd = startColumn;
            while (wordEnd < lineLength && isWordCharacter(lineText.at(wordEnd)))
            {
                ++wordEnd;
            }
            end = block.position() + wordEnd;
        }
        else if (startColumn < lineLength)
        {
            end = block.position() + startColumn + 1;
        }

        if (end <= start)
        {
            mapped.fullLine = true;
            start = block.position();
            end = start + lineLength;
        }
    }

    mapped.start = start;
    mapped.end = end;
    mapped.block = block.blockNumber();
    mapped.mapped = true;
    mapped.stale = isStale(problem);
    return mapped;
}

void SuEditorProblemsPrivate::mapRecords()
{
    groups.clear();
    if (!document || path.isEmpty())
    {
        return;
    }

    QHash<QString, int> byIdentity;
    QVector<Mapped> mappedRecords;
    mappedRecords.reserve(records.size());
    for (const SuProblem& problem : records)
    {
        const Mapped mapped = mapRecord(problem);
        if (mapped.mapped)
        {
            mappedRecords.append(mapped);
        }
    }

    std::sort(mappedRecords.begin(), mappedRecords.end(), [](const Mapped& lhs, const Mapped& rhs)
    {
        if (lhs.start != rhs.start)
        {
            return lhs.start < rhs.start;
        }
        return severityRank(lhs.problem.severity) > severityRank(rhs.problem.severity);
    });

    for (const Mapped& mapped : mappedRecords)
    {
        const SuProblem& problem = mapped.problem;
        const QString identity = QStringLiteral("%1\x1f%2\x1f%3\x1f%4\x1f%5\x1f%6\x1f%7")
                                     .arg(problem.line)
                                     .arg(problem.column)
                                     .arg(problem.endLine)
                                     .arg(problem.endColumn)
                                     .arg(static_cast<int>(problem.severity))
                                     .arg(problem.code)
                                     .arg(problem.message);

        const auto existing = byIdentity.constFind(identity);
        if (existing != byIdentity.constEnd())
        {
            Group& group = groups[existing.value()];
            group.records.append(problem);
            group.severity = maxSeverity(group.severity, problem.severity);
            group.stale = group.stale && mapped.stale;
            group.fullLine = group.fullLine || mapped.fullLine;
            continue;
        }

        Group group;
        group.start = mapped.start;
        group.end = mapped.end;
        group.block = mapped.block;
        group.fullLine = mapped.fullLine;
        group.severity = problem.severity;
        group.stale = mapped.stale;
        group.records.append(problem);
        byIdentity.insert(identity, int(groups.size()));
        groups.append(group);
    }

    std::sort(groups.begin(), groups.end(), [](const Group& lhs, const Group& rhs)
    {
        if (lhs.start != rhs.start)
        {
            return lhs.start < rhs.start;
        }
        if (lhs.severity != rhs.severity)
        {
            return severityRank(lhs.severity) > severityRank(rhs.severity);
        }
        return lhs.block < rhs.block;
    });
}

void SuEditorProblemsPrivate::recount()
{
    errors = warnings = infos = notes = stale = 0;
    sources.clear();
    int mappedRecords = 0;
    for (auto it = records.cbegin(); it != records.cend(); ++it)
    {
        switch (it->severity)
        {
        case SuProblemSeverity::Error:
            ++errors;
            break;
        case SuProblemSeverity::Warning:
            ++warnings;
            break;
        case SuProblemSeverity::Info:
            ++infos;
            break;
        case SuProblemSeverity::Note:
            ++notes;
            break;
        }
        if (isStale(*it))
        {
            ++stale;
        }
        if (!it->source.isEmpty())
        {
            ++sources[it->source];
        }
    }

    for (const Group& group : groups)
    {
        mappedRecords += int(group.records.size());
    }
    unmapped = qMax(0, int(records.size()) - mappedRecords);
}

void SuEditorProblemsPrivate::applyDecorations()
{
    if (!viewer)
    {
        return;
    }

    if (!showInline)
    {
        viewer->setDecorations(ProblemsOwner, {});
        hidden = 0;
        return;
    }

    const SuEditorTheme theme = SuEditorTheme::fromPalette(viewer->palette());
    QList<SuTextDecoration> decorations;
    QList<DrawRange> ranges;
    QHash<int, SuProblemSeverity> lineFallbacks;
    QTextDocument* doc = textDocument();

    for (const Group& group : groups)
    {
        if (isInformation(group.severity) && !showInformation)
        {
            continue;
        }

        if (group.fullLine)
        {
            const auto existing = lineFallbacks.constFind(group.block);
            if (existing == lineFallbacks.constEnd())
            {
                lineFallbacks.insert(group.block, group.severity);
            }
            else
            {
                lineFallbacks.insert(group.block, maxSeverity(existing.value(), group.severity));
            }
            continue;
        }

        if (group.end <= group.start)
        {
            continue;
        }
        ranges.append(DrawRange { group.start, group.end, group.severity, group.stale });
    }

    if (highlightErrorLines)
    {
        for (const Group& group : groups)
        {
            if (group.severity == SuProblemSeverity::Error)
            {
                const auto existing = lineFallbacks.constFind(group.block);
                lineFallbacks.insert(group.block, existing == lineFallbacks.constEnd() ?
                                                      SuProblemSeverity::Error :
                                                      maxSeverity(existing.value(), SuProblemSeverity::Error));
            }
        }
    }

    if (doc)
    {
        for (auto it = lineFallbacks.cbegin(); it != lineFallbacks.cend(); ++it)
        {
            const QTextBlock block = doc->findBlockByNumber(it.key());
            if (!block.isValid())
            {
                continue;
            }
            SuTextDecoration decoration;
            decoration.start = block.position();
            decoration.length = 0;
            decoration.fullWidth = true;
            decoration.background = theme.diagnosticBackground(it.value());
            decorations.append(decoration);
        }
    }

    std::sort(ranges.begin(), ranges.end(), [](const DrawRange& lhs, const DrawRange& rhs)
    {
        return lhs.start < rhs.start;
    });

    QVector<DrawRange> merged;
    merged.reserve(ranges.size());
    for (const DrawRange& range : ranges)
    {
        if (range.end <= range.start)
        {
            continue;
        }
        if (!merged.isEmpty() && range.start < merged.last().end)
        {
            DrawRange& current = merged.last();
            current.end = qMax(current.end, range.end);
            current.severity = maxSeverity(current.severity, range.severity);
            current.stale = current.stale && range.stale;
            continue;
        }
        merged.append(range);
    }

    hidden = 0;
    if (merged.size() > MaxRenderedRanges)
    {
        std::sort(merged.begin(), merged.end(), [](const DrawRange& lhs, const DrawRange& rhs)
        {
            if (lhs.severity != rhs.severity)
            {
                return severityRank(lhs.severity) > severityRank(rhs.severity);
            }
            return lhs.start < rhs.start;
        });
        hidden = merged.size() - MaxRenderedRanges;
        merged.resize(MaxRenderedRanges);
        std::sort(merged.begin(), merged.end(), [](const DrawRange& lhs, const DrawRange& rhs)
        {
            return lhs.start < rhs.start;
        });
    }

    for (const DrawRange& range : merged)
    {
        SuTextDecoration decoration;
        decoration.start = range.start;
        decoration.length = range.end - range.start;
        // Every diagnostic, trusted or stale, gets the same warning squiggle. Severity and
        // staleness change only the color strength and the gutter icon, never the underline
        // shape, so the editor looks the same in the light and dark themes.
        decoration.underline = SuUnderlineStyle::Wave;
        QColor color = theme.diagnosticColor(range.severity);
        if (range.stale)
        {
            color.setAlpha(UndoStaleAlpha);
        }
        decoration.underlineColor = color;
        decorations.append(decoration);
    }

    viewer->setDecorations(ProblemsOwner, decorations);
}

void SuEditorProblemsPrivate::applyGutterMarks()
{
    if (!viewer)
    {
        return;
    }

    if (!showGutter)
    {
        viewer->setDiagnosticsColumnVisible(false);
        viewer->clearGutterMarks(ProblemsOwner);
        return;
    }

    viewer->setDiagnosticsColumnVisible(true);
    const SuEditorTheme theme = SuEditorTheme::fromPalette(viewer->palette());
    QHash<int, QList<const Group*>> byBlock;
    for (const Group& group : groups)
    {
        byBlock[group.block].append(&group);
    }

    QList<SuGutterMark> marks;
    marks.reserve(byBlock.size());
    for (auto it = byBlock.cbegin(); it != byBlock.cend(); ++it)
    {
        SuProblemSeverity severity = it.value().isEmpty() ? SuProblemSeverity::Info : it.value().first()->severity;
        bool stale = true;
        for (const Group* group : it.value())
        {
            severity = maxSeverity(severity, group->severity);
            stale = stale && group->stale;
        }

        SuGutterMark mark;
        mark.block = it.key();
        mark.color = theme.diagnosticColor(severity);
        mark.icon = SuProblemVisuals::iconName(severity);
        mark.hollow = stale;
        mark.toolTip = htmlForGroups(it.value());
        marks.append(mark);
    }

    viewer->setGutterMarks(ProblemsOwner, marks);
}

void SuEditorProblemsPrivate::applyOverviewMarks()
{
    if (!viewer)
    {
        return;
    }

    // The overview rail is independent of the inline-squiggle and severity-column switches:
    // it is the whole-file map, controlled by its own setting. Information and notes still
    // follow the same visibility rule as the inline projection.
    QHash<int, QList<const Group*>> byBlock;
    for (const Group& group : groups)
    {
        if (isInformation(group.severity) && !showInformation)
        {
            continue;
        }
        byBlock[group.block].append(&group);
    }

    const SuEditorTheme theme = SuEditorTheme::fromPalette(viewer->palette());
    QList<SuOverviewMark> marks;
    marks.reserve(byBlock.size());
    for (auto it = byBlock.cbegin(); it != byBlock.cend(); ++it)
    {
        const Group* representative = it.value().isEmpty() ? nullptr : it.value().first();
        SuProblemSeverity severity = representative ? representative->severity : SuProblemSeverity::Info;
        bool stale = true;
        for (const Group* group : it.value())
        {
            if (severityRank(group->severity) > severityRank(severity))
            {
                severity = group->severity;
                representative = group;
            }
            stale = stale && group->stale;
        }

        SuOverviewMark mark;
        mark.block = it.key();
        mark.position = representative ? representative->start : -1;
        mark.kind = overviewKindForSeverity(severity);
        mark.color = theme.diagnosticColor(severity);
        mark.faded = stale;
        mark.toolTip = htmlForGroups(it.value());
        marks.append(mark);
    }

    viewer->setOverviewMarks(ProblemsOwner, marks);
}

QList<const SuEditorProblemsPrivate::Group*> SuEditorProblemsPrivate::groupsAt(int position) const
{
    QList<const Group*> hits;
    for (const Group& group : groups)
    {
        if (group.start <= position && position < group.end)
        {
            hits.append(&group);
        }
    }
    if (hits.isEmpty())
    {
        if (QTextDocument* doc = textDocument())
        {
            const int block = doc->findBlock(position).blockNumber();
            for (const Group& group : groups)
            {
                if (group.block == block)
                {
                    hits.append(&group);
                }
            }
        }
    }
    return hits;
}

QString SuEditorProblemsPrivate::htmlForGroups(const QList<const Group*>& groups) const
{
    QString html;
    int shown = 0;
    for (const Group* group : groups)
    {
        if (!group || group->records.isEmpty() || shown >= MaxTooltipEntries)
        {
            continue;
        }

        if (shown > 0)
        {
            html += QStringLiteral("<hr>");
        }

        const SuProblem& first = group->records.first();
        QString message = first.message.toHtmlEscaped();
        message.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
        html += QStringLiteral("<b>%1</b>: %2").arg(severityName(group->severity), message);

        QStringList sources;
        QStringList codes;
        for (const SuProblem& problem : group->records)
        {
            if (!problem.source.isEmpty() && !sources.contains(problem.source))
            {
                sources.append(problem.source);
            }
            if (!problem.code.isEmpty() && !codes.contains(problem.code))
            {
                codes.append(problem.code);
            }
        }

        if (!sources.isEmpty() || !codes.isEmpty())
        {
            html += QStringLiteral("<br><span style=\"color:gray\">");
            html += sources.join(QStringLiteral(", ")).toHtmlEscaped();
            if (!codes.isEmpty())
            {
                if (!sources.isEmpty())
                {
                    html += QStringLiteral(" · ");
                }
                html += codes.join(QStringLiteral(", ")).toHtmlEscaped();
            }
            html += QStringLiteral("</span>");
        }

        if (group->stale)
        {
            html +=
                QStringLiteral("<br><i>Out of date: the buffer has changed since this diagnostic was produced.</i>");
        }
        ++shown;
    }

    if (int(groups.size()) > shown)
    {
        html += QStringLiteral("<br>+%1 more").arg(int(groups.size()) - shown);
    }
    return html;
}

// -----------------------------------------------------------------------------

SuEditorProblems::SuEditorProblems(SuDocument* document,
                                   SuTextViewer* viewer,
                                   SuProblemManager* store,
                                   QObject* parent) :
    QObject { parent }, impl { new SuEditorProblemsPrivate { this, document, viewer, store ? store : problemManager } }
{
}

SuEditorProblems::~SuEditorProblems()
{
    delete impl;
}

void SuEditorProblems::notifyChanged()
{
    emit problemsChanged();
}

QString SuEditorProblems::path() const
{
    return impl->path;
}

bool SuEditorProblems::hasProblems() const
{
    return !impl->groups.isEmpty();
}

int SuEditorProblems::problemCount() const
{
    return int(impl->records.size());
}

int SuEditorProblems::staleCount() const
{
    return impl->stale;
}

int SuEditorProblems::unmappedCount() const
{
    return impl->unmapped;
}

int SuEditorProblems::hiddenCount() const
{
    return impl->hidden;
}

QPair<int, int> SuEditorProblems::counts() const
{
    return { impl->errors, impl->warnings };
}

int SuEditorProblems::infoCount() const
{
    return impl->infos;
}

int SuEditorProblems::noteCount() const
{
    return impl->notes;
}

QHash<QString, int> SuEditorProblems::sourceCounts() const
{
    return impl->sources;
}

QList<SuProblem> SuEditorProblems::problems() const
{
    QList<SuProblem> result = impl->records.values();
    std::sort(result.begin(), result.end(), [](const SuProblem& lhs, const SuProblem& rhs)
    {
        if (lhs.line != rhs.line)
        {
            return lhs.line < rhs.line;
        }
        if (lhs.column != rhs.column)
        {
            return lhs.column < rhs.column;
        }
        if (lhs.severity != rhs.severity)
        {
            return severityRank(lhs.severity) > severityRank(rhs.severity);
        }
        return lhs.message < rhs.message;
    });
    return result;
}

QString SuEditorProblems::toolTipHtmlAt(int position) const
{
    if (!impl->viewer)
    {
        return {};
    }

    int bounded = position;
    if (QTextDocument* doc = impl->textDocument())
    {
        bounded = qBound(0, position, qMax(0, doc->characterCount() - 1));
    }
    return impl->htmlForGroups(impl->groupsAt(bounded));
}

bool SuEditorProblems::nextProblem(int position, bool forward, int* start, int* end) const
{
    // Navigation targets are the ranges the user can see: several records at the same start
    // (for example the same error reported with different wording) are one stop, not two.
    QVector<QPair<int, int>> targets;
    for (const SuEditorProblemsPrivate::Group& group : impl->groups)
    {
        if (targets.isEmpty() || targets.last().first != group.start)
        {
            targets.append({ group.start, group.end });
        }
        else if (group.end > targets.last().second)
        {
            targets.last().second = group.end;
        }
    }

    const int count = int(targets.size());
    if (count == 0)
    {
        return false;
    }

    int base = -1;
    for (int index = 0; index < count; ++index)
    {
        if (targets.at(index).first <= position && position <= targets.at(index).second)
        {
            base = index;
            break;
        }
    }

    int target = -1;
    if (base >= 0)
    {
        target = forward ? (base + 1) % count : (base + count - 1) % count;
    }
    else if (forward)
    {
        for (int index = 0; index < count; ++index)
        {
            if (targets.at(index).first > position)
            {
                target = index;
                break;
            }
        }
        if (target < 0)
        {
            target = 0;
        }
    }
    else
    {
        for (int index = count - 1; index >= 0; --index)
        {
            if (targets.at(index).first < position)
            {
                target = index;
                break;
            }
        }
        if (target < 0)
        {
            target = count - 1;
        }
    }

    if (target < 0)
    {
        return false;
    }
    if (start)
    {
        *start = targets.at(target).first;
    }
    if (end)
    {
        *end = targets.at(target).second;
    }
    return true;
}

bool SuEditorProblems::problemAtBlock(int block, int* start, int* end) const
{
    for (const SuEditorProblemsPrivate::Group& group : impl->groups)
    {
        if (group.block != block)
        {
            continue;
        }
        if (start)
        {
            *start = group.start;
        }
        if (end)
        {
            *end = group.end;
        }
        return true;
    }
    return false;
}

void SuEditorProblems::applyDisplaySettings()
{
    const SuEditorSettings settings = SuEditorSettings::load();
    impl->showInline = settings.problemsInline;
    impl->showGutter = settings.problemGutter;
    impl->highlightErrorLines = settings.problemLines;
    impl->showInformation = settings.informationProblems;
    if (impl->viewer)
    {
        impl->viewer->setDiagnosticsColumnVisible(impl->showGutter);
    }
    impl->applyPresentation();
}

void SuEditorProblems::refreshFromStore()
{
    if (!impl->store)
    {
        return;
    }

    impl->storeRevision = impl->store->revision();
    impl->records.clear();
    if (!impl->path.isEmpty())
    {
        const QList<SuProblem> problems = impl->store->problemsForFile(impl->path);
        for (const SuProblem& problem : problems)
        {
            impl->records.insert(problem.id, problem);
        }
    }
    impl->pruneUntrusted();
    impl->remapTimer.stop();
    impl->rebuild();
}

QT_END_NAMESPACE
