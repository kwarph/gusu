// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QDialog>
#include <QString>

QT_BEGIN_NAMESPACE

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;

/**
 * @class SuVcsCommitDialog
 * @brief The message dialog behind the Changes panel's Commit action.
 *
 * @details The dialog shows the repository and the number of staged files, and collects a
 * multi-line commit message. Commit stays disabled while the trimmed message is empty or there
 * is nothing staged; Ctrl+Enter commits. The dialog only collects input: the creator sends the
 * message to SuVcsService::requestCommit() after the dialog was accepted.
 */
class GUSU_EXPORT SuVcsCommitDialog : public QDialog
{
    Q_OBJECT
public:
    SuVcsCommitDialog(const QString& repositoryName,
                      const QString& repositoryRoot,
                      int stagedCount,
                      QWidget* parent = nullptr,
                      bool amend = false);
    ~SuVcsCommitDialog() override;

    /// True when the dialog commits with --amend (message-only is allowed with nothing staged).
    bool isAmend() const;
    void setAmendMode(bool amend);

    /// "Push after commit" — the caller sends the push after a successful commit.
    bool pushAfterCommit() const;
    void setPushAfterCommit(bool push);

    /// The message as typed; the caller trims it before sending it to the service.
    QString message() const;

    /// Replaces the message text (restore or tests) and re-evaluates the Commit button.
    void setMessage(const QString& message);

    QString repositoryRoot() const;
    int stagedCount() const;

    /// The Commit button, so a test can check its enabled state without a modal loop.
    QPushButton* commitButton() const;

private:
    void updateCommitState();

    QString mRepositoryRoot;
    int mStagedCount { 0 };
    bool mAmend { false };
    QLabel* mTitle { nullptr };
    QLabel* mSummary { nullptr };
    QPlainTextEdit* mMessage { nullptr };
    QCheckBox* mPush { nullptr };
    QPushButton* mCommit { nullptr };
};

QT_END_NAMESPACE
