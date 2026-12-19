// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuOutlineView.h"

#include "SuToolBar.h"

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuOutlineFilterDialog.h"
#include "SuOutlineFilterItem.h"
#include "SuOutlineProxyModel.h"
#include "SuSelectionKeys.h"
#include "SuServices.h"

#include <QcwFixedRowHeightItemDelegate.h>

#include <QAction>
#include <QItemSelectionModel>
#include <QToolBar>
#include <QTimer>
#include <QTreeView>

QT_BEGIN_NAMESPACE

SuOutlineView::SuOutlineView(QWidget* parent) :
    SuTreeView { parent }
{
    mToolBar = new SuToolBar { this };
    mToolBar->setObjectName(QStringLiteral("outlineToolBar"));
    mToolBar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    subscribeWindowTopic(QString(SuSelectionKeys::SelectionTopic), [this](const QVariantMap& payload)
    {
        followSelection(payload);
    });
}

SuOutlineView::~SuOutlineView()
{
    closeFilterDialog();
}

QToolBar* SuOutlineView::topRightToolBar() const
{
    return mToolBar;
}

bool SuOutlineView::postSetupUi()
{
    mEmptyProxy = proxyModel();

    auto* view = internalView();
    if (!view)
    {
        return false;
    }

    view->setHeaderHidden(true);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->setItemDelegate(new QcwFixedRowHeightItemDelegate { view });

    // A current-index change is the navigation gesture: a mouse click and keyboard arrow
    // navigation both update it. The cursor-follow path in applySelection() marks its own
    // currentChanged handler as programmatic so it does not bounce back into the editor while
    // the tree view still receives the signal and repaints its current row. activated remains
    // for Enter and platforms/styles that activate items on a single click themselves.
    connect(view, &QTreeView::activated, this, &SuOutlineView::navigateTo);
    connectSelectionModel();
    return true;
}

void SuOutlineView::retranslateUi()
{
    SuTreeView::retranslateUi();
    populateToolBar();
    updateActionsState();
}

void SuOutlineView::updateActionsState()
{
    // Filtering is a language model's offer; without one the dialog would be empty.
    if (QAction* filter = namedActions().value(SuTreeView::Filter))
    {
        filter->setEnabled(mModel && !mModel->filterItems().isEmpty());
    }
}

void SuOutlineView::followSelection(const QVariantMap& selection)
{
    if (selection.isEmpty())
    {
        showEmptyState();
        return;
    }

    const QString kind = selection.value(QString(SuSelectionKeys::Kind)).toString();
    if (!kind.isEmpty() && kind != QString(SuSelectionKeys::TextKind))
    {
        showEmptyState();
        return;
    }

    const QString path = selection.value(QString(SuSelectionKeys::Path)).toString();
    if (path.isEmpty())
    {
        showEmptyState();
        return;
    }

    const int position = selection.value(QString(SuSelectionKeys::Position)).toInt();
    const int anchor = selection.value(QString(SuSelectionKeys::Anchor), position).toInt();

    auto* service = SuServices::get<SuEditorService>();
    SuEditor* editor = service ? service->editorForFile(path) : nullptr;
    SuOutlineProxyModel* model = editor ? editor->outlineModel() : nullptr;
    if (!editor || !model || !model->sourceModel())
    {
        showEmptyState();
        return;
    }

    if (model != mModel || editor != mEditor)
    {
        adoptModel(model, editor);
    }

    mPosition = position;
    mAnchor = anchor;
    applySelection();
}

void SuOutlineView::adoptModel(SuOutlineProxyModel* model, SuEditor* editor)
{
    closeFilterDialog();

    if (mModel)
    {
        mModel->setActive(false);
        disconnectModel();
    }

    mModel = model;
    mEditor = editor;

    if (!setModel(model))
    {
        showEmptyState();
        return;
    }

    connectSelectionModel();
    connectModel();
    model->setActive(true);
    model->refresh();

    if (auto* view = internalView())
    {
        view->expandAll();
    }
}

void SuOutlineView::showEmptyState()
{
    closeFilterDialog();

    if (mModel)
    {
        mModel->setActive(false);
    }

    disconnectModel();

    mModel = nullptr;
    mEditor = nullptr;
    mPosition = -1;
    mAnchor = -1;

    if (!mEmptyProxy)
    {
        return;
    }

    if (proxyModel() != mEmptyProxy)
    {
        setModel(mEmptyProxy);
        connectSelectionModel();
    }

    if (auto* view = internalView())
    {
        view->setCurrentIndex({});
        view->clearSelection();
    }
}

