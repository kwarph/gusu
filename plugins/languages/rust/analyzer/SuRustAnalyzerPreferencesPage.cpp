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
    SuPreferencesPage { parent }
{
    mExecutableGroup = new QGroupBox { tr("rust-analyzer executable"), this };
    auto* groupLayout = new QVBoxLayout { mExecutableGroup };
    groupLayout->setContentsMargins(9, 6, 9, 6);
    groupLayout->setSpacing(4);

    auto* executableLayout = new QHBoxLayout;
    executableLayout->setContentsMargins(0, 0, 0, 0);
    executableLayout->setSpacing(4);
    mExecutable = new QLineEdit { mExecutableGroup };
    mExecutable->setObjectName(QStringLiteral("rustAnalyzerExecutable"));
    mExecutable->setPlaceholderText(tr("Use PATH"));
    executableLayout->addWidget(mExecutable, 1);

    mBrowseButton = new QPushButton { tr("Browse..."), mExecutableGroup };
    executableLayout->addWidget(mBrowseButton);
    mDetectButton = new QPushButton { tr("Detect"), mExecutableGroup };
    executableLayout->addWidget(mDetectButton);

    mExecutableStatus = new QLabel { mExecutableGroup };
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
    mCommandLabel = new QLabel { tr("Command:"), this };
    commandLayout->addWidget(mCommandLabel);
    commandLayout->addWidget(mCheckCommand);
    commandLayout->addStretch(1);

    auto* form = new QFormLayout;
    form->addRow(mExecutableGroup);
    mExtraArgumentsLabel = new QLabel { tr("Extra arguments:"), this };
    form->addRow(mExtraArgumentsLabel, mExtraArguments);
    form->addRow(QString {}, commandLayout);

    mNote = new QLabel { tr("rust-analyzer uses the project's selected Cargo toolchain "
                            "(RUSTUP_TOOLCHAIN) when it can resolve one. Changes apply to new "
                            "sessions; restart the language server to apply them to a running "
                            "session."),
                         this };
    mNote->setWordWrap(true);
    QFont noteFont = mNote->font();
    noteFont.setItalic(true);
    mNote->setFont(noteFont);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(mNote);
    layout->addStretch(1);

    connect(mExecutable, &QLineEdit::textChanged, this, [this](const QString&)
    {
        mExecutableStatusKind = ExecutableStatus::Auto;
        updateExecutableStatus();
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
    connect(mBrowseButton, &QPushButton::clicked, this, [this]()
    {
        const QString chosen = QFileDialog::getOpenFileName(this, tr("Select rust-analyzer"), mExecutable->text());
        if (!chosen.isEmpty())
        {
            mExecutable->setText(chosen);
        }
    });
    connect(mDetectButton, &QPushButton::clicked, this, [this]()
    {
        const SuBuildToolSpec spec = rustAnalyzerSpec();
        const QList<SuToolCandidate> candidates = SuToolDiscovery::discover(spec);
        if (candidates.isEmpty())
        {
            mExecutableStatusKind = ExecutableStatus::NotFound;
            mStatusExecutableText = mExecutable->text();
            updateExecutableStatus();
            return;
        }
        const SuToolCandidate candidate = SuToolDiscovery::probe(candidates.first().path, spec);
        mExecutable->setText(candidate.path);
        mDetectedVersion = candidate.version;
        mDetectedPath = candidate.path;
        mExecutableStatusKind = ExecutableStatus::Detected;
        updateExecutableStatus();
    });

    loadSettings();
}

void SuRustAnalyzerPreferencesPage::updateExecutableStatus()
{
    if (mExecutableStatusKind == ExecutableStatus::NotFound
        && mExecutable->text() == mStatusExecutableText)
    {
        mExecutableStatus->setText(tr("Not found on PATH"));
        return;
    }
    if (mExecutableStatusKind == ExecutableStatus::Detected && mExecutable->text() == mDetectedPath)
    {
        mExecutableStatus->setText(mDetectedVersion.isEmpty() ?
                                       tr("Detected: %1").arg(mDetectedPath) :
                                       tr("Detected: %1 — %2").arg(mDetectedVersion, mDetectedPath));
        return;
    }
    mExecutableStatus->setText(mExecutable->text().isEmpty() ? tr("Use PATH") : tr("Configured"));
}

void SuRustAnalyzerPreferencesPage::retranslateUi()
{
    mExecutableGroup->setTitle(tr("rust-analyzer executable"));
    mExecutable->setPlaceholderText(tr("Use PATH"));
    mBrowseButton->setText(tr("Browse..."));
    mDetectButton->setText(tr("Detect"));
    updateExecutableStatus();
    mExtraArguments->setToolTip(tr("Space-separated arguments appended to the rust-analyzer command."));
    mExtraArgumentsLabel->setText(tr("Extra arguments:"));
    mCheckOnSave->setText(tr("Run cargo check on save"));
    mCheckOnSave->setToolTip(tr("Reports workspace-wide diagnostics for files that are not open. "
                                "It runs cargo concurrently with Build, so the two can wait on the "
                                "same target directory."));
    mCommandLabel->setText(tr("Command:"));
    mNote->setText(tr("rust-analyzer uses the project's selected Cargo toolchain "
                      "(RUSTUP_TOOLCHAIN) when it can resolve one. Changes apply to new "
                      "sessions; restart the language server to apply them to a running "
                      "session."));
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
