// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSearchResultsView.h"

#include "SuSearchResultsModel.h"
#include "SuSearchResultsService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuToolBar.h"

#include <QcwPerspective.h>
#include <QcwTabFolder.h>
#include <QcwTabFolderContainer.h>
#include <QcwTreeProxyModel.h>
#include <QcwWindow.h>
#include <QcwFixedRowHeightItemDelegate.h>

#include <QAction>
#include <QApplication>
#include <QBoxLayout>
#include <QFontMetrics>
#include <QIcon>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSet>
#include <QShowEvent>
#include <QSpacerItem>
#include <QStyle>
#include <QTextLayout>
#include <QTextOption>
#include <QToolBar>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{

// Extra horizontal room required before the summary and rewrite controls share a row.
constexpr int SummarySameRowPadding = 80;

/**
 * The match row: `line:column` followed by the complete source line, with the hit painted in
 * the theme's highlight colour. Group rows keep the default delegate.
 *
 * The full line can be wider than the panel. The match is what the reader came for, so it is
 * fitted first and the head is elided from the left, the tail from the right; the tooltip keeps
 * the untouched line. A selected row already has the highlight background, so there the match
 * is underlined instead of painted over it.
 */
class SuSearchResultsItemDelegate : public QcwFixedRowHeightItemDelegate
{
public:
    using QcwFixedRowHeightItemDelegate::QcwFixedRowHeightItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const QString lineText = index.data(SuSearchResultsRoles::LineTextRole).toString();
        if (!index.parent().isValid() || lineText.isEmpty())
        {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);

        QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
        const QRect textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &opt, opt.widget);
        const bool selected = opt.state & QStyle::State_Selected;
        const QPalette palette = opt.palette;
        const QColor textColor = selected ? palette.color(QPalette::HighlightedText) : palette.color(QPalette::Text);

        opt.text.clear();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const QFontMetrics metrics { opt.font };
        const QString prefix = QStringLiteral("%1:%2  ")
                                   .arg(index.data(SuSearchResultsRoles::LineRole).toInt() + 1)
                                   .arg(index.data(SuSearchResultsRoles::CharacterRole).toInt() + 1);
        int available = textRect.width() - metrics.horizontalAdvance(prefix);
        if (available <= 0)
        {
            return;
        }

        const int start = index.data(SuSearchResultsRoles::MatchStartRole).toInt();
        const int length = index.data(SuSearchResultsRoles::MatchLengthRole).toInt();
        QString head = lineText.left(start);
        QString match = lineText.mid(start, length);
        QString tail = lineText.mid(start + length);

        int matchWidth = metrics.horizontalAdvance(match);
        if (matchWidth > available)
        {
            match = metrics.elidedText(match, Qt::ElideRight, available);
            matchWidth = metrics.horizontalAdvance(match);
        }

        const int headAvailable = qMax(0, available - matchWidth);
        head = metrics.elidedText(head, Qt::ElideLeft, headAvailable);
        const int tailAvailable = qMax(0, available - metrics.horizontalAdvance(head) - matchWidth);
        tail = metrics.elidedText(tail, Qt::ElideRight, tailAvailable);

        const QString visible = head + match + tail;
        if (visible.isEmpty())
        {
            return;
        }

        QTextLayout layout { visible, opt.font };
        QTextOption textOption;
        textOption.setWrapMode(QTextOption::NoWrap);
        layout.setTextOption(textOption);

        QTextCharFormat matchFormat;
        if (selected)
        {
            matchFormat.setFontUnderline(true);
        }
        else
        {
            QColor background = palette.color(QPalette::Highlight);
            background.setAlpha(70);
            matchFormat.setBackground(background);
        }

        QTextLayout::FormatRange range;
        range.start = head.size();
        range.length = match.size();
        range.format = matchFormat;
        layout.setFormats({ range });

        layout.beginLayout();
        QTextLine line = layout.createLine();
        if (line.isValid())
        {
            line.setLineWidth(available);
        }
        layout.endLayout();

        painter->save();
        painter->setClipRect(textRect);
        painter->setPen(textColor);
        const int baseline = textRect.center().y() + (metrics.ascent() - metrics.descent()) / 2;
        painter->drawText(QPoint { textRect.left(), baseline }, prefix);
        layout.draw(painter, QPointF { qreal(textRect.left() + metrics.horizontalAdvance(prefix)),
                                       qreal(baseline - metrics.ascent()) });
        painter->restore();
    }
};

} // namespace

