// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProcessStatusWidget.h"

#include "SuIconNames.h"
#include "SuIcons.h"
#include "SuProcessRegistry.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QProgressBar>
#include <QStringList>
#include <QToolButton>

QT_BEGIN_NAMESPACE

SuProcessStatusWidget::SuProcessStatusWidget(QWidget* parent) :
    SuProcessStatusWidget { Mode::OtherProcesses, parent }
{
}

SuProcessStatusWidget::SuProcessStatusWidget(Mode mode, QWidget* parent) :
    QWidget { parent }, mMode { mode }
{
    const bool languageServers = mMode == Mode::LanguageServers;
    setObjectName(languageServers ? QStringLiteral("languageServerStatusWidget") :
                                    QStringLiteral("processStatusWidget"));
    setCursor(Qt::PointingHandCursor);
    setAccessibleName(languageServers ? tr("Language servers") : tr("Running processes"));
    setAccessibleDescription(tr("Click to show the Processes view."));

    auto* layout = new QHBoxLayout { this };
    layout->setContentsMargins(2, 0, 2, 0);
    layout->setSpacing(4);

    mButton = new QToolButton { this };
    mButton->setObjectName(languageServers ? QStringLiteral("languageServerStatusButton") :
                                             QStringLiteral("processStatusButton"));
    mButton->setAutoRaise(true);
    mButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    mButton->setIcon(SuIcons::icon(languageServers ? SuIconNames::ViewLanguageServers : SuIconNames::ViewProcesses));
    mButton->setAccessibleName(languageServers ? tr("Language servers") : tr("Running processes"));
    mButton->setCursor(Qt::PointingHandCursor);
    connect(mButton, &QToolButton::clicked, this, &SuProcessStatusWidget::activated);

    layout->addWidget(mButton);
    if (!languageServers)
    {
        mProgress = new QProgressBar { this };
        mProgress->setObjectName(QStringLiteral("processStatusProgress"));
        mProgress->setRange(0, 0);
        mProgress->setTextVisible(false);
        mProgress->setFixedSize(48, 8);
        // Let a click on the bar fall through to this widget instead of being swallowed.
        mProgress->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(mProgress);
    }

    auto* registry = SuProcessRegistry::instance();
    connect(registry, &SuProcessRegistry::processAdded, this, &SuProcessStatusWidget::refresh);
    connect(registry, &SuProcessRegistry::processRemoved, this, &SuProcessStatusWidget::refresh);
    connect(registry, &SuProcessRegistry::processChanged, this, &SuProcessStatusWidget::refresh);
    refresh();
}

void SuProcessStatusWidget::refresh()
{
    QList<SuProcessInfo> processes;
    for (const SuProcessInfo& info : SuProcessRegistry::instance()->processes())
    {
        const bool languageServer = info.kind == SuProcessKind::LanguageServer;
        if ((mMode == Mode::LanguageServers) == languageServer)
        {
            processes.append(info);
        }
    }

    QString text;
    if (mMode == Mode::LanguageServers)
    {
        text = tr("Language servers (%1)").arg(processes.size());
    }
    else if (processes.isEmpty())
    {
        text = tr("No processes");
    }
    else if (processes.size() == 1)
    {
        text = processes.constFirst().label;
    }
    else
    {
        text = tr("%1 processes").arg(processes.size());
    }
    mButton->setText(text);

    QStringList toolTip;
    for (const SuProcessInfo& info : processes)
    {
        toolTip.append(info.label);
    }
    toolTip.append(tr("Click to show the Processes view."));
    mButton->setToolTip(toolTip.join(QLatin1Char { '\n' }));
    setToolTip(mButton->toolTip());
    if (mProgress)
    {
        mProgress->setVisible(!processes.isEmpty());
    }
    show();
}

void SuProcessStatusWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        emit activated();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SuProcessStatusWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);

    if (event->type() == QEvent::LanguageChange)
    {
        retranslateUi();
    }
}

void SuProcessStatusWidget::retranslateUi()
{
    const bool languageServers = mMode == Mode::LanguageServers;
    const QString accessibleName = languageServers ? tr("Language servers") : tr("Running processes");

    setAccessibleName(accessibleName);
    setAccessibleDescription(tr("Click to show the Processes view."));
    if (mButton)
    {
        mButton->setAccessibleName(accessibleName);
    }
    refresh();
}

QT_END_NAMESPACE
