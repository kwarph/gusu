// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuExecutablesModel.h"
#include "SuIconNames.h"
#include "SuIcons.h"

#include <QcwTreeItem.h>
#include <QIcon>
#include <QSet>

#include <algorithm>

QT_BEGIN_NAMESPACE

namespace
{

enum class NodeKind
{
    Project,
    Configuration,
    Tests,
    Executable
};

class SuExecutablesItem : public QcwTreeItem
{
public:
    using QcwTreeItem::QcwTreeItem;

    NodeKind kind { NodeKind::Project };
    QString projectName;
    QString configurationId;
    QString configurationLabel;
    QString label;
    QString detail;
    SuBuildArtifact artifact;
};

QString formatSize(qint64 bytes)
{
    if (bytes < 1024)
    {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024 * 1024)
    {
        return QStringLiteral("%1 KiB").arg(QString::number(bytes / 1024.0, 'f', 1));
    }
    return QStringLiteral("%1 MiB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
}

QIcon artifactIcon()
{
    return SuIcons::icon(SuIconNames::FileBinary);
}

QIcon folderIcon()
{
    return SuIcons::icon(SuIconNames::Folder);
}

QIcon configurationIcon()
{
    return SuIcons::icon(SuIconNames::Gear);
}

QIcon testsIcon()
{
    return SuIcons::icon(SuIconNames::Beaker);
}

} // namespace

SuExecutablesModel::SuExecutablesModel(QObject* parent) :
    QcwTreeModel { parent }, mColumnLabels { tr("Name") }
{
}

void SuExecutablesModel::setProjects(const QStringList& projectNames)
{
    QStringList sorted = projectNames;
    sorted.removeDuplicates();
    std::sort(sorted.begin(), sorted.end(), [](const QString& left, const QString& right)
    {
        return QString::compare(left, right, Qt::CaseInsensitive) < 0;
    });

    if (mProjects == sorted)
    {
        return;
    }

    mProjects = sorted;
    rebuildAll();
}

void SuExecutablesModel::setArtifacts(const QString& projectName, const QList<SuBuildArtifact>& artifacts)
{
    QList<SuBuildArtifact> executables;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        if (artifact.kind == SuBuildArtifactKind::Executable || artifact.kind == SuBuildArtifactKind::Script)
        {
            executables.append(artifact);
        }
    }

    mArtifacts.insert(projectName, executables);
    if (mProjects.contains(projectName))
    {
        rebuildProject(projectName);
    }
}

void SuExecutablesModel::removeProject(const QString& projectName)
{
    mArtifacts.remove(projectName);
    if (!mProjects.removeOne(projectName))
    {
        return;
    }

    const QcwTreeItem* root = rootItem();
    for (int row = 0; row < root->childCount(); ++row)
    {
        const auto* item = static_cast<const SuExecutablesItem*>(root->childAt(row));
        if (item && item->projectName == projectName)
        {
            removeRows(row, 1, QModelIndex());
            break;
        }
    }
}

void SuExecutablesModel::clearProjects()
{
    mProjects.clear();
    mArtifacts.clear();
    clearData();
}

void SuExecutablesModel::rebuildAll()
{
    clearData();
    for (const QString& projectName : mProjects)
    {
        addProjectRow(projectName);
        rebuildProject(projectName);
    }
}

void SuExecutablesModel::addProjectRow(const QString& projectName)
{
    auto* item = new SuExecutablesItem;
    item->kind = NodeKind::Project;
    item->projectName = projectName;
    item->label = projectName;

    const int row = rootItem()->childCount();
    beginInsertRows(QModelIndex(), row, row);
    rootItem()->addChild(item);
    endInsertRows();
}

QcwTreeItem* SuExecutablesModel::projectItem(const QString& projectName) const
{
    const QcwTreeItem* root = rootItem();
    for (int row = 0; row < root->childCount(); ++row)
    {
        auto* item = static_cast<SuExecutablesItem*>(root->childAt(row));
        if (item->kind == NodeKind::Project && item->projectName == projectName)
        {
            return item;
        }
    }
    return nullptr;
}

