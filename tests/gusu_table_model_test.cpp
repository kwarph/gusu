// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Shared table model and its proxy: columns, headers, editing flags, typed sorting and filters.

#include "SuTableView.h"
#include "SuTreeView.h"

#include <QcwTableModel.h>
#include <QcwTableProxyModel.h>
#include <QcwTableView.h>

#include <QAction>
#include <QApplication>
#include <QStandardItemModel>
#include <QTableView>
#include <QTreeView>
#include <QcwColumnMeta.h>
#include <QcwTreeProxyModel.h>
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

class TestModel : public QcwTableModel
{
public:
    struct Row
    {
        QString name;
        int value { 0 };
    };

    TestModel()
    {
        resetColumns({ QStringLiteral("Name"), QStringLiteral("Value") },
                     { QcwTableDataType::String, QcwTableDataType::Int });
        mRows = { { QStringLiteral("alpha"), 10 }, { QStringLiteral("beta"), 2 }, { QStringLiteral("gamma"), 30 } };
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : mRows.size();
    }

    QVariant data(const QModelIndex& index, int role) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= mRows.size())
        {
            return {};
        }

        const Row& row = mRows.at(index.row());
        if (role == Qt::DisplayRole || role == Qt::EditRole)
        {
            return index.column() == 0 ? QVariant { row.name } : QVariant { row.value };
        }
        return {};
    }

protected:
    void clearExtraData() override
    {
        mRows.clear();
    }

private:
    QList<Row> mRows;
};

} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };

    TestModel model;
    check(model.columnCount() == 2, QStringLiteral("resetColumns sets the column count"));
    check(model.rowCount() == 3, QStringLiteral("row count comes from the data"));
    check(model.dataType(1) == QcwTableDataType::Int, QStringLiteral("column data type is retained"));

    model.setColumnAliases({ { QStringLiteral("Name"), QStringLiteral("Title") } });
    check(model.headerData(0, Qt::Horizontal, Qt::DisplayRole).toString() == QStringLiteral("Title"),
          QStringLiteral("display header uses the alias"));
    check(model.headerData(0, Qt::Horizontal, Qt::EditRole).toString() == QStringLiteral("Name"),
          QStringLiteral("edit header keeps the canonical name"));

    check(!(model.flags(model.index(0, 0)) & Qt::ItemIsEditable), QStringLiteral("cells are read-only by default"));
    model.setEditable(true);
    check(model.flags(model.index(0, 0)) & Qt::ItemIsEditable, QStringLiteral("editable models expose ItemIsEditable"));

    QcwTableProxyModel proxy { [](int column)
    {
        return column == 1 ? QcwTableDataType::Int : QcwTableDataType::String;
    } };
    proxy.setSourceModel(&model);
    check(proxy.rowCount() == 3, QStringLiteral("proxy starts with every row"));

    proxy.sort(1, Qt::AscendingOrder);
    check(proxy.data(proxy.index(0, 0)).toString() == QStringLiteral("beta"), QStringLiteral("numeric sort: 2 first"));
    check(proxy.data(proxy.index(1, 0)).toString() == QStringLiteral("alpha"),
          QStringLiteral("numeric sort: 10 second"));
    check(proxy.data(proxy.index(2, 0)).toString() == QStringLiteral("gamma"), QStringLiteral("numeric sort: 30 last"));

    proxy.setFilters(0, { QStringLiteral("alpha") }, true);
    check(proxy.rowCount() == 1, QStringLiteral("include filter keeps matching rows"));
    proxy.clearFilters(0);
    check(proxy.rowCount() == 3, QStringLiteral("clearing a filter restores rows"));

    proxy.setFilters(0, { QStringLiteral("alpha") }, false);
    check(proxy.rowCount() == 2, QStringLiteral("exclude filter drops matching rows"));
    proxy.clearAllFilters();
    check(proxy.rowCount() == 3, QStringLiteral("clearAllFilters restores rows"));

    SuTableView view;
    auto* viewProxy = new QcwTableProxyModel([](int column)
    {
        return column == 1 ? QcwTableDataType::Int : QcwTableDataType::String;
    }, &view);
    check(view.setupUi(&model, viewProxy, true, false), QStringLiteral("table view accepts the model"));
    check(view.internalView() != nullptr && view.internalView()->model() == viewProxy,
          QStringLiteral("table view is backed by the proxy"));

    QStandardItemModel treeModel;
    treeModel.appendRow(new QStandardItem { QStringLiteral("root") });
    QcwTreeProxyModel treeProxy;
    treeProxy.setSourceModel(&treeModel);
    SuTreeView treeView;
    check(treeView.setupUi(&treeModel, &treeProxy, false, true, true), QStringLiteral("tree view accepts the model"));
    check(treeView.internalView() != nullptr && treeView.internalView()->model() == &treeProxy,
          QStringLiteral("tree view is backed by the proxy"));

    // setupUi(showFilterBar = false) hides the bar, and the checkable action must say so.
    QAction* showFilterBar = treeView.findChild<QAction*>(QStringLiteral("showFilterBarAction"));
    check(showFilterBar != nullptr && showFilterBar->isCheckable() && !showFilterBar->isChecked(),
          QStringLiteral("a hidden filter bar leaves Show Filter Bar unchecked"));

    SuTreeView visibleFilterView;
    QcwTreeProxyModel visibleFilterProxy;
    visibleFilterProxy.setSourceModel(&treeModel);
    check(visibleFilterView.setupUi(&treeModel, &visibleFilterProxy, true, true, true),
          QStringLiteral("a tree view with a visible filter bar is set up"));
    QAction* visibleShowFilterBar = visibleFilterView.findChild<QAction*>(QStringLiteral("showFilterBarAction"));
    check(visibleShowFilterBar != nullptr && visibleShowFilterBar->isChecked(),
          QStringLiteral("a visible filter bar starts with Show Filter Bar checked"));
    visibleShowFilterBar->trigger();
    check(!visibleShowFilterBar->isChecked(), QStringLiteral("triggering the action unchecks it and hides the bar"));

    QcwColumnMeta meta;
    meta.name = QStringLiteral("Build Output");
    meta.visibleColumn = 3;
    meta.visible = false;
    const auto decoded = QcwColumnMeta::fromString(meta.toString());
    check(decoded.name == meta.name && decoded.visibleColumn == 3 && !decoded.visible,
          QStringLiteral("column metadata round-trips, including a name with spaces"));
    const auto malformed = QcwColumnMeta::fromString(QStringLiteral("broken"));
    check(malformed.name.isEmpty() && malformed.visibleColumn == -1 && malformed.visible,
          QStringLiteral("malformed column metadata is ignored"));

    model.clearData();
    check(model.rowCount() == 0 && proxy.rowCount() == 0, QStringLiteral("clearData empties model and proxy"));

    if (failures == 0)
    {
        QTextStream { stdout } << "passed\n";
    }
    return failures == 0 ? 0 : 1;
}
