// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProblemsView.h"
#include "SuProblemsModel.h"

#include "SuIcons.h"
#include "SuIconNames.h"
#include "SuToolBar.h"

#include <QcwTableProxyModel.h>
#include <QcwSettings.h>
#include <QcwTableView.h>

#include <QAbstractItemModel>
#include <QAction>
#include <QApplication>
#include <QHeaderView>
#include <QPainter>
#include <QSettings>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTableView>
#include <QToolBar>

QT_BEGIN_NAMESPACE

namespace
{

constexpr char MergeDuplicatesKey[] = "gusu/problems/mergeDuplicates";
constexpr int SeverityCellPadding = 4;
constexpr int SeverityIconSide = 16;
constexpr int SeverityIconTextGap = 4;

/// The Severity cell is the only column with a decoration. Qt's default delegate places the
/// icon and the word almost flush, so this delegate reserves a fixed 4 px gap after the glyph.
/// Everything else (background, selection, alternating row, focus) is still painted by the
/// style through CE_ItemViewItem.
class SeverityItemDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if (index.column() != SuProblemsModel::Severity)
        {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem opt(option);
        initStyleOption(&opt, index);
        const QString text = opt.text;
        const QIcon icon = opt.icon;

        // Let the style paint the cell background and state without the content, then place the
        // icon and the severity word at known positions.
        opt.text.clear();
        opt.icon = QIcon();
        QStyle* style = opt.widget ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const QRect content = option.rect.adjusted(SeverityCellPadding, 0, -SeverityCellPadding, 0);
        const int iconY = content.top() + (content.height() - SeverityIconSide) / 2;
        icon.paint(painter, QRect { content.left(), iconY, SeverityIconSide, SeverityIconSide }, Qt::AlignCenter,
                   (option.state & QStyle::State_Enabled) ? QIcon::Normal : QIcon::Disabled);

        const QRect textRect = content.adjusted(SeverityIconSide + SeverityIconTextGap, 0, 0, 0);
        const QPalette::ColorRole textRole =
            (option.state & QStyle::State_Selected) ? QPalette::HighlightedText : QPalette::Text;
        style->drawItemText(painter, textRect, opt.displayAlignment, opt.palette,
                            (opt.state & QStyle::State_Enabled) != 0, text, textRole);
    }
};

} // namespace

SuProblemsView::SuProblemsView(QWidget* parent) :
    SuTableView { parent }
{
}

QToolBar* SuProblemsView::topRightToolBar() const
{
    return mToolBar;
}

void SuProblemsView::prepareExtraActions()
{
    // A table has no expand/collapse actions; its useful toolbar actions are the selected-row
    // copy, CSV export, column adjustment and the duplicate-merge toggle.
    mMergeAction = new QAction { tr("Merge Duplicates"), this };
    mMergeAction->setObjectName(QStringLiteral("problemsMergeDuplicates"));
    mMergeAction->setCheckable(true);
    mMergeAction->setIcon(SuIcons::icon(SuIconNames::MergeDuplicates));
    mMergeAction->setToolTip(tr("Merge Duplicates"));
    mMergeAction->setStatusTip(tr("Show one row for identical diagnostics from different sources"));

    mClearAction = new QAction { tr("Clear"), this };
    mClearAction->setObjectName(QStringLiteral("problemsClear"));
    mClearAction->setIcon(SuIcons::icon(SuIconNames::Clear));
    mClearAction->setToolTip(tr("Clear"));
    mClearAction->setStatusTip(
        tr("Remove all diagnostics from the Problems list; producers refill on their next update"));
    mClearAction->setEnabled(false);
    connect(mClearAction, &QAction::triggered, this, &SuProblemsView::clearRequested);

    const bool merge = QcwSettings::get().value(QLatin1String { MergeDuplicatesKey }, true).toBool();
    mModel->setMergeDuplicates(merge);
    mMergeAction->setChecked(mModel->mergeDuplicates());

    connect(mMergeAction, &QAction::toggled, this, [this](bool checked)
    {
        if (!mModel)
        {
            return;
        }

        mModel->setMergeDuplicates(checked);
        QSettings settings = QcwSettings::get();
        settings.setValue(QLatin1String { MergeDuplicatesKey }, checked);
        settings.sync();
    });

    connect(mModel, &SuProblemsModel::mergeDuplicatesChanged, this, [this](bool merge)
    {
        const QSignalBlocker blocker { mMergeAction };
        mMergeAction->setChecked(merge);
    });

    const auto syncClearAction = [this]()
    {
        if (mClearAction)
        {
            mClearAction->setEnabled(mModel && mModel->rowCount() > 0);
        }
    };

    connect(mModel, &QAbstractItemModel::rowsInserted, this, syncClearAction);
    connect(mModel, &QAbstractItemModel::rowsRemoved, this, syncClearAction);
    connect(mModel, &QAbstractItemModel::modelReset, this, syncClearAction);

    syncClearAction();
}

