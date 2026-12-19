// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBreakPointsView.h"

#include "SuBreakpointManager.h"
#include "SuBreakpointsModel.h"
#include "SuDebugService.h"
#include "SuEditorService.h"
#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"
#include "SuToolBar.h"

#include <QcwTableView.h>

#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QToolBar>

QT_BEGIN_NAMESPACE

SuBreakPointsView::SuBreakPointsView(QWidget* parent) :
    SuTableView { parent }
{
    mToolBar = new SuToolBar { this };
    mToolBar->setObjectName(QStringLiteral("debugBreakpointsToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    mToolBar->setMovable(false);
    mToolBar->setFloatable(false);

    mToggleAction = new QAction { tr("Enable/Disable"), this };
    mToggleAction->setObjectName(QStringLiteral("debugBreakpointsToggle"));
    mToggleAction->setIcon(SuIcons::icon(SuIconNames::Breakpoint));
    connect(mToggleAction, &QAction::triggered, this, &SuBreakPointsView::toggleSelected);

    mEditAction = new QAction { tr("Edit Breakpoint..."), this };
    mEditAction->setObjectName(QStringLiteral("debugBreakpointsEdit"));
    mEditAction->setIcon(SuIcons::icon(SuIconNames::Edit));
    connect(mEditAction, &QAction::triggered, this, &SuBreakPointsView::editBreakpoint);

    mRemoveAction = new QAction { tr("Remove"), this };
    mRemoveAction->setObjectName(QStringLiteral("debugBreakpointsRemove"));
    mRemoveAction->setIcon(SuIcons::icon(SuIconNames::Trash));
    connect(mRemoveAction, &QAction::triggered, this, &SuBreakPointsView::removeSelected);

    mRemoveAllAction = new QAction { tr("Remove All"), this };
    mRemoveAllAction->setObjectName(QStringLiteral("debugBreakpointsRemoveAll"));
    mRemoveAllAction->setIcon(SuIcons::icon(SuIconNames::Clear));
    connect(mRemoveAllAction, &QAction::triggered, this, &SuBreakPointsView::removeAll);

    updateBreakpointActions();
}

SuBreakPointsView::~SuBreakPointsView() = default;

bool SuBreakPointsView::postSetupUi()
{
    mModel = qobject_cast<SuBreakpointsModel*>(sourceModel());
    auto* view = internalView();
    if (!mModel || !view)
    {
        return false;
    }

    view->setObjectName(QStringLiteral("debugBreakpointsTable"));
    view->setAccessibleName(tr("Breakpoints"));
    view->setAccessibleDescription(tr("Double-click a row to open the breakpoint's source line."));
    view->setFrameShape(QFrame::NoFrame);
    view->setShowGrid(false);
    view->setWordWrap(false);
    view->setSelectionBehavior(QAbstractItemView::SelectRows);
    view->horizontalHeader()->setStretchLastSection(true);
    view->horizontalHeader()->setHighlightSections(false);
    view->setColumnWidth(SuBreakpointsModel::BreakpointColumn, 420);
    view->setColumnWidth(SuBreakpointsModel::ConditionColumn, 130);

    // The model already orders by file name and line number. SuTableView enables header sorting
    // with column 0 active, which would compare the merged "file:line" text and put :12 before
    // :5; start unsorted and let the user pick a column explicitly.
    view->sortByColumn(-1, Qt::AscendingOrder);

    // activated covers both a double-click and Enter.
    connect(view, &QTableView::activated, this, [this](const QModelIndex& index)
    {
        openIndex(index);
    });

    attachService();
    return true;
}

void SuBreakPointsView::attachService()
{
    auto* service = SuServices::get<SuDebugService>();
    if (!service || !mModel)
    {
        return;
    }

    mModel->setManager(service->breakpoints());
    if (auto* manager = service->breakpoints())
    {
        connect(manager, &SuBreakpointManager::changed, this, [this]()
        {
            updateBreakpointActions();
        });
    }
    updateBreakpointActions();
}

QToolBar* SuBreakPointsView::topRightToolBar() const
{
    return mToolBar;
}

QTableView* SuBreakPointsView::tableView() const
{
    return internalView();
}

SuBreakpointsModel* SuBreakPointsView::breakpointsModel() const
{
    return mModel;
}

void SuBreakPointsView::prepareExtraActions()
{
    contextMenu()->addSeparator();
    contextMenu()->addAction(mToggleAction);
    contextMenu()->addAction(mEditAction);
    contextMenu()->addSeparator();
    contextMenu()->addAction(mRemoveAction);
    contextMenu()->addAction(mRemoveAllAction);
}

void SuBreakPointsView::updateActionsState()
{
    SuTableView::updateActionsState();
    updateBreakpointActions();
}

void SuBreakPointsView::updateBreakpointActions()
{
    const QModelIndexList selection =
        internalView() ? internalView()->selectionModel()->selectedRows(SuBreakpointsModel::BreakpointColumn) :
                         QModelIndexList {};
    const bool hasSelection = !selection.isEmpty();
    const bool hasBreakpoints = mModel && mModel->rowCount() > 0;

    if (mRemoveAction)
    {
        mRemoveAction->setEnabled(hasSelection);
    }
    if (mRemoveAllAction)
    {
        mRemoveAllAction->setEnabled(hasBreakpoints);
    }
    if (mToggleAction)
    {
        mToggleAction->setEnabled(hasSelection);
    }
    if (mEditAction)
    {
        mEditAction->setEnabled(selection.size() == 1);
    }
}

void SuBreakPointsView::removeSelected()
{
    auto* manager = mModel ? mModel->manager() : nullptr;
    if (!manager || !internalView())
    {
        return;
    }

    QStringList ids;
    for (const QModelIndex& index : internalView()->selectionModel()->selectedRows(0))
    {
        const QString id = index.data(SuBreakpointsModel::BreakpointIdRole).toString();
        if (!id.isEmpty())
        {
            ids.append(id);
        }
    }
    for (const QString& id : std::as_const(ids))
    {
        manager->removeBreakpoint(id);
    }
}

void SuBreakPointsView::removeAll()
{
    auto* manager = mModel ? mModel->manager() : nullptr;
    if (manager)
    {
        manager->clear();
    }
}

void SuBreakPointsView::toggleSelected()
{
    auto* manager = mModel ? mModel->manager() : nullptr;
    if (!manager || !internalView())
    {
        return;
    }

    for (const QModelIndex& index : internalView()->selectionModel()->selectedRows(0))
    {
        const QString id = index.data(SuBreakpointsModel::BreakpointIdRole).toString();
        const bool enabled = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        manager->setEnabled(id, !enabled);
    }
}

void SuBreakPointsView::editBreakpoint()
{
    auto* manager = mModel ? mModel->manager() : nullptr;
    if (!manager || !internalView() || !internalView()->currentIndex().isValid())
    {
        return;
    }

    const QModelIndex index = internalView()->currentIndex();
    const QString id = index.data(SuBreakpointsModel::BreakpointIdRole).toString();

    // DAP passes both strings to the adapter verbatim, so the dialog edits them together: a
    // breakpoint can carry a condition, a hit count, or both.
    QDialog dialog { this };
    dialog.setObjectName(QStringLiteral("breakpointConditionsDialog"));
    dialog.setWindowTitle(tr("Breakpoint Conditions"));
    dialog.setMinimumWidth(420);

    auto* layout = new QFormLayout { &dialog };
    auto* conditionEdit = new QLineEdit { &dialog };
    conditionEdit->setObjectName(QStringLiteral("breakpointConditionEdit"));
    conditionEdit->setText(index.siblingAtColumn(SuBreakpointsModel::ConditionColumn).data(Qt::DisplayRole).toString());
    conditionEdit->setPlaceholderText(tr("e.g. i == 3 (empty for none)"));
    auto* hitCountEdit = new QLineEdit { &dialog };
    hitCountEdit->setObjectName(QStringLiteral("breakpointHitCountEdit"));
    hitCountEdit->setText(index.siblingAtColumn(SuBreakpointsModel::HitCountColumn).data(Qt::DisplayRole).toString());
    hitCountEdit->setPlaceholderText(tr("e.g. 5 or >= 3 (empty for none)"));
    auto* hint =
        new QLabel { tr("Hit count 5 stops on the fifth hit; >= 3 stops on the third hit and later."), &dialog };
    hint->setWordWrap(true);
    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog };
    layout->addRow(tr("Condition:"), conditionEdit);
    layout->addRow(tr("Hit count:"), hitCountEdit);
    layout->addRow(hint);
    layout->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    // A condition and a hit count are independent: keep whichever field the user edited and
    // send both, so clearing one does not silently drop the other.
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    manager->setConditions(id, conditionEdit->text().trimmed(), hitCountEdit->text().trimmed());
}

void SuBreakPointsView::openIndex(const QModelIndex& index)
{
    if (!index.isValid())
    {
        return;
    }
    const QString path = index.data(SuBreakpointsModel::PathRole).toString();
    const int line = index.data(SuBreakpointsModel::LineRole).toInt();
    if (path.isEmpty() || line <= 0)
    {
        return;
    }
    if (auto* editors = SuServices::get<SuEditorService>())
    {
        editors->openFileAt(this, path, line, 1, true);
    }
}

void SuBreakPointsView::populateToolBar()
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

    addAction(SuTableView::Copy, "debugBreakpointsCopy", SuIconNames::Copy, tr("Copy"));
    addAction(SuTableView::ExportToCSV, "debugBreakpointsExport", SuIconNames::Export, tr("Export to CSV"));
    addAction(SuTableView::AdjustColumnsWidth, "debugBreakpointsAdjustColumns", SuIconNames::AdjustColumns,
              tr("Adjust Columns"));

    mToolBar->addSeparator();
    mToolBar->addAction(mToggleAction);
    mToolBar->addAction(mEditAction);
    mToolBar->addSeparator();
    mToolBar->addAction(mRemoveAction);
    mToolBar->addAction(mRemoveAllAction);
}

void SuBreakPointsView::retranslateUi()
{
    SuTableView::retranslateUi();

    setWindowTitle(tr("Break Points"));
    setAccessibleName(tr("Break Points"));
    setAccessibleDescription(tr("Workspace breakpoints, one file and line per row."));
    if (mToolBar)
    {
        mToolBar->setAccessibleName(tr("Break Points toolbar"));
    }

    if (mRemoveAction)
    {
        mRemoveAction->setText(tr("Remove"));
        mRemoveAction->setToolTip(tr("Remove the selected breakpoints"));
    }
    if (mRemoveAllAction)
    {
        mRemoveAllAction->setText(tr("Remove All"));
        mRemoveAllAction->setToolTip(tr("Remove every breakpoint"));
    }
    if (mToggleAction)
    {
        mToggleAction->setText(tr("Enable/Disable"));
        mToggleAction->setToolTip(tr("Toggle the selected breakpoints"));
    }
    if (mEditAction)
    {
        mEditAction->setText(tr("Edit Breakpoint..."));
        mEditAction->setToolTip(tr("Edit the condition and hit count of the selected breakpoint"));
    }

    populateToolBar();
}

QT_END_NAMESPACE