class SuSearchResultsViewPrivate
{
public:
    explicit SuSearchResultsViewPrivate(SuSearchResultsView* interface);

    void activateIndex(const QModelIndex& proxyIndex);
    void attachToService();
    void syncFromService();
    void handleSessionReset(const QString& windowId);
    void handleMatchesAppended(SuSearchSession session, const QList<SuSearchMatch>& matches);
    void handleCancelling(SuSearchSession session);
    void handleFinished(SuSearchSession session, const SuSearchEnd& end);
    void applyState(const SuSearchSessionState& state);
    void clearShown();
    QString windowId() const;
    void updateStatus();
    void syncTitle();
    void expandNewGroups();
    void setSearchUiActive(bool active);
    void populateToolBar();
    void applyOptions();
    void updateTransformButton();
    void updateTransformControls();
    void setStatusText(const QString& text);
    void updateSummaryLayout();
    bool transformValueValid() const;
    void requestApply();

public:
    SuSearchResultsView* owner;

    QPointer<SuSearchResultsService> service;
    SuSearchResultsModel* model { nullptr };
    QcwTreeProxyModel* proxyModel { nullptr };
    QLabel* statusLabel { nullptr };
    QToolBar* toolBar { nullptr };
    QAction* cancelAction { nullptr };
    QAction* clearAction { nullptr };
    QBoxLayout* summaryLayout { nullptr };
    QSpacerItem* summarySpacer { nullptr };
    QWidget* transformRow { nullptr };
    QLineEdit* transformEdit { nullptr };
    QPushButton* transformButton { nullptr };
    QLabel* transformStatusLabel { nullptr };
    SuSearchOptions options;
    bool transformApplied { false };
    bool transformEdited { false };
    bool updatingTransform { false };
    QString title;
    QSet<QString> expandedGroups;
    SuSearchSession session { 0 };
    bool searching { false };
    bool cancelling { false };
    SuSearchEnd end;
};

// -----------------------------------------------------------------------------

SuSearchResultsView::SuSearchResultsView(QWidget* parent) :
    SuTreeView { parent }, impl { new SuSearchResultsViewPrivate { this } }
{
    impl->toolBar = new SuToolBar { this };
    impl->toolBar->setObjectName(QStringLiteral("searchResultsToolBar"));
    impl->toolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    impl->toolBar->setMovable(false);
    impl->toolBar->setFloatable(false);

    impl->cancelAction = new QAction { tr("Cancel"), this };
    impl->cancelAction->setObjectName(QStringLiteral("searchResultsCancel"));
    impl->cancelAction->setIcon(SuIcons::icon(SuIconNames::SearchStop));
    impl->cancelAction->setVisible(false);
    impl->cancelAction->setEnabled(false);

    connect(impl->cancelAction, &QAction::triggered, this, [this]()
    {
        if (impl->searching && !impl->cancelling)
        {
            emit cancelRequested();
        }
    });

    impl->clearAction = new QAction { tr("Clear All Results"), this };
    impl->clearAction->setObjectName(QStringLiteral("searchResultsClear"));
    impl->clearAction->setIcon(SuIcons::icon(SuIconNames::Clear));
    impl->clearAction->setToolTip(tr("Clear All Results"));
    impl->clearAction->setEnabled(false);
    connect(impl->clearAction, &QAction::triggered, this, [this]()
    {
        if (impl->searching)
        {
            return;
        }
        // Clear is service state, not panel state: every consumer of the window's session must
        // drop the same rows and annotations together.
        if (impl->service)
        {
            impl->service->clearResults(this);
        }
        else
        {
            impl->clearShown();
        }
    });
}

QToolBar* SuSearchResultsView::topRightToolBar() const
{
    return impl ? impl->toolBar : nullptr;
}

SuSearchResultsView::~SuSearchResultsView()
{
    delete impl;
}

bool SuSearchResultsView::isSearching() const
{
    return impl->searching;
}

QString SuSearchResultsView::title() const
{
    return impl->title;
}

int SuSearchResultsView::matchCount() const
{
    return impl->model ? impl->model->matchCount() : 0;
}

int SuSearchResultsView::fileCount() const
{
    return impl->model ? impl->model->fileCount() : 0;
}

QList<SuSearchMatch> SuSearchResultsView::matches() const
{
    return impl->model ? impl->model->allMatches() : QList<SuSearchMatch> {};
}

