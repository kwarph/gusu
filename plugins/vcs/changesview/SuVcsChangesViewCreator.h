// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwNotification.h>
#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

#include <QHash>
#include <QPointer>
#include <QSet>

QT_BEGIN_NAMESPACE

class SuVcsChangesModel;
class SuVcsChangesView;
class SuVcsService;

/**
 * @class SuVcsChangesViewCreator
 * @brief Owns the process-wide Changes model and wires SuVcsService to the panel.
 *
 * @details The status snapshots are workspace-scoped data, so one model is shared by every
 * window (the same rule as Problems). Each created view owns its own proxy, filter and
 * selection. The creator seeds the model from repositoryStatuses(), applies later snapshots,
 * prunes repositories on repositoriesChanged()/repositoryRemoved(), and forwards Refresh and
 * file activation to the service and the editor service. The panel's diff/stage/unstage
 * requests also land here: the creator creates or reveals a SuVcsDiffView of the VCS view type
 * and turns the two sides of the selected group into HEAD/Index/WorkTree revisions. The view
 * itself knows neither.
 */
class SuVcsChangesViewCreator : public QcwViewCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gsvcschangesview.json")
    Q_INTERFACES(QcwViewCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString defaultWindowTitle() const override;
    QIcon defaultViewIcon() const override;
    bool singleInstancePerWindow() const override;

protected:
    QcwView* doCreate(QWidget* parent, const QList<QVariant>& args) override;

private:
    void ensureModel();
    void applyServiceSnapshot();
    void updateViewError(SuVcsChangesView* view) const;
    void openDiff(SuVcsChangesView* view,
                  const QString& repositoryRoot,
                  const QString& absolutePath,
                  const QString& originalPath,
                  int area);
    void revert(SuVcsChangesView* view, const QString& repositoryRoot, const QStringList& absolutePaths);
    void commit(SuVcsChangesView* view, const QString& repositoryRoot);
    void postNotification(QcwNotification::Level level, const QString& text) const;

    SuVcsChangesModel* mModel { nullptr };
    QPointer<SuVcsService> mService;
    QSet<quint64> mPendingOperations;
    QHash<quint64, bool> mPendingCommits;
    QSet<quint64> mPendingPushes;
    QSet<quint64> mPendingStashes;
    QSet<quint64> mPendingResolutions;
    bool mSubscribed { false };
};

QT_END_NAMESPACE
