// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuVcsTypes.h"

#include <QcwTreeModel.h>

#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @struct SuVcsCommitFileRoles
 * @brief The extra item roles the History file list answers.
 */
struct SuVcsCommitFileRoles
{
    enum Role
    {
        /// QString: the repository-relative path of the file in the commit.
        FilePathRole = Qt::UserRole + 1,

        /// QString: the pre-commit path of a rename/copy; empty otherwise.
        OriginalPathRole,

        /// int: the SuVcsChangeKind of the row.
        ChangeKindRole,

        /// int: the row in the model.
        FileIndexRole
    };
};

/**
 * @class SuVcsCommitFilesModel
 * @brief The files one commit touched, shown next to the inline diff of the History view.
 *
 * @details One column, displayed the way the Changes panel shows a file row: the one-letter
 * status (A/M/D/R/C/T), two spaces, then the repository-relative path, all painted in the shared
 * SuVcsStatusColors accent for that state ("M  src/main.cpp"). A rename or copy carries the old
 * path in SuVcsCommitFileRoles::OriginalPathRole and in the tooltip. The tooltip mirrors the
 * Changes panel: the absolute path, the change kind name and, for a rename or copy, the absolute
 * original path. The model is owned by the History view creator (one per view) and never talks
 * to the VCS service.
 */
class SuVcsCommitFilesModel : public QcwTreeModel
{
    Q_OBJECT
public:
    enum Column
    {
        File,
        ColumnCount
    };

    explicit SuVcsCommitFilesModel(QObject* parent = nullptr);

    /// Replaces the rows with @p files and resets the model.
    void setFiles(const QList<SuVcsCommitFile>& files);

    /// The repository root used to turn the stored relative paths into tooltip paths.
    void setRepositoryRoot(const QString& root);

    /// Drops every row.
    void clearFiles();

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    /// The file at top-level @p row, or nullptr outside the model.
    const SuVcsCommitFile* fileAt(int row) const;

    /// The top-level row of @p relativePath, or -1 when the model does not list it.
    int rowOfPath(const QString& relativePath) const;

    /// Number of file rows.
    int count() const;

    /// Re-applies the translated column captions after a language change.
    void retranslate();

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    QStringList mColumnLabels;
    QString mRepositoryRoot;
};

QT_END_NAMESPACE
