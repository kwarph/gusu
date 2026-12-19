// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Shared item-view appearance: 26 px rows, 16 px icons, 16 px tree indentation and overlay
// scroll bars, whether the view is a SuTreeView/SuTableView or a plain dialog widget configured
// through SuItemViewDefaults.

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuItemViewDefaults.h"
#include "SuSplitToolButton.h"
#include "SuTableView.h"
#include "SuTreeView.h"

#include <QcwTableModel.h>
#include <QcwTableProxyModel.h>
#include <QcwTableView.h>

#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QFile>
#include <QHeaderView>
#include <QListWidget>
#include <QMenu>
#include <QStandardItemModel>
#include <QStyleOptionViewItem>
#include <QTableView>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QcwFixedRowHeightItemDelegate.h>
#include <QcwOverlayScrollBar.h>
#include <QcwSplitter.h>
#include <QcwTreeProxyModel.h>
#include <QcwTreeView.h>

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

bool hasOverlayVerticalBar(QAbstractScrollArea* area)
{
    if (!area)
    {
        return false;
    }

    const auto bars = area->findChildren<QcwOverlayScrollBar*>();
    for (const auto* bar : bars)
    {
        if (bar->orientation() == Qt::Vertical)
        {
            return true;
        }
    }
    return false;
}

int firstRowHeight(QAbstractItemView* view)
{
    if (!view || !view->model() || !view->itemDelegate())
    {
        return -1;
    }

    QStyleOptionViewItem option;
    return view->itemDelegate()->sizeHint(option, view->model()->index(0, 0)).height();
}

bool hasFixedRowDelegate(QAbstractItemView* view)
{
    return view && dynamic_cast<QcwFixedRowHeightItemDelegate*>(view->itemDelegate()) != nullptr;
}

const QSize IconSize { QcwFixedRowHeightItemDelegate::IconSize, QcwFixedRowHeightItemDelegate::IconSize };

class TestModel : public QcwTableModel
{
public:
    TestModel()
    {
        resetColumns({ QStringLiteral("Name"), QStringLiteral("Value") },
                     { QcwTableDataType::String, QcwTableDataType::Int });
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 2;
    }

    QVariant data(const QModelIndex& index, int role) const override
    {
        if (!index.isValid())
        {
            return {};
        }
        if (role == Qt::DisplayRole || role == Qt::EditRole)
        {
            return index.column() == 0 ? QVariant { QStringLiteral("row") } : QVariant { index.row() };
        }
        return {};
    }

protected:
    void clearExtraData() override
    {
    }
};

