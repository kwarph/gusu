// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectEncodingPreferencesPage.h"

#include "SuEditorSettings.h"
#include "SuTextEncoding.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuProjectEncodingPreferencesPage::SuProjectEncodingPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent }
{
    mEncoding = new QComboBox { this };
    mEncoding->setObjectName(QStringLiteral("projectEncoding"));
    mEncodingLabel = new QLabel { tr("Project encoding:"), this };

    auto* form = new QFormLayout;
    form->addRow(mEncodingLabel, mEncoding);

    mNote = new QLabel { tr("The project encoding is the fallback for files without a BOM that are "
                            "not valid UTF-8. A document can be reopened with another encoding from "
                            "its editor."),
                         this };
    mNote->setObjectName(QStringLiteral("projectEncodingNote"));
    mNote->setWordWrap(true);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(mNote);
    layout->addStretch(1);

    connect(mEncoding, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        writeSettings();
    });

    populateEncodingCombo();
    loadSettings();
}

QString SuProjectEncodingPreferencesPage::settingsGroup() const
{
    return QStringLiteral("editor/encoding");
}

QString SuProjectEncodingPreferencesPage::name() const
{
    return tr("File Encodings");
}

bool SuProjectEncodingPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(), tr("encoding"), tr("text encoding"), tr("UTF-8"), tr("file encoding") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuProjectEncodingPreferencesPage::retranslateUi()
{
    mEncodingLabel->setText(tr("Project encoding:"));
    mNote->setText(tr("The project encoding is the fallback for files without a BOM that are "
                      "not valid UTF-8. A document can be reopened with another encoding from "
                      "its editor."));
    populateEncodingCombo();
}

void SuProjectEncodingPreferencesPage::loadSettings()
{
    const QSettings store = settings();
    const QString stored = store.value(SuEditorSettings::ProjectEncodingKey).toString();
    const QSignalBlocker blocker { mEncoding };
    const int index = mEncoding->findData(stored);
    mEncoding->setCurrentIndex(index < 0 ? 0 : index);
}

void SuProjectEncodingPreferencesPage::writeSettings()
{
    QSettings store = settings();
    const QString encoding = mEncoding->currentData().toString();
    if (encoding.isEmpty())
    {
        store.remove(SuEditorSettings::ProjectEncodingKey);
    }
    else
    {
        store.setValue(SuEditorSettings::ProjectEncodingKey, encoding);
    }
}

void SuProjectEncodingPreferencesPage::restoreDefaults()
{
    QSettings store = settings();
    store.remove(SuEditorSettings::ProjectEncodingKey);
    loadSettings();
}

void SuProjectEncodingPreferencesPage::populateEncodingCombo()
{
    const QString current = mEncoding->currentData().toString();
    const QSignalBlocker blocker { mEncoding };
    mEncoding->clear();
    mEncoding->addItem(tr("Inherit workspace default (%1)")
                           .arg(SuTextEncoding::displayName(SuTextEncoding::workspaceDefaultEncoding())),
                       QString {});
    for (const QString& encoding : SuTextEncoding::availableEncodings())
    {
        mEncoding->addItem(SuTextEncoding::displayName(encoding), encoding);
    }
    const int index = mEncoding->findData(current);
    if (index >= 0)
    {
        mEncoding->setCurrentIndex(index);
    }
}

QT_END_NAMESPACE
