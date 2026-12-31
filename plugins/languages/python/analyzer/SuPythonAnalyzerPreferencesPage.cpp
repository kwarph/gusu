// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuPythonAnalyzerPreferencesPage.h"

#include "SuPythonInterpreterScanner.h"
#include "SuPythonTool.h"

#include <QComboBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

SuPythonAnalyzerPreferencesPage::SuPythonAnalyzerPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent }
{
    mTypeChecker = new QComboBox { this };
    mTypeChecker->setObjectName(QStringLiteral("pythonTypeChecker"));
    for (const SuPythonToolSpec& spec : SuPythonTool::typeCheckers())
    {
        mTypeChecker->addItem(spec.displayName, spec.id);
        mTypeChecker->setItemData(mTypeChecker->count() - 1, spec.description, Qt::ToolTipRole);
    }

    mExecutable = new QLineEdit { this };
    mExecutable->setObjectName(QStringLiteral("pythonTypeCheckerExecutable"));
    mExecutable->setPlaceholderText(tr("Auto-detect (project environment -> PATH -> uvx)"));
    mBrowseButton = new QPushButton { tr("Browse..."), this };
    mBrowseButton->setObjectName(QStringLiteral("pythonTypeCheckerBrowse"));

    auto* executableRow = new QWidget { this };
    auto* executableLayout = new QHBoxLayout { executableRow };
    executableLayout->setContentsMargins(0, 0, 0, 0);
    executableLayout->setSpacing(4);
    executableLayout->addWidget(mExecutable, 1);
    executableLayout->addWidget(mBrowseButton);

    mStatus = new QLabel { this };
    mStatus->setObjectName(QStringLiteral("pythonTypeCheckerStatus"));
    mStatus->setWordWrap(true);
    mStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);

    mExtraArguments = new QLineEdit { this };
    mExtraArguments->setObjectName(QStringLiteral("pythonTypeCheckerExtraArguments"));

    mFormatter = new QComboBox { this };
    mFormatter->setObjectName(QStringLiteral("pythonFormatter"));
    for (const SuPythonToolSpec& spec : SuPythonTool::formatters())
    {
        mFormatter->addItem(spec.displayName, spec.id);
        mFormatter->setItemData(mFormatter->count() - 1, spec.description, Qt::ToolTipRole);
    }

    mFormatterExecutable = new QLineEdit { this };
    mFormatterExecutable->setObjectName(QStringLiteral("pythonFormatterExecutable"));
    mFormatterExecutable->setPlaceholderText(tr("Auto-detect (project environment -> PATH -> uvx)"));
    mFormatterBrowseButton = new QPushButton { tr("Browse..."), this };
    mFormatterBrowseButton->setObjectName(QStringLiteral("pythonFormatterBrowse"));

    auto* formatterRow = new QWidget { this };
    auto* formatterLayout = new QHBoxLayout { formatterRow };
    formatterLayout->setContentsMargins(0, 0, 0, 0);
    formatterLayout->setSpacing(4);
    formatterLayout->addWidget(mFormatterExecutable, 1);
    formatterLayout->addWidget(mFormatterBrowseButton);

    mFormatterStatus = new QLabel { this };
    mFormatterStatus->setObjectName(QStringLiteral("pythonFormatterStatus"));
    mFormatterStatus->setWordWrap(true);
    mFormatterStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* form = new QFormLayout;
    mTypeCheckerLabel = new QLabel { tr("Type checker:"), this };
    mTypeCheckerLabel->setObjectName(QStringLiteral("pythonTypeCheckerLabel"));
    mExecutableLabel = new QLabel { tr("Executable:"), this };
    mExecutableLabel->setObjectName(QStringLiteral("pythonTypeCheckerExecutableLabel"));
    mExtraArgumentsLabel = new QLabel { tr("Extra arguments:"), this };
    mExtraArgumentsLabel->setObjectName(QStringLiteral("pythonTypeCheckerExtraArgumentsLabel"));
    mFormatterLabel = new QLabel { tr("Formatter:"), this };
    mFormatterLabel->setObjectName(QStringLiteral("pythonFormatterLabel"));
    mFormatterExecutableLabel = new QLabel { tr("Formatter executable:"), this };
    mFormatterExecutableLabel->setObjectName(QStringLiteral("pythonFormatterExecutableLabel"));
    form->addRow(mTypeCheckerLabel, mTypeChecker);
    form->addRow(mExecutableLabel, executableRow);
    form->addRow(QString {}, mStatus);
    form->addRow(mExtraArgumentsLabel, mExtraArguments);
    form->addRow(mFormatterLabel, mFormatter);
    form->addRow(mFormatterExecutableLabel, formatterRow);
    form->addRow(QString {}, mFormatterStatus);

    mNote = new QLabel { tr("The tools are looked up in the selected interpreter's environment first, "
                            "then PATH, then uvx — the same order PyCharm uses. The project's "
                            "selected Python interpreter is passed to the type checker as pythonPath."),
                         this };
    mNote->setObjectName(QStringLiteral("pythonToolsNote"));
    mNote->setWordWrap(true);
    QFont noteFont = mNote->font();
    noteFont.setItalic(true);
    mNote->setFont(noteFont);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(mNote);
    layout->addStretch(1);

    connect(mTypeChecker, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        typeCheckerChanged();
    });
    connect(mExecutable, &QLineEdit::textChanged, this, [this](const QString&)
    {
        updateStatus();
        writeSettings();
    });
    connect(mExtraArguments, &QLineEdit::textChanged, this, [this](const QString&)
    {
        writeSettings();
    });
    connect(mFormatter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        formatterChanged();
    });
    connect(mFormatterExecutable, &QLineEdit::textChanged, this, [this](const QString&)
    {
        updateFormatterStatus();
        writeSettings();
    });
    connect(mFormatterBrowseButton, &QPushButton::clicked, this, [this]()
    {
        const QString chosen =
            QFileDialog::getOpenFileName(this, tr("Select Python formatter"), mFormatterExecutable->text());
        if (!chosen.isEmpty())
        {
            mFormatterExecutable->setText(chosen);
        }
    });
    connect(mBrowseButton, &QPushButton::clicked, this, [this]()
    {
        const QString chosen =
            QFileDialog::getOpenFileName(this, tr("Select Python type checker"), mExecutable->text());
        if (!chosen.isEmpty())
        {
            mExecutable->setText(chosen);
        }
    });

    loadSettings();
}

