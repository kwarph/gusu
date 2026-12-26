// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDiffView.h"

#include "SuDiffModel.h"
#include "SuEditorSettings.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuPlainTextViewer.h"
#include "SuTextViewer.h"

#include <QAction>
#include <QColor>
#include <QHBoxLayout>
#include <QHash>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QcwSplitter.h>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QSyntaxHighlighter>
#include <QTextDocument>
#include <QcwSettings.h>
#include <QcwTopicService.h>
#include <QToolTip>
#include <QTextLayout>
#include <QToolBar>
#include <QVBoxLayout>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{
constexpr QLatin1String DiffLayoutSetting { "gusu/diff/layout" };
constexpr QLatin1String DiffCompactSetting { "gusu/diff/compact" };
constexpr QLatin1String DiffDecorationOwner { "diff" };

QColor addedBackground()
{
    return QColor { 46, 160, 67, 48 };
}

QColor removedBackground()
{
    return QColor { 248, 81, 73, 48 };
}

QColor changedBackground()
{
    return QColor { 210, 153, 34, 55 };
}

QColor wordChangedBackground()
{
    return QColor { 210, 110, 34, 120 };
}

/// The differing middle of two changed lines, relative to each line. A shared prefix and
/// suffix stay unhighlighted, so only the actual edit is emphasized.
void changedSpans(
    const QString& left, const QString& right, int* leftStart, int* leftLength, int* rightStart, int* rightLength)
{
    int prefix = 0;
    while (prefix < left.size() && prefix < right.size() && left.at(prefix) == right.at(prefix))
    {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < left.size() - prefix && suffix < right.size() - prefix &&
           left.at(left.size() - 1 - suffix) == right.at(right.size() - 1 - suffix))
    {
        ++suffix;
    }
    *leftStart = prefix;
    *leftLength = left.size() - prefix - suffix;
    *rightStart = prefix;
    *rightLength = right.size() - prefix - suffix;
}

/// One role-coloured range inside one source line (column offset from the line start).
struct SourceSpan
{
    int column { 0 };
    int length { 0 };
    SuHighlightRole role { SuHighlightRole::Normal };
};

QHash<int, QList<SourceSpan>> splitBySourceLine(const QString& text, const SuTextHighlightSpans& spans)
{
    QHash<int, QList<SourceSpan>> result;
    if (text.isEmpty() || spans.isEmpty())
    {
        return result;
    }

    QList<int> starts;
    starts.append(0);
    for (int index = 0; index < text.size(); ++index)
    {
        if (text.at(index) == QLatin1Char { '\n' })
        {
            starts.append(index + 1);
        }
    }

    for (const SuTextHighlightSpan& span : spans)
    {
        const int start = qMax(0, span.start);
        const int end = qMin(text.size(), span.start + qMax(0, span.length));
        if (end <= start || starts.isEmpty())
        {
            continue;
        }

        auto lineIterator = std::upper_bound(starts.cbegin(), starts.cend(), start);
        int line = static_cast<int>(lineIterator - starts.cbegin()) - 1;
        if (line < 0)
        {
            line = 0;
        }

        while (line < starts.size() && starts.at(line) < end)
        {
            const int lineStart = starts.at(line);
            const int lineEnd = line + 1 < starts.size() ? starts.at(line + 1) - 1 : text.size();
            const int segmentStart = qMax(start, lineStart);
            const int segmentEnd = qMin(end, lineEnd);
            if (segmentEnd > segmentStart)
            {
                result[line].append(SourceSpan { segmentStart - lineStart, segmentEnd - segmentStart, span.role });
            }
            ++line;
        }
    }
    return result;
}

QTextLayout::FormatRange highlightRange(const SourceSpan& span, int offset, const SuEditorTheme& theme)
{
    QTextLayout::FormatRange range;
    range.start = offset + span.column;
    range.length = span.length;
    range.format = theme.format(span.role);
    return range;
}

QString displayText(const QList<SuDiffRow>& rows, bool left)
{
    QStringList lines;
    lines.reserve(rows.size());
    for (const SuDiffRow& row : rows)
    {
        if (left)
        {
            lines.append(row.kind == SuDiffRowKind::Added ? QString {} : row.leftText);
        }
        else
        {
            lines.append(row.kind == SuDiffRowKind::Removed ? QString {} : row.rightText);
        }
    }
    return lines.join(QLatin1Char { '\n' });
}
} // namespace

/**
 * @brief Applies pre-mapped role ranges to one display document.
 *
 * @details The diff documents hold aligned display rows, not source text, so the language
 * highlighter never runs on them directly: the spans are computed on the source snapshots and
 * translated to display block/column pairs. This highlighter only plays back that table, which
 * keeps QSyntaxHighlighter's per-block application (and its invalidation) for free.
 */
class SuDiffHighlightApplier : public QSyntaxHighlighter
{
public:
    explicit SuDiffHighlightApplier(QTextDocument* document) :
        QSyntaxHighlighter { document }
    {
    }

    void setRanges(const QHash<int, QList<QTextLayout::FormatRange>>& ranges)
    {
        mRanges = ranges;
        rehighlight();
    }

protected:
    void highlightBlock(const QString& text) override
    {
        Q_UNUSED(text)
        const auto it = mRanges.constFind(currentBlock().blockNumber());
        if (it == mRanges.cend())
        {
            return;
        }
        for (const QTextLayout::FormatRange& range : *it)
        {
            setFormat(range.start, range.length, range.format);
        }
    }

private:
    QHash<int, QList<QTextLayout::FormatRange>> mRanges;
};

class SuDiffViewPrivate
{
public:
    explicit SuDiffViewPrivate(SuDiffView* owner);

    void buildUi();
    void applyEditorSettings();
    void applyWordWrap();
    void connectViewer(SuPlainTextViewer* viewer);
    void buildSideRows();
    void buildUnifiedRows();
    void appendDisplayRow(int modelRow, bool unified);
    void rebuild();
    void applyDecorations();
    void updateHeader();
    void updateStatus();
    void updateActions();
    void showMessage(const QString& text);
    void applySourceHighlights();
    void clearSourceHighlights();
    quint64 currentTextHash() const;
    void revealHunk(int index);
    void updateHunkFromCursor(SuPlainTextViewer* viewer);
    int hunkForModelRow(int modelRow) const;
    QString lineNumberLabel(bool left, int blockNumber) const;
    int firstChangedRow(const SuDiffHunk& hunk) const;

public:
    SuDiffView* owner;
    SuDiffModel* model { nullptr };
    struct DisplayRow
    {
        SuDiffRowKind kind { SuDiffRowKind::Context };
        bool changed { false };
        bool gap { false };
        int gapStart { -1 };
        int gapCount { 0 };
        int leftLine { -1 };
        int rightLine { -1 };
        int modelRow { -1 };
        QString text;
        QString leftText;
        QString rightText;
    };

