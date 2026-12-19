// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuVcsTypes.h"

#include <QDialog>
#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class SuVcsService;

/**
 * @class SuVcsStashDialog
 * @brief Saves the working-tree changes to the stash and manages the existing entries.
 *
 * @details The dialog is the Vcs menu's Stashes... surface. It talks to SuVcsService directly
 * (all calls are asynchronous): the top row creates a stash with an optional message and the
 * untracked files, the table lists the stack newest first, and the buttons pop, apply or drop
 * the selected entry. Every successful operation refreshes the list; failures stay in the
 * dialog's status line instead of closing it.
 */
class GUSU_EXPORT SuVcsStashDialog : public QDialog
{
    Q_OBJECT
public:
    SuVcsStashDialog(SuVcsService* service, const QString& repositoryRoot, QWidget* parent = nullptr);
    ~SuVcsStashDialog() override;

    QString repositoryRoot() const;

    QTreeWidget* stashList() const;
    QTreeWidget* stashFiles() const;
    QLineEdit* messageEdit() const;
    QCheckBox* includeUntrackedCheck() const;
    QLabel* statusLabel() const;
    QPushButton* stashButton() const;
    QPushButton* popButton() const;
    QPushButton* applyButton() const;
    QPushButton* dropButton() const;

    /// Asks for the stash list again (also called once when the dialog opens).
    void refresh();

    /// Asks for the selected stash's changed files.
    void refreshFiles();

    /// The operations behind the buttons; public so tests can drive them without a modal loop.
    void stashChanges();
    void popSelected();
    void applySelected();
    void dropSelected();

    void setMessage(const QString& message);
    void setIncludeUntracked(bool include);

    /// The selected entry's `stash@{N}` index, or -1.
    int selectedIndex() const;

    /// The selected entry's stash commit id, or an empty string.
    QString selectedStashId() const;

    /// Emits stashFileDiffRequested for the selected file row (double-click handler).
    void openSelectedStashFileDiff();


    /// True while a request is outstanding; the action buttons are disabled then.
    bool isBusy() const;

signals:
    /// A file in the preview was double-clicked; the controller opens its stash diff.
    void stashFileDiffRequested(const QString& repositoryRoot,
                                const QString& stashCommitId,
                                const QString& path,
                                const QString& originalPath);

private:
    void connectService();
    void fillList(const QList<SuVcsStashEntry>& entries);
    void updateActions();
    void setBusy(bool busy);
    void showStatus(const QString& text);
    void handleList(const SuVcsStashListResult& result);
    void handleStash(const SuVcsStashResult& result);
    void handleFiles(const SuVcsStashFilesResult& result);

    QPointer<SuVcsService> mService;
    QString mRoot;

    QLabel* mHeader { nullptr };
    QLineEdit* mMessage { nullptr };
    QCheckBox* mIncludeUntracked { nullptr };
    QPushButton* mStash { nullptr };
    QTreeWidget* mList { nullptr };
    QLabel* mFilesLabel { nullptr };
    QTreeWidget* mFiles { nullptr };
    QPushButton* mPop { nullptr };
    QPushButton* mApply { nullptr };
    QPushButton* mDrop { nullptr };
    QPushButton* mRefresh { nullptr };
    QLabel* mStatus { nullptr };

    quint64 mListRequestId { 0 };
    quint64 mStashRequestId { 0 };
    quint64 mFilesRequestId { 0 };
    QString mSelectedStashId;
    QString mPendingSummary;
    bool mBusy { false };
};

QT_END_NAMESPACE
