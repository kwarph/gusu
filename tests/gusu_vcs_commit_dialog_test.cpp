// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuVcsCommitDialog: repository summary, message validation, the Commit button and shortcuts.

#include "SuVcsCommitDialog.h"

#include <QApplication>
#include <QCoreApplication>
#include <QCheckBox>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextStream>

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
    QCoreApplication::setApplicationName(QStringLiteral("gusu-vcs-commit-dialog-test"));

    SuVcsCommitDialog dialog { QStringLiteral("silicon"), QStringLiteral("/work/silicon"), 3 };
    check(dialog.windowTitle() == QStringLiteral("Commit Changes"), QStringLiteral("the dialog names the action"));
    check(dialog.repositoryRoot() == QStringLiteral("/work/silicon"),
          QStringLiteral("the dialog keeps the repository root"));
    check(dialog.stagedCount() == 3, QStringLiteral("the dialog keeps the staged count"));

    auto* title = dialog.findChild<QLabel*>(QStringLiteral("vcsCommitTitle"));
    auto* summary = dialog.findChild<QLabel*>(QStringLiteral("vcsCommitSummary"));
    check(title != nullptr && title->text().contains(QStringLiteral("silicon")),
          QStringLiteral("the title shows the repository name"));
    check(summary != nullptr && summary->text().contains(QStringLiteral("3 staged files")),
          QStringLiteral("the summary counts the staged files"));
    check(summary != nullptr && summary->toolTip().contains(QStringLiteral("silicon")),
          QStringLiteral("the summary tooltip carries the repository path"));

    auto* commit = dialog.commitButton();
    check(commit != nullptr && commit->text() == QStringLiteral("Commit"),
          QStringLiteral("the dialog has a Commit button"));
    check(commit != nullptr && !commit->isEnabled(), QStringLiteral("an empty message disables Commit"));

    dialog.setMessage(QStringLiteral("   \n\t "));
    check(commit != nullptr && !commit->isEnabled(), QStringLiteral("a whitespace-only message disables Commit"));

    dialog.setMessage(QStringLiteral("Fix the parser\n\nBody line"));
    check(commit != nullptr && commit->isEnabled(), QStringLiteral("a real message enables Commit"));
    check(dialog.message() == QStringLiteral("Fix the parser\n\nBody line"),
          QStringLiteral("the dialog returns the message as typed"));
    if (commit)
    {
        commit->click();
    }
    check(dialog.result() == int(QDialog::Accepted), QStringLiteral("the Commit button accepts the dialog"));

    SuVcsCommitDialog empty { QStringLiteral("silicon"), QStringLiteral("/work/silicon"), 0 };
    auto* emptySummary = empty.findChild<QLabel*>(QStringLiteral("vcsCommitSummary"));
    check(emptySummary != nullptr && emptySummary->text().contains(QStringLiteral("No staged changes")),
          QStringLiteral("the dialog says when nothing is staged"));
    empty.setMessage(QStringLiteral("message"));
    check(empty.commitButton() != nullptr && !empty.commitButton()->isEnabled(),
          QStringLiteral("nothing staged keeps Commit disabled even with a message"));

    // Amend mode: no staged changes are required, the action is labelled Amend, and the
    // optional push checkbox is available.
    SuVcsCommitDialog amend { QStringLiteral("silicon"), QStringLiteral("/work/silicon"), 0, nullptr, true };
    check(amend.windowTitle() == QStringLiteral("Amend Last Commit") && amend.isAmend(),
          QStringLiteral("amend mode titles the dialog Amend Last Commit"));
    check(amend.commitButton() != nullptr && amend.commitButton()->text() == QStringLiteral("Amend"),
          QStringLiteral("amend mode labels the action Amend"));
    auto* amendSummary = amend.findChild<QLabel*>(QStringLiteral("vcsCommitSummary"));
    check(amendSummary != nullptr && amendSummary->text().contains(QStringLiteral("Amends HEAD")),
          QStringLiteral("amend mode explains that HEAD is replaced"));
    amend.setMessage(QStringLiteral("amended message"));
    check(amend.commitButton() != nullptr && amend.commitButton()->isEnabled(),
          QStringLiteral("amend mode allows a message-only amend"));
    check(!amend.pushAfterCommit(), QStringLiteral("push after commit starts off"));
    amend.setPushAfterCommit(true);
    check(amend.pushAfterCommit(), QStringLiteral("the dialog exposes the push choice"));
    check(dialog.pushAfterCommit() == false && dialog.findChild<QCheckBox*>(QStringLiteral("vcsCommitPush")) != nullptr,
          QStringLiteral("the normal dialog also offers push after commit"));

    // Ctrl+Enter accepts without leaving the message editor.
    SuVcsCommitDialog shortcut { QStringLiteral("silicon"), QStringLiteral("/work/silicon"), 1 };
    shortcut.setMessage(QStringLiteral("Shortcut commit"));
    shortcut.show();
    QApplication::setActiveWindow(&shortcut);
    QCoreApplication::processEvents();
    auto* editor = shortcut.findChild<QPlainTextEdit*>(QStringLiteral("vcsCommitMessage"));
    check(editor != nullptr, QStringLiteral("the dialog has a message editor"));
    if (editor)
    {
        QKeyEvent key { QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier };
        QApplication::sendEvent(editor, &key);
    }
    check(shortcut.result() == int(QDialog::Accepted), QStringLiteral("Ctrl+Enter accepts the dialog"));

    SuVcsCommitDialog cancelled { QStringLiteral("silicon"), QStringLiteral("/work/silicon"), 1 };
    cancelled.reject();
    check(cancelled.result() == int(QDialog::Rejected), QStringLiteral("Cancel closes the dialog without committing"));

    QTextStream { failures ? stderr : stdout } << (failures ? "FAILED" : "PASSED") << ": " << failures
                                               << " failure(s)\n";
    return failures == 0 ? 0 : 1;
}
