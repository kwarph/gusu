// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppEditorPreferencesPage.h"

#include "SuCppEditorSettings.h"

#include <QCheckBox>
#include <QFont>
#include <QLabel>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

SuCppEditorPreferencesPage::SuCppEditorPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent }
{
    mFormatOnSave = new QCheckBox { tr("Format the document after saving (clang-format)"), this };
    mFormatOnSave->setObjectName(QStringLiteral("cppFormatOnSave"));
    mFormatOnSave->setToolTip(tr("Uses the project's .clang-format through clangd."));

    mNote = new QLabel { tr("Formatting style comes from the project's .clang-format; this switch only "
                            "controls whether the C/C++ editor formats after a save."),
                         this };
    mNote->setWordWrap(true);
    QFont noteFont = mNote->font();
    noteFont.setItalic(true);
    mNote->setFont(noteFont);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addWidget(mFormatOnSave);
    layout->addWidget(mNote);
    layout->addStretch(1);

    connect(mFormatOnSave, &QCheckBox::toggled, this, [this](bool checked)
    {
        QSettings store = settings();
        store.setValue(SuCppEditorSettings::FormatOnSaveKey, checked);
    });

    loadSettings();
}

void SuCppEditorPreferencesPage::retranslateUi()
{
    mFormatOnSave->setText(tr("Format the document after saving (clang-format)"));
    mFormatOnSave->setToolTip(tr("Uses the project's .clang-format through clangd."));
    mNote->setText(tr("Formatting style comes from the project's .clang-format; this switch only "
                      "controls whether the C/C++ editor formats after a save."));
}

QString SuCppEditorPreferencesPage::settingsGroup() const
{
    return QStringLiteral("editor/cpp");
}

QString SuCppEditorPreferencesPage::name() const
{
    return tr("C/C++");
}

bool SuCppEditorPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(), mFormatOnSave->text(), tr("clang-format"), tr("format on save") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuCppEditorPreferencesPage::loadSettings()
{
    const QSignalBlocker blocker { mFormatOnSave };
    mFormatOnSave->setChecked(SuCppEditorSettings::formatOnSave());
}

void SuCppEditorPreferencesPage::restoreDefaults()
{
    QSettings store = settings();
    store.remove(SuCppEditorSettings::FormatOnSaveKey);
    loadSettings();
}

QT_END_NAMESPACE