void SuExecutablesModel::rebuildProject(const QString& projectName)
{
    SuExecutablesItem* project = static_cast<SuExecutablesItem*>(projectItem(projectName));
    if (!project)
    {
        return;
    }

    const QModelIndex projectIndex = indexFromItem(project);
    const QList<SuBuildArtifact> artifacts = mArtifacts.value(projectName);

    // Group by configuration while preserving the catalog's Debug/Release/custom order.
    QStringList order;
    QHash<QString, QString> labels;
    QHash<QString, QList<SuBuildArtifact>> grouped;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        const QString id = artifact.configurationId;
        if (!grouped.contains(id))
        {
            order.append(id);
            labels.insert(id, artifact.configurationLabel.isEmpty() ?
                                 SuBuildArtifact::configurationLabelFor(id, artifact.buildType) :
                                 artifact.configurationLabel);
        }
        grouped[id].append(artifact);
    }

    // Keep existing configuration rows when their id is still present; remove the others.
    QSet<QString> desired;
    for (const QString& id : order)
    {
        desired.insert(id);
    }
    for (int row = project->childCount() - 1; row >= 0; --row)
    {
        const auto* child = static_cast<const SuExecutablesItem*>(project->childAt(row));
        if (!child || child->kind != NodeKind::Configuration || !desired.contains(child->configurationId))
        {
            removeRows(row, 1, projectIndex);
        }
    }

    for (const QString& configurationId : order)
    {
        QcwTreeItem* existing = nullptr;
        for (int row = 0; row < project->childCount(); ++row)
        {
            auto* child = static_cast<SuExecutablesItem*>(project->childAt(row));
            if (child->kind == NodeKind::Configuration && child->configurationId == configurationId)
            {
                existing = child;
                break;
            }
        }

        if (!existing)
        {
            addConfigurationRow(project, projectIndex, projectName, configurationId, labels.value(configurationId),
                                grouped.value(configurationId));
            continue;
        }

        auto* configuration = static_cast<SuExecutablesItem*>(existing);
        configuration->configurationLabel = labels.value(configurationId);
        if (!grouped.value(configurationId).isEmpty())
        {
            configuration->detail = grouped.value(configurationId).first().buildDirectory;
        }
        const QModelIndex configurationIndex = indexFromItem(configuration);

        // Remove and rebuild the children so applications and the Tests group follow the
        // snapshot, while the configuration row itself keeps its expanded state.
        if (configuration->childCount() > 0)
        {
            removeRows(0, configuration->childCount(), configurationIndex);
        }

        QList<SuBuildArtifact> applications;
        QList<SuBuildArtifact> tests;
        for (const SuBuildArtifact& artifact : grouped.value(configurationId))
        {
            (artifact.isTest ? tests : applications).append(artifact);
        }

        for (const SuBuildArtifact& artifact : applications)
        {
            addArtifactRow(configuration, configurationIndex, artifact);
        }

        if (!tests.isEmpty())
        {
            auto* testsItem = new SuExecutablesItem;
            testsItem->kind = NodeKind::Tests;
            testsItem->projectName = projectName;
            testsItem->configurationId = configurationId;
            testsItem->configurationLabel = configuration->configurationLabel;
            testsItem->label = tr("Tests (%1)").arg(tests.size());

            const int row = configuration->childCount();
            beginInsertRows(configurationIndex, row, row);
            configuration->addChild(testsItem);
            endInsertRows();

            const QModelIndex testsIndex = indexFromItem(testsItem);
            for (const SuBuildArtifact& artifact : tests)
            {
                addArtifactRow(testsItem, testsIndex, artifact);
            }
        }

        configuration->configurationLabel = labels.value(configurationId);
    }
}

void SuExecutablesModel::addConfigurationRow(QcwTreeItem* project,
                                             const QModelIndex& projectIndex,
                                             const QString& projectName,
                                             const QString& configurationId,
                                             const QString& configurationLabel,
                                             const QList<SuBuildArtifact>& artifacts)
{
    auto* configuration = new SuExecutablesItem;
    configuration->kind = NodeKind::Configuration;
    configuration->projectName = projectName;
    configuration->configurationId = configurationId;
    configuration->configurationLabel = configurationLabel;
    configuration->label = configurationLabel;
    if (!artifacts.isEmpty())
    {
        configuration->detail = artifacts.first().buildDirectory;
    }

    const int row = project->childCount();
    beginInsertRows(projectIndex, row, row);
    project->addChild(configuration);
    endInsertRows();

    const QModelIndex configurationIndex = indexFromItem(configuration);
    QList<SuBuildArtifact> applications;
    QList<SuBuildArtifact> tests;
    for (const SuBuildArtifact& artifact : artifacts)
    {
        (artifact.isTest ? tests : applications).append(artifact);
    }

    for (const SuBuildArtifact& artifact : applications)
    {
        addArtifactRow(configuration, configurationIndex, artifact);
    }

    if (!tests.isEmpty())
    {
        auto* testsItem = new SuExecutablesItem;
        testsItem->kind = NodeKind::Tests;
        testsItem->projectName = projectName;
        testsItem->configurationId = configurationId;
        testsItem->configurationLabel = configurationLabel;
        testsItem->label = tr("Tests (%1)").arg(tests.size());

        const int testsRow = configuration->childCount();
        beginInsertRows(configurationIndex, testsRow, testsRow);
        configuration->addChild(testsItem);
        endInsertRows();

        const QModelIndex testsIndex = indexFromItem(testsItem);
        for (const SuBuildArtifact& artifact : tests)
        {
            addArtifactRow(testsItem, testsIndex, artifact);
        }
    }
}

