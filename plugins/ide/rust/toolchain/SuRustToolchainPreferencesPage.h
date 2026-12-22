// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuCompilerEntry.h"

#include <QList>

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QLabel;
class QGroupBox;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * @class SuRustToolchainPreferencesPage
 * @brief Rust's Tool Chains page: the installed rustup toolchains and manual rustc paths.
 *
 * @details Rust's "tool chain" is a rustup toolchain name plus its rustc, not a C/C++ compiler
 * pair, so this page has its own compact list instead of SuCompilerPreferencesPage. The list
 * is stored in `gusu/toolchain/rust/entries` (the same SuCompilerStore schema); the Cargo page
 * selects one via `defaultToolchain`. A manual entry has no rustup name and only supplies a
 * rustc path.
 */
class SuRustToolchainPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuRustToolchainPreferencesPage(QString group, QWidget* parent = nullptr);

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
    void showEntry(int index);
    void updateEntryFromUi();
    void addManual();
    void removeSelected();
    void removeAll();
    void redetect();
    void writeSettings();
    QString newManualId() const;
    int selectedEntryIndex() const;

    QString mGroup;
    QList<SuCompilerEntry> mEntries;
    bool mUpdatingUi { false };

    QTreeWidget* mTree { nullptr };
    QPushButton* mAddButton { nullptr };
    QPushButton* mRemoveButton { nullptr };
    QPushButton* mRemoveAllButton { nullptr };
    QPushButton* mRedetectButton { nullptr };

    QLineEdit* mName { nullptr };
    QLineEdit* mToolchain { nullptr };
    QLineEdit* mRustc { nullptr };
    QPushButton* mBrowse { nullptr };
    QGroupBox* mDetailsGroup { nullptr };
    QLabel* mNameLabel { nullptr };
    QLabel* mToolchainLabel { nullptr };
    QLabel* mRustcLabel { nullptr };
    QLabel* mHostLabel { nullptr };
    QLabel* mVersionLabel { nullptr };
    QLabel* mAbiLabel { nullptr };
    QLabel* mNote { nullptr };
    QLabel* mDetailsHint { nullptr };
    QLabel* mHost { nullptr };
    QLabel* mVersion { nullptr };
    QLabel* mAbi { nullptr };
    QTreeWidgetItem* mAutoGroupItem { nullptr };
    QTreeWidgetItem* mManualGroupItem { nullptr };
};

QT_END_NAMESPACE