QcwTableDataType::Type columnType(int column)
{
    return column == 1 ? QcwTableDataType::Int : QcwTableDataType::String;
}

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    // --- SuTreeView: the wrapper's own widgets already carry the shared appearance ------------
    QStandardItemModel treeModel;
    treeModel.appendRow(new QStandardItem { QStringLiteral("root") });
    QcwTreeProxyModel treeProxy;
    treeProxy.setSourceModel(&treeModel);

    SuTreeView tree;
    check(tree.setupUi(&treeModel, &treeProxy, false, true, true), QStringLiteral("the tree view is set up"));

    auto* treeWidget = qobject_cast<QcwTreeView*>(tree.internalView());
    check(treeWidget != nullptr, QStringLiteral("the tree view wraps a QcwTreeView"));
    if (treeWidget)
    {
        check(treeWidget->indentation() == QcwTreeView::Indentation,
              QStringLiteral("the tree indents by QcwTreeView::Indentation (%1 px)").arg(QcwTreeView::Indentation));
        check(treeWidget->iconSize() == IconSize, QStringLiteral("the tree icons are %1 px").arg(IconSize.width()));
        check(treeWidget->uniformRowHeights(), QStringLiteral("the tree lays out rows with a uniform height"));
        check(hasFixedRowDelegate(treeWidget), QStringLiteral("the tree uses the fixed-row-height delegate"));
        check(firstRowHeight(treeWidget) == QcwFixedRowHeightItemDelegate::RowHeight,
              QStringLiteral("a tree row is %1 px").arg(QcwFixedRowHeightItemDelegate::RowHeight));
        check(hasOverlayVerticalBar(treeWidget), QStringLiteral("the tree scrolls with an overlay bar"));
    }
    check(tree.findChild<QcwSplitter*>() != nullptr,
          QStringLiteral("the tree wrapper splits its panes with QcwSplitter"));

    // A non-sortable tree keeps the model's row order. QcwTreeView starts with sorting enabled,
    // so Qt leaves a descending column-0 sort in the proxy even after setSortingEnabled(false);
    // that reordered the Debug call frames and the Variables rows by display text.
    QStandardItemModel orderModel;
    for (const QString& name : { QStringLiteral("beta"), QStringLiteral("alpha"), QStringLiteral("gamma") })
    {
        orderModel.appendRow(new QStandardItem { name });
    }
    QcwTreeProxyModel orderProxy;
    SuTreeView orderTree;
    check(orderTree.setupUi(&orderModel, &orderProxy, false, true, false),
          QStringLiteral("the non-sortable tree view is set up"));
    check(orderProxy.rowCount() == 3 && orderProxy.index(0, 0).data().toString() == QStringLiteral("beta") &&
              orderProxy.index(1, 0).data().toString() == QStringLiteral("alpha") &&
              orderProxy.index(2, 0).data().toString() == QStringLiteral("gamma"),
          QStringLiteral("a non-sortable tree keeps the source row order"));

    // --- SuTableView: the same row height through the vertical header -------------------------
    TestModel tableModel;
    SuTableView table;
    auto* tableProxy = new QcwTableProxyModel { columnType, &table };
    check(table.setupUi(&tableModel, tableProxy, true, false),
          QStringLiteral("the table view is set up"));

    auto* tableWidget = table.internalView();
    check(tableWidget != nullptr, QStringLiteral("the table view has a widget"));
    if (tableWidget)
    {
        check(tableWidget->verticalHeader()->defaultSectionSize() == QcwFixedRowHeightItemDelegate::RowHeight,
              QStringLiteral("a table row is %1 px").arg(QcwFixedRowHeightItemDelegate::RowHeight));
        check(tableWidget->iconSize() == IconSize,
              QStringLiteral("the table icons are %1 px").arg(IconSize.width()));
        check(hasOverlayVerticalBar(tableWidget), QStringLiteral("the table scrolls with an overlay bar"));
    }

    // --- A plain dialog tree, the case SuItemViewDefaults exists for --------------------------
    QTreeWidget plainTree;
    plainTree.setColumnCount(2);
    plainTree.setHeaderLabels({ QStringLiteral("Name"), QStringLiteral("Value") });
    new QTreeWidgetItem { &plainTree, { QStringLiteral("row"), QStringLiteral("1") } };
    SuItemViewDefaults::apply(&plainTree, nullptr);
    check(hasFixedRowDelegate(&plainTree), QStringLiteral("a dialog tree gets the fixed-row delegate"));
    check(firstRowHeight(&plainTree) == QcwFixedRowHeightItemDelegate::RowHeight,
          QStringLiteral("a dialog tree row is %1 px").arg(QcwFixedRowHeightItemDelegate::RowHeight));
    check(plainTree.iconSize() == IconSize, QStringLiteral("a dialog tree uses %1 px icons").arg(IconSize.width()));
    check(plainTree.indentation() == QcwTreeView::Indentation,
          QStringLiteral("a dialog tree indents by QcwTreeView::Indentation"));
    check(plainTree.uniformRowHeights(), QStringLiteral("a dialog tree lays out rows with a uniform height"));
    check(hasOverlayVerticalBar(&plainTree), QStringLiteral("a dialog tree scrolls with an overlay bar"));

    // --- A plain dialog list: rows and icons, no indentation ---------------------------------
    QListWidget plainList;
    new QListWidgetItem { QStringLiteral("row"), &plainList };
    SuItemViewDefaults::apply(&plainList, nullptr);
    check(hasFixedRowDelegate(&plainList), QStringLiteral("a dialog list gets the fixed-row delegate"));
    check(firstRowHeight(&plainList) == QcwFixedRowHeightItemDelegate::RowHeight,
          QStringLiteral("a dialog list row is %1 px").arg(QcwFixedRowHeightItemDelegate::RowHeight));
    check(plainList.iconSize() == IconSize, QStringLiteral("a dialog list uses %1 px icons").arg(IconSize.width()));
    check(hasOverlayVerticalBar(&plainList), QStringLiteral("a dialog list scrolls with an overlay bar"));

    // A null view is documented as ignored; a crash here would take a dialog down with it.
    SuItemViewDefaults::apply(nullptr, nullptr);
    check(true, QStringLiteral("a null view is ignored"));

    // --- Tool bars: a split (menu) button reserves the arrow's width ----------------------
    {
        QFile themeFile { QStringLiteral(GUSU_THEME_MAIN_CSS) };
        const QString css = themeFile.open(QIODevice::ReadOnly) ? QString::fromUtf8(themeFile.readAll()) : QString();
        check(!css.isEmpty(), QStringLiteral("the theme stylesheet is readable"));

        QToolBar bar;
        bar.setStyleSheet(css);
        bar.setIconSize(QSize(16, 16));

        auto* plainAction = new QAction { SuIcons::icon(SuIconNames::Save), QStringLiteral("Save"), &bar };
        auto* plain = new QToolButton { &bar };
        plain->setDefaultAction(plainAction);
        plain->setIconSize(QSize(16, 16));
        bar.addWidget(plain);

        auto* backAction = new QAction { SuIcons::icon(SuIconNames::ArrowLeft), QStringLiteral("Back"), &bar };
        auto* split = new SuSplitToolButton { &bar };
        split->setAction(backAction, new QMenu { split });
        bar.addWidget(split);

        check(plain->sizeHint().width() >= 19,
              QStringLiteral("a plain toolbar button keeps at least its 19 px box; width is %1")
                  .arg(plain->sizeHint().width()));
        check(split->actionButton() != nullptr && split->menuButton() != nullptr,
              QStringLiteral("the split button composes an action button and a menu button"));
        check(split->actionButton()->iconSize().width() == 16 &&
                  split->menuButton()->iconSize().width() == 10,
              QStringLiteral("the split button keeps the action icon and a smaller menu triangle"));
        check(split->menuButton()->minimumWidth() == 16 && split->menuButton()->maximumWidth() == 16,
              QStringLiteral("the menu chevron keeps its compact arrow box"));
        check(split->menuButton()->styleSheet().contains(QStringLiteral("menu-indicator")),
              QStringLiteral("the menu button hides the style's own popup indicator"));
        check(split->sizeHint().width() == split->actionButton()->sizeHint().width() + 16,
              QStringLiteral("the split button is the action button plus the arrow box; width is %1")
                  .arg(split->sizeHint().width()));
    }

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