SuSearchOptions SuSearchResultsView::searchOptions() const
{
    return impl->options;
}

void SuSearchResultsView::focusTransformField()
{
    if (!impl->transformEdit || !impl->transformRow || impl->options.transform == SuSearchTransform::None)
    {
        return;
    }

    // The panel is activated just after the result arrives; deferring the focus lets the tab
    // switch and the row's show() settle first.
    QTimer::singleShot(0, this, [this]()
    {
        if (!impl->transformRow || !impl->transformEdit || !impl->transformRow->isVisible())
        {
            return;
        }
        impl->transformEdit->setFocus(Qt::OtherFocusReason);
        impl->transformEdit->selectAll();
    });
}

void SuSearchResultsView::setTransformResult(const QString& message, bool applied)
{
    if (!impl->transformRow || impl->options.transform == SuSearchTransform::None)
    {
        return;
    }

    impl->transformApplied = applied;
    if (impl->transformStatusLabel)
    {
        impl->transformStatusLabel->setText(message);
    }
    impl->updateTransformButton();
}

bool SuSearchResultsView::postSetupUi()
{
    auto* view = internalView();
    if (!view)
    {
        return false;
    }

    impl->model = qobject_cast<SuSearchResultsModel*>(sourceModel());
    impl->proxyModel = qobject_cast<QcwTreeProxyModel*>(proxyModel());

    if (!impl->model || !impl->proxyModel)
    {
        return false;
    }

    view->setHeaderHidden(true);
    view->setUniformRowHeights(true);
    view->setItemDelegate(new SuSearchResultsItemDelegate { view });

    // The rewrite row: a Rename/Replace result gets one field and one icon button. The
    // placeholder carries the intent, so no text label competes with the summary for width.
    impl->transformRow = new QWidget { this };
    impl->transformRow->setObjectName(QStringLiteral("searchResultsTransformRow"));
    auto* transformLayout = new QHBoxLayout { impl->transformRow };
    transformLayout->setContentsMargins(6, 0, 6, 0);
    transformLayout->setSpacing(6);
    impl->transformEdit = new QLineEdit { impl->transformRow };
    impl->transformEdit->setObjectName(QStringLiteral("searchResultsTransformEdit"));
    impl->transformEdit->setClearButtonEnabled(true);
    impl->transformEdit->setMinimumWidth(200);
    impl->transformButton = new QPushButton { impl->transformRow };
    impl->transformButton->setObjectName(QStringLiteral("searchResultsTransformApply"));
    impl->transformStatusLabel = new QLabel { impl->transformRow };
    impl->transformStatusLabel->setObjectName(QStringLiteral("searchResultsTransformStatus"));
    transformLayout->addWidget(impl->transformEdit);
    transformLayout->addWidget(impl->transformButton);
    transformLayout->addWidget(impl->transformStatusLabel, 1);
    impl->transformRow->hide();

    connect(impl->transformEdit, &QLineEdit::textChanged, this, [this]()
    {
        if (!impl->updatingTransform)
        {
            impl->transformEdited = true;
        }
        impl->updateTransformButton();
    });
    connect(impl->transformEdit, &QLineEdit::returnPressed, this, [this]()
    {
        impl->requestApply();
    });
    connect(impl->transformButton, &QPushButton::clicked, this, [this]()
    {
        impl->requestApply();
    });

    impl->statusLabel = new QLabel { this };
    impl->statusLabel->setObjectName(QStringLiteral("searchResultsStatus"));
    impl->statusLabel->setContentsMargins(6, 3, 6, 3);
    impl->statusLabel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);

    // The summary and the rewrite controls share one responsive box: a wide panel puts them on
    // one row (summary left, field and icon button right); a narrow panel stacks them.
    impl->summaryLayout = new QBoxLayout { QBoxLayout::TopToBottom };
    impl->summaryLayout->setObjectName(QStringLiteral("searchResultsSummaryLayout"));
    impl->summaryLayout->setContentsMargins(0, 0, 0, 0);
    impl->summaryLayout->setSpacing(6);
    impl->summaryLayout->addWidget(impl->statusLabel);
    impl->summaryLayout->addWidget(impl->transformRow);
    // The spacer keeps the rewrite controls next to the summary instead of pushing them to the
    // far right; in the stacked direction it is collapsed so it does not add vertical space.
    impl->summarySpacer = new QSpacerItem { 0, 0, QSizePolicy::Expanding, QSizePolicy::Minimum };
    impl->summaryLayout->addItem(impl->summarySpacer);
    mainLayout()->insertLayout(0, impl->summaryLayout);

    connect(view, &QTreeView::activated, this, [this](const QModelIndex& index)
    {
        impl->activateIndex(index);
    });

    impl->attachToService();
    impl->syncTitle();
    impl->updateStatus();
    impl->updateSummaryLayout();

    // The creator adds the tab after setup(), and a restored folder applies the saved tab text
    // after this call returns. One deferred sync covers both without depending on the view
    // becoming visible. It also picks up a session the service already holds when the view is
    // created after the search (the service creates the panel before it announces a session).
    QTimer::singleShot(0, this, [this]()
    {
        impl->attachToService();
        impl->syncFromService();
        impl->syncTitle();
    });
    return true;
}

