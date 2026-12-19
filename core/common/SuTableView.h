// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QcwView.h>

QT_BEGIN_NAMESPACE

class QVBoxLayout;
class QSplitter;
class QcwTableView;

class QcwTableModel;
class QcwTableProxyModel;
class SuTableViewPrivate;

class GUSU_EXPORT SuTableView : public QcwView
{
    Q_OBJECT

public: // The part of contracts
    static constexpr QLatin1String ConfigView { "SuTableView/configView" };
    static constexpr QLatin1String AdjustColumnsWidth { "SuTableView/adjustColumnsWidth" };
    static constexpr QLatin1String GotoLine { "SuTableView/gotoLine" };
    static constexpr QLatin1String FilterByColumn { "SuTableView/filterByColumn" };
    static constexpr QLatin1String ClearFilterOnColumn { "SuTableView/clearFilterOnColumn" };
    static constexpr QLatin1String ClearAllFilters { "SuTableView/clearAllFilters" };
    static constexpr QLatin1String Copy { "SuTableView/copy" };
    static constexpr QLatin1String ExportToCSV { "SuTableView/exportToCSV" };
    static constexpr QLatin1String AdjustColumnWidthByHeader { "SuTableView/adjustColumnWidthByHeader" };
    static constexpr QLatin1String FillTableWidth { "SuTableView/fillTableWidth" };
    static constexpr QLatin1String ShowLineNumber { "SuTableView/showLineNumber" };

public:
    explicit SuTableView(QWidget* parent = nullptr);
    ~SuTableView() override;

    bool setupUi(QcwTableModel* sourceModel,
                 QcwTableProxyModel* proxyModel,
                 bool sortable = true,
                 bool editable = false);

    QcwTableView* internalView() const;

    QHash<QString, QcwCommandHandler*> commandHandlers() const override;

    void saveExtraState(QVariantMap& state) const override;
    void restoreExtraState(const QVariantMap& state) override;

    void exportDataToCSV(const QString& filename) const;

    void setFillTableWidth(bool fill);
    void adjustColumnsWidth();

protected:
    void retranslateUi() override;

    virtual void prepareExtraActions();
    virtual void updateActionsState();
    virtual bool postSetupUi();

    QcwTableModel* sourceModel() const;
    QcwTableProxyModel* proxyModel() const;

    QVBoxLayout* mainLayout() const;
    QSplitter* splitter() const;

private:
    SuTableViewPrivate* impl;
    friend class SuTableViewPrivate;
};

QT_END_NAMESPACE