    QList<SuDiffRow> rows;
    QList<DisplayRow> sideRows;
    QList<DisplayRow> unifiedRows;
    QSet<int> expandedGaps;
    int lineNumberDigits { 1 };
    bool compact { false };

    QStackedWidget* stack { nullptr };
    QWidget* content { nullptr };
    QWidget* header { nullptr };
    QLabel* leftLabel { nullptr };
    QLabel* rightLabel { nullptr };
    QcwSplitter* splitter { nullptr };
    SuPlainTextViewer* leftViewer { nullptr };
    SuPlainTextViewer* rightViewer { nullptr };
    QTextDocument* leftDocument { nullptr };
    QTextDocument* rightDocument { nullptr };
    QLabel* message { nullptr };

    SuDiffHighlightApplier* leftHighlighter { nullptr };
    SuDiffHighlightApplier* rightHighlighter { nullptr };
    SuTextHighlightSpans leftHighlights;
    SuTextHighlightSpans rightHighlights;
    quint64 highlightTextHash { 0 };

    QToolBar* toolBar { nullptr };
    QAction* previousAction { nullptr };
    QAction* nextAction { nullptr };
    QAction* refreshAction { nullptr };
    QAction* layoutAction { nullptr };
    QAction* compactAction { nullptr };
    QAction* wordWrapAction { nullptr };
    bool extrasInstalled { false };

    QWidget* statusWidget { nullptr };
    QLabel* statusLabel { nullptr };

    int hunkIndex { -1 };
    bool syncingScroll { false };
    bool suppressHunkCursorUpdates { false };
    bool customLabels { false };
    QString leftText;
    QString rightText;
    SuDiffView::Layout layout { SuDiffView::Layout::SideBySide };
};

SuDiffViewPrivate::SuDiffViewPrivate(SuDiffView* owner) :
    owner { owner }
{
}

void SuDiffViewPrivate::buildUi()
{
    auto* outer = new QVBoxLayout { owner };
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    stack = new QStackedWidget { owner };
    outer->addWidget(stack);

    content = new QWidget { stack };
    auto* contentLayout = new QVBoxLayout { content };
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(0);

    header = new QWidget { content };
    header->setObjectName(QStringLiteral("diffHeader"));
    auto* headerLayout = new QHBoxLayout { header };
    headerLayout->setContentsMargins(6, 3, 6, 3);
    headerLayout->setSpacing(12);
    leftLabel = new QLabel { header };
    leftLabel->setObjectName(QStringLiteral("diffLeftLabel"));
    leftLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    leftLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    rightLabel = new QLabel { header };
    rightLabel->setObjectName(QStringLiteral("diffRightLabel"));
    rightLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    rightLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    headerLayout->addWidget(leftLabel, 1);
    headerLayout->addWidget(rightLabel, 1);
    contentLayout->addWidget(header);

    splitter = new QcwSplitter { Qt::Horizontal, content };
    splitter->setChildrenCollapsible(false);
    leftViewer = new SuPlainTextViewer { splitter };
    leftViewer->setObjectName(QStringLiteral("diffLeftPane"));
    rightViewer = new SuPlainTextViewer { splitter };
    rightViewer->setObjectName(QStringLiteral("diffRightPane"));
    splitter->addWidget(leftViewer);
    splitter->addWidget(rightViewer);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    contentLayout->addWidget(splitter, 1);

    leftDocument = new QTextDocument { owner };
    rightDocument = new QTextDocument { owner };
    leftViewer->setDocument(leftDocument);
    rightViewer->setDocument(rightDocument);

    // Diff panes are code surfaces: they share the editor font and tab width, and follow later
    // changes through the same app-level topic the editors listen to.
    applyEditorSettings();
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorSettings::ChangedTopic), owner, [this](const QVariantMap&)
        {
            applyEditorSettings();
        });
    }

    // The appliers are children of their documents (QSyntaxHighlighter's constructor parents
    // them there); ~SuDiffView releases them before the documents, as that rule requires.
    leftHighlighter = new SuDiffHighlightApplier { leftDocument };
    rightHighlighter = new SuDiffHighlightApplier { rightDocument };

    for (SuPlainTextViewer* viewer : { leftViewer, rightViewer })
    {
        viewer->setReadOnly(true);
        viewer->setLineNumbersVisible(true);
        viewer->setCurrentLineHighlighted(false);
        connectViewer(viewer);
        viewer->addToolTipHandler(QStringLiteral("diffGap"), 0,
                                  [this, viewer](const QPoint& viewportPosition, const QPoint& globalPosition)
        {
            const int position = viewer->positionAt(viewportPosition);
            QTextCursor cursor = viewer->textCursor();
            cursor.setPosition(position);
            const int block = cursor.blockNumber();
            const QList<DisplayRow>& display = layout == SuDiffView::Layout::Unified ? unifiedRows : sideRows;
            if (block >= 0 && block < display.size() && display.at(block).gap)
            {
                QToolTip::showText(globalPosition, SuDiffView::tr("Click to expand this run of unchanged lines."),
                                   viewer->viewportWidget());
                return true;
            }
            return false;
        });
    }

    leftViewer->setLineNumberLabelProvider([this](int blockNumber)
    {
        return lineNumberLabel(true, blockNumber);
    });
    rightViewer->setLineNumberLabelProvider([this](int blockNumber)
    {
        return lineNumberLabel(false, blockNumber);
    });

    message = new QLabel { stack };
    message->setObjectName(QStringLiteral("diffMessage"));
    message->setAlignment(Qt::AlignCenter);
    message->setWordWrap(true);
    message->setMargin(24);

    stack->addWidget(content);
    stack->addWidget(message);
    stack->setCurrentWidget(message);
    message->setText(SuDiffView::tr("No diff loaded."));

    toolBar = new QToolBar { owner };
    toolBar->setObjectName(QStringLiteral("diffToolBar"));
    toolBar->setIconSize(QSize(16, 16));
    toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolBar->setMovable(false);
    toolBar->setFloatable(false);

    previousAction = new QAction { SuDiffView::tr("Previous Hunk"), owner };
    previousAction->setObjectName(QStringLiteral("diffPreviousHunk"));
    previousAction->setIcon(SuIcons::icon(SuIconNames::ArrowUp));
    previousAction->setShortcut(QKeySequence(QStringLiteral("Shift+F7")));
    previousAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(previousAction, &QAction::triggered, owner, &SuDiffView::previousHunk);
    toolBar->addAction(previousAction);
    owner->addAction(previousAction);

    nextAction = new QAction { SuDiffView::tr("Next Hunk"), owner };
    nextAction->setObjectName(QStringLiteral("diffNextHunk"));
    nextAction->setIcon(SuIcons::icon(SuIconNames::ArrowDown));
    nextAction->setShortcut(QKeySequence(QStringLiteral("F7")));
    nextAction->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(nextAction, &QAction::triggered, owner, &SuDiffView::nextHunk);
    toolBar->addAction(nextAction);
    owner->addAction(nextAction);

    toolBar->addSeparator();
    refreshAction = new QAction { SuDiffView::tr("Refresh"), owner };
    refreshAction->setObjectName(QStringLiteral("diffRefresh"));
    refreshAction->setIcon(SuIcons::icon(SuIconNames::Refresh));
    QObject::connect(refreshAction, &QAction::triggered, owner, &SuDiffView::refresh);
    toolBar->addAction(refreshAction);
    owner->addAction(refreshAction);

    toolBar->addSeparator();
    layoutAction = new QAction { SuDiffView::tr("Unified Diff"), owner };
    layoutAction->setObjectName(QStringLiteral("diffUnifiedLayout"));
    layoutAction->setIcon(SuIcons::icon(SuIconNames::Diff));
    layoutAction->setCheckable(true);
    QObject::connect(layoutAction, &QAction::toggled, owner, [this](bool unified)
    {
        owner->setLayout(unified ? SuDiffView::Layout::Unified : SuDiffView::Layout::SideBySide);
    });
    toolBar->addAction(layoutAction);
    owner->addAction(layoutAction);

    compactAction = new QAction { SuDiffView::tr("Collapse Unchanged"), owner };
    compactAction->setObjectName(QStringLiteral("diffCollapseUnchanged"));
    compactAction->setIcon(SuIcons::icon(SuIconNames::Fold));
    compactAction->setCheckable(true);
    QObject::connect(compactAction, &QAction::toggled, owner, [this](bool compact)
    {
        this->compact = compact;
        expandedGaps.clear();
        rebuild();
        QSettings settings = QcwSettings::get();
        settings.setValue(QString { DiffCompactSetting }, compact);
    });
    toolBar->addAction(compactAction);
    owner->addAction(compactAction);

    wordWrapAction = SuEditorSettings::createWordWrapAction(owner);
    wordWrapAction->setObjectName(QStringLiteral("diffWordWrap"));
    toolBar->addAction(wordWrapAction);
    owner->addAction(wordWrapAction);

    // Apply the remembered presentation without writing it back: a programmatic setChecked
    // would otherwise persist the value it is reading.
    const QSettings settings = QcwSettings::get();
    layout = settings.value(QString { DiffLayoutSetting }).toString() == QStringLiteral("unified") ?
                 SuDiffView::Layout::Unified :
                 SuDiffView::Layout::SideBySide;
    compact = settings.value(QString { DiffCompactSetting }, false).toBool();
    {
        const QSignalBlocker layoutBlocker { layoutAction };
        layoutAction->setChecked(layout == SuDiffView::Layout::Unified);
        layoutAction->setToolTip(layout == SuDiffView::Layout::Unified ? SuDiffView::tr("Switch to side-by-side diff") :
                                                                         SuDiffView::tr("Switch to unified diff"));
        const QSignalBlocker compactBlocker { compactAction };
        compactAction->setChecked(compact);
    }
    if (model)
    {
        rebuild();
    }

    statusWidget = new QWidget { owner };
    statusWidget->setObjectName(QStringLiteral("diffStatus"));
    statusWidget->hide();
    auto* statusLayout = new QHBoxLayout { statusWidget };
    statusLayout->setContentsMargins(6, 0, 6, 0);
    statusLayout->setSpacing(12);
    statusLabel = new QLabel { statusWidget };
    statusLabel->setObjectName(QStringLiteral("diffStatusLabel"));
    statusLayout->addWidget(statusLabel);
    statusLayout->addStretch(1);
}