void SuSearchResultsView::retranslateUi()
{
    SuTreeView::retranslateUi();

    if (impl->cancelAction)
    {
        impl->cancelAction->setText(tr("Cancel"));
        impl->cancelAction->setToolTip(tr("Cancel"));
    }
    if (impl->clearAction)
    {
        impl->clearAction->setText(tr("Clear All Results"));
        impl->clearAction->setToolTip(tr("Clear All Results"));
    }
    if (impl->transformRow && impl->options.transform != SuSearchTransform::None)
    {
        impl->updateTransformControls();
    }
    impl->populateToolBar();
    impl->updateStatus();
}

void SuSearchResultsView::showEvent(QShowEvent* event)
{
    SuTreeView::showEvent(event);

    // The panel may have been created before the window was known, or may have missed a signal
    // while hidden; pull the service's state before the reader sees a stale (or empty) tree.
    impl->attachToService();
    impl->syncFromService();

    // QCW saves the tab text in the layout, so a layout written by an older build can still
    // carry a result title here. Showing the view is late enough for the tab to exist and early
    // enough for the reader to never see the old title.
    impl->syncTitle();
}

void SuSearchResultsView::resizeEvent(QResizeEvent* event)
{
    SuTreeView::resizeEvent(event);
    if (impl)
    {
        impl->updateSummaryLayout();
    }
}

// -----------------------------------------------------------------------------

SuSearchResultsViewPrivate::SuSearchResultsViewPrivate(SuSearchResultsView* interface) :
    owner { interface }
{
}

void SuSearchResultsViewPrivate::attachToService()
{
    if (service)
    {
        return;
    }

    service = SuServices::get<SuSearchResultsService>();
    if (!service)
    {
        return;
    }

    QObject::connect(service, &SuSearchResultsService::searchResultsShown, owner,
                     [this](const QString& windowId, SuSearchSession)
    {
        handleSessionReset(windowId);
    });
    QObject::connect(service, &SuSearchResultsService::searchingStarted, owner,
                     [this](const QString& windowId, SuSearchSession)
    {
        handleSessionReset(windowId);
    });
    QObject::connect(service, &SuSearchResultsService::searchMatchesAppended, owner,
                     [this](SuSearchSession session, const QList<SuSearchMatch>& matches)
    {
        handleMatchesAppended(session, matches);
    });
    QObject::connect(service, &SuSearchResultsService::searchCancelling, owner, [this](SuSearchSession session)
    {
        handleCancelling(session);
    });
    QObject::connect(service, &SuSearchResultsService::searchingEnded, owner,
                     [this](SuSearchSession session, const SuSearchEnd& end)
    {
        handleFinished(session, end);
    });
    QObject::connect(service, &SuSearchResultsService::searchCleared, owner, [this](const QString& windowId)
    {
        if (windowId == this->windowId())
        {
            clearShown();
        }
    });
}

void SuSearchResultsViewPrivate::syncFromService()
{
    if (!service)
    {
        return;
    }

    const QString id = windowId();
    if (id.isEmpty())
    {
        return;
    }

    const SuSearchSessionState state = service->sessionState(id);
    if (state.session == session && state.searching == searching && state.cancelling == cancelling)
    {
        // No reset happened while the view was not listening; keep the reader's expansion and
        // selection untouched.
        return;
    }

    applyState(state);
}

QString SuSearchResultsViewPrivate::windowId() const
{
    return suSearchWindowId(owner->owningWindow());
}

