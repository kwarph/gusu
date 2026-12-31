// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuProjectEncodingPreferencesPage.h"

#include "SuEditorSettings.h"
#include "SuPathGlob.h"
#include "SuTextEncoding.h"

#include <QAbstractItemView>
#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QVariant>

QT_BEGIN_NAMESPACE

SuProjectEncodingPreferencesPage::SuProjectEncodingPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent }
{
    mEncoding = new QComboBox { this };
    mEncoding->setObjectName(QStringLiteral("projectEncoding"));
    mEncodingLabel = new QLabel { tr("Project encoding:"), this };

    auto* form = new QFormLayout;
    form->addRow(mEncodingLabel, mEncoding);

    mRulesLabel = new QLabel { tr("Path encoding overrides:"), this };
    mRulesHint = new QLabel { tr("Rules are checked from top to bottom; the first match wins. "
                                 "Patterns are relative to the project root: * matches within one "
                                 "folder, ** crosses folders, and a pattern without / matches the "
                                 "file name. Matching is case-sensitive."),
                              this };
    mRulesHint->setObjectName(QStringLiteral("encodingRulesHint"));
    mRulesHint->setWordWrap(true);

    mRuleTable = new QTableWidget { 0, 2, this };
    mRuleTable->setObjectName(QStringLiteral("encodingRulesTable"));
    mRuleTable->setHorizontalHeaderLabels({ tr("Path"), tr("Encoding") });
    mRuleTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    mRuleTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    mRuleTable->verticalHeader()->setVisible(false);
    mRuleTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    mRuleTable->setSelectionMode(QAbstractItemView::SingleSelection);
    mRuleTable->setMinimumHeight(120);

    mAddRule = new QPushButton { tr("Add Rule"), this };
    mAddRule->setObjectName(QStringLiteral("encodingRuleAdd"));
    mRemoveRule = new QPushButton { tr("Remove"), this };
    mRemoveRule->setObjectName(QStringLiteral("encodingRuleRemove"));
    mRuleUp = new QPushButton { tr("Move Up"), this };
    mRuleUp->setObjectName(QStringLiteral("encodingRuleUp"));
    mRuleDown = new QPushButton { tr("Move Down"), this };
    mRuleDown->setObjectName(QStringLiteral("encodingRuleDown"));

    auto* buttons = new QHBoxLayout;
    buttons->addWidget(mAddRule);
    buttons->addWidget(mRemoveRule);
    buttons->addStretch(1);
    buttons->addWidget(mRuleUp);
    buttons->addWidget(mRuleDown);

    mNote = new QLabel { tr("The project encoding is the fallback for files without a BOM. A matching "
                            "path rule overrides it; a document can still be reopened with another "
                            "encoding from its editor."),
                         this };
    mNote->setObjectName(QStringLiteral("projectEncodingNote"));
    mNote->setWordWrap(true);

    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->addLayout(form);
    layout->addWidget(mRulesLabel);
    layout->addWidget(mRulesHint);
    layout->addWidget(mRuleTable);
    layout->addLayout(buttons);
    layout->addWidget(mNote);
    layout->addStretch(1);

    connect(mEncoding, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int)
    {
        writeSettings();
    });
    connect(mAddRule, &QPushButton::clicked, this, &SuProjectEncodingPreferencesPage::addRule);
    connect(mRemoveRule, &QPushButton::clicked, this, &SuProjectEncodingPreferencesPage::removeRule);
    connect(mRuleUp, &QPushButton::clicked, this, [this]()
    {
        moveRule(-1);
    });
    connect(mRuleDown, &QPushButton::clicked, this, [this]()
    {
        moveRule(1);
    });
    connect(mRuleTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item)
    {
        if (!item || item->column() != 0 || item->row() < 0 || item->row() >= mRules.size())
        {
            return;
        }
        const int row = item->row();
        mRules[row].pattern = item->text();
        updateRuleValidity(row);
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
    return QStringList { name(),           mRulesLabel ? mRulesLabel->text() : QString {},
                         tr("encoding"),   tr("text encoding"),
                         tr("UTF-8"),      tr("file encoding"),
                         tr("path rules"), tr("glob"),
                         tr("wildcard") }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuProjectEncodingPreferencesPage::retranslateUi()
{
    mEncodingLabel->setText(tr("Project encoding:"));
    mRulesLabel->setText(tr("Path encoding overrides:"));
    mRulesHint->setText(tr("Rules are checked from top to bottom; the first match wins. Patterns are "
                           "relative to the project root: * matches within one folder, ** crosses "
                           "folders, and a pattern without / matches the file name. Matching is "
                           "case-sensitive."));
    mRuleTable->setHorizontalHeaderLabels({ tr("Path"), tr("Encoding") });
    mAddRule->setText(tr("Add Rule"));
    mRemoveRule->setText(tr("Remove"));
    mRuleUp->setText(tr("Move Up"));
    mRuleDown->setText(tr("Move Down"));
    mNote->setText(tr("The project encoding is the fallback for files without a BOM. A matching path "
                      "rule overrides it; a document can still be reopened with another encoding "
                      "from its editor."));
    populateEncodingCombo();
    rebuildRuleTable();
}

void SuProjectEncodingPreferencesPage::loadSettings()
{
    const QSettings store = settings();
    const QString stored = store.value(SuEditorSettings::ProjectEncodingKey).toString();
    mRules.clear();
    for (const SuTextEncoding::Rule& rule :
         SuTextEncoding::parseRules(store.value(SuEditorSettings::EncodingRulesKey).toString()))
    {
        mRules.append(RuleRow { rule.pattern, rule.encoding });
    }

    const QSignalBlocker blocker { mEncoding };
    const int index = mEncoding->findData(stored);
    mEncoding->setCurrentIndex(index < 0 ? 0 : index);
    rebuildRuleTable();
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

    QList<SuTextEncoding::Rule> rules;
    for (const RuleRow& row : mRules)
    {
        SuTextEncoding::Rule rule;
        rule.pattern = row.pattern;
        rule.encoding = row.encoding;
        rules.append(rule);
    }
    const QString serialized = SuTextEncoding::serializeRules(rules);
    if (serialized == QLatin1String("[]"))
    {
        store.remove(SuEditorSettings::EncodingRulesKey);
    }
    else
    {
        store.setValue(SuEditorSettings::EncodingRulesKey, serialized);
    }
}

void SuProjectEncodingPreferencesPage::restoreDefaults()
{
    QSettings store = settings();
    store.remove(SuEditorSettings::ProjectEncodingKey);
    store.remove(SuEditorSettings::EncodingRulesKey);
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

void SuProjectEncodingPreferencesPage::rebuildRuleTable()
{
    const QSignalBlocker blocker { mRuleTable };
    mRuleTable->setRowCount(0);
    mRuleTable->setRowCount(mRules.size());
    for (int row = 0; row < mRules.size(); ++row)
    {
        auto* patternItem = new QTableWidgetItem { mRules.at(row).pattern };
        mRuleTable->setItem(row, 0, patternItem);
        auto* encodingCombo = new QComboBox { mRuleTable };
        encodingCombo->setObjectName(QStringLiteral("encodingRuleEncoding"));
        for (const QString& encoding : SuTextEncoding::availableEncodings())
        {
            encodingCombo->addItem(SuTextEncoding::displayName(encoding), encoding);
        }
        const int index = encodingCombo->findData(mRules.at(row).encoding);
        encodingCombo->setCurrentIndex(index < 0 ? 0 : index);
        connect(encodingCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, row, encodingCombo](int)
        {
            if (row < 0 || row >= mRules.size())
            {
                return;
            }
            mRules[row].encoding = encodingCombo->currentData().toString();
            writeSettings();
        });
        mRuleTable->setCellWidget(row, 1, encodingCombo);
        updateRuleValidity(row);
    }
}

void SuProjectEncodingPreferencesPage::addRule()
{
    QString encoding = SuTextEncoding::canonicalName(mEncoding->currentData().toString());
    if (encoding.isEmpty())
    {
        encoding = SuTextEncoding::workspaceDefaultEncoding();
    }
    mRules.append(RuleRow { QString {}, encoding });
    rebuildRuleTable();
    const int row = mRules.size() - 1;
    if (row >= 0)
    {
        mRuleTable->setCurrentCell(row, 0);
        if (QTableWidgetItem* item = mRuleTable->item(row, 0))
        {
            mRuleTable->editItem(item);
        }
    }
}

void SuProjectEncodingPreferencesPage::removeRule()
{
    const int row = mRuleTable->currentRow();
    if (row < 0 || row >= mRules.size())
    {
        return;
    }
    mRules.removeAt(row);
    writeSettings();
    rebuildRuleTable();
    if (!mRules.isEmpty())
    {
        mRuleTable->setCurrentCell(qMin(row, mRules.size() - 1), 0);
    }
}

void SuProjectEncodingPreferencesPage::moveRule(int delta)
{
    const int row = mRuleTable->currentRow();
    const int target = row + delta;
    if (row < 0 || row >= mRules.size() || target < 0 || target >= mRules.size())
    {
        return;
    }
    mRules.swapItemsAt(row, target);
    writeSettings();
    rebuildRuleTable();
    mRuleTable->setCurrentCell(target, 0);
}

void SuProjectEncodingPreferencesPage::updateRuleValidity(int row)
{
    QTableWidgetItem* item = mRuleTable->item(row, 0);
    if (!item)
    {
        return;
    }
    const QSignalBlocker blocker { mRuleTable };
    const QString pattern = item->text().trimmed();
    SuPathGlob glob;
    QString error;
    if (pattern.isEmpty())
    {
        item->setToolTip(tr("Enter a path pattern."));
        item->setData(Qt::ForegroundRole, QVariant {});
        return;
    }
    if (!SuPathGlob::compile(pattern, &glob, &error))
    {
        item->setToolTip(error);
        item->setForeground(QBrush { QColor { 200, 60, 60 } });
        return;
    }
    item->setToolTip(QString {});
    item->setData(Qt::ForegroundRole, QVariant {});
}

QT_END_NAMESPACE