void SuDiffViewPrivate::applyEditorSettings()
{
    const SuEditorSettings settings = SuEditorSettings::load();
    settings.applyTo(leftViewer);
    settings.applyTo(rightViewer);
    applyWordWrap();
}

void SuDiffViewPrivate::applyWordWrap()
{
    // Side-by-side diff pads both panes to one display row per source row and synchronizes the
    // scrollbars by pixel value; wrapping either pane would break that alignment. The unified
    // layout shows a single pane, so it can follow the editor's Word Wrap choice.
    const SuEditorSettings settings = SuEditorSettings::load();
    const bool unifiedWrap = layout == SuDiffView::Layout::Unified && settings.wordWrap;
    if (leftViewer)
    {
        leftViewer->setWordWrap(unifiedWrap);
    }
    if (rightViewer)
    {
        rightViewer->setWordWrap(false);
    }
}

void SuDiffViewPrivate::connectViewer(SuPlainTextViewer* viewer)
{
    if (!viewer)
    {
        return;
    }

    QObject::connect(viewer, &SuTextViewer::paletteChanged, owner, [this]()
    {
        applyDecorations();
        // The role spans are theme-independent; only their colours are re-derived.
        applySourceHighlights();
    });
    if (auto* edit = qobject_cast<QPlainTextEdit*>(viewer->inputWidget()))
    {
        QObject::connect(edit->verticalScrollBar(), &QScrollBar::valueChanged, owner, [this, viewer](int value)
        {
            if (syncingScroll)
            {
                return;
            }
            SuPlainTextViewer* other = viewer == leftViewer ? rightViewer : leftViewer;
            auto* otherEdit = other ? qobject_cast<QPlainTextEdit*>(other->inputWidget()) : nullptr;
            if (!otherEdit)
            {
                return;
            }
            QScrollBar* otherBar = otherEdit->verticalScrollBar();
            syncingScroll = true;
            otherBar->setValue(qBound(0, value, otherBar->maximum()));
            syncingScroll = false;
        });
    }
    QObject::connect(viewer, &SuTextViewer::contextMenuAboutToShow, owner, [this](QMenu* menu)
    {
        owner->extendContextMenu(menu);
    });
    QObject::connect(viewer, &SuTextViewer::cursorPositionChanged, owner, [this, viewer]()
    {
        updateHunkFromCursor(viewer);
    });
    if (QWidget* viewport = viewer->viewportWidget())
    {
        viewport->installEventFilter(owner);
    }
}