void SuOutlineView::connectModel()
{
    if (!mModel)
    {
        return;
    }

    // A rebuild resets the model and then inserts the new rows, and a filter change inserts the
    // rows it lets through; both have to finish before expansion and the cursor selection are
    // restored. The deferred, coalesced restore runs once after that batch.
    mResetConnection = connect(mModel, &QAbstractItemModel::modelReset, this, [this]()
    {
        scheduleRestore();
    });
    mInsertConnection = connect(mModel, &QAbstractItemModel::rowsInserted, this, [this]()
    {
        scheduleRestore();
    });

    // The editor owns the model; losing it (tab closed) must not leave the view pointing at a
    // destroyed tree.
    mDestroyedConnection = connect(mModel, &QObject::destroyed, this, [this]()
    {
        showEmptyState();
    });
}

void SuOutlineView::disconnectModel()
{
    disconnect(mResetConnection);
    disconnect(mInsertConnection);
    disconnect(mDestroyedConnection);
    mResetConnection = {};
    mInsertConnection = {};
    mDestroyedConnection = {};
}

void SuOutlineView::connectSelectionModel()
{
    disconnect(mCurrentConnection);
    auto* view = internalView();
    QItemSelectionModel* selection = view ? view->selectionModel() : nullptr;
    if (!selection)
    {
        return;
    }
    mCurrentConnection = connect(selection, &QItemSelectionModel::currentChanged, this,
                                 [this](const QModelIndex& current, const QModelIndex& /*previous*/)
    {
        if (!mApplyingSelection && current.isValid())
        {
            navigateTo(current);
        }
    });
}

void SuOutlineView::scheduleRestore()
{
    if (mRestoreScheduled)
    {
        return;
    }

    mRestoreScheduled = true;
    QTimer::singleShot(0, this, [this]()
    {
        mRestoreScheduled = false;
        if (auto* view = internalView())
        {
            view->expandAll();
        }
        applySelection();
    });
}

void SuOutlineView::applySelection()
{
    auto* view = internalView();
    if (!view || !mModel)
    {
        return;
    }

    if (mPosition < 0)
    {
        mApplyingSelection = true;
        view->setCurrentIndex({});
        view->clearSelection();
        mApplyingSelection = false;
        return;
    }

    const QModelIndex index = mModel->indexForPosition(mPosition, mAnchor);
    if (!index.isValid())
    {
        mApplyingSelection = true;
        view->setCurrentIndex({});
        view->clearSelection();
        mApplyingSelection = false;
        return;
    }

    if (view->currentIndex() == index)
    {
        return;
    }

    for (QModelIndex parent = index.parent(); parent.isValid(); parent = parent.parent())
    {
        view->expand(parent);
    }

    mApplyingSelection = true;
    view->setCurrentIndex(index);
    mApplyingSelection = false;
    view->scrollTo(index, QAbstractItemView::EnsureVisible);
}

void SuOutlineView::navigateTo(const QModelIndex& index)
{
    if (!mEditor || !mModel || !index.isValid())
    {
        return;
    }

    const int position = mModel->positionForIndex(index);
    if (position < 0)
    {
        return;
    }

    const int highlightEnd = mModel->highlightEndForIndex(index);
    if (highlightEnd > position)
    {
        mEditor->revealRange(position, highlightEnd);
    }
    else
    {
        mEditor->revealPosition(position);
    }
}

void SuOutlineView::excludeRows()
{
    if (!mModel)
    {
        return;
    }

    // The dialog is window modal: the filters belong to the window's Outline, and an
    // application-modal dialog would block every other window for a workspace-wide setting.
    if (mFilterDialog)
    {
        mFilterDialog->raise();
        mFilterDialog->activateWindow();
        return;
    }

    const QList<SuOutlineFilterItem> items = mModel->filterItems();
    QList<bool> enabled;
    enabled.reserve(items.size());
    for (const SuOutlineFilterItem& item : items)
    {
        enabled.append(mModel->isFilterEnabled(QString(item.settingKey)));
    }

    auto* dialog = new SuOutlineFilterDialog { items, enabled, window() };
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(dialog, &SuOutlineFilterDialog::filterToggled, this, [this](const QString& settingKey, bool enabled)
    {
        if (mModel)
        {
            mModel->setFilterEnabled(settingKey, enabled);
            applySelection();
        }
    });
    connect(dialog, &QDialog::finished, this, [this]()
    {
        mFilterDialog = nullptr;
        applySelection();
    });

    mFilterDialog = dialog;
    dialog->open();
}

void SuOutlineView::closeFilterDialog()
{
    auto* dialog = mFilterDialog.data();
    if (!dialog)
    {
        return;
    }

    mFilterDialog = nullptr;
    QObject::disconnect(dialog, nullptr, this, nullptr);
    dialog->close();
}

void SuOutlineView::populateToolBar()
{
    if (!mToolBar)
    {
        return;
    }

    mToolBar->clear();
    const auto& actions = namedActions();
    const QLatin1String order[] { SuTreeView::ExpandAll, SuTreeView::CollapseAll, SuTreeView::Filter };
    for (const QLatin1String& key : order)
    {
        if (QAction* action = actions.value(key))
        {
            mToolBar->addAction(action);
        }
    }
}

QT_END_NAMESPACE
