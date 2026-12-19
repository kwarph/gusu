// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsConsole.h"

#include "SuVcsService.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuServices.h"

#include <QDir>
#include <QFileInfo>
#include <QShowEvent>
#include <QTimer>

QT_BEGIN_NAMESPACE

namespace
{
QString operationName(SuVcsRemoteOperation operation)
{
    switch (operation)
    {
    case SuVcsRemoteOperation::Fetch:
        return SuVcsConsole::tr("Fetch");
    case SuVcsRemoteOperation::Pull:
        return SuVcsConsole::tr("Pull");
    case SuVcsRemoteOperation::Push:
        return SuVcsConsole::tr("Push");
    }
    return SuVcsConsole::tr("Fetch");
}

QString repositoryName(const QString& root)
{
    const QString name = QFileInfo { QDir::cleanPath(root) }.fileName();
    return name.isEmpty() ? QDir::cleanPath(root) : name;
}

/// Git progress uses carriage returns to overwrite its current line. The console is append-only,
/// so each update becomes its own readable line instead of a control character.
QString progressText(const QByteArray& data)
{
    QString text = QString::fromUtf8(data);
    text.replace(QLatin1Char { '\r' }, QLatin1Char { '\n' });
    return text;
}
} // namespace

SuVcsConsole::SuVcsConsole(QWidget* parent) :
    SuConsole { parent }
{
    // Like the build console: the view is constructed before the perspective attaches it, so
    // the service may become reachable only after the event loop has turned.
    QTimer::singleShot(0, this, [this]
    {
        attachToVcsService();
    });
}

SuVcsConsole::~SuVcsConsole()
{
    for (const auto& connection : std::as_const(mConnections))
    {
        disconnect(connection);
    }
}

void SuVcsConsole::showEvent(QShowEvent* event)
{
    SuConsole::showEvent(event);
    attachToVcsService();
}

void SuVcsConsole::attachToVcsService()
{
    if (mVcsService)
    {
        return;
    }

    mVcsService = SuServices::get<SuVcsService>();
    if (!mVcsService)
    {
        return;
    }

    mConnections.append(QObject::connect(mVcsService, &SuVcsService::remoteStarted, this,
                                         [this](quint64, const QString& root, SuVcsRemoteOperation operation)
    {
        clear();
        append(tr("[%1 %2]\n").arg(operationName(operation), repositoryName(root)));
        // The console cannot cancel a remote command yet; keep the shared toolbar's Stop
        // clearly inactive instead of implying an action it does not have.
        setStopEnabled(false);
    }));

    mConnections.append(QObject::connect(mVcsService, &SuVcsService::remoteOutput, this,
                                         [this](quint64, const QByteArray& data)
    {
        append(progressText(data));
    }));

    mConnections.append(QObject::connect(mVcsService, &SuVcsService::remoteFinished, this,
                                         [this](const SuVcsRemoteResult& result)
    {
        if (result.canceled)
        {
            append(tr("\n[%1 canceled]\n").arg(operationName(result.operation)));
        }
        else if (result.success)
        {
            append(tr("\n[%1 completed]\n").arg(operationName(result.operation)));
        }
        else
        {
            append(tr("\n[%1 failed]\n%2\n").arg(operationName(result.operation), result.error));
        }
        setStopEnabled(false);
    }));
}

QT_END_NAMESPACE