void SuDiffViewPrivate::rebuild()
{
    applyWordWrap();
    hunkIndex = -1;
    if (!model)
    {
        showMessage(SuDiffView::tr("No diff loaded."));
        updateActions();
        updateStatus();
        owner->updateScenarioState();
        return;
    }

    if (model->isTooLarge())
    {
        showMessage(model->errorText().isEmpty() ? SuDiffView::tr("The inputs are too large to compare.") :
                                                   model->errorText());
        updateActions();
        updateStatus();
        owner->updateScenarioState();
        return;
    }

    rows = model->rows();
    if (rows.isEmpty())
    {
        showMessage(SuDiffView::tr("Both sides are empty; there is nothing to compare."));
        updateActions();
        updateStatus();
        owner->updateScenarioState();
        return;
    }

    leftViewer->setLineNumberWidthHint(0);
    rightViewer->setLineNumberWidthHint(0);
    rightViewer->show();
    suppressHunkCursorUpdates = true;
    if (layout == SuDiffView::Layout::Unified)
    {
        buildUnifiedRows();
        QStringList lines;
        lines.reserve(unifiedRows.size());
        for (const DisplayRow& row : std::as_const(unifiedRows))
        {
            lines.append(row.text);
        }
        leftDocument->setPlainText(lines.join(QLatin1Char { '\n' }));
        rightDocument->setPlainText(QString {});
        leftViewer->setLineNumberWidthHint(lineNumberDigits * 2 + 1);
        rightViewer->hide();
    }
    else
    {
        buildSideRows();
        QStringList leftLines;
        QStringList rightLines;
        leftViewer->setLineNumberWidthHint(lineNumberDigits);
        rightViewer->setLineNumberWidthHint(lineNumberDigits);
        leftLines.reserve(sideRows.size());
        rightLines.reserve(sideRows.size());
        for (const DisplayRow& row : std::as_const(sideRows))
        {
            if (row.gap)
            {
                leftLines.append(row.leftText);
                rightLines.append(row.rightText);
            }
            else
            {
                leftLines.append(row.kind == SuDiffRowKind::Added ? QString {} : row.leftText);
                rightLines.append(row.kind == SuDiffRowKind::Removed ? QString {} : row.rightText);
            }
        }
        leftDocument->setPlainText(leftLines.join(QLatin1Char { '\n' }));
        rightDocument->setPlainText(rightLines.join(QLatin1Char { '\n' }));
    }
    suppressHunkCursorUpdates = false;
    if (auto* leftEdit = qobject_cast<QPlainTextEdit*>(leftViewer->inputWidget()))
    {
        leftEdit->verticalScrollBar()->setValue(0);
    }
    if (auto* rightEdit = qobject_cast<QPlainTextEdit*>(rightViewer->inputWidget()))
    {
        rightEdit->verticalScrollBar()->setValue(0);
    }
    applyDecorations();
    applySourceHighlights();
    updateHeader();
    stack->setCurrentWidget(content);
    updateActions();
    updateStatus();
    owner->updateScenarioState();
}

void SuDiffViewPrivate::appendDisplayRow(int modelRow, bool unified)
{
    const SuDiffRow& row = rows.at(modelRow);
    QList<DisplayRow>& target = unified ? unifiedRows : sideRows;
    if (!unified)
    {
        DisplayRow display;
        display.kind = row.kind;
        display.changed = row.kind == SuDiffRowKind::Changed;
        display.leftLine = row.leftLine;
        display.rightLine = row.rightLine;
        display.modelRow = modelRow;
        display.leftText = row.leftText;
        display.rightText = row.rightText;
        target.append(display);
        return;
    }

    switch (row.kind)
    {
    case SuDiffRowKind::Context:
        target.append({ SuDiffRowKind::Context, false, false, -1, 0, row.leftLine, row.rightLine, modelRow,
                        QStringLiteral("  ") + row.leftText, row.leftText, row.rightText });
        break;
    case SuDiffRowKind::Removed:
        target.append({ SuDiffRowKind::Removed,
                        false,
                        false,
                        -1,
                        0,
                        row.leftLine,
                        -1,
                        modelRow,
                        QStringLiteral("- ") + row.leftText,
                        row.leftText,
                        {} });
        break;
    case SuDiffRowKind::Added:
        target.append({ SuDiffRowKind::Added,
                        false,
                        false,
                        -1,
                        0,
                        -1,
                        row.rightLine,
                        modelRow,
                        QStringLiteral("+ ") + row.rightText,
                        {},
                        row.rightText });
        break;
    case SuDiffRowKind::Changed:
        target.append({ SuDiffRowKind::Removed, true, false, -1, 0, row.leftLine, -1, modelRow,
                        QStringLiteral("- ") + row.leftText, row.leftText, row.rightText });
        target.append({ SuDiffRowKind::Added, true, false, -1, 0, -1, row.rightLine, modelRow,
                        QStringLiteral("+ ") + row.rightText, row.leftText, row.rightText });
        break;
    }
}

void SuDiffViewPrivate::buildSideRows()
{
    sideRows.clear();
    sideRows.reserve(rows.size());
    // Reserve the gutter for the whole file, not only for the rows compact mode keeps; the
    // compressed block count would otherwise shrink the number column and eat its padding.
    int maxLine = -1;
    for (const SuDiffRow& row : std::as_const(rows))
    {
        maxLine = qMax(maxLine, row.leftLine);
        maxLine = qMax(maxLine, row.rightLine);
    }
    lineNumberDigits = QString::number(qMax(1, maxLine + 1)).size();
    if (!compact)
    {
        for (int index = 0; index < rows.size(); ++index)
        {
            appendDisplayRow(index, false);
        }
        return;
    }

    QVector<bool> visible(rows.size(), false);
    for (const SuDiffHunk& hunk : model ? model->hunks() : QList<SuDiffHunk> {})
    {
        for (int row = hunk.firstRow; row < hunk.firstRow + hunk.rowCount && row < rows.size(); ++row)
        {
            visible[row] = true;
        }
    }
    const int threshold = qMax(1, 2 * (model ? model->options().contextLines : 3) + 1);

    for (int index = 0; index < rows.size();)
    {
        if (visible.at(index))
        {
            appendDisplayRow(index, false);
            ++index;
            continue;
        }

        int end = index;
        while (end < rows.size() && !visible.at(end))
        {
            ++end;
        }
        const int count = end - index;
        if (expandedGaps.contains(index) || count <= threshold)
        {
            for (int row = index; row < end; ++row)
            {
                appendDisplayRow(row, false);
            }
        }
        else
        {
            const QString marker = SuDiffView::tr("... %1 unchanged lines ...").arg(count);
            DisplayRow gap;
            gap.gap = true;
            gap.gapStart = index;
            gap.gapCount = count;
            gap.leftText = marker;
            gap.rightText = marker;
            sideRows.append(gap);
        }
        index = end;
    }
}

