// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsCommitDialog.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTextCursor>
#include <QPushButton>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuVcsCommitDialog::SuVcsCommitDialog(const QString& repositoryName,
                                     const QString& repositoryRoot,
                                     int stagedCount,
                                     QWidget* parent,
                                     bool amend) :
    QDialog { parent },
    mRepositoryRoot { repositoryRoot },
    mStagedCount { qMax(0, stagedCount) },
    mAmend { amend }
{
    setObjectName(QStringLiteral("vcsCommitDialog"));
    setWindowTitle(amend ? tr("Amend Last Commit") : tr("Commit Changes"));
    setModal(true);
    resize(560, 360);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(8);

    const QString name = repositoryName.isEmpty() ? QFileInfo { repositoryRoot }.fileName() : repositoryName;
    mTitle = new QLabel { this };
    mTitle->setObjectName(QStringLiteral("vcsCommitTitle"));
    mTitle->setTextFormat(Qt::RichText);
    mTitle->setText(tr("<b>%1</b>").arg(name.toHtmlEscaped()));
    layout->addWidget(mTitle);

    mSummary = new QLabel { this };
    mSummary->setObjectName(QStringLiteral("vcsCommitSummary"));
    mSummary->setWordWrap(true);
    mSummary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    const QString files = mStagedCount == 1 ? tr("1 staged file") : tr("%1 staged files").arg(mStagedCount);
    mSummary->setText(QStringLiteral("%1 · %2").arg(files, QDir::toNativeSeparators(repositoryRoot)));
    mSummary->setToolTip(QDir::toNativeSeparators(repositoryRoot));
    layout->addWidget(mSummary);

    mMessage = new QPlainTextEdit { this };
    mMessage->setObjectName(QStringLiteral("vcsCommitMessage"));
    mMessage->setPlaceholderText(tr("Commit message"));
    mMessage->setTabChangesFocus(true);
    mMessage->setAccessibleName(tr("Commit message"));
    layout->addWidget(mMessage, 1);

    mPush = new QCheckBox { tr("Push after commit"), this };
    mPush->setObjectName(QStringLiteral("vcsCommitPush"));
    layout->addWidget(mPush);

    auto* buttons = new QDialogButtonBox { QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this };
    mCommit = buttons->button(QDialogButtonBox::Ok);
    mCommit->setObjectName(QStringLiteral("vcsCommitButton"));
    layout->addWidget(buttons);

    connect(mMessage, &QPlainTextEdit::textChanged, this, [this]()
    {
        updateCommitState();
    });
    
    connect(mCommit, &QPushButton::clicked, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    // The message editor swallows Return, so both Enter spellings get their own shortcut.
    for (const QString& sequence : { QStringLiteral("Ctrl+Return"), QStringLiteral("Ctrl+Enter") })
    {
        auto* shortcut = new QShortcut { QKeySequence { sequence }, this };
        connect(shortcut, &QShortcut::activated, this, [this]()
        {
            if (mCommit->isEnabled())
            {
                accept();
            }
        });
    }

    setAmendMode(mAmend);
    updateCommitState();
    QTimer::singleShot(0, mMessage, [this]()
    {
        mMessage->setFocus();
    });
}

SuVcsCommitDialog::~SuVcsCommitDialog() = default;

QString SuVcsCommitDialog::message() const
{
    return mMessage ? mMessage->toPlainText() : QString {};
}

void SuVcsCommitDialog::setMessage(const QString& message)
{
    if (!mMessage)
    {
        return;
    }
    mMessage->setPlainText(message);
    mMessage->moveCursor(QTextCursor::End);
    updateCommitState();
}

bool SuVcsCommitDialog::isAmend() const
{
    return mAmend;
}

void SuVcsCommitDialog::setAmendMode(bool amend)
{
    mAmend = amend;
    if (mCommit)
    {
        mCommit->setText(amend ? tr("Amend") : tr("Commit"));
    }
    if (mSummary && mStagedCount == 0)
    {
        mSummary->setText(amend ?
                              tr("Amends HEAD. No staged changes: only the message changes.") :
                              tr("No staged changes. Stage files in the Changes panel first."));
    }
    updateCommitState();
}

bool SuVcsCommitDialog::pushAfterCommit() const
{
    return mPush && mPush->isChecked();
}

void SuVcsCommitDialog::setPushAfterCommit(bool push)
{
    if (mPush)
    {
        mPush->setChecked(push);
    }
}

QString SuVcsCommitDialog::repositoryRoot() const
{
    return mRepositoryRoot;
}

int SuVcsCommitDialog::stagedCount() const
{
    return mStagedCount;
}

QPushButton* SuVcsCommitDialog::commitButton() const
{
    return mCommit;
}

void SuVcsCommitDialog::updateCommitState()
{
    const bool hasMessage = mMessage && !mMessage->toPlainText().trimmed().isEmpty();
    if (mCommit)
    {
        mCommit->setEnabled((mStagedCount > 0 || mAmend) && hasMessage);
    }
}

QT_END_NAMESPACE
