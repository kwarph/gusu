// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuGlobalPreferencesPage.h"

#include "SuBuildSettings.h"
#include "SuTextEncoding.h"
#include "SuWorkspaceSettings.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFont>
#include <QFormLayout>
#include <QLabel>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
constexpr QLatin1String AutosaveEnabledKey { "gusu/editor/autosave/enabled" };
constexpr QLatin1String AutosaveIntervalKey { "gusu/editor/autosave/intervalSeconds" };
constexpr int DefaultAutosaveIntervalSeconds = 60;
} // namespace

SuGlobalPreferencesPage::SuGlobalPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent },
    mAskAtStartup { new QCheckBox { tr("Ask me to choose a workspace at startup"), this } },
    mSaveBeforeBuild { new QCheckBox { tr("Save unsaved files before building"), this } },
    mBuildBeforeRun { new QCheckBox { tr("Build before running or debugging"), this } },
    mAutosaveEnabled { new QCheckBox { tr("Enable autosave"), this } },
    mAutosaveInterval { new QSpinBox { this } }
{
    mAskAtStartup->setObjectName(QStringLiteral("globalAskAtStartup"));
    mSaveBeforeBuild->setObjectName(QStringLiteral("globalSaveBeforeBuild"));
    mBuildBeforeRun->setObjectName(QStringLiteral("globalBuildBeforeRun"));
    mAutosaveEnabled->setObjectName(QStringLiteral("globalAutosaveEnabled"));
    mAutosaveInterval->setObjectName(QStringLiteral("globalAutosaveInterval"));
    mAutosaveInterval->setRange(5, 3600);
    mAutosaveInterval->setSuffix(tr(" s"));

    mToolEncoding = new QComboBox { this };
    mToolEncoding->setObjectName(QStringLiteral("globalToolEncoding"));
    mToolEncoding->setToolTip(
        tr("Decodes build, run and toolchain output. System Default follows the current locale."));

    auto* form = new QFormLayout;
    form->addRow(QString {}, mAskAtStartup);
    form->addRow(QString {}, mSaveBeforeBuild);
    form->addRow(QString {}, mBuildBeforeRun);
    form->addRow(QString {}, mAutosaveEnabled);
    mAutosaveIntervalLabel = new QLabel { tr("Autosave interval:"), this };
    form->addRow(mAutosaveIntervalLabel, mAutosaveInterval);
    mToolEncodingLabel = new QLabel { tr("Tool output encoding:"), this };
    form->addRow(mToolEncodingLabel, mToolEncoding);

    mNote = new QLabel { tr("Autosave settings are stored, but automatic saving is not active; "
                            "files are not saved automatically."),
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

    connect(mAskAtStartup, &QCheckBox::toggled, this, [this](bool checked)
    {
        SuWorkspaceSettings::setAskAtStartup(checked);
    });
    connect(mSaveBeforeBuild, &QCheckBox::toggled, this, [this](bool)
    {
        writeSettings();
    });
    connect(mBuildBeforeRun, &QCheckBox::toggled, this, [this](bool)
    {
        writeSettings();
    });
    connect(mAutosaveEnabled, &QCheckBox::toggled, this, [this](bool checked)
    {
        mAutosaveInterval->setEnabled(checked);
        writeSettings();
    });
    connect(mAutosaveInterval, &QSpinBox::valueChanged, this, [this](int)
    {
        writeSettings();
    });
    connect(mToolEncoding, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        writeSettings();
    });

    populateToolEncodingCombo();
    loadSettings();
}

void SuGlobalPreferencesPage::retranslateUi()
{
    mAskAtStartup->setText(tr("Ask me to choose a workspace at startup"));
    mSaveBeforeBuild->setText(tr("Save unsaved files before building"));
    mBuildBeforeRun->setText(tr("Build before running or debugging"));
    mAutosaveEnabled->setText(tr("Enable autosave"));
    mAutosaveInterval->setSuffix(tr(" s"));
    mAutosaveIntervalLabel->setText(tr("Autosave interval:"));
    mToolEncodingLabel->setText(tr("Tool output encoding:"));
    mToolEncoding->setToolTip(
        tr("Decodes build, run and toolchain output. System Default follows the current locale."));
    populateToolEncodingCombo();
    mNote->setText(tr("Autosave settings are stored, but automatic saving is not active; "
                      "files are not saved automatically."));
}