void SuSearchResultsViewPrivate::handleSessionReset(const QString& windowId)
{
    if (!service || windowId != this->windowId())
    {
        return;
    }

    const SuSearchSessionState state = service->sessionState(windowId);
    applyState(state);
    // A live rename/replace result (or the start of a Replace search) wants the field focused;
    // a result restored by an initial sync does not, so starting the application never steals
    // focus.
    owner->focusTransformField();
}

void SuSearchResultsViewPrivate::handleMatchesAppended(SuSearchSession sessionId, const QList<SuSearchMatch>& matches)
{
    if (sessionId != session || !searching)
    {
        return;
    }

    if (model)
    {
        model->appendMatches(matches);
    }
    expandNewGroups();
    updateTransformButton();
    updateStatus();
}

void SuSearchResultsViewPrivate::handleCancelling(SuSearchSession sessionId)
{
    if (sessionId != session || !searching || cancelling)
    {
        return;
    }

    cancelling = true;
    if (cancelAction)
    {
        cancelAction->setEnabled(false);
    }
    updateStatus();
}

void SuSearchResultsViewPrivate::handleFinished(SuSearchSession sessionId, const SuSearchEnd& searchEnd)
{
    if (sessionId != session)
    {
        return;
    }

    searching = false;
    cancelling = false;
    end = searchEnd;
    setSearchUiActive(false);
    expandNewGroups();
    updateTransformButton();
    updateStatus();
}

void SuSearchResultsViewPrivate::applyState(const SuSearchSessionState& state)
{
    if (state.session == 0)
    {
        clearShown();
        return;
    }

    session = state.session;
    title = state.title;
    options = state.options;
    searching = state.searching;
    cancelling = state.cancelling;
    end = state.end;
    transformApplied = false;
    transformEdited = false;
    expandedGroups.clear();

    if (model)
    {
        model->setMatches(state.matches);
    }

    setSearchUiActive(state.searching);
    applyOptions();
    if (!state.searching)
    {
        if (auto* view = owner->internalView())
        {
            view->expandAll();
        }
    }
    else
    {
        expandNewGroups();
    }

    updateStatus();
    emit owner->resultChanged();
}

void SuSearchResultsViewPrivate::clearShown()
{
    session = 0;
    title.clear();
    options = {};
    searching = false;
    cancelling = false;
    transformApplied = false;
    transformEdited = false;
    end = {};
    expandedGroups.clear();

    if (model)
    {
        model->clearMatches();
    }

    setSearchUiActive(false);
    applyOptions();
    updateStatus();
    if (auto* view = owner->internalView())
    {
        view->clearSelection();
    }
    emit owner->resultChanged();
}

void SuSearchResultsViewPrivate::activateIndex(const QModelIndex& proxyIndex)
{
    if (!proxyIndex.isValid() || !model || !owner->proxyModel())
    {
        return;
    }

    SuSearchMatch match;
    if (!model->matchAt(owner->proxyModel()->mapToSource(proxyIndex), &match))
    {
        return;
    }

    QString matchedText;
    if (match.range.end.line == match.range.start.line && !match.lineText.isEmpty())
    {
        const int start = qBound(0, match.range.start.character, match.lineText.size());
        const int end = qBound(start, match.range.end.character, match.lineText.size());
        matchedText = match.lineText.mid(start, end - start);
    }

    emit owner->matchActivated(match.path, match.range.start.line + 1, match.range.start.character + 1,
                               match.range.end.line + 1, match.range.end.character + 1, matchedText);
}

void SuSearchResultsViewPrivate::syncTitle()
{
    // The title never follows the result: QCW writes it into the saved layout, and a restored
    // panel holds no result, so a result-specific title would describe content that is gone.
    // The result title and the counts are in the status line. QCW does not make tab text follow
    // windowTitle, and both C++ perspectives pre-create the panel, so every tab showing this
    // view is synced too.
    const QString title = SuSearchResultsView::tr("Search Results");
    owner->setWindowTitle(title);

    QcwWindow* window = owner->owningWindow();
    if (!window)
    {
        return;
    }

    for (QcwPerspective* perspective : window->allPerspectives())
    {
        if (!perspective)
        {
            continue;
        }

        QSet<QcwTabFolder*> folders = perspective->floatingFolders();
        if (auto* container = perspective->folderContainer())
        {
            folders.unite(container->folders());
        }

        for (QcwTabFolder* folder : folders)
        {
            const int index = folder->indexOf(owner);
            if (index >= 0)
            {
                folder->setTabText(index, title);
            }
        }
    }
}