QString SuPythonAnalyzerPreferencesPage::settingsGroup() const
{
    return QStringLiteral("lsp/python/tools");
}

QString SuPythonAnalyzerPreferencesPage::name() const
{
    return tr("Python Tools");
}

bool SuPythonAnalyzerPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(),
                         tr("Python language server"),
                         tr("type checker"),
                         tr("formatter"),
                         QStringLiteral("basedpyright"),
                         QStringLiteral("pyright"),
                         QStringLiteral("pyrefly"),
                         QStringLiteral("ty"),
                         QStringLiteral("ruff"),
                         QStringLiteral("black"),
                         QStringLiteral("uvx") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuPythonAnalyzerPreferencesPage::loadSettings()
{
    const QSignalBlocker checkerBlocker { mTypeChecker };
    const QSignalBlocker executableBlocker { mExecutable };
    const QSignalBlocker argumentsBlocker { mExtraArguments };
    const QSignalBlocker formatterBlocker { mFormatter };
    const QSignalBlocker formatterExecutableBlocker { mFormatterExecutable };
    mCurrentToolId = SuPythonToolSettings::typeCheckerId();
    const int index = mTypeChecker->findData(mCurrentToolId);
    mTypeChecker->setCurrentIndex(index < 0 ? 0 : index);
    if (index < 0)
    {
        mCurrentToolId = mTypeChecker->currentData().toString();
    }
    mExecutable->setText(SuPythonToolSettings::executableOverride(mCurrentToolId));
    mExtraArguments->setText(SuPythonToolSettings::extraArguments().join(QLatin1Char(' ')));
    mCurrentFormatterId = SuPythonToolSettings::formatterId();
    const int formatterIndex = mFormatter->findData(mCurrentFormatterId);
    mFormatter->setCurrentIndex(formatterIndex < 0 ? 0 : formatterIndex);
    if (formatterIndex < 0)
    {
        mCurrentFormatterId = mFormatter->currentData().toString();
    }
    mFormatterExecutable->setText(SuPythonToolSettings::executableOverride(mCurrentFormatterId));
    updateStatus();
    updateFormatterStatus();
}

