// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuClangdPreferencesPage.h"

#include "SuClangdSettings.h"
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
SuBuildToolSpec clangdSpec()
{
    SuBuildToolSpec spec;
    spec.id = QStringLiteral("clangd");
    spec.label = SuClangdPreferencesPage::tr("clangd executable:");
    spec.executableNames = { QStringLiteral("clangd") };
    spec.environmentVariable = QStringLiteral("CLANGD");
    spec.required = true;
    return spec;
}
} // namespace

SuClangdPreferencesPage::SuClangdPreferencesPage(QWidget* parent) :
    QcwPreferencesPage { parent }
{
    // Same shape as the build-system tool rows: the path and buttons share one line and the
    // detection result gets its own line, so a long version string cannot squeeze the edit.
    auto* executableGroup = new QGroupBox { tr("clangd executable"), this };
    auto* groupLayout = new QVBoxLayout { executableGroup };
    groupLayout->setContentsMargins(9, 6, 9, 6);
    groupLayout->setSpacing(4);

    auto* executableLayout = new QHBoxLayout;
    executableLayout->setContentsMargins(0, 0, 0, 0);
    executableLayout->setSpacing(4);
    mExecutable = new QLineEdit { executableGroup };
    mExecutable->setObjectName(QStringLiteral("clangdExecutable"));
    mExecutable->setPlaceholderText(tr("Use PATH"));
    executableLayout->addWidget(mExecutable, 1);

    auto* browse = new QPushButton { tr("Browse..."), executableGroup };
    executableLayout->addWidget(browse);
    auto* detect = new QPushButton { tr("Detect"), executableGroup };
    executableLayout->addWidget(detect);

    mExecutableStatus = new QLabel { executableGroup };
    mExecutableStatus->setObjectName(QStringLiteral("clangdExecutableStatus"));
    mExecutableStatus->setWordWrap(true);
    mExecutableStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);

    groupLayout->addLayout(executableLayout);
    groupLayout->addWidget(mExecutableStatus);

    mExtraArguments = new QLineEdit { this };
    mExtraArguments->setObjectName(QStringLiteral("clangdExtraArguments"));
    mExtraArguments->setToolTip(tr("Space-separated arguments appended to the clangd command."));

    mFallbackStyle = new QComboBox { this };
    mFallbackStyle->setObjectName(QStringLiteral("clangdFallbackStyle"));
    mFallbackStyle->addItems(SuClangdSettings::fallbackStyles());
    mFallbackStyle->setToolTip(tr("clang-format style used when the file and its parent directories "
                                  "have no .clang-format. A project .clang-format always wins."));

    mBackgroundIndex = new QCheckBox { tr("Build a background index"), this };
    mBackgroundIndex->setObjectName(QStringLiteral("clangdBackgroundIndex"));
    mBackgroundIndex->setToolTip(tr("Required for cross-file references; disable it for very large trees."));

    auto* form = new QFormLayout;
    form->addRow(executableGroup);
    form->addRow(tr("Extra arguments:"), mExtraArguments);
    form->addRow(tr("Formatting fallback:"), mFallbackStyle);
    form->addRow(QString {}, mBackgroundIndex);

    auto* note = new QLabel { tr("Formatting uses the project's .clang-format when one is found; the "
                                 "fallback style applies otherwise. Changes apply to new clangd "
                                 "sessions; restart the language server to apply them to an "
                                 "already-running session."),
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
    connect(mFallbackStyle, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        writeSettings();
    });
    connect(mBackgroundIndex, &QCheckBox::toggled, this, [this](bool)
    {
        writeSettings();
    });
    connect(browse, &QPushButton::clicked, this, [this]()
    {
        const QString chosen = QFileDialog::getOpenFileName(this, tr("Select clangd"), mExecutable->text());
        if (!chosen.isEmpty())
        {
            mExecutable->setText(chosen);
        }
    });
    connect(detect, &QPushButton::clicked, this, [this]()
    {
        const SuBuildToolSpec spec = clangdSpec();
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

QString SuClangdPreferencesPage::settingsGroup() const
{
    return QStringLiteral("lsp/cpp/clangd");
}

QString SuClangdPreferencesPage::name() const
{
    return tr("clangd");
}

bool SuClangdPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(),
                         tr("C/C++ language server"),
                         tr("clangd executable"),
                         tr("Extra arguments"),
                         tr("formatting fallback"),
                         tr("clang-format style"),
                         tr("background index") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuClangdPreferencesPage::loadSettings()
{
    const SuClangdSettings settings = SuClangdSettings::load();
    const QSignalBlocker executableBlocker { mExecutable };
    const QSignalBlocker argumentsBlocker { mExtraArguments };
    const QSignalBlocker styleBlocker { mFallbackStyle };
    const QSignalBlocker backgroundBlocker { mBackgroundIndex };
    mExecutable->setText(settings.executable);
    mExecutableStatus->setText(settings.executable.isEmpty() ? tr("Use PATH") : tr("Configured"));
    mExtraArguments->setText(settings.extraArguments.join(QLatin1Char(' ')));
    mFallbackStyle->setCurrentText(settings.fallbackStyle);
    mBackgroundIndex->setChecked(settings.backgroundIndex);
}

void SuClangdPreferencesPage::writeSettings()
{
    QSettings store = QcwSettings::get();
    store.setValue(SuClangdSettings::ExecutableKey, mExecutable->text().trimmed());
    store.setValue(SuClangdSettings::ExtraArgumentsKey, QProcess::splitCommand(mExtraArguments->text()));
    store.setValue(SuClangdSettings::FallbackStyleKey, mFallbackStyle->currentText());
    store.setValue(SuClangdSettings::BackgroundIndexKey, mBackgroundIndex->isChecked());
}

void SuClangdPreferencesPage::restoreDefaults()
{
    QSettings store = QcwSettings::get();
    store.remove(SuClangdSettings::ExecutableKey);
    store.remove(SuClangdSettings::ExtraArgumentsKey);
    store.remove(SuClangdSettings::FallbackStyleKey);
    store.remove(SuClangdSettings::BackgroundIndexKey);
    loadSettings();
}

QT_END_NAMESPACE
