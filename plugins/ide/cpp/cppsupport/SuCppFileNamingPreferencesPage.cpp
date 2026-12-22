// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppFileNamingPreferencesPage.h"

#include "SuCppFileNaming.h"

#include <QComboBox>
#include <QFont>
#include <QFormLayout>
#include <QLabel>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{

QString styleLabel(const QString& id)
{
    if (id == QLatin1String("lowercase"))
    {
        return SuCppFileNamingPreferencesPage::tr("lowercase");
    }
    if (id == QLatin1String("snake_case"))
    {
        return SuCppFileNamingPreferencesPage::tr("snake_case (with underscore)");
    }
    if (id == QLatin1String("camelCase"))
    {
        return SuCppFileNamingPreferencesPage::tr("camelCase");
    }
    if (id == QLatin1String("PascalCase"))
    {
        return SuCppFileNamingPreferencesPage::tr("PascalCase");
    }
    return SuCppFileNamingPreferencesPage::tr("Keep as typed");
}

} // namespace

SuCppFileNamingPreferencesPage::SuCppFileNamingPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent },
    mHeaderSuffix { new QComboBox { this } },
    mSourceSuffix { new QComboBox { this } },
    mStyle { new QComboBox { this } },
    mPreview { new QLabel { this } }
{
    mHeaderSuffix->setObjectName(QStringLiteral("fileNamingHeaderSuffix"));
    mHeaderSuffix->setEditable(true);
    mHeaderSuffix->addItems({ QStringLiteral(".h"), QStringLiteral(".hpp"), QStringLiteral(".hh"),
                              QStringLiteral(".hxx"), QStringLiteral(".h++") });

    mSourceSuffix->setObjectName(QStringLiteral("fileNamingSourceSuffix"));
    mSourceSuffix->setEditable(true);
    mSourceSuffix->addItems({ QStringLiteral(".cpp"), QStringLiteral(".cc"), QStringLiteral(".cxx"),
                              QStringLiteral(".c"), QStringLiteral(".c++") });

    mStyle->setObjectName(QStringLiteral("fileNamingStyle"));
    for (const QString& id : SuCppFileNaming::styles())
    {
        mStyle->addItem(styleLabel(id), id);
    }

    mPreview->setObjectName(QStringLiteral("fileNamingPreview"));
    mPreview->setWordWrap(true);

    mNote = new QLabel { tr("Applies to File > New (C/C++ Class, Header File and Source File). A suffix "
                            "typed into the dialog is kept; the class name itself is never renamed."),
                         this };
    mNote->setWordWrap(true);
    QFont noteFont = mNote->font();
    noteFont.setItalic(true);
    mNote->setFont(noteFont);

    mHeaderSuffixLabel = new QLabel { tr("Header suffix:"), this };
    mSourceSuffixLabel = new QLabel { tr("Source suffix:"), this };
    mStyleLabel = new QLabel { tr("File name style:"), this };
    mPreviewLabel = new QLabel { tr("Preview:"), this };

    auto* form = new QFormLayout;
    form->addRow(mHeaderSuffixLabel, mHeaderSuffix);
    form->addRow(mSourceSuffixLabel, mSourceSuffix);
    form->addRow(mStyleLabel, mStyle);
    form->addRow(mPreviewLabel, mPreview);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(mNote);
    layout->addStretch(1);

    connect(mHeaderSuffix, &QComboBox::currentTextChanged, this, [this](const QString&)
    {
        writeSettings();
        updatePreview();
    });
    connect(mSourceSuffix, &QComboBox::currentTextChanged, this, [this](const QString&)
    {
        writeSettings();
        updatePreview();
    });
    connect(mStyle, &QComboBox::currentIndexChanged, this, [this](int)
    {
        writeSettings();
        updatePreview();
    });

    loadSettings();
}

void SuCppFileNamingPreferencesPage::retranslateUi()
{
    mHeaderSuffixLabel->setText(tr("Header suffix:"));
    mSourceSuffixLabel->setText(tr("Source suffix:"));
    mStyleLabel->setText(tr("File name style:"));
    mPreviewLabel->setText(tr("Preview:"));
    mNote->setText(tr("Applies to File > New (C/C++ Class, Header File and Source File). A suffix "
                      "typed into the dialog is kept; the class name itself is never renamed."));

    const QSignalBlocker blocker { mStyle };
    for (int index = 0; index < mStyle->count(); ++index)
    {
        mStyle->setItemText(index, styleLabel(mStyle->itemData(index).toString()));
    }
    updatePreview();
}

QString SuCppFileNamingPreferencesPage::settingsGroup() const
{
    return QStringLiteral("cpp/file-naming");
}

QString SuCppFileNamingPreferencesPage::name() const
{
    return tr("File Naming");
}

bool SuCppFileNamingPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(),          tr("suffix"),     tr("naming style"), tr("snake_case"),
                         tr("camelCase"), tr("PascalCase"), tr("lowercase"),    tr("new file") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuCppFileNamingPreferencesPage::updatePreview()
{
    const QString stem = SuCppFileNaming::styledStem(QStringLiteral("MyClass"), mStyle->currentData().toString());
    const QString headerFile = stem + mHeaderSuffix->currentText();
    const QString sourceFile = stem + mSourceSuffix->currentText();
    mPreview->setText(tr("MyClass → %1 / %2").arg(headerFile, sourceFile));
}

void SuCppFileNamingPreferencesPage::loadSettings()
{
    const QSignalBlocker headerBlocker { mHeaderSuffix };
    const QSignalBlocker sourceBlocker { mSourceSuffix };
    const QSignalBlocker styleBlocker { mStyle };

    mHeaderSuffix->setCurrentText(SuCppFileNaming::headerSuffix());
    mSourceSuffix->setCurrentText(SuCppFileNaming::sourceSuffix());
    const int styleIndex = mStyle->findData(SuCppFileNaming::style());
    mStyle->setCurrentIndex(styleIndex < 0 ? 0 : styleIndex);
    updatePreview();
}

void SuCppFileNamingPreferencesPage::writeSettings()
{
    QSettings store = settings();

    const QString headerSuffix = mHeaderSuffix->currentText().trimmed();
    if (headerSuffix.isEmpty() || headerSuffix == SuCppFileNaming::defaultHeaderSuffix())
    {
        store.remove(SuCppFileNaming::HeaderSuffixKey);
    }
    else
    {
        store.setValue(SuCppFileNaming::HeaderSuffixKey, headerSuffix);
    }

    const QString sourceSuffix = mSourceSuffix->currentText().trimmed();
    if (sourceSuffix.isEmpty() || sourceSuffix == SuCppFileNaming::defaultSourceSuffix())
    {
        store.remove(SuCppFileNaming::SourceSuffixKey);
    }
    else
    {
        store.setValue(SuCppFileNaming::SourceSuffixKey, sourceSuffix);
    }

    const QString style = mStyle->currentData().toString();
    if (style == SuCppFileNaming::defaultStyle())
    {
        store.remove(SuCppFileNaming::StyleKey);
    }
    else
    {
        store.setValue(SuCppFileNaming::StyleKey, style);
    }
}

void SuCppFileNamingPreferencesPage::restoreDefaults()
{
    QSettings store = settings();
    store.remove(SuCppFileNaming::HeaderSuffixKey);
    store.remove(SuCppFileNaming::SourceSuffixKey);
    store.remove(SuCppFileNaming::StyleKey);
    loadSettings();
}

QT_END_NAMESPACE