void SuSearchResultsViewPrivate::updateStatus()
{
    if (clearAction)
    {
        clearAction->setEnabled(!searching && owner->matchCount() > 0);
    }

    if (!statusLabel)
    {
        return;
    }

    const int matches = owner->matchCount();
    const int files = owner->fileCount();

    if (searching)
    {
        if (cancelling)
        {
            setStatusText(title.isEmpty() ? SuSearchResultsView::tr("Cancelling...") :
                                            SuSearchResultsView::tr("%1, cancelling...").arg(title));
        }
        else if (matches == 0)
        {
            setStatusText(title.isEmpty() ? SuSearchResultsView::tr("Searching...") :
                                            SuSearchResultsView::tr("%1, searching...").arg(title));
        }
        else
        {
            setStatusText(
                title.isEmpty() ?
                    SuSearchResultsView::tr("Searching... %1 result(s) in %2 file(s)").arg(matches).arg(files) :
                    SuSearchResultsView::tr("%1, searching... %2 result(s) in %3 file(s)")
                        .arg(title)
                        .arg(matches)
                        .arg(files));
        }
        return;
    }

    QString suffix;
    if (end.skippedFiles > 0)
    {
        suffix += SuSearchResultsView::tr(", %1 file(s) skipped").arg(end.skippedFiles);
    }
    if (end.truncated)
    {
        suffix += SuSearchResultsView::tr(", stopped at the match limit");
    }

    QString text;
    switch (end.reason)
    {
    case SuSearchEnd::Reason::Cancelled:
        text =
            title.isEmpty() ?
                SuSearchResultsView::tr("Cancelled: %1 result(s) in %2 file(s)").arg(matches).arg(files) :
                SuSearchResultsView::tr("%1, cancelled: %2 result(s) in %3 file(s)").arg(title).arg(matches).arg(files);
        break;
    case SuSearchEnd::Reason::Failed:
        text = title.isEmpty() ? SuSearchResultsView::tr("Search failed: %1").arg(end.message) :
                                 SuSearchResultsView::tr("%1, search failed: %2").arg(title, end.message);
        break;
    case SuSearchEnd::Reason::Completed:
    default:
        if (matches == 0)
        {
            text = title.isEmpty() ? SuSearchResultsView::tr("No results.") :
                                     SuSearchResultsView::tr("%1, no results").arg(title);
        }
        else
        {
            text = title.isEmpty() ?
                       SuSearchResultsView::tr("%1 result(s) in %2 file(s)").arg(matches).arg(files) :
                       SuSearchResultsView::tr("%1, %2 result(s) in %3 file(s)").arg(title).arg(matches).arg(files);
        }
        break;
    }

    setStatusText(text + suffix);
}

void SuSearchResultsViewPrivate::applyOptions()
{
    if (!transformRow || !transformEdit || !transformButton)
    {
        return;
    }

    const bool active = options.transform != SuSearchTransform::None;
    transformRow->setVisible(active);
    if (transformStatusLabel)
    {
        transformStatusLabel->clear();
    }
    updateSummaryLayout();
    if (!active)
    {
        return;
    }

    updateTransformControls();
    updatingTransform = true;
    transformEdit->setText(options.subject);
    updatingTransform = false;
    transformEdited = false;
    updateTransformButton();
    updateSummaryLayout();
}

void SuSearchResultsViewPrivate::updateTransformControls()
{
    if (!transformEdit || !transformButton)
    {
        return;
    }

    const bool rename = options.transform == SuSearchTransform::Rename;
    const QString action = rename ? SuSearchResultsView::tr("Rename") : SuSearchResultsView::tr("Replace");
    transformButton->setText(action);
    transformButton->setToolTip(action);
    transformButton->setAccessibleName(action);
    transformEdit->setPlaceholderText(rename ? SuSearchResultsView::tr("New name") :
                                               SuSearchResultsView::tr("Replacement text"));
}

void SuSearchResultsViewPrivate::setStatusText(const QString& text)
{
    if (!statusLabel)
    {
        return;
    }

    statusLabel->setText(text);
    statusLabel->setToolTip(text);
    updateSummaryLayout();
}

