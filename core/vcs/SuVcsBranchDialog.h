// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"
#include "SuVcsTypes.h"

#include <QDialog>
#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

class QLineEdit;
class QPushButton;
class QTreeWidget;

/**
 * @class SuVcsBranchDialog
 * @brief Picks the revision a merge or rebase starts from.
 *
 * @details The dialog is pure: the caller lists the branches through SuVcsService and passes
 * them in, so the dialog never runs Git. The current branch is shown but cannot be selected
 * (a branch cannot merge into or rebase onto itself), remote-tracking branches are valid
 * targets, and a filter narrows the list by name or upstream. The accepted value is the short
 * branch name Git understands (`main`, `origin/main`).
 */
class GUSU_EXPORT SuVcsBranchDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Mode
    {
        Merge,
        Rebase,
        Switch
    };

    SuVcsBranchDialog(const QString& repositoryName,
                      SuVcsIntegrationKind kind,
                      const QList<SuVcsBranch>& branches,
                      QWidget* parent = nullptr);
    SuVcsBranchDialog(const QString& repositoryName,
                      Mode mode,
                      const QList<SuVcsBranch>& branches,
                      QWidget* parent = nullptr);
    ~SuVcsBranchDialog() override;

    Mode mode() const;
    SuVcsIntegrationKind kind() const;

    /// The selected branch's short name, or an empty string.
    QString selectedRevision() const;
    QString selectedBranchName() const;

    QTreeWidget* branchList() const;
    QLineEdit* filterEdit() const;
    QPushButton* acceptButton() const;

    /// Selects @p name when it is a valid target; returns false when no such row exists.
    bool selectBranch(const QString& name);

    void setFilter(const QString& text);

private:
    void fillBranches();
    void applyFilter();
    void updateAcceptState();

    QString mRepositoryName;
    Mode mMode { Mode::Merge };
    SuVcsIntegrationKind mKind { SuVcsIntegrationKind::Merge };
    QList<SuVcsBranch> mBranches;
    QLineEdit* mFilter { nullptr };
    QTreeWidget* mList { nullptr };
    QPushButton* mAccept { nullptr };
};

QT_END_NAMESPACE
