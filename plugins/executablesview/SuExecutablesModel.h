// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuBuildTypes.h"

#include <QcwTreeModel.h>

#include <QHash>
#include <QStringList>

QT_BEGIN_NAMESPACE

/**
 * @class SuExecutablesModel
 * @brief Project > configuration > executable tree fed by the build service artifact snapshot.
 *
 * @details The model is process-wide (the view creator owns it) and contains application and
 * test artifacts. The per-view proxy decides whether test rows are visible. Project and
 * configuration rows survive an artifact update; their executable children are replaced, so a
 * build does not collapse the project or configuration the user expanded.
 */
class SuExecutablesModel : public QcwTreeModel
{
    Q_OBJECT
public:
    enum Role
    {
        ProjectRole = Qt::UserRole + 100,
        ConfigurationIdRole,
        ConfigurationLabelRole,
        PathRole,
        TargetRole,
        KindRole,
        IsTestRole,
        TestNamesRole,
        IsTestsGroupRole,
        ArtifactRole
    };

    explicit SuExecutablesModel(QObject* parent = nullptr);

    /// Replaces the set of open projects; unchanged projects keep their rows and artifacts.
    void setProjects(const QStringList& projectNames);

    /// Replaces one project's artifact snapshot. Non-executable artifacts are ignored.
    void setArtifacts(const QString& projectName, const QList<SuBuildArtifact>& artifacts);

    /// Removes a project row and its artifacts.
    void removeProject(const QString& projectName);

    void clearProjects();

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;

protected:
    QcwTreeItem* createItem() const override;
    const QStringList& columnLabels() const override;
    void clearExtraData() override;

private:
    void rebuildAll();
    void addProjectRow(const QString& projectName);
    void rebuildProject(const QString& projectName);
    void addConfigurationRow(QcwTreeItem* projectItem,
                             const QModelIndex& projectIndex,
                             const QString& projectName,
                             const QString& configurationId,
                             const QString& configurationLabel,
                             const QList<SuBuildArtifact>& artifacts);
    void addArtifactRow(QcwTreeItem* parentItem,
                        const QModelIndex& parentIndex,
                        const SuBuildArtifact& artifact);
    QcwTreeItem* projectItem(const QString& projectName) const;

    QHash<QString, QList<SuBuildArtifact>> mArtifacts;
    QStringList mProjects;
    QStringList mColumnLabels;
};

QT_END_NAMESPACE
