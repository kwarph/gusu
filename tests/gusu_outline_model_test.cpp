// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// The language-neutral Outline models: the roles the source model answers, kind filtering
// through the settings store, and the cursor <-> row mapping the view relies on.

#include "SuOutlineFilterDialog.h"
#include "SuOutlineFilterItem.h"
#include "SuOutlineModel.h"
#include "SuOutlineProxyModel.h"

#include <QApplication>
#include <QListWidget>
#include <QSettings>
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

constexpr QLatin1String ClassesKey { "gusu/cpp/outline/classes" };
constexpr QLatin1String FunctionsKey { "gusu/cpp/outline/functions" };

QList<SuOutlineFilterItem> filterItems()
{
    SuOutlineFilterItem classes;
    classes.name = QStringLiteral("Classes");
    classes.settingKey = ClassesKey;

    SuOutlineFilterItem functions;
    functions.name = QStringLiteral("Functions");
    functions.settingKey = FunctionsKey;

    return { classes, functions };
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-outline-model-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/cpp/outline"));
    }

    SuOutlineModel source;
    SuOutlineProxyModel proxy;
    proxy.setSourceModel(&source);
    proxy.setFilterItems(filterItems());

    SuOutlineEntry widget;
    widget.name = QStringLiteral("Widget");
    widget.detail = QStringLiteral("class Widget");
    widget.filterKey = ClassesKey;
    widget.position = 10;
    widget.rangeStart = 0;
    widget.rangeEnd = 100;
    const QModelIndex widgetIndex = source.addEntry(widget);

    SuOutlineEntry paint;
    paint.name = QStringLiteral("paint");
    paint.filterKey = FunctionsKey;
    paint.position = 20;
    paint.rangeStart = 10;
    paint.rangeEnd = 50;
    paint.highlightEnd = 25;
    source.addEntry(paint, widgetIndex);

    SuOutlineEntry helper;
    helper.name = QStringLiteral("helper");
    helper.filterKey = FunctionsKey;
    helper.position = 110;
    helper.rangeStart = 100;
    helper.rangeEnd = 150;
    source.addEntry(helper);

    check(proxy.rowCount() == 2, QStringLiteral("both top-level symbols are visible"));

    const QModelIndex widgetRow = proxy.index(0, 0);
    const QModelIndex paintRow = proxy.index(0, 0, widgetRow);
    check(widgetRow.data(Qt::DisplayRole).toString() == QStringLiteral("Widget"),
          QStringLiteral("the entry name is the display role"));
    check(widgetRow.data(Qt::ToolTipRole).toString() == QStringLiteral("Widget"),
          QStringLiteral("the display text is the tooltip when no display override is set"));
    check(widgetRow.data(SuOutlineRoles::FilterKeyRole).toString() == QString::fromLatin1(ClassesKey),
          QStringLiteral("the filter key role passes through the proxy"));
    check(paintRow.isValid() && paintRow.data(Qt::DisplayRole).toString() == QStringLiteral("paint"),
          QStringLiteral("a child row is nested under its parent"));

    check(proxy.indexForPosition(30) == paintRow,
          QStringLiteral("a cursor inside a child maps to the child, not the parent"));
    check(proxy.indexForPosition(5) == widgetRow, QStringLiteral("a cursor outside the child maps to the parent"));
    check(proxy.indexForPosition(120).data(Qt::DisplayRole).toString() == QStringLiteral("helper"),
          QStringLiteral("a cursor maps to the following top-level symbol"));
    check(!proxy.indexForPosition(500).isValid(), QStringLiteral("a cursor outside every range maps to no row"));
    check(proxy.indexForPosition(500, 30) == paintRow,
          QStringLiteral("the anchor is tried when the position matches nothing"));
    check(proxy.positionForIndex(paintRow) == 20, QStringLiteral("activating a row yields its reveal offset"));
    check(proxy.highlightEndForIndex(paintRow) == 25,
          QStringLiteral("the highlight end reaches the proxy for the symbol's own name"));
    check(proxy.highlightEndForIndex(widgetRow) == -1, QStringLiteral("a row without a highlight end reports none"));

    proxy.setFilterEnabled(QString::fromLatin1(FunctionsKey), false);
    check(proxy.isFilterEnabled(QString::fromLatin1(FunctionsKey)) == false,
          QStringLiteral("the disabled filter is reported as disabled"));
    check(proxy.rowCount() == 1, QStringLiteral("disabled kinds hide their rows"));
    check(!proxy.index(0, 0, widgetRow).isValid(), QStringLiteral("a hidden child is unreachable"));
    check(!proxy.indexForPosition(30).isValid(), QStringLiteral("a cursor in a hidden row selects nothing"));
    {
        QSettings settings;
        check(settings.value(QString::fromLatin1(FunctionsKey), true).toBool() == false,
              QStringLiteral("the toggle is written to the settings store"));
    }

    proxy.setFilterEnabled(QString::fromLatin1(FunctionsKey), true);
    check(proxy.rowCount() == 2, QStringLiteral("enabling a filter brings the rows back"));

    proxy.setFilterText(QStringLiteral("hel"));
    check(proxy.rowCount() == 1, QStringLiteral("the filter text narrows the tree"));
    check(proxy.index(0, 0).data(Qt::DisplayRole).toString() == QStringLiteral("helper"),
          QStringLiteral("the matching row stays visible"));
    proxy.clearFilterText();
    check(proxy.rowCount() == 2, QStringLiteral("clearing the text restores the tree"));

    // A row without a filter key is always visible, even when filters are disabled.
    SuOutlineEntry fileSymbol;
    fileSymbol.name = QStringLiteral("Translation unit");
    source.addEntry(fileSymbol);
    check(proxy.rowCount() == 3, QStringLiteral("a keyless row is added next to the symbol rows"));
    proxy.setFilterEnabled(QString::fromLatin1(ClassesKey), false);
    check(proxy.rowCount() == 2, QStringLiteral("the keyless row survives every filter"));
    check(proxy.index(1, 0).data(Qt::DisplayRole).toString() == QStringLiteral("Translation unit"),
          QStringLiteral("the keyless row is the one that survived"));

    // The filter dialog applies every toggle immediately; the view relays it to its model.
    SuOutlineFilterDialog dialog { filterItems(), { true, true } };
    auto* filterList = dialog.findChild<QListWidget*>();
    check(filterList && filterList->count() == 2, QStringLiteral("the filter dialog lists every filter"));
    QString toggledKey;
    bool toggledEnabled = true;
    int toggles = 0;
    QObject::connect(&dialog, &SuOutlineFilterDialog::filterToggled, &dialog, [&](const QString& key, bool enabled)
    {
        toggledKey = key;
        toggledEnabled = enabled;
        ++toggles;
    });
    if (filterList && filterList->count() == 2)
    {
        filterList->item(1)->setCheckState(Qt::Unchecked);
        check(toggles == 1 && toggledKey == QString::fromLatin1(FunctionsKey) && !toggledEnabled,
              QStringLiteral("toggling a filter applies immediately"));
    }

    proxy.clearFilterText();
    source.clearRows();
    check(proxy.rowCount() == 0, QStringLiteral("clearing the source empties the proxy"));

    return failures == 0 ? 0 : 1;
}
