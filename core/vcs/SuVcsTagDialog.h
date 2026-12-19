// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuVcsTypes.h"

#include <QDialog>
#include <QPointer>
#include <QString>

QT_BEGIN_NAMESPACE

class QLabel;
class QPushButton;
class QTreeWidget;
class SuVcsService;

/**
 * @class SuVcsTagDialog
 * @brief Lists the repository's tags and deletes the selected local tag.
 *
 * @details The dialog talks to SuVcsService directly; calls are asynchronous and the action
 * buttons are disabled while one is outstanding. Deletion only removes the local ref (the
 * commit remains), so the confirmation says exactly that. Tags are created from History's
 * Create Tag... action; this is the matching view/delete surface.
 */
class GUSU_EXPORT SuVcsTagDialog : public QDialog
{
    Q_OBJECT
public:
    SuVcsTagDialog(SuVcsService* service, const QString& repositoryRoot, QWidget* parent = nullptr);
    ~SuVcsTagDialog() override;

    QString repositoryRoot() const;
    QTreeWidget* tagList() const;
    QPushButton* deleteButton() const;
    QPushButton* pushButton() const;
    QPushButton* fetchButton() const;
    QPushButton* refreshButton() const;
    QLabel* statusLabel() const;

    /// True while a list or delete request is outstanding.
    bool isBusy() const;

    /// Asks for the tag list again (also called once when the dialog opens).
    void refresh();

    /// Deletes the selected tag after the confirmation; public so tests can drive it.
    void deleteSelected();

    /// Pushes the selected tag to origin; public so tests can drive it.
    void pushSelected();

    /// Fetches tags from the remotes; public so tests can drive it.
    void fetchTags();

    /// The selected tag name, or an empty string.
    QString selectedTagName() const;

private:
    void connectService();
    void fillList(const QList<SuVcsTagEntry>& tags);
    void updateActions();
    void setBusy(bool busy);
    void showStatus(const QString& text);
    void handleList(const SuVcsTagListResult& result);
    void handleDelete(const SuVcsTagDeleteResult& result);
    void handlePush(const SuVcsTagPushResult& result);
    void handleFetch(const SuVcsTagFetchResult& result);

    QPointer<SuVcsService> mService;
    QString mRoot;

    QLabel* mHeader { nullptr };
    QTreeWidget* mList { nullptr };
    QPushButton* mDelete { nullptr };
    QPushButton* mPush { nullptr };
    QPushButton* mFetch { nullptr };
    QPushButton* mRefresh { nullptr };
    QLabel* mStatus { nullptr };

    quint64 mListRequestId { 0 };
    quint64 mDeleteRequestId { 0 };
    quint64 mPushRequestId { 0 };
    quint64 mFetchRequestId { 0 };
    bool mBusy { false };
};

QT_END_NAMESPACE
