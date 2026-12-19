// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuVcsTypes.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

QT_BEGIN_NAMESPACE

class QTimer;
class SuEditor;
class SuVcsService;
struct SuVcsFileContent;

/**
 * @class SuVcsEditorDecoration
 * @brief Applies SuVcsService file states to open editors as tab/status decorations.
 *
 * @details The adapter resolves the editor service lazily and iterates its open editors; it
 * never stores an editor pointer. Editor topics (opened/saved/pathChanged) keep new tabs and
 * path changes covered, and a VCS status event re-applies every open file's decoration. The
 * editor API is generic and owner-keyed; SuTextEditor renders the badge in its tab title and
 * status bar. A null service makes the adapter inert.
 */
class SuVcsEditorDecoration : public QObject
{
    Q_OBJECT
public:
    explicit SuVcsEditorDecoration(SuVcsService* service = nullptr, QObject* parent = nullptr);
    ~SuVcsEditorDecoration() override;

private:
    void subscribeTopics();
    void applyToEditors();
    void ensureEditorServiceConnection();
    void applyToEditor(SuEditor* editor);

    void scheduleLineBars(SuEditor* editor);
    void updateLineBars(SuEditor* editor);
    void handleHeadContent(const SuVcsFileContent& content);
    void forgetEditor(SuEditor* editor);
    QString repositoryRootFor(const QString& path) const;

    struct PendingHead
    {
        QPointer<SuEditor> editor;
        QString path;
        quint64 generation { 0 };
        size_t textHash { 0 };
        bool hasStatus { false };
    };

    SuVcsService* mService { nullptr };
    bool mTopicsSubscribed { false };
    bool mEditorServiceConnected { false };
    int mSubscribeAttempts { 0 };

    QTimer* mLineTimer { nullptr };
    QSet<SuEditor*> mLineEditors;
    QSet<SuEditor*> mPendingLineEditors;
    QHash<SuEditor*, quint64> mLineGeneration;
    QHash<quint64, PendingHead> mPendingHeads;
};

QT_END_NAMESPACE
