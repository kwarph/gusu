// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRunConsole.h"

#include "SuPlainTextViewer.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuRunConsole::SuRunConsole(QWidget* parent) :
    SuConsole { parent }
{
    setAccessibleName(tr("Run output"));
    setAccessibleDescription(tr("Output of one program run."));
}

void SuRunConsole::postSetupUi()
{
    mSeparator = new QFrame { this };
    mSeparator->setObjectName(QStringLiteral("runConsoleInputSeparator"));
    mSeparator->setFrameShape(QFrame::HLine);
    mSeparator->setFrameShadow(QFrame::Sunken);

    mInputRow = new QWidget { this };
    mInputRow->setObjectName(QStringLiteral("runConsoleInputRow"));
    auto* rowLayout = new QHBoxLayout { mInputRow };
    rowLayout->setContentsMargins(6, 0, 0, 0);
    rowLayout->setSpacing(6);

    auto* prompt = new QLabel { QStringLiteral(">"), mInputRow };
    prompt->setObjectName(QStringLiteral("runConsoleInputPrompt"));
    mInput = new QLineEdit { mInputRow };
    mInput->setObjectName(QStringLiteral("runConsoleInput"));
    mInput->setAccessibleName(tr("Program input"));
    mInput->setPlaceholderText(tr("Type input and press Enter"));
    mInput->setFont(viewer() ? viewer()->font() : font());
    mInput->setFrame(false);
    mInput->setClearButtonEnabled(true);
    mInput->setTextMargins(2, 2, 2, 2);
    rowLayout->addWidget(prompt);
    rowLayout->addWidget(mInput, 1);

    auto* layout = qobject_cast<QVBoxLayout*>(this->layout());
    if (layout)
    {
        layout->addWidget(mSeparator);
        layout->addWidget(mInputRow);
    }

    mSeparator->hide();
    mInputRow->hide();
    connect(mInput, &QLineEdit::returnPressed, this, &SuRunConsole::submitInput);
}

void SuRunConsole::setInputEnabled(bool enabled)
{
    if (!mInputRow || !mInput)
    {
        return;
    }

    if (enabled && viewer())
    {
        mInput->setFont(viewer()->font());
    }

    mSeparator->setVisible(enabled);
    mInputRow->setVisible(enabled);
    mInput->setEnabled(enabled);

    if (!enabled)
    {
        mInput->clear();
    }
    else
    {
        // Let the host reveal the page and tab before taking focus; if it is still hidden the
        // delayed focusInput() check leaves the editor focus alone.
        QTimer::singleShot(0, this, &SuRunConsole::focusInput);
    }
}

bool SuRunConsole::isInputEnabled() const
{
    return mInputRow && mInputRow->isVisible();
}

void SuRunConsole::showEvent(QShowEvent* event)
{
    SuConsole::showEvent(event);
    if (isInputEnabled())
    {
        QTimer::singleShot(0, this, &SuRunConsole::focusInput);
    }
}

void SuRunConsole::focusInput()
{
    if (!mInput || !mInput->isEnabled() || !isVisible())
    {
        return;
    }
    mInput->setFocus(Qt::OtherFocusReason);
}

void SuRunConsole::submitInput()
{
    if (!mInput)
    {
        return;
    }

    const QString text = mInput->text();
    // stdin is a pipe, not a terminal, so the child does not echo the line. Show the local
    // echo here; the program's own prompt/output follows it.
    append(QStringLiteral("%1\n").arg(text));
    mInput->clear();
    emit inputSubmitted(text);
}

QT_END_NAMESPACE