void SuExecutablesModel::addArtifactRow(QcwTreeItem* parent,
                                        const QModelIndex& parentIndex,
                                        const SuBuildArtifact& artifact)
{
    auto* item = new SuExecutablesItem;
    item->kind = NodeKind::Executable;
    item->projectName = artifact.projectName;
    item->configurationId = artifact.configurationId;
    item->configurationLabel = artifact.configurationLabel;
    item->label = artifact.targetName;
    item->artifact = artifact;

    const int row = parent->childCount();
    beginInsertRows(parentIndex, row, row);
    parent->addChild(item);
    endInsertRows();
}

QVariant SuExecutablesModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.column() != 0)
    {
        return {};
    }

    const auto* item = static_cast<const SuExecutablesItem*>(itemForIndex(index));
    if (!item)
    {
        return {};
    }

    switch (role)
    {
    case Qt::DisplayRole:
        return item->label;

    case Qt::DecorationRole:
        switch (item->kind)
        {
        case NodeKind::Project:
            return folderIcon();
        case NodeKind::Configuration:
            return configurationIcon();
        case NodeKind::Tests:
            return testsIcon();
        case NodeKind::Executable:
            return artifactIcon();
        }
        return {};

    case Qt::ToolTipRole:
        if (item->kind == NodeKind::Project)
        {
            return item->projectName;
        }
        if (item->kind == NodeKind::Configuration)
        {
            return item->detail;
        }
        if (item->kind == NodeKind::Tests)
        {
            return tr("Test executables. Use Show Tests to hide this group.");
        }
        if (item->kind == NodeKind::Executable)
        {
            QString tooltip = item->artifact.path;
            tooltip += QStringLiteral("\n%1, %2")
                           .arg(item->artifact.configurationLabel, formatSize(item->artifact.size));
            if (item->artifact.modifiedAt.isValid())
            {
                tooltip += QStringLiteral("\n%1").arg(item->artifact.modifiedAt.toLocalTime().toString(Qt::ISODate));
            }
            if (item->artifact.isTest && !item->artifact.testNames.isEmpty())
            {
                tooltip += QStringLiteral("\nTests: %1").arg(item->artifact.testNames.join(QStringLiteral(", ")));
                tooltip += QStringLiteral("\nRunning this test here does not apply the test runner's environment or "
                                          "arguments.");
            }
            return tooltip;
        }
        return {};

    case ProjectRole:
    case ConfigurationIdRole:
    case ConfigurationLabelRole:
    case PathRole:
    case TargetRole:
    case KindRole:
    case IsTestRole:
    case TestNamesRole:
    case IsTestsGroupRole:
    case ArtifactRole:
        break;
    }

    const bool isExecutable = item->kind == NodeKind::Executable;
    switch (role)
    {
    case ProjectRole:
        return item->projectName;
    case ConfigurationIdRole:
        return item->configurationId;
    case ConfigurationLabelRole:
        return item->configurationLabel;
    case PathRole:
        return isExecutable ? QVariant { item->artifact.path } : QVariant {};
    case TargetRole:
        return isExecutable ? QVariant { item->artifact.targetName } : QVariant {};
    case KindRole:
        return isExecutable ? QVariant::fromValue(item->artifact.kind) : QVariant {};
    case IsTestRole:
        return isExecutable && item->artifact.isTest;
    case TestNamesRole:
        return isExecutable ? QVariant { item->artifact.testNames } : QVariant {};
    case IsTestsGroupRole:
        return item->kind == NodeKind::Tests;
    case ArtifactRole:
        return isExecutable ? QVariant::fromValue(item->artifact) : QVariant {};
    default:
        return {};
    }
}

Qt::ItemFlags SuExecutablesModel::flags(const QModelIndex& index) const
{
    if (!index.isValid())
    {
        return Qt::NoItemFlags;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

QcwTreeItem* SuExecutablesModel::createItem() const
{
    return new SuExecutablesItem;
}

const QStringList& SuExecutablesModel::columnLabels() const
{
    return mColumnLabels;
}

void SuExecutablesModel::clearExtraData()
{
}

QT_END_NAMESPACE
