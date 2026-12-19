// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustAnalyzerPreferencesPage.h"

#include "SuRustAnalyzerSettings.h"
#include "SuToolDiscovery.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSettings>
#include <QVBoxLayout>
#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

namespace
{
SuBuildToolSpec rustAnalyzerSpec()
{
    SuBuildToolSpec spec;
    spec.id = QStringLiteral("rust-analyzer");
    spec.label = SuRustAnalyzerPreferencesPage::tr("rust-analyzer executable:");
    spec.executableNames = { QStringLiteral("rust-analyzer") };
    spec.environmentVariable = QStringLiteral("RUST_ANALYZER");
    spec.required = true;
    return spec;
}
} // namespace

SuRustAnalyzerPreferencesPage::SuRustAnalyzerPreferencesPage(QWidget* parent) :
    QcwPreferencesPage { parent }
{
    auto* executableGroup = new QGroupBox { tr("rust-analyzer executable"), this };
    auto* groupLayout = new QVBoxLayout { executableGroup };
    groupLayout->setContentsMargins(9, 6, 9, 6);
    groupLayout->setSpacing(4);

    auto* executableLayout = new QHBoxLayout;
    executableLayout->setContentsMargins(0, 0, 0, 0);
    executableLayout->setSpacing(4);
    mExecutable = new QLineEdit { executableGroup };
    mExecutable->setObjectName(QStringLiteral("rustAnalyzerExecutable"));
    mExecutable->setPlaceholderText(tr("Use PATH"));
    executableLayout->addWidget(mExecutable, 1);

    auto* browse = new QPushButton { tr("Browse..."), executableGroup };
    executableLayout->addWidget(browse);
    auto* detect = new QPushButton { tr("Detect"), executableGroup };
    executableLayout->addWidget(detect);

    mExecutableStatus = new QLabel { executableGroup };
    mExecutableStatus->setObjectName(QStringLiteral("rustAnalyzerExecutableStatus"));
    mExecutableStatus->setWordWrap(true);
    mExecutableStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);

    groupLayout->addLayout(executableLayout);
    groupLayout->addWidget(mExecutableStatus);

    mExtraArguments = new QLineEdit { this };
    mExtraArguments->setObjectName(QStringLiteral("rustAnalyzerExtraArguments"));
    mExtraArguments->setToolTip(tr("Space-separated arguments appended to the rust-analyzer command."));

    mCheckOnSave = new QCheckBox { tr("Run cargo check on save"), this };
    mCheckOnSave->setObjectName(QStringLiteral("rustAnalyzerCheckOnSave"));
    mCheckOnSave->setToolTip(tr("Reports workspace-wide diagnostics for files that are not open. "
                                "It runs cargo concurrently with Build, so the two can wait on the "
                                "same target directory."));

    mCheckCommand = new QComboBox { this };
    mCheckCommand->setObjectName(QStringLiteral("rustAnalyzerCheckCommand"));
    mCheckCommand->addItem(QStringLiteral("check"));
    mCheckCommand->addItem(QStringLiteral("clippy"));
    mCheckCommand->setEnabled(false);

    auto* commandLayout = new QHBoxLayout;
    commandLayout->setContentsMargins(0, 0, 0, 0);
    commandLayout->addWidget(mCheckOnSave);
    commandLayout->addWidget(new QLabel { tr("Command:"), this });
    commandLayout->addWidget(mCheckCommand);
    commandLayout->addStretch(1);

    auto* form = new QFormLayout;
    form->addRow(executableGroup);
    form->addRow(tr("Extra arguments:"), mExtraArguments);
    form->addRow(QString {}, commandLayout);

    auto* note = new QLabel { tr("rust-analyzer uses the project's selected Cargo toolchain "
                                 "(RUSTUP_TOOLCHAIN) when it can resolve one. Changes apply to new "
                                 "sessions; restart the language server to apply them to a running "
                                 "session."),
                              this };
    note->setWordWrap(true);
    QFont noteFont = note->font();
    noteFont.setItalic(true);
    note->setFont(noteFont);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(note);
    layout->addStretch(1);

    connect(mExecutable, &QLineEdit::textChanged, this, [this](const QString&)
    {
        mExecutableStatus->setText(mExecutable->text().isEmpty() ? tr("Use PATH") : tr("Configured"));
        writeSettings();
    });
    connect(mExtraArguments, &QLineEdit::textChanged, this, [this](const QString&)
    {
        writeSettings();
    });
    connect(mCheckOnSave, &QCheckBox::toggled, this, [this](bool checked)
    {
        mCheckCommand->setEnabled(checked);
        writeSettings();
    });
    connect(mCheckCommand, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        writeSettings();
    });
    connect(browse, &QPushButton::clicked, this, [this]()
    {
        const QString chosen = QFileDialog::getOpenFileName(this, tr("Select rust-analyzer"), mExecutable->text());
        if (!chosen.isEmpty())
        {
            mExecutable->setText(chosen);
        }
    });
    connect(detect, &QPushButton::clicked, this, [this]()
    {
        const SuBuildToolSpec spec = rustAnalyzerSpec();
        const QList<SuToolCandidate> candidates = SuToolDiscovery::discover(spec);
        if (candidates.isEmpty())
        {
            mExecutableStatus->setText(tr("Not found on PATH"));
            return;
        }
        const SuToolCandidate candidate = SuToolDiscovery::probe(candidates.first().path, spec);
        mExecutable->setText(candidate.path);
        mExecutableStatus->setText(candidate.version.isEmpty() ?
                                       tr("Detected: %1").arg(candidate.path) :
                                       tr("Detected: %1 — %2").arg(candidate.version, candidate.path));
    });

    loadSettings();
}