void SuPythonAnalyzerPreferencesPage::writeSettings()
{
    SuPythonToolSettings::setTypeCheckerId(mTypeChecker->currentData().toString());
    SuPythonToolSettings::setExtraArguments(QProcess::splitCommand(mExtraArguments->text()));
    SuPythonToolSettings::setExecutableOverride(mCurrentToolId, mExecutable->text().trimmed());
    SuPythonToolSettings::setFormatterId(mFormatter->currentData().toString());
    SuPythonToolSettings::setExecutableOverride(mCurrentFormatterId, mFormatterExecutable->text().trimmed());
}

void SuPythonAnalyzerPreferencesPage::updateStatus()
{
    const SuPythonToolSpec spec = SuPythonTool::typeChecker(mCurrentToolId);
    const SuPythonToolLocation location = SuPythonTool::locate(spec, SuPythonInterpreterScanner::defaultInterpreter());
    if (!location.isValid())
    {
        mStatus->setText(tr("Not found in the project environment, PATH or uvx"));
        return;
    }
    mStatus->setText(tr("Found via %1: %2 %3")
                         .arg(location.source, location.program, location.arguments.join(QLatin1Char(' ')))
                         .trimmed());
}

void SuPythonAnalyzerPreferencesPage::updateFormatterStatus()
{
    const SuPythonToolSpec spec = SuPythonTool::formatter(mCurrentFormatterId);
    const SuPythonToolLocation location = SuPythonTool::locate(spec, SuPythonInterpreterScanner::defaultInterpreter());
    if (!location.isValid())
    {
        mFormatterStatus->setText(tr("Not found in the project environment, PATH or uvx"));
        return;
    }
    mFormatterStatus->setText(tr("Found via %1: %2 %3")
                                  .arg(location.source, location.program, location.arguments.join(QLatin1Char(' ')))
                                  .trimmed());
}

void SuPythonAnalyzerPreferencesPage::typeCheckerChanged()
{
    // Preserve the executable override of the tool that was selected before the switch.
    writeSettings();
    mCurrentToolId = mTypeChecker->currentData().toString();
    {
        const QSignalBlocker blocker { mExecutable };
        mExecutable->setText(SuPythonToolSettings::executableOverride(mCurrentToolId));
    }
    writeSettings();
    updateStatus();
}

void SuPythonAnalyzerPreferencesPage::formatterChanged()
{
    // Preserve the executable override of the formatter that was selected before the switch.
    writeSettings();
    mCurrentFormatterId = mFormatter->currentData().toString();
    {
        const QSignalBlocker blocker { mFormatterExecutable };
        mFormatterExecutable->setText(SuPythonToolSettings::executableOverride(mCurrentFormatterId));
    }
    writeSettings();
    updateFormatterStatus();
}

void SuPythonAnalyzerPreferencesPage::retranslateUi()
{
    mTypeCheckerLabel->setText(tr("Type checker:"));
    mExecutableLabel->setText(tr("Executable:"));
    mExtraArgumentsLabel->setText(tr("Extra arguments:"));
    mFormatterLabel->setText(tr("Formatter:"));
    mFormatterExecutableLabel->setText(tr("Formatter executable:"));
    mExecutable->setPlaceholderText(tr("Auto-detect (project environment -> PATH -> uvx)"));
    mFormatterExecutable->setPlaceholderText(tr("Auto-detect (project environment -> PATH -> uvx)"));
    mBrowseButton->setText(tr("Browse..."));
    mFormatterBrowseButton->setText(tr("Browse..."));
    mNote->setText(tr("The tools are looked up in the selected interpreter's environment first, "
                      "then PATH, then uvx — the same order PyCharm uses. The project's "
                      "selected Python interpreter is passed to the type checker as pythonPath."));
    updateStatus();
    updateFormatterStatus();
}

void SuPythonAnalyzerPreferencesPage::restoreDefaults()
{
    QSettings store = QcwSettings::get();
    store.remove(QStringLiteral("gusu/python/tools/typeChecker"));
    store.remove(QStringLiteral("gusu/python/tools/formatter"));
    store.remove(QStringLiteral("gusu/python/lsp/extraArguments"));
    for (const SuPythonToolSpec& spec : SuPythonTool::all())
    {
        store.remove(SuPythonToolSettings::executableKey(spec.id));
    }
    loadSettings();
}

QT_END_NAMESPACE
