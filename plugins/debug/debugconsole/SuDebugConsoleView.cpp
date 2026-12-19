// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDebugConsoleView.h"

#include "SuDebugService.h"
#include "SuDebugSession.h"
#include "SuServices.h"

#include <QFrame>
#include <QKeyEvent>
#include <QLineEdit>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
/// Debuggee output is the Run console's job; everything else is the debugger's.
bool isDebuggeeCategory(const QString& category)
{
    return category == QStringLiteral("stdout") || category == QStringLiteral("stderr");
}
} // namespace

SuDebugConsoleView::SuDebugConsoleView(QWidget* parent) :
    SuConsole { parent }
{
}

SuDebugConsoleView::~SuDebugConsoleView() = default;

QLineEdit* SuDebugConsoleView::input() const
{
    return mInput;
}

void SuDebugConsoleView::postSetupUi()
{
    if (auto* layout = qobject_cast<QVBoxLayout*>(this->layout()))
    {
        // A rule above the input keeps the read-only log and the REPL field visually apart.
        auto* line = new QFrame { this };
        line->setFrameShape(QFrame::HLine);
        line->setFrameShadow(QFrame::Sunken);
        layout->addWidget(line);

        mInput = new QLineEdit { this };
        mInput->setObjectName(QStringLiteral("debugConsoleInput"));
        mInput->setFrame(false);
        mInput->installEventFilter(this);
        layout->addWidget(mInput);

        connect(mInput, &QLineEdit::returnPressed, this, [this]()
        {
            submit();
        });
    }

    connect(this, &SuConsole::stopRequested, this, [this]()
    {
        if (mService)
        {
            mService->stopSession();
        }
    });

    attachService();
}

void SuDebugConsoleView::attachService()
{
    mService = SuServices::get<SuDebugService>();
    if (!mService)
    {
        return;
    }

    connect(mService, &SuDebugService::sessionStarted, this, [this]()
    {
        attachSession();
        setStopEnabled(true);
        append(tr("Debug session started.\n"));
    });
    connect(mService, &SuDebugService::sessionEnded, this, [this]()
    {
        detachSession();
        setStopEnabled(false);
        append(tr("Debug session ended.\n"));
    });
    connect(mService, &SuDebugService::activeChanged, this, [this](bool active)
    {
        setStopEnabled(active);
    });
    connect(mService, &SuDebugService::output, this, [this](const QString& category, const QString& text)
    {
        if (isDebuggeeCategory(category) || text.isEmpty())
        {
            return;
        }
        append(text.endsWith(QLatin1Char { '\n' }) ? text : text + QLatin1Char { '\n' });
    });
    connect(mService, &SuDebugService::stopped, this, [this](const QString& reason)
    {
        appendSessionStatus(reason);
    });
    connect(mService, &SuDebugService::continued, this, [this]()
    {
        append(tr("Continued.\n"));
    });
    connect(mService, &SuDebugService::errorOccurred, this, [this](const QString& message)
    {
        append(tr("Error: %1\n").arg(message));
    });

    if (mService->isActive())
    {
        attachSession();
        setStopEnabled(true);
    }
}

void SuDebugConsoleView::attachSession()
{
    detachSession();
    mSession = mService ? mService->session() : nullptr;
    if (!mSession)
    {
        return;
    }
    mSessionConnections.push_back(
        connect(mSession, &SuDebugSession::evaluated, this,
                [this](const QString&, const QString& result, const QString& type, const QString& error)
    {
        if (!error.isEmpty())
        {
            append(tr("Error: %1\n").arg(error));
            return;
        }
        append(type.isEmpty() ? QStringLiteral("= %1\n").arg(result) : QStringLiteral("= %1 : %2\n").arg(result, type));
    }));
    mSessionConnections.push_back(connect(mSession, &SuDebugSession::errorOccurred, this, [this](const QString& message)
    {
        append(tr("Error: %1\n").arg(message));
    }));
}

void SuDebugConsoleView::detachSession()
{
    for (const QMetaObject::Connection& connection : mSessionConnections)
    {
        QObject::disconnect(connection);
    }
    mSessionConnections.clear();
    mSession = nullptr;
}

void SuDebugConsoleView::appendSessionStatus(const QString& reason)
{
    if (reason == QStringLiteral("breakpoint"))
    {
        append(tr("Stopped at a breakpoint.\n"));
    }
    else if (reason == QStringLiteral("entry") || reason.isEmpty() || reason == QStringLiteral("stopped"))
    {
        append(tr("Stopped at program entry. Press Continue (F5) to run to a breakpoint.\n"));
    }
    else
    {
        append(tr("Stopped (%1).\n").arg(reason));
    }
}

void SuDebugConsoleView::submit()
{
    if (!mInput)
    {
        return;
    }
    const QString expression = mInput->text().trimmed();
    if (expression.isEmpty())
    {
        return;
    }
    mInput->clear();
    if (mHistory.isEmpty() || mHistory.last() != expression)
    {
        mHistory.append(expression);
    }
    mHistoryIndex = mHistory.size();
    append(QStringLiteral("> %1\n").arg(expression));

    if (!mSession)
    {
        append(tr("Error: there is no active debug session.\n"));
        return;
    }
    mSession->evaluate(expression);
}

bool SuDebugConsoleView::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == mInput && event->type() == QEvent::KeyPress)
    {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Up && !mHistory.isEmpty())
        {
            mHistoryIndex = qMax(0, mHistoryIndex - 1);
            mInput->setText(mHistory.at(mHistoryIndex));
            return true;
        }
        if (key->key() == Qt::Key_Down && !mHistory.isEmpty())
        {
            mHistoryIndex = qMin(mHistory.size(), mHistoryIndex + 1);
            mInput->setText(mHistoryIndex < mHistory.size() ? mHistory.at(mHistoryIndex) : QString {});
            return true;
        }
    }
    return SuConsole::eventFilter(watched, event);
}

void SuDebugConsoleView::retranslateUi()
{
    SuConsole::retranslateUi();
    setWindowTitle(tr("Debugger Console"));
    setAccessibleName(tr("Debugger Console"));
    setAccessibleDescription(tr("Output of the debug adapter and a REPL for expression evaluation."));
    if (mInput)
    {
        mInput->setPlaceholderText(tr("Evaluate expression..."));
        mInput->setAccessibleName(tr("Debugger expression input"));
    }
}

QT_END_NAMESPACE
