// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildDescriptors.h"
#include "SuCompilerEntry.h"

#include <QList>

#include "SuPreferencesPage.h"

QT_BEGIN_NAMESPACE

class QCheckBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

/**
 * @class SuCompilerPreferencesPage
 * @brief The Tool Chains page: detected compiler pairs, manual entries and their details.
 *
 * @details Mirrors QtCreator's Compilers page without the parts gusu does not support (a device
 * selector, cloning and autodetection settings). Providers declare the compiler families in
 * SuToolchainDescriptor::compilerKinds; this page scans them, keeps the result as one JSON list
 * per provider and edits the selected entry's paths, flags and ABI. The list is machine-wide,
 * so the page is workspace-scoped.
 */
class SuCompilerPreferencesPage : public SuPreferencesPage
{
    Q_OBJECT
public:
    explicit SuCompilerPreferencesPage(SuToolchainDescriptor descriptor, QString group, QWidget* parent = nullptr);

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
    void addManual(const SuCompilerKind& kind);
    void removeSelected();
    void removeAll();
    void redetect();
    void writeSettings();
    QString providerId() const;
    QString newManualId() const;
    int selectedEntryIndex() const;
    const SuCompilerKind* kindForType(const QString& type) const;

    SuToolchainDescriptor mDescriptor;
    QString mGroup;
    QList<SuCompilerEntry> mEntries;
    bool mUpdatingUi { false };

    QTreeWidget* mTree { nullptr };
    QPushButton* mAddButton { nullptr };
    QPushButton* mRemoveButton { nullptr };
    QPushButton* mRemoveAllButton { nullptr };
    QPushButton* mRedetectButton { nullptr };

    QLineEdit* mName { nullptr };
    QLineEdit* mCCompiler { nullptr };
    QLineEdit* mCxxCompiler { nullptr };
    QLineEdit* mCodegenFlags { nullptr };
    QLineEdit* mLinkerFlags { nullptr };
    QLineEdit* mTargetTriple { nullptr };
    QLineEdit* mToolchainFile { nullptr };
    QLineEdit* mSysroot { nullptr };
    QCheckBox* mProvideCxx { nullptr };
    QList<QPushButton*> mBrowseButtons;
    QGroupBox* mDetailsGroup { nullptr };
    QLabel* mNameLabel { nullptr };
    QLabel* mTypeLabel { nullptr };
    QLabel* mCCompilerLabel { nullptr };
    QLabel* mCxxCompilerLabel { nullptr };
    QLabel* mCodegenFlagsLabel { nullptr };
    QLabel* mLinkerFlagsLabel { nullptr };
    QLabel* mAbiLabel { nullptr };
    QLabel* mTargetTripleLabel { nullptr };
    QLabel* mToolchainFileLabel { nullptr };
    QLabel* mSysrootLabel { nullptr };
    QLabel* mVersionLabel { nullptr };
    QLabel* mNote { nullptr };
    QLabel* mDetailsHint { nullptr };
    QLabel* mType { nullptr };
    QLabel* mAbi { nullptr };
    QLabel* mVersion { nullptr };
    QTreeWidgetItem* mAutoGroupItem { nullptr };
    QTreeWidgetItem* mManualGroupItem { nullptr };
};

QT_END_NAMESPACE