void SuSearchResultsViewPrivate::updateSummaryLayout()
{
    if (!summaryLayout || !statusLabel || !transformRow)
    {
        return;
    }

    const bool active = options.transform != SuSearchTransform::None;
    const int spacing = summaryLayout->count() > 1 ? summaryLayout->spacing() : 0;
    const int needed =
        statusLabel->sizeHint().width() + transformRow->sizeHint().width() + spacing + SummarySameRowPadding;
    const bool sameRow = active && owner->width() >= needed;
    summaryLayout->setDirection(sameRow ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    summaryLayout->setStretch(0, 0);
    summaryLayout->setStretch(1, 0);
    if (summarySpacer)
    {
        summarySpacer->changeSize(0, 0, sameRow ? QSizePolicy::Expanding : QSizePolicy::Minimum, QSizePolicy::Minimum);
        summaryLayout->setStretch(2, sameRow ? 1 : 0);
        summaryLayout->invalidate();
    }

    if (transformRow->isVisible())
    {
        summaryLayout->setContentsMargins(0, 6, 0, 6);
    }
    else
    {
        summaryLayout->setContentsMargins(0, 0, 0, 0);
    }
}

void SuSearchResultsViewPrivate::updateTransformButton()
{
    if (!transformRow || !transformEdit || !transformButton)
    {
        return;
    }

    const bool active = options.transform != SuSearchTransform::None;
    transformRow->setVisible(active);
    if (!active)
    {
        return;
    }

    transformEdit->setEnabled(!transformApplied);
    const QString value = transformEdit->text();
    // Rename needs a new, non-empty identifier. Replace accepts an empty value only after the
    // user edited the field: that is the explicit "delete every match" case, not an accidental
    // click on an untouched, empty field.
    const bool actionable = options.transform == SuSearchTransform::Replace ?
                                (transformEdited || !value.isEmpty()) :
                                (!value.isEmpty() && value != options.subject);
    transformButton->setEnabled(!searching && !transformApplied && owner->matchCount() > 0 && actionable &&
                                transformValueValid());
}

bool SuSearchResultsViewPrivate::transformValueValid() const
{
    if (!transformEdit || options.valuePattern.isEmpty())
    {
        return true;
    }

    const QRegularExpression expression { options.valuePattern };
    if (!expression.isValid())
    {
        // A producer bug in the pattern must not lock the user out of the field.
        return true;
    }

    const QString value = transformEdit->text();
    const QRegularExpressionMatch match = expression.match(value);
    return match.hasMatch() && match.capturedStart() == 0 && match.capturedLength() == value.size();
}

void SuSearchResultsViewPrivate::requestApply()
{
    if (!transformButton || !transformButton->isEnabled() || !transformEdit)
    {
        return;
    }

    emit owner->applyRequested(transformEdit->text());
}

void SuSearchResultsViewPrivate::expandNewGroups()
{
    auto* view = owner->internalView();
    if (!view || !model || !owner->proxyModel())
    {
        return;
    }

    // Only groups this streaming search has not shown before are expanded. A group the reader
    // collapsed stays collapsed while later batches arrive.
    for (int row = 0; row < model->rowCount(); ++row)
    {
        const QModelIndex source = model->index(row, 0);
        const QString path = source.data(SuSearchResultsRoles::PathRole).toString();
        if (path.isEmpty() || expandedGroups.contains(path))
        {
            continue;
        }

        const QModelIndex proxy = owner->proxyModel()->mapFromSource(source);
        if (proxy.isValid())
        {
            view->expand(proxy);
            expandedGroups.insert(path);
        }
    }
}

void SuSearchResultsViewPrivate::setSearchUiActive(bool active)
{
    if (!cancelAction)
    {
        return;
    }

    cancelAction->setVisible(active);
    cancelAction->setEnabled(active);
}

void SuSearchResultsViewPrivate::populateToolBar()
{
    if (!toolBar)
    {
        return;
    }

    toolBar->clear();
    const auto& actions = owner->namedActions();
    if (QAction* expandAll = actions.value(SuTreeView::ExpandAll))
    {
        toolBar->addAction(expandAll);
    }
    if (QAction* collapseAll = actions.value(SuTreeView::CollapseAll))
    {
        toolBar->addAction(collapseAll);
    }
    if (clearAction)
    {
        if (!toolBar->actions().isEmpty())
        {
            toolBar->addSeparator();
        }
        toolBar->addAction(clearAction);
    }
    if (cancelAction)
    {
        if (!toolBar->actions().isEmpty())
        {
            toolBar->addSeparator();
        }
        toolBar->addAction(cancelAction);
    }
}

QT_END_NAMESPACE