QString SuRustAnalyzerPreferencesPage::settingsGroup() const
{
    return QStringLiteral("lsp/rust/rust-analyzer");
}

QString SuRustAnalyzerPreferencesPage::name() const
{
    return tr("rust-analyzer");
}

bool SuRustAnalyzerPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(), tr("Rust language server"), tr("rust-analyzer executable"), tr("Extra arguments"),
                         tr("cargo check") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuRustAnalyzerPreferencesPage::loadSettings()
{
    const SuRustAnalyzerSettings settings = SuRustAnalyzerSettings::load();
    const QSignalBlocker executableBlocker { mExecutable };
    const QSignalBlocker argumentsBlocker { mExtraArguments };
    const QSignalBlocker checkBlocker { mCheckOnSave };
    const QSignalBlocker commandBlocker { mCheckCommand };
    mExecutable->setText(settings.executable);
    mExecutableStatus->setText(settings.executable.isEmpty() ? tr("Use PATH") : tr("Configured"));
    mExtraArguments->setText(settings.extraArguments.join(QLatin1Char(' ')));
    mCheckOnSave->setChecked(settings.checkOnSave);
    mCheckCommand->setCurrentText(settings.checkCommand);
    mCheckCommand->setEnabled(settings.checkOnSave);
}

void SuRustAnalyzerPreferencesPage::writeSettings()
{
    QSettings store = QcwSettings::get();
    store.setValue(SuRustAnalyzerSettings::ExecutableKey, mExecutable->text().trimmed());
    store.setValue(SuRustAnalyzerSettings::ExtraArgumentsKey, QProcess::splitCommand(mExtraArguments->text()));
    store.setValue(SuRustAnalyzerSettings::CheckOnSaveKey, mCheckOnSave->isChecked());
    store.setValue(SuRustAnalyzerSettings::CheckCommandKey, mCheckCommand->currentText());
}

void SuRustAnalyzerPreferencesPage::restoreDefaults()
{
    QSettings store = QcwSettings::get();
    store.remove(SuRustAnalyzerSettings::ExecutableKey);
    store.remove(SuRustAnalyzerSettings::ExtraArgumentsKey);
    store.remove(SuRustAnalyzerSettings::CheckOnSaveKey);
    store.remove(SuRustAnalyzerSettings::CheckCommandKey);
    loadSettings();
}

QT_END_NAMESPACE