QString SuGlobalPreferencesPage::settingsGroup() const
{
    return QStringLiteral("global");
}

QString SuGlobalPreferencesPage::name() const
{
    return tr("Global");
}

bool SuGlobalPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(),
                         mAskAtStartup->text(),
                         mSaveBeforeBuild->text(),
                         mBuildBeforeRun->text(),
                         mAutosaveEnabled->text(),
                         tr("Autosave interval"),
                         tr("Tool output encoding"),
                         tr("workspace startup"),
                         tr("autosave") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuGlobalPreferencesPage::loadSettings()
{
    const QSignalBlocker askBlocker { mAskAtStartup };
    const QSignalBlocker saveBlocker { mSaveBeforeBuild };
    const QSignalBlocker runBlocker { mBuildBeforeRun };
    const QSignalBlocker autosaveBlocker { mAutosaveEnabled };
    const QSignalBlocker intervalBlocker { mAutosaveInterval };
    const QSignalBlocker toolEncodingBlocker { mToolEncoding };

    mAskAtStartup->setChecked(SuWorkspaceSettings::askAtStartup());

    const QSettings store = settings();
    mSaveBeforeBuild->setChecked(
        store.value(SuBuildSettings::SaveBeforeBuildKey, SuBuildSettings::defaultSaveBeforeBuild()).toBool());
    mBuildBeforeRun->setChecked(
        store.value(SuBuildSettings::BuildBeforeRunKey, SuBuildSettings::defaultBuildBeforeRun()).toBool());
    mAutosaveEnabled->setChecked(store.value(AutosaveEnabledKey, false).toBool());
    mAutosaveInterval->setValue(store.value(AutosaveIntervalKey, DefaultAutosaveIntervalSeconds).toInt());
    const QString toolEncoding = SuTextEncoding::canonicalName(store.value(SuTextEncoding::ToolEncodingKey).toString());
    mToolEncoding->setCurrentIndex(
        qMax(0, mToolEncoding->findData(toolEncoding.isEmpty() ? QStringLiteral("System") : toolEncoding)));
    mAutosaveInterval->setEnabled(mAutosaveEnabled->isChecked());
}

void SuGlobalPreferencesPage::writeSettings()
{
    QSettings store = settings();
    store.setValue(SuBuildSettings::SaveBeforeBuildKey, mSaveBeforeBuild->isChecked());
    store.setValue(SuBuildSettings::BuildBeforeRunKey, mBuildBeforeRun->isChecked());
    store.setValue(AutosaveEnabledKey, mAutosaveEnabled->isChecked());
    store.setValue(AutosaveIntervalKey, mAutosaveInterval->value());
    store.setValue(SuTextEncoding::ToolEncodingKey, mToolEncoding->currentData().toString());
}

void SuGlobalPreferencesPage::restoreDefaults()
{
    const QSignalBlocker askBlocker { mAskAtStartup };
    const QSignalBlocker saveBlocker { mSaveBeforeBuild };
    const QSignalBlocker runBlocker { mBuildBeforeRun };
    const QSignalBlocker autosaveBlocker { mAutosaveEnabled };
    const QSignalBlocker intervalBlocker { mAutosaveInterval };
    const QSignalBlocker toolEncodingBlocker { mToolEncoding };

    mAskAtStartup->setChecked(false);
    mSaveBeforeBuild->setChecked(SuBuildSettings::defaultSaveBeforeBuild());
    mBuildBeforeRun->setChecked(SuBuildSettings::defaultBuildBeforeRun());
    mAutosaveEnabled->setChecked(false);
    mAutosaveInterval->setValue(DefaultAutosaveIntervalSeconds);
    mToolEncoding->setCurrentIndex(qMax(0, mToolEncoding->findData(QStringLiteral("System"))));

    SuWorkspaceSettings::setAskAtStartup(false);
    writeSettings();
}

void SuGlobalPreferencesPage::populateToolEncodingCombo()
{
    const QString current = mToolEncoding->currentData().toString();
    const QSignalBlocker blocker { mToolEncoding };
    mToolEncoding->clear();
    for (const QString& encoding : SuTextEncoding::availableEncodings())
    {
        mToolEncoding->addItem(SuTextEncoding::displayName(encoding), encoding);
    }
    const int index = mToolEncoding->findData(current);
    if (index >= 0)
    {
        mToolEncoding->setCurrentIndex(index);
    }
}

QT_END_NAMESPACE
