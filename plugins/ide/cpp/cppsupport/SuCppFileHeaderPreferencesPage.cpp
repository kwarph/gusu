// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppFileHeaderPreferencesPage.h"

#include "SuFileHeader.h"

#include <QCheckBox>
#include <QFont>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuCppFileHeaderPreferencesPage::SuCppFileHeaderPreferencesPage(QWidget* parent) :
    QcwPreferencesPage { parent }
{
    mEnabled = new QCheckBox { tr("Insert a header into newly created C/C++ files"), this };
    mEnabled->setObjectName(QStringLiteral("insertHeaderEnabled"));

    mTemplate = new QPlainTextEdit { this };
    mTemplate->setObjectName(QStringLiteral("insertHeaderTemplate"));
    mTemplate->setTabChangesFocus(true);
    mTemplate->setMinimumHeight(120);

    auto* templateLabel = new QLabel { tr("Header template:"), this };
    mPlaceholders = new QLabel { this };
    mPlaceholders->setWordWrap(true);
    mPlaceholders->setText(
        tr("Placeholders: %1")
            .arg(QStringList { "${year}", "${user}", "${project}", "${name}", "${filename}" }.join(QLatin1Char(' '))));
    QFont placeholderFont = mPlaceholders->font();
    placeholderFont.setItalic(true);
    placeholderFont.setPointSizeF(qMax(6.0, placeholderFont.pointSizeF() - 1.0));
    mPlaceholders->setFont(placeholderFont);

    auto* note = new QLabel { tr("Applied by File > New (C/C++ files). An empty template uses the built-in "
                                 "copyright line."),
                              this };
    note->setWordWrap(true);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addWidget(mEnabled);
    layout->addWidget(templateLabel);
    layout->addWidget(mTemplate, 1);
    layout->addWidget(mPlaceholders);
    layout->addWidget(note);

    connect(mEnabled, &QCheckBox::toggled, this, [this](bool checked)
    {
        mTemplate->setEnabled(checked);
        writeSettings();
    });
    connect(mTemplate, &QPlainTextEdit::textChanged, this, [this]()
    {
        writeSettings();
    });

    loadSettings();
}

QString SuCppFileHeaderPreferencesPage::settingsGroup() const
{
    return QStringLiteral("cpp/file-header");
}

QString SuCppFileHeaderPreferencesPage::name() const
{
    return tr("File Header");
}

bool SuCppFileHeaderPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(), tr("license"), tr("copyright"), tr("header template"), mPlaceholders->text() }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuCppFileHeaderPreferencesPage::loadSettings()
{
    const QSignalBlocker enabledBlocker { mEnabled };
    const QSignalBlocker templateBlocker { mTemplate };
    mEnabled->setChecked(SuFileHeader::enabled());
    mTemplate->setPlainText(SuFileHeader::templateText());
    mTemplate->setEnabled(mEnabled->isChecked());
}

void SuCppFileHeaderPreferencesPage::writeSettings()
{
    QSettings store = settings();
    store.setValue(SuFileHeader::EnabledKey, mEnabled->isChecked());
    const QString text = mTemplate->toPlainText();
    if (text.isEmpty())
    {
        store.remove(SuFileHeader::TemplateKey);
    }
    else
    {
        store.setValue(SuFileHeader::TemplateKey, text);
    }
}

void SuCppFileHeaderPreferencesPage::restoreDefaults()
{
    QSettings store = settings();
    store.remove(SuFileHeader::EnabledKey);
    store.remove(SuFileHeader::TemplateKey);
    loadSettings();
}

QT_END_NAMESPACE
