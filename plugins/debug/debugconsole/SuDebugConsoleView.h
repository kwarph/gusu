// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuConsole.h"

#include <QMetaObject>
#include <QStringList>

#include <vector>

QT_BEGIN_NAMESPACE

class QLineEdit;
class SuDebugService;
class SuDebugSession;

/**
 * @class SuDebugConsoleView
 * @brief The debugger's own console: adapter messages, session status and a REPL input line.
 *
 * @details This is the debugger's console, not the debuggee's. DAP output with category
 * `stdout`/`stderr` belongs to the debuggee and is routed to the Run console page; everything
 * else (the adapter's messages, evaluate results, errors) lands here.
 * The REPL input evaluates in the selected frame; Up/Down walk the command history.
 *
 * The class derives from SuConsole so the text surface, Find bar and Clear action are shared;
 * the console's Stop is wired to SuDebugService::stopSession().
 */
class SuDebugConsoleView : public SuConsole
{
    Q_OBJECT
public:
    explicit SuDebugConsoleView(QWidget* parent = nullptr);
    ~SuDebugConsoleView() override;

    QLineEdit* input() const;

    bool eventFilter(QObject* watched, QEvent* event) override;

protected:
    void postSetupUi() override;
    void retranslateUi() override;

private:
    void attachService();
    void attachSession();
    void detachSession();
    void submit();
    void appendSessionStatus(const QString& reason);

private:
    SuDebugService* mService { nullptr };
    SuDebugSession* mSession { nullptr };
    QLineEdit* mInput { nullptr };
    QStringList mHistory;
    int mHistoryIndex { 0 };
    std::vector<QMetaObject::Connection> mSessionConnections;
};

QT_END_NAMESPACE