void SuDiffViewPrivate::buildUnifiedRows()
{
    unifiedRows.clear();
    int maxLine = -1;
    for (const SuDiffRow& row : std::as_const(rows))
    {
        maxLine = qMax(maxLine, row.leftLine);
        maxLine = qMax(maxLine, row.rightLine);
    }
    lineNumberDigits = QString::number(qMax(1, maxLine + 1)).size();
    if (!compact)
    {
        for (int index = 0; index < rows.size(); ++index)
        {
            appendDisplayRow(index, true);
        }
        return;
    }

    QVector<bool> visible(rows.size(), false);
    for (const SuDiffHunk& hunk : model ? model->hunks() : QList<SuDiffHunk> {})
    {
        for (int row = hunk.firstRow; row < hunk.firstRow + hunk.rowCount && row < rows.size(); ++row)
        {
            visible[row] = true;
        }
    }
    const int threshold = qMax(1, 2 * (model ? model->options().contextLines : 3) + 1);

    for (int index = 0; index < rows.size();)
    {
        if (visible.at(index))
        {
            appendDisplayRow(index, true);
            ++index;
            continue;
        }

        int end = index;
        while (end < rows.size() && !visible.at(end))
        {
            ++end;
        }
        const int count = end - index;
        if (expandedGaps.contains(index) || count <= threshold)
        {
            for (int row = index; row < end; ++row)
            {
                appendDisplayRow(row, true);
            }
        }
        else
        {
            const QString marker = SuDiffView::tr("... %1 unchanged lines ...").arg(count);
            DisplayRow gap;
            gap.gap = true;
            gap.gapStart = index;
            gap.gapCount = count;
            gap.text = marker;
            unifiedRows.append(gap);
        }
        index = end;
    }
}

void SuDiffViewPrivate::applyDecorations()
{
    QList<SuTextDecoration> leftDecorations;
    QList<SuTextDecoration> rightDecorations;

    if (layout == SuDiffView::Layout::Unified)
    {
        for (int index = 0; index < unifiedRows.size(); ++index)
        {
            const DisplayRow& row = unifiedRows.at(index);
            if (row.gap || row.kind == SuDiffRowKind::Context)
            {
                continue;
            }

            const int blockPosition = leftDocument->findBlockByNumber(index).position();
            SuTextDecoration decoration;
            decoration.start = blockPosition;
            decoration.length = 0;
            decoration.fullWidth = true;
            decoration.background = row.changed ?
                                        changedBackground() :
                                        (row.kind == SuDiffRowKind::Removed ? removedBackground() : addedBackground());
            leftDecorations.append(decoration);

            if (row.changed)
            {
                int leftStart = 0;
                int leftLength = 0;
                int rightStart = 0;
                int rightLength = 0;
                changedSpans(row.leftText, row.rightText, &leftStart, &leftLength, &rightStart, &rightLength);
                const int start = row.kind == SuDiffRowKind::Removed ? leftStart : rightStart;
                const int length = row.kind == SuDiffRowKind::Removed ? leftLength : rightLength;
                if (length > 0)
                {
                    SuTextDecoration word;
                    word.start = blockPosition + 2 + start;
                    word.length = length;
                    word.background = wordChangedBackground();
                    leftDecorations.append(word);
                }
            }
        }
        leftViewer->setDecorations(QString(DiffDecorationOwner), leftDecorations);
        rightViewer->clearDecorations(QString(DiffDecorationOwner));
        return;
    }

    leftDecorations.reserve(sideRows.size() / 2);
    rightDecorations.reserve(sideRows.size() / 2);
    for (int index = 0; index < sideRows.size(); ++index)
    {
        const DisplayRow& row = sideRows.at(index);
        if (row.gap || row.kind == SuDiffRowKind::Context)
        {
            continue;
        }

        const int blockPosition = leftDocument->findBlockByNumber(index).position();
        const int rightBlockPosition = rightDocument->findBlockByNumber(index).position();
        if (row.kind == SuDiffRowKind::Removed || row.kind == SuDiffRowKind::Changed)
        {
            SuTextDecoration decoration;
            decoration.start = blockPosition;
            decoration.length = 0;
            decoration.fullWidth = true;
            decoration.background = row.kind == SuDiffRowKind::Changed ? changedBackground() : removedBackground();
            leftDecorations.append(decoration);
        }
        if (row.kind == SuDiffRowKind::Added || row.kind == SuDiffRowKind::Changed)
        {
            SuTextDecoration decoration;
            decoration.start = rightBlockPosition;
            decoration.length = 0;
            decoration.fullWidth = true;
            decoration.background = row.kind == SuDiffRowKind::Changed ? changedBackground() : addedBackground();
            rightDecorations.append(decoration);
        }
        if (row.kind == SuDiffRowKind::Changed)
        {
            int leftStart = 0;
            int leftLength = 0;
            int rightStart = 0;
            int rightLength = 0;
            changedSpans(row.leftText, row.rightText, &leftStart, &leftLength, &rightStart, &rightLength);
            if (leftLength > 0)
            {
                SuTextDecoration word;
                word.start = blockPosition + leftStart;
                word.length = leftLength;
                word.background = wordChangedBackground();
                leftDecorations.append(word);
            }
            if (rightLength > 0)
            {
                SuTextDecoration word;
                word.start = rightBlockPosition + rightStart;
                word.length = rightLength;
                word.background = wordChangedBackground();
                rightDecorations.append(word);
            }
        }
    }

    leftViewer->setDecorations(QString(DiffDecorationOwner), leftDecorations);
    rightViewer->setDecorations(QString(DiffDecorationOwner), rightDecorations);
}

void SuDiffViewPrivate::updateHeader()
{
    const QString left = customLabels ? leftText : (model ? model->leftLabel() : QString {});
    const QString right = customLabels ? rightText : (model ? model->rightLabel() : QString {});
    leftLabel->setText(left);
    rightLabel->setText(right);
    header->setVisible(!left.isEmpty() || !right.isEmpty());
}