bool SuProblemsView::postSetupUi()
{
    mModel = qobject_cast<SuProblemsModel*>(sourceModel());
    auto* view = internalView();
    if (!mModel || !view)
    {
        return false;
    }

    // The toolbar is view chrome; prepareExtraActions() adds the actions it shows.
    mToolBar = new SuToolBar { this };
    mToolBar->setObjectName(QStringLiteral("problemsToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mToolBar->setMovable(false);
    mToolBar->setFloatable(false);
    mToolBar->setAccessibleName(tr("Problems toolbar"));

    setAccessibleName(tr("Problems panel"));
    setAccessibleDescription(tr("Diagnostics from builds and language servers. Double-click a row to open it."));

    view->setAccessibleName(tr("Problems list"));
    view->setAccessibleDescription(tr("Double-click a row to open the diagnostic at its location."));
    view->setItemDelegateForColumn(SuProblemsModel::Severity, new SeverityItemDelegate { view });
    // Row height comes from the vertical header, not from a delegate: a fixed height avoids
    // the per-row sizeHint() cost of a delegate on a potentially large Problems list.
    view->verticalHeader()->setDefaultSectionSize(26);
    view->setShowGrid(false);

    connect(view, &QTableView::doubleClicked, this, [this](const QModelIndex& index)
    {
        activateProblem(index);
    });

    return true;
}

void SuProblemsView::retranslateUi()
{
    SuTableView::retranslateUi();

    if (mMergeAction)
    {
        mMergeAction->setText(tr("Merge Duplicates"));
    }

    if (mClearAction)
    {
        mClearAction->setText(tr("Clear"));
        mClearAction->setStatusTip(
            tr("Remove all diagnostics from the Problems list; producers refill on their next update"));
    }

    populateToolBar();
}

void SuProblemsView::populateToolBar()
{
    if (!mToolBar)
    {
        return;
    }

    mToolBar->clear();
    const auto addAction =
        [this](QLatin1String key, const char* objectName, const QString& iconName, const QString& toolTip)
    {
        if (QAction* action = namedActions().value(key))
        {
            if (action->objectName().isEmpty())
            {
                action->setObjectName(QString::fromLatin1(objectName));
            }
            action->setIcon(SuIcons::icon(iconName));
            action->setToolTip(toolTip);
            mToolBar->addAction(action);
        }
    };

    addAction(SuTableView::Copy, "problemsCopy", SuIconNames::Copy, tr("Copy"));
    addAction(SuTableView::ExportToCSV, "problemsExport", SuIconNames::Export, tr("Export to CSV"));
    addAction(SuTableView::AdjustColumnsWidth, "problemsAdjustColumns", SuIconNames::AdjustColumns,
              tr("Adjust Columns"));

    if (mMergeAction)
    {
        mToolBar->addSeparator();
        mToolBar->addAction(mMergeAction);
    }

    if (mClearAction)
    {
        mToolBar->addAction(mClearAction);
    }
}

void SuProblemsView::activateProblem(const QModelIndex& proxyIndex)
{
    if (!mModel || !proxyModel() || !proxyIndex.isValid())
    {
        return;
    }

    const QModelIndex sourceIndex = proxyModel()->mapToSource(proxyIndex);
    const SuProblem* problem = mModel->problemAt(sourceIndex.row());
    if (!problem)
    {
        return;
    }

    emit problemActivated(problem->path, problem->line, problem->column);
}

QT_END_NAMESPACE
