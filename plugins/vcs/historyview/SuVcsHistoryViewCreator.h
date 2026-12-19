// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <QcwPluginTemplate.h>
#include <QcwViewCreator.h>

#include <QcwNotification.h>

#include <QHash>
#include <QPointer>

QT_BEGIN_NAMESPACE

/**
 * @class SuVcsHistoryViewCreator
 * @brief Creates the per-window History view and wires its actions to the service and editors.
 *
 * @details The view is a per-window singleton (the C++ perspective pre-creates it in the bottom
 * folder), so opening the history of another file retargets the existing view. The saved
 * arguments are the repository root and the absolute file path; a restored session asks the VCS
 * service for the history again instead of restoring a stale commit list.
 *
 * The creator owns what the view must not do itself: the comparison tabs opened through
 * SuVcsDiffOpener, the read-only snapshot editors opened through SuEditorService, and the
 * cherry-pick/revert/tag service requests with their prompts and notifications.
 */
class SuVcsHistoryView;
class SuVcsService;

class SuVcsHistoryViewCreator : public QcwViewCreator
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qcw.QcwViewCreator" FILE "gsvcshistoryview.json")
    Q_INTERFACES(QcwViewCreator)
    QCW_PLUGIN_INTERFACE

public:
    QString defaultWindowTitle() const override;
    QIcon defaultViewIcon() const override;
    bool singleInstancePerWindow() const override;

protected:
    QcwView* doCreate(QWidget* parent, const QList<QVariant>& args) override;

private:
    SuVcsService* ensureService();
    void connectService();
    void postNotification(QcwNotification::Level level, const QString& text) const;

    QPointer<SuVcsService> mService;
    bool mConnected { false };
    QHash<quint64, QPointer<SuVcsHistoryView>> mPendingPicks;
    QHash<quint64, QPointer<SuVcsHistoryView>> mPendingTags;
};

QT_END_NAMESPACE