void SuDiffViewPrivate::updateStatus()
{
    updateActions();
    if (!model)
    {
        statusLabel->setText(SuDiffView::tr("No diff"));
        return;
    }
    if (model->isTooLarge())
    {
        statusLabel->setText(SuDiffView::tr("Diff unavailable"));
        return;
    }
    if (rows.isEmpty())
    {
        statusLabel->setText(SuDiffView::tr("No content"));
        return;
    }

    const SuDiffStats stats = model->stats();
    const int total = model->hunks().size();
    const QString hunkPosition = total == 0 ? QStringLiteral("0") : QString::number(hunkIndex >= 0 ? hunkIndex + 1 : 0);
    QString text = SuDiffView::tr("Hunk %1/%2 · +%3 -%4 ~%5")
                       .arg(hunkPosition)
                       .arg(total)
                       .arg(stats.added)
                       .arg(stats.removed)
                       .arg(stats.changed);
    if (hunkIndex < 0)
    {
        text += SuDiffView::tr(" · click a change or press F7");
    }
    if (model->isCoarse())
    {
        text += SuDiffView::tr(" (approximate)");
    }
    statusLabel->setText(text);
}

void SuDiffViewPrivate::updateActions()
{
    const bool hasHunks = model && !model->hunks().isEmpty();
    previousAction->setEnabled(hasHunks);
    nextAction->setEnabled(hasHunks);
    refreshAction->setEnabled(model != nullptr);
    if (layoutAction)
    {
        layoutAction->setEnabled(model != nullptr && !model->rows().isEmpty());
    }
    if (compactAction)
    {
        compactAction->setEnabled(model != nullptr && !model->rows().isEmpty());
    }
    if (wordWrapAction)
    {
        wordWrapAction->setEnabled(model != nullptr && !model->rows().isEmpty() &&
                                   layout == SuDiffView::Layout::Unified);
    }
}

quint64 SuDiffViewPrivate::currentTextHash() const
{
    if (!model)
    {
        return 0;
    }
    return qHash(model->leftText()) ^ (qHash(model->rightText()) * 31);
}

void SuDiffViewPrivate::clearSourceHighlights()
{
    if (leftHighlighter)
    {
        leftHighlighter->setRanges({});
    }
    if (rightHighlighter)
    {
        rightHighlighter->setRanges({});
    }
}

void SuDiffViewPrivate::applySourceHighlights()
{
    if (!leftHighlighter || !rightHighlighter)
    {
        return;
    }

    // A producer sets the spans right after the model texts. If the texts changed in between
    // (another setTexts), the old spans belong to another comparison and must not be mapped.
    if (!model || highlightTextHash == 0 || highlightTextHash != currentTextHash() ||
        (leftHighlights.isEmpty() && rightHighlights.isEmpty()))
    {
        clearSourceHighlights();
        return;
    }

    const QHash<int, QList<SourceSpan>> leftLines = splitBySourceLine(model->leftText(), leftHighlights);
    const QHash<int, QList<SourceSpan>> rightLines = splitBySourceLine(model->rightText(), rightHighlights);
    const SuEditorTheme theme = SuEditorTheme::fromPalette(leftViewer ? leftViewer->palette() : owner->palette());

    using MappedRanges = QHash<int, QList<QTextLayout::FormatRange>>;
    const auto appendSpans =
        [&theme](const QList<SourceSpan>& spans, int offset, QList<QTextLayout::FormatRange>* ranges)
    {
        for (const SourceSpan& span : spans)
        {
            ranges->append(highlightRange(span, offset, theme));
        }
    };

    MappedRanges leftMapped;
    MappedRanges rightMapped;
    if (layout == SuDiffView::Layout::Unified)
    {
        // One document holds both sides; the marker prefix shifts every source column by two.
        for (int index = 0; index < unifiedRows.size(); ++index)
        {
            const DisplayRow& row = unifiedRows.at(index);
            if (row.gap)
            {
                continue;
            }
            QList<QTextLayout::FormatRange> ranges;
            appendSpans(leftLines.value(row.leftLine), 2, &ranges);
            appendSpans(rightLines.value(row.rightLine), 2, &ranges);
            if (!ranges.isEmpty())
            {
                leftMapped.insert(index, ranges);
            }
        }
    }
    else
    {
        for (int index = 0; index < sideRows.size(); ++index)
        {
            const DisplayRow& row = sideRows.at(index);
            if (row.gap)
            {
                continue;
            }

            QList<QTextLayout::FormatRange> leftRanges;
            appendSpans(leftLines.value(row.leftLine), 0, &leftRanges);
            if (!leftRanges.isEmpty())
            {
                leftMapped.insert(index, leftRanges);
            }

            QList<QTextLayout::FormatRange> rightRanges;
            appendSpans(rightLines.value(row.rightLine), 0, &rightRanges);
            if (!rightRanges.isEmpty())
            {
                rightMapped.insert(index, rightRanges);
            }
        }
    }

    leftHighlighter->setRanges(leftMapped);
    rightHighlighter->setRanges(rightMapped);
}

void SuDiffViewPrivate::showMessage(const QString& text)
{
    clearSourceHighlights();
    leftViewer->clearDecorations(QString(DiffDecorationOwner));
    rightViewer->clearDecorations(QString(DiffDecorationOwner));
    message->setText(text);
    stack->setCurrentWidget(message);
}

QString SuDiffViewPrivate::lineNumberLabel(bool left, int blockNumber) const
{
    if (layout == SuDiffView::Layout::Unified)
    {
        if (blockNumber < 0 || blockNumber >= unifiedRows.size())
        {
            return {};
        }
        const DisplayRow& row = unifiedRows.at(blockNumber);
        if (row.gap)
        {
            return {};
        }
        const QString first =
            row.leftLine >= 0 ? QString::number(row.leftLine + 1) : QString(lineNumberDigits, QLatin1Char { ' ' });
        const QString second =
            row.rightLine >= 0 ? QString::number(row.rightLine + 1) : QString(lineNumberDigits, QLatin1Char { ' ' });
        return first + QLatin1Char { ' ' } + second;
    }

    if (blockNumber < 0 || blockNumber >= sideRows.size())
    {
        return {};
    }
    const DisplayRow& row = sideRows.at(blockNumber);
    if (row.gap)
    {
        return {};
    }
    const int line = left ? row.leftLine : row.rightLine;
    return line >= 0 ? QString::number(line + 1) : QString {};
}

int SuDiffViewPrivate::firstChangedRow(const SuDiffHunk& hunk) const
{
    const int end = qMin(static_cast<int>(rows.size()), hunk.firstRow + hunk.rowCount);
    for (int row = hunk.firstRow; row < end; ++row)
    {
        if (rows.at(row).kind != SuDiffRowKind::Context)
        {
            return row;
        }
    }
    return hunk.firstRow;
}

