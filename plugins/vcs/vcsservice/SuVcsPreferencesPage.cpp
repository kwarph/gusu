// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuVcsPreferencesPage.h"

#include "SuVcsTypes.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

namespace
{
constexpr QLatin1String GitExecutableKey { "gusu/vcs/gitExecutable" };

QString normalizedGitExecutable(const QString& text)
{
    const QString trimmed = text.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("git") : trimmed;
}
} // namespace

SuVcsPreferencesPage::SuVcsPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent },
    mPullMode { new QComboBox { this } },
    mGitExecutable { new QLineEdit { this } }
{
    mPullMode->setObjectName(QStringLiteral("vcsPullMode"));
    mPullMode->addItem(tr("Fast-forward only"), QStringLiteral("ff-only"));
    mPullMode->addItem(tr("Merge"), QStringLiteral("merge"));
    mPullMode->addItem(tr("Rebase"), QStringLiteral("rebase"));
    mPullMode->setToolTip(tr("Fast-forward only refuses a diverged branch; Merge creates a merge commit; "
                             "Rebase replays local commits on top of the upstream and keeps history linear."));
    mGitExecutable->setPlaceholderText(QStringLiteral("git"));

    auto* form = new QFormLayout;
    mPullLabel = new QLabel { tr("Pull:"), this };
    form->addRow(mPullLabel, mPullMode);
    mGitExecutableLabel = new QLabel { tr("Git executable:"), this };
    form->addRow(mGitExecutableLabel, mGitExecutable);

    mScopeHint = new QLabel { tr("This is the workspace default. Vcs > Pull Mode stores the choice "
                                 "for one project, and a project with its own value ignores this one."),
                              this };
    mScopeHint->setObjectName(QStringLiteral("vcsPullModeScopeHint"));
    mScopeHint->setWordWrap(true);

    mHint = new QLabel { tr("Authentication uses the system credential helper or SSH agent; "
                            "the IDE does not store credentials."),
                         this };
    mHint->setWordWrap(true);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(mScopeHint);
    layout->addWidget(mHint);
    layout->addStretch(1);

    connect(mPullMode, &QComboBox::currentIndexChanged, this, [this](int)
    {
        writeSettings();
    });
    connect(mGitExecutable, &QLineEdit::editingFinished, this, [this]()
    {
        writeSettings();
    });

    loadSettings();
}

void SuVcsPreferencesPage::retranslateUi()
{
    mPullLabel->setText(tr("Pull:"));
    mPullMode->setItemText(0, tr("Fast-forward only"));
    mPullMode->setItemText(1, tr("Merge"));
    mPullMode->setItemText(2, tr("Rebase"));
    mPullMode->setToolTip(tr("Fast-forward only refuses a diverged branch; Merge creates a merge commit; "
                             "Rebase replays local commits on top of the upstream and keeps history linear."));
    mGitExecutableLabel->setText(tr("Git executable:"));
    mScopeHint->setText(tr("This is the workspace default. Vcs > Pull Mode stores the choice "
                           "for one project, and a project with its own value ignores this one."));
    mHint->setText(tr("Authentication uses the system credential helper or SSH agent; "
                      "the IDE does not store credentials."));
}

QString SuVcsPreferencesPage::settingsGroup() const
{
    return QStringLiteral("vcs/git");
}

QString SuVcsPreferencesPage::name() const
{
    return tr("Git");
}

bool SuVcsPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(), tr("Pull"), tr("Fast-forward only"), tr("Merge"), tr("Rebase"),
                         tr("Git executable"), tr("credential helper"), tr("SSH agent") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

QComboBox* SuVcsPreferencesPage::pullModeCombo() const
{
    return mPullMode;
}

QLineEdit* SuVcsPreferencesPage::gitExecutableEdit() const
{
    return mGitExecutable;
}

void SuVcsPreferencesPage::restoreDefaults()
{
    {
        const QSignalBlocker blocker { mPullMode };
        mPullMode->setCurrentIndex(0);
    }
    {
        const QSignalBlocker blocker { mGitExecutable };
        mGitExecutable->clear();
    }
    writeSettings();
}

void SuVcsPreferencesPage::loadSettings()
{
    const QSettings settings = QcwSettings::get();
    const QString mode = settings.value(QString(suVcsWorkspacePullModeKey()), QStringLiteral("ff-only")).toString();
    const int index = mPullMode->findData(mode);
    {
        const QSignalBlocker blocker { mPullMode };
        mPullMode->setCurrentIndex(index >= 0 ? index : 0);
    }
    {
        const QSignalBlocker blocker { mGitExecutable };
        mGitExecutable->setText(settings.value(QString { GitExecutableKey }, QStringLiteral("git")).toString());
    }
}

void SuVcsPreferencesPage::writeSettings()
{
    QSettings settings = QcwSettings::get();
    settings.setValue(QString(suVcsWorkspacePullModeKey()), mPullMode->currentData().toString());
    settings.setValue(QString { GitExecutableKey }, normalizedGitExecutable(mGitExecutable->text()));
}

QT_END_NAMESPACE
