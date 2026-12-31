// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuInterpreterEntry.h"
#include "SuPreferencesPage.h"

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

class QLabel;
class QPushButton;
class QTreeWidget;

/**
 * @class SuPythonToolchainPreferencesPage
 * @brief Python's "Interpreters" page, following the environment-based model.
 *
 * @details Lists System, Virtualenv, Conda, Pipenv, Poetry, uv and Hatch interpreters. The list
 * is machine-wide in `gusu/toolchain/python/interpreters`; each project selects one in the
 * Python profile's main toolbar. The first version discovers and probes environments; creating
 * environments and package management are later phases.
 */
class SuPythonToolchainPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuPythonToolchainPreferencesPage(QString group, QWidget* parent = nullptr);

    QString settingsGroup() const override;
    QString name() const override;
    bool matchesFilter(const QString& filterText) const override;
    void restoreDefaults() override;
    void loadSettings() override;

protected:
    void retranslateUi() override;

private:
    void buildUi();
    void rebuildTree();
    void writeSettings();
    void addManual();
    void removeSelected();
    void removeAll();
    void redetect();
    int selectedEntryIndex() const;

    QString mGroup;
    QList<SuInterpreterEntry> mEntries;
    QTreeWidget* mTree { nullptr };
    QPushButton* mAddButton { nullptr };
    QPushButton* mRemoveButton { nullptr };
    QPushButton* mRemoveAllButton { nullptr };
    QPushButton* mRedetectButton { nullptr };
    QLabel* mNote { nullptr };
};

QT_END_NAMESPACE