int SuDiffViewPrivate::hunkForModelRow(int modelRow) const
{
    if (!model || modelRow < 0)
    {
        return -1;
    }
    const QList<SuDiffHunk>& hunks = model->hunks();
    for (int index = 0; index < hunks.size(); ++index)
    {
        const SuDiffHunk& hunk = hunks.at(index);
        if (modelRow >= hunk.firstRow && modelRow < hunk.firstRow + hunk.rowCount)
        {
            return index;
        }
    }
    return -1;
}

void SuDiffViewPrivate::updateHunkFromCursor(SuPlainTextViewer* viewer)
{
    if (!model || !viewer || suppressHunkCursorUpdates || !rows.size())
    {
        return;
    }

    const int displayRow = viewer->textCursor().blockNumber();
    const QList<DisplayRow>& display = layout == SuDiffView::Layout::Unified ? unifiedRows : sideRows;
    if (displayRow < 0 || displayRow >= display.size())
    {
        return;
    }
    const int index = hunkForModelRow(display.at(displayRow).modelRow);
    if (index == hunkIndex)
    {
        return;
    }
    // Moving the caret is a selection gesture, like F7; it must not scroll the panes.
    hunkIndex = index;
    updateStatus();
    owner->updateScenarioState();
}

void SuDiffViewPrivate::revealHunk(int index)
{
    if (!model || index < 0 || index >= model->hunks().size() || rows.isEmpty())
    {
        return;
    }

    const SuDiffHunk hunk = model->hunks().at(index);
    const int modelRow = firstChangedRow(hunk);
    hunkIndex = index;

    int displayRow = modelRow;
    if (layout == SuDiffView::Layout::SideBySide && compact)
    {
        displayRow = -1;
        for (int row = 0; row < sideRows.size(); ++row)
        {
            if (sideRows.at(row).modelRow == modelRow && !sideRows.at(row).gap)
            {
                displayRow = row;
                break;
            }
        }
        if (displayRow < 0)
        {
            displayRow = 0;
        }
    }
    else if (layout == SuDiffView::Layout::Unified)
    {
        displayRow = -1;
        for (int row = 0; row < unifiedRows.size(); ++row)
        {
            if (unifiedRows.at(row).modelRow == modelRow && unifiedRows.at(row).kind != SuDiffRowKind::Context)
            {
                displayRow = row;
                break;
            }
        }
        if (displayRow < 0)
        {
            for (int row = 0; row < unifiedRows.size(); ++row)
            {
                if (unifiedRows.at(row).modelRow == modelRow)
                {
                    displayRow = row;
                    break;
                }
            }
        }
        if (displayRow < 0)
        {
            return;
        }
    }

    for (SuPlainTextViewer* viewer : { leftViewer, rightViewer })
    {
        if (layout == SuDiffView::Layout::Unified && viewer != leftViewer)
        {
            continue;
        }
        const QTextBlock block = viewer->document()->findBlockByNumber(displayRow);
        if (!block.isValid())
        {
            continue;
        }
        QTextCursor cursor { block };
        cursor.movePosition(QTextCursor::StartOfBlock);
        cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        viewer->setTextCursor(cursor);
    }
    leftViewer->centerCursor();
    updateStatus();
    owner->updateScenarioState();
}

bool SuDiffView::eventFilter(QObject* watched, QEvent* event)
{
    if (impl && event->type() == QEvent::MouseButtonPress)
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        for (SuPlainTextViewer* viewer : { impl->leftViewer, impl->rightViewer })
        {
            if (!viewer || watched != viewer->viewportWidget())
            {
                continue;
            }
            auto* edit = qobject_cast<QPlainTextEdit*>(viewer->inputWidget());
            if (!edit)
            {
                continue;
            }
            const QPoint position = mouse->position().toPoint();
            const QTextCursor clicked = edit->cursorForPosition(position);
            // A click in the empty space below the last row also lands on the last block; only
            // a click on the block's own line may expand a collapsed gap.
            const QRect clickedRect = edit->cursorRect(clicked);
            if (position.y() < clickedRect.top() || position.y() > clickedRect.bottom())
            {
                continue;
            }
            const int block = clicked.blockNumber();
            const QList<SuDiffViewPrivate::DisplayRow>& rows =
                impl->layout == Layout::Unified ? impl->unifiedRows : impl->sideRows;
            if (block >= 0 && block < rows.size() && rows.at(block).gap)
            {
                impl->expandedGaps.insert(rows.at(block).gapStart);
                impl->rebuild();
                return true;
            }
        }
    }
    return QcwView::eventFilter(watched, event);
}

SuDiffView::SuDiffView(QWidget* parent) :
    QcwView { parent }, impl { new SuDiffViewPrivate { this } }
{
    impl->buildUi();
    retranslateUi();
}

SuDiffView::~SuDiffView()
{
    if (impl)
    {
        // The model is borrowed and may be a child of this view, deleted later by ~QObject.
        // Its destroyed() hook above touches impl, so drop it before impl goes away.
        if (impl->model)
        {
            QObject::disconnect(impl->model, nullptr, this, nullptr);
        }

        // The highlighters are children of their documents and touch them while detaching, so
        // they go before the documents (the same lifetime rule as SuDocumentSyntax).
        delete impl->leftHighlighter;
        impl->leftHighlighter = nullptr;
        delete impl->rightHighlighter;
        impl->rightHighlighter = nullptr;

        // The viewers borrow the documents, so they must die first (SuDocument's ownership rule
        // applies to every viewer, not only to an editor).
        delete impl->leftViewer;
        impl->leftViewer = nullptr;
        delete impl->rightViewer;
        impl->rightViewer = nullptr;
        delete impl->leftDocument;
        impl->leftDocument = nullptr;
        delete impl->rightDocument;
        impl->rightDocument = nullptr;
        delete impl;
        impl = nullptr;
    }
}

void SuDiffView::setModel(SuDiffModel* model)
{
    if (impl->model == model)
    {
        return;
    }

    if (impl->model)
    {
        QObject::disconnect(impl->model, nullptr, this, nullptr);
    }
    impl->model = model;
    if (impl->model)
    {
        QObject::connect(impl->model, &SuDiffModel::changed, this, [this]()
        {
            impl->rebuild();
        });
        QObject::connect(impl->model, &QObject::destroyed, this, [this]()
        {
            impl->model = nullptr;
            impl->rows.clear();
            impl->showMessage(tr("No diff loaded."));
            impl->updateActions();
            impl->updateStatus();
        });
    }
    impl->rebuild();

    if (!impl->extrasInstalled)
    {
        impl->extrasInstalled = true;
        populateToolBar(impl->toolBar);
    }
}

