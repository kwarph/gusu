// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Status bar process indicators: language-server count, other-process label/count, busy bar,
// click signals and always-visible empty states.

#include "SuProcessRegistry.h"
#include "SuProcessStatusWidget.h"

#include <QApplication>
#include <QProgressBar>
#include <QTextStream>
#include <QToolButton>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    SuProcessStatusWidget widget;
    SuProcessStatusWidget languageServerWidget { SuProcessStatusWidget::Mode::LanguageServers };
    widget.show();
    languageServerWidget.show();
    QCoreApplication::processEvents();
    check(!widget.isHidden() && !languageServerWidget.isHidden(),
          QStringLiteral("both indicators stay visible with an empty registry"));

    auto* button = widget.findChild<QToolButton*>(QStringLiteral("processStatusButton"));
    auto* progress = widget.findChild<QProgressBar*>(QStringLiteral("processStatusProgress"));
    auto* languageButton = languageServerWidget.findChild<QToolButton*>(QStringLiteral("languageServerStatusButton"));
    check(button != nullptr && progress != nullptr, QStringLiteral("the other-process indicator has a button and busy bar"));
    check(languageButton != nullptr, QStringLiteral("the language-server indicator has its own button"));
    check(languageServerWidget.findChild<QProgressBar*>() == nullptr,
          QStringLiteral("the language-server indicator has no progress bar"));
    check(button && button->text() == QStringLiteral("No processes"),
          QStringLiteral("the empty other-process indicator says no processes"));
    check(languageButton && languageButton->text() == QStringLiteral("Language servers (0)"),
          QStringLiteral("the empty language-server indicator carries the count"));
    check(progress && !progress->isVisible(), QStringLiteral("the busy bar is hidden for an empty process list"));

    bool activated = false;
    QObject::connect(&widget, &SuProcessStatusWidget::activated, [&activated]()
    {
        activated = true;
    });
    bool languageActivated = false;
    QObject::connect(&languageServerWidget, &SuProcessStatusWidget::activated, [&languageActivated]()
    {
        languageActivated = true;
    });

    SuProcessInfo first;
    first.kind = SuProcessKind::Build;
    first.label = QStringLiteral("Build — demo");
    const QString firstId = SuProcessRegistry::instance()->addProcess(first, [](bool)
    {
    });
    QCoreApplication::processEvents();
    check(!widget.isHidden() && progress->isVisible(), QStringLiteral("one active process shows the indicator"));
    check(button->text() == QStringLiteral("Build — demo"), QStringLiteral("one process uses its label"));
    check(languageButton->text() == QStringLiteral("Language servers (0)"),
          QStringLiteral("an other-kind process does not change the language-server count"));

    SuProcessInfo second;
    second.kind = SuProcessKind::Run;
    second.label = QStringLiteral("Run: demo");
    const QString secondId = SuProcessRegistry::instance()->addProcess(second, [](bool)
    {
    });
    QCoreApplication::processEvents();
    check(button->text() == QStringLiteral("2 processes"), QStringLiteral("several processes use a count"));
    check(button->toolTip().contains(QStringLiteral("Build — demo")) &&
              button->toolTip().contains(QStringLiteral("Run: demo")),
          QStringLiteral("the tooltip lists the processes"));

    SuProcessInfo languageServer;
    languageServer.kind = SuProcessKind::LanguageServer;
    languageServer.label = QStringLiteral("clangd");
    const QString languageServerId = SuProcessRegistry::instance()->addProcess(languageServer, [](bool)
    {
    });
    SuProcessInfo otherLanguageServer;
    otherLanguageServer.kind = SuProcessKind::LanguageServer;
    otherLanguageServer.label = QStringLiteral("rust-analyzer");
    const QString otherLanguageServerId = SuProcessRegistry::instance()->addProcess(otherLanguageServer, [](bool)
    {
    });
    QCoreApplication::processEvents();
    check(languageButton->text() == QStringLiteral("Language servers (2)"),
          QStringLiteral("several language servers use the count label"));
    check(languageButton->toolTip().contains(QStringLiteral("clangd")) &&
              languageButton->toolTip().contains(QStringLiteral("rust-analyzer")),
          QStringLiteral("the language-server tooltip lists only language servers"));
    check(!languageButton->toolTip().contains(QStringLiteral("Build — demo")) &&
              !button->toolTip().contains(QStringLiteral("clangd")),
          QStringLiteral("each tooltip lists only its own process family"));
    check(button->text() == QStringLiteral("2 processes"),
          QStringLiteral("language servers do not count as other processes"));

    button->click();
    check(activated, QStringLiteral("clicking the indicator emits activated"));
    languageButton->click();
    check(languageActivated, QStringLiteral("clicking the language-server indicator emits activated"));

    SuProcessRegistry::instance()->removeProcess(firstId);
    SuProcessRegistry::instance()->removeProcess(secondId);
    SuProcessRegistry::instance()->removeProcess(languageServerId);
    SuProcessRegistry::instance()->removeProcess(otherLanguageServerId);
    QCoreApplication::processEvents();
    check(!widget.isHidden() && !languageServerWidget.isHidden(),
          QStringLiteral("both indicators remain visible when no process remains"));
    check(button->text() == QStringLiteral("No processes") &&
              languageButton->text() == QStringLiteral("Language servers (0)"),
          QStringLiteral("both indicators return to their empty text"));
    check(!progress->isVisible(), QStringLiteral("the busy bar hides when no other process remains"));

    return failures == 0 ? 0 : 1;
}