SuDiffModel* SuDiffView::model() const
{
    return impl->model;
}

void SuDiffView::setSideLabels(const QString& left, const QString& right)
{
    impl->customLabels = !left.isEmpty() || !right.isEmpty();
    impl->leftText = left;
    impl->rightText = right;
    impl->updateHeader();
}

void SuDiffView::setLayout(Layout layout)
{
    if (impl->layout == layout)
    {
        return;
    }
    impl->layout = layout;
    QSettings settings = QcwSettings::get();
    settings.setValue(QString { DiffLayoutSetting },
                      layout == Layout::Unified ? QStringLiteral("unified") : QStringLiteral("side-by-side"));
    if (impl->layoutAction)
    {
        const QSignalBlocker blocker { impl->layoutAction };
        impl->layoutAction->setChecked(layout == Layout::Unified);
        impl->layoutAction->setToolTip(layout == Layout::Unified ? tr("Switch to side-by-side diff") :
                                                                   tr("Switch to unified diff"));
    }
    impl->rebuild();
}

SuDiffView::Layout SuDiffView::layout() const
{
    return impl->layout;
}

void SuDiffView::setCompactMode(bool compact)
{
    if (!impl->compactAction)
    {
        topRightToolBar();
    }
    if (impl->compact == compact)
    {
        return;
    }
    impl->compact = compact;
    {
        const QSignalBlocker blocker { impl->compactAction };
        impl->compactAction->setChecked(compact);
    }
    impl->expandedGaps.clear();
    impl->rebuild();
    QSettings settings = QcwSettings::get();
    settings.setValue(QString { DiffCompactSetting }, compact);
}

bool SuDiffView::isCompactMode() const
{
    return impl->compact;
}

void SuDiffView::setPresentation(Layout layout, bool compact)
{
    const bool layoutChanged = impl->layout != layout;
    const bool compactChanged = impl->compact != compact;
    if (!layoutChanged && !compactChanged)
    {
        return;
    }

    impl->layout = layout;
    impl->compact = compact;
    impl->expandedGaps.clear();

    if (impl->layoutAction)
    {
        const QSignalBlocker blocker { impl->layoutAction };
        impl->layoutAction->setChecked(layout == Layout::Unified);
        impl->layoutAction->setToolTip(layout == Layout::Unified ? tr("Switch to side-by-side diff") :
                                                                   tr("Switch to unified diff"));
    }
    if (impl->compactAction)
    {
        const QSignalBlocker blocker { impl->compactAction };
        impl->compactAction->setChecked(compact);
    }

    impl->rebuild();
}

int SuDiffView::currentHunk() const
{
    return impl->hunkIndex;
}

void SuDiffView::nextHunk()
{
    if (!impl->model)
    {
        return;
    }
    const int count = impl->model->hunks().size();
    if (count == 0)
    {
        return;
    }
    const int next = impl->hunkIndex < 0 ? 0 : (impl->hunkIndex + 1) % count;
    impl->revealHunk(next);
}

void SuDiffView::previousHunk()
{
    if (!impl->model)
    {
        return;
    }
    const int count = impl->model->hunks().size();
    if (count == 0)
    {
        return;
    }
    const int previous = impl->hunkIndex < 0 ? count - 1 : (impl->hunkIndex - 1 + count) % count;
    impl->revealHunk(previous);
}

void SuDiffView::refresh()
{
    emit refreshRequested();
}

void SuDiffView::setScenarioMessage(const QString& message)
{
    if (message.isEmpty())
    {
        if (impl->stack->currentWidget() == impl->content)
        {
            return;
        }
        impl->rebuild();
        return;
    }

    impl->hunkIndex = -1;
    impl->showMessage(message);
    impl->updateActions();
    impl->updateStatus();
    updateScenarioState();
}

void SuDiffView::setSourceHighlights(const SuTextHighlightSpans& left, const SuTextHighlightSpans& right)
{
    impl->leftHighlights = left;
    impl->rightHighlights = right;
    impl->highlightTextHash = impl->currentTextHash();
    impl->applySourceHighlights();
}

QToolBar* SuDiffView::topRightToolBar() const
{
    return impl->toolBar;
}

QWidget* SuDiffView::statusBarWidget() const
{
    return impl->statusWidget;
}

void SuDiffView::retranslateUi()
{
    QcwView::retranslateUi();
    if (!impl)
    {
        return;
    }
    impl->previousAction->setText(tr("Previous Hunk"));
    impl->previousAction->setToolTip(tr("Previous Hunk (Shift+F7)"));
    impl->previousAction->setStatusTip(tr("Select the previous changed region"));
    impl->nextAction->setText(tr("Next Hunk"));
    impl->nextAction->setToolTip(tr("Next Hunk (F7)"));
    impl->nextAction->setStatusTip(tr("Select the next changed region"));
    impl->refreshAction->setText(tr("Refresh"));
    impl->refreshAction->setToolTip(tr("Re-read both sides"));
    impl->refreshAction->setStatusTip(tr("Reload the two sides and compare them again"));
    impl->layoutAction->setText(tr("Unified Diff"));
    impl->layoutAction->setToolTip(impl->layout == Layout::Unified ? tr("Switch to side-by-side diff") :
                                                                     tr("Switch to unified diff"));
    impl->layoutAction->setStatusTip(tr("Toggle the unified diff layout"));
    impl->compactAction->setText(tr("Collapse Unchanged"));
    impl->compactAction->setToolTip(tr("Hide long runs of unchanged lines; click a collapsed row to expand that run"));
    impl->compactAction->setStatusTip(
        tr("Collapse unchanged context between hunks; a clicked '…' row is expanded individually"));
    impl->wordWrapAction->setText(tr("Word Wrap"));
    impl->wordWrapAction->setToolTip(tr("Wrap long lines in the unified diff layout"));
    impl->wordWrapAction->setStatusTip(tr("Wrap long lines in the unified diff; side-by-side stays unwrapped"));
    impl->toolBar->setAccessibleName(tr("Diff toolbar"));
}

void SuDiffView::populateToolBar(QToolBar* toolbar)
{
    Q_UNUSED(toolbar)
}

void SuDiffView::extendContextMenu(QMenu* menu)
{
    Q_UNUSED(menu)
}

void SuDiffView::updateScenarioState()
{
}

QT_END_NAMESPACE
