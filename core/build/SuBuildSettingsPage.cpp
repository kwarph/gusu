// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuBuildSettingsPage.h"

#include "SuBuildSettings.h"
#include "SuBuildSystem.h"
#include "SuCompilerStore.h"
#include "SuInterpreterStore.h"
#include "SuToolDiscovery.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

#include <QcwPluginManager.h>

QT_BEGIN_NAMESPACE

namespace
{

QString objectToken(const QString& text)
{
    QString token = text;
    token.replace(QLatin1Char('/'), QLatin1Char('_'));
    token.replace(QLatin1Char('+'), QLatin1Char('p'));
    return token;
}

QStringList splitArguments(const QString& text)
{
    return QProcess::splitCommand(text);
}

QLineEdit* lineEditOf(QWidget* editor)
{
    if (auto* edit = qobject_cast<QLineEdit*>(editor))
    {
        return edit;
    }
    return editor ? editor->findChild<QLineEdit*>() : nullptr;
}

} // namespace

class SuBuildSettingsPagePrivate
{
public:
    enum class ToolStatus
    {
        Hint,
        NotFound,
        Detected
    };

    struct ToolRow
    {
        SuBuildToolSpec spec;
        QWidget* row { nullptr };
        QLineEdit* edit { nullptr };
        QLabel* status { nullptr };
        QPushButton* browse { nullptr };
        QPushButton* detect { nullptr };
        ToolStatus statusKind { ToolStatus::Hint };
        QString detectedVersion;
        QString detectedPath;
    };

    struct OptionRow
    {
        SuBuildSettingField field;
        QWidget* editor { nullptr };
        QLabel* preview { nullptr };
        QPushButton* browse { nullptr };
    };

    explicit SuBuildSettingsPagePrivate(SuBuildSettingsPage* interface);

    void addToolRow(QFormLayout* form, const SuBuildToolSpec& spec);
    void addOptionRow(QFormLayout* form, const SuBuildSettingField& field);
    void refreshDescriptor();
    void applyOptionValue(OptionRow& row, const QVariant& value);
    QVariant optionEditorValue(const OptionRow& row) const;
    void updateToolStatus(const ToolRow& row);
    void updateToolchainPreview(OptionRow& row);
    /// Rebuilds a tool chain combo from SuCompilerStore, keeping the current selection when it
    /// still exists. The list is machine-level data another page writes while this one is alive.
    void refreshToolchainChoice(OptionRow& row);
    void refreshToolchainChoices();
    void writeSettings();
    void setFieldsEnabled(bool enabled);
    bool hasProjectOverride(QSettings& store) const;

    QString optionPrefix() const;
    QString projectOptionKey(const QString& key) const;
    QString workspaceOptionKey(const QString& key) const;
    QString projectToolKey(const QString& toolId) const;
    QString workspaceToolKey(const QString& toolId) const;

public:
    SuBuildSettingsPage* owner;
    SuBuildSettingsPage::Descriptor descriptor;
    bool projectScope { false };
    QCheckBox* override { nullptr };
    QGroupBox* optionsGroup { nullptr };
    QFormLayout* optionsForm { nullptr };
    QList<ToolRow> tools;
    QList<OptionRow> options;
};

// -----------------------------------------------------------------------------

SuBuildSettingsPage::SuBuildSettingsPage(const Descriptor& descriptor, SuProject* project, QWidget* parent) :
    SuPreferencesPage { parent }, impl { new SuBuildSettingsPagePrivate { this } }
{
    impl->descriptor = descriptor;
    impl->projectScope = project != nullptr;

    auto* layout = new QVBoxLayout { this };
    auto* form = new QFormLayout;

    if (impl->projectScope)
    {
        impl->override = new QCheckBox { tr("Override the workspace defaults for this section"), this };
        impl->override->setObjectName(QStringLiteral("buildSectionOverride"));
        form->addRow(impl->override);
        connect(impl->override, &QCheckBox::toggled, this, [this](bool checked)
        {
            impl->setFieldsEnabled(checked);
            impl->writeSettings();
            if (!checked)
            {
                loadSettings();
            }
        });
    }

    for (const SuBuildToolSpec& spec : impl->descriptor.tools)
    {
        impl->addToolRow(form, spec);
    }
    layout->addLayout(form);

    if (!impl->descriptor.options.isEmpty())
    {
        auto* optionsGroup = new QGroupBox { tr("%1 Settings").arg(impl->descriptor.title), this };
        optionsGroup->setObjectName(QStringLiteral("buildOptionsGroup"));
        impl->optionsGroup = optionsGroup;
        auto* optionsForm = new QFormLayout { optionsGroup };
        impl->optionsForm = optionsForm;
        // Export compile_commands.json is a build-output option, not a build behavior; keep it
        // at the bottom instead of between generator and the configure arguments.
        for (const SuBuildSettingField& field : impl->descriptor.options)
        {
            if (field.key != QStringLiteral("exportCompileCommands"))
            {
                impl->addOptionRow(optionsForm, field);
            }
        }
        for (const SuBuildSettingField& field : impl->descriptor.options)
        {
            if (field.key == QStringLiteral("exportCompileCommands"))
            {
                impl->addOptionRow(optionsForm, field);
            }
        }
        layout->addWidget(optionsGroup);
    }
    layout->addStretch(1);

    // A project page's QSettings provider is installed only when the dialog shows the page;
    // loading in the constructor would read the workspace store. QcwPreferencesWidget calls
    // loadSettings() when the page becomes visible.
    if (impl->projectScope)
    {
        impl->setFieldsEnabled(false);
    }
    else
    {
        loadSettings();
    }
}

SuBuildSettingsPage::~SuBuildSettingsPage()
{
    delete impl;
}

void SuBuildSettingsPage::retranslateUi()
{
    impl->refreshDescriptor();

    if (impl->override)
    {
        impl->override->setText(tr("Override the workspace defaults for this section"));
    }
    if (impl->optionsGroup)
    {
        impl->optionsGroup->setTitle(tr("%1 Settings").arg(impl->descriptor.title));
    }

    for (auto& row : impl->tools)
    {
        if (row.edit)
        {
            row.edit->setPlaceholderText(tr("Use PATH"));
        }
        if (row.browse)
        {
            row.browse->setText(tr("Browse..."));
        }
        if (row.detect)
        {
            row.detect->setText(tr("Detect"));
        }
        // Re-render the tool status (hint, detected version or not-found) in the new
        // language from the state it already holds; the path and settings are untouched.
        impl->updateToolStatus(row);
    }

    for (auto& row : impl->options)
    {
        if (row.browse)
        {
            row.browse->setText(tr("Browse..."));
        }
        if (row.field.kind == SuBuildSettingKind::ToolchainChoice ||
            row.field.kind == SuBuildSettingKind::InterpreterChoice)
        {
            if (auto* combo = qobject_cast<QComboBox*>(row.editor))
            {
                const int index = combo->findData(QString());
                if (index >= 0)
                {
                    // setItemText() would emit currentTextChanged() and write the setting.
                    const QSignalBlocker blocker { combo };
                    combo->setItemText(index, tr("System default (let the build system decide)"));
                }
            }
        }
        // Recomputes the page-owned compiler preview lines from the current selection.
        impl->updateToolchainPreview(row);
    }
}

QString SuBuildSettingsPage::settingsGroup() const
{
    return impl->descriptor.group;
}

QString SuBuildSettingsPage::name() const
{
    return impl->descriptor.title;
}

bool SuBuildSettingsPage::matchesFilter(const QString& filter) const
{
    const QString term = filter.trimmed();
    if (term.isEmpty())
    {
        return true;
    }

    QStringList terms { impl->descriptor.group, impl->descriptor.title };
    for (const auto& row : impl->tools)
    {
        terms.append(row.spec.label);
        terms.append(row.spec.id);
        if (row.status)
        {
            terms.append(row.status->text());
        }
    }
    for (const auto& row : impl->options)
    {
        terms.append(row.field.label);
        terms.append(row.field.key);
        if (auto* combo = qobject_cast<QComboBox*>(row.editor))
        {
            for (int index = 0; index < combo->count(); ++index)
            {
                terms.append(combo->itemText(index));
            }
        }
    }
    return terms.join(QLatin1Char(' ')).contains(term, Qt::CaseInsensitive);
}

void SuBuildSettingsPage::restoreDefaults()
{
    if (!impl->projectScope)
    {
        QSettings store = settings();
        for (auto& row : impl->options)
        {
            impl->applyOptionValue(row, row.field.defaultValue);
            impl->updateToolchainPreview(row);
            store.setValue(impl->workspaceOptionKey(row.field.key), row.field.defaultValue);
        }
        for (auto& row : impl->tools)
        {
            const QSignalBlocker blocker { row.edit };
            row.edit->clear();
            row.statusKind = SuBuildSettingsPagePrivate::ToolStatus::Hint;
            impl->updateToolStatus(row);
            store.setValue(impl->workspaceToolKey(row.spec.id), QString());
        }
        return;
    }

    QSettings store = settings();
    for (const auto& row : impl->options)
    {
        store.remove(impl->projectOptionKey(row.field.key));
    }

    for (const auto& row : impl->tools)
    {
        store.remove(impl->projectToolKey(row.spec.id));
    }

    loadSettings();
}

void SuBuildSettingsPage::loadSettings()
{
    QSettings store = settings();
    const bool overridden = impl->projectScope && impl->hasProjectOverride(store);

    if (impl->override)
    {
        const QSignalBlocker blocker { impl->override };
        impl->override->setChecked(overridden);
    }

    // A combo's item list is rebuilt first: applyOptionValue() can only select an id that is in
    // the list.
    impl->refreshToolchainChoices();

    for (auto& row : impl->options)
    {
        const QVariant workspaceValue =
            SuBuildSettings::option(nullptr, impl->optionPrefix(), row.field.key, row.field.defaultValue);
        const QVariant value = impl->projectScope && overridden ?
                                   store.value(impl->projectOptionKey(row.field.key), workspaceValue) :
                                   workspaceValue;
        impl->applyOptionValue(row, value);
        impl->updateToolchainPreview(row);
    }

    for (auto& row : impl->tools)
    {
        const QString workspacePath = SuBuildSettings::toolPath(nullptr, row.spec.id);
        const QString path = impl->projectScope && overridden ?
                                 store.value(impl->projectToolKey(row.spec.id), workspacePath).toString() :
                                 workspacePath;
        const QSignalBlocker blocker { row.edit };
        row.edit->setText(path);
        row.statusKind = SuBuildSettingsPagePrivate::ToolStatus::Hint;
        impl->updateToolStatus(row);
    }

    impl->setFieldsEnabled(!impl->projectScope || overridden);
}

// -----------------------------------------------------------------------------

SuBuildSettingsPagePrivate::SuBuildSettingsPagePrivate(SuBuildSettingsPage* interface) :
    owner { interface }
{
}

void SuBuildSettingsPagePrivate::refreshDescriptor()
{
    // The build-system adapter owns the translatable tool and option labels. Ask it again for
    // a live language switch instead of keeping the labels captured at page registration.
    for (QcwPlugin* plugin :
         QcwPluginManager::instance()->getPluginsByCategory(QString(SuBuildSystem::Category)))
    {
        auto* system = qobject_cast<SuBuildSystem*>(plugin);
        if (!system || system->buildSystemId() != descriptor.namespaceId)
        {
            continue;
        }

        const SuBuildSystemDescriptor fresh = system->descriptor();
        descriptor.title = fresh.displayName;

        QHash<QString, SuBuildToolSpec> freshTools;
        for (const SuBuildToolSpec& spec : fresh.tools)
        {
            freshTools.insert(spec.id, spec);
        }
        for (ToolRow& row : tools)
        {
            if (!freshTools.contains(row.spec.id))
            {
                continue;
            }
            row.spec = freshTools.value(row.spec.id);
            auto* group = qobject_cast<QGroupBox*>(row.row);
            if (group)
            {
                QString title = row.spec.label.trimmed();
                if (title.endsWith(QLatin1Char(':')))
                {
                    title.chop(1);
                }
                group->setTitle(title);
                group->setToolTip(row.spec.description);
            }
            if (row.edit)
            {
                row.edit->setToolTip(row.spec.description);
            }
        }

        QHash<QString, SuBuildSettingField> freshOptions;
        for (const SuBuildSettingField& field : fresh.options)
        {
            freshOptions.insert(field.key, field);
        }
        for (OptionRow& row : options)
        {
            if (!freshOptions.contains(row.field.key))
            {
                continue;
            }
            row.field = freshOptions.value(row.field.key);
            if (auto* check = qobject_cast<QCheckBox*>(row.editor))
            {
                check->setText(row.field.label);
            }
            else if (optionsForm)
            {
                if (auto* label = qobject_cast<QLabel*>(optionsForm->labelForField(row.editor)))
                {
                    label->setText(row.field.label);
                }
            }
            if (row.editor)
            {
                row.editor->setToolTip(row.field.toolTip);
            }
            if (auto* edit = lineEditOf(row.editor))
            {
                edit->setToolTip(row.field.toolTip);
            }
        }
        return;
    }
}

void SuBuildSettingsPagePrivate::addToolRow(QFormLayout* form, const SuBuildToolSpec& spec)
{
    // A tool is a small group: title, a full-width path row with the buttons, then the
    // detection result on its own line. Keeping the result out of the edit row is what stops
    // a long "Detected: <version> - <path>" from squeezing the line edit.
    auto* group = new QGroupBox { owner };
    group->setObjectName(QStringLiteral("buildToolGroup_%1").arg(objectToken(spec.id)));
    QString title = spec.label.trimmed();
    if (title.endsWith(QLatin1Char(':')))
    {
        title.chop(1);
    }
    group->setTitle(title);
    group->setToolTip(spec.description);

    auto* groupLayout = new QVBoxLayout { group };
    groupLayout->setContentsMargins(9, 6, 9, 6);
    groupLayout->setSpacing(4);

    auto* rowLayout = new QHBoxLayout;
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(4);

    auto* edit = new QLineEdit { group };
    edit->setObjectName(QStringLiteral("buildTool_%1").arg(objectToken(spec.id)));
    edit->setPlaceholderText(SuBuildSettingsPage::tr("Use PATH"));
    edit->setToolTip(spec.description);
    rowLayout->addWidget(edit, 1);

    auto* browse = new QPushButton { SuBuildSettingsPage::tr("Browse..."), group };
    rowLayout->addWidget(browse);

    auto* detect = new QPushButton { SuBuildSettingsPage::tr("Detect"), group };
    rowLayout->addWidget(detect);

    auto* status = new QLabel { group };
    status->setObjectName(QStringLiteral("buildToolStatus_%1").arg(objectToken(spec.id)));
    status->setWordWrap(true);
    status->setTextInteractionFlags(Qt::TextSelectableByMouse);

    groupLayout->addLayout(rowLayout);
    groupLayout->addWidget(status);

    form->addRow(group);
    tools.append({ spec, group, edit, status, browse, detect });

    QObject::connect(edit, &QLineEdit::textChanged, owner, [this, spec](const QString&)
    {
        writeSettings();
        for (ToolRow& tool : tools)
        {
            if (tool.spec.id == spec.id)
            {
                tool.statusKind = ToolStatus::Hint;
                updateToolStatus(tool);
                break;
            }
        }
    });

    QObject::connect(browse, &QPushButton::clicked, owner, [this, edit, label = spec.label]()
    {
        const QString chosen =
            QFileDialog::getOpenFileName(owner, SuBuildSettingsPage::tr("Select %1").arg(label), edit->text());
        if (!chosen.isEmpty())
        {
            edit->setText(chosen);
        }
    });

    QObject::connect(detect, &QPushButton::clicked, owner, [this, spec, edit]()
    {
        ToolRow* row = nullptr;
        for (ToolRow& tool : tools)
        {
            if (tool.spec.id == spec.id)
            {
                row = &tool;
                break;
            }
        }
        if (!row)
        {
            return;
        }

        const QList<SuToolCandidate> candidates = SuToolDiscovery::discover(spec);
        if (candidates.isEmpty())
        {
            row->statusKind = ToolStatus::NotFound;
            updateToolStatus(*row);
            return;
        }

        const SuToolCandidate candidate = SuToolDiscovery::probe(candidates.first().path, spec);
        edit->setText(candidate.path);
        row->statusKind = ToolStatus::Detected;
        row->detectedVersion = candidate.version;
        row->detectedPath = candidate.path;
        updateToolStatus(*row);
    });
}

void SuBuildSettingsPagePrivate::addOptionRow(QFormLayout* form, const SuBuildSettingField& field)
{
    QWidget* editor = nullptr;
    QLabel* preview = nullptr;
    QPushButton* browseButton = nullptr;

    switch (field.kind)
    {
    case SuBuildSettingKind::Boolean:
    {
        auto* check = new QCheckBox { field.label, owner };
        check->setObjectName(
            QStringLiteral("buildOption_%1_%2").arg(objectToken(optionPrefix()), objectToken(field.key)));
        QObject::connect(check, &QCheckBox::toggled, owner, [this](bool)
        {
            writeSettings();
        });
        editor = check;
        break;
    }
    case SuBuildSettingKind::Integer:
    {
        auto* spin = new QSpinBox { owner };
        spin->setRange(0, 9999);
        spin->setObjectName(
            QStringLiteral("buildOption_%1_%2").arg(objectToken(optionPrefix()), objectToken(field.key)));
        QObject::connect(spin, &QSpinBox::valueChanged, owner, [this](int)
        {
            writeSettings();
        });
        editor = spin;
        break;
    }
    case SuBuildSettingKind::Choice:
    {
        auto* combo = new QComboBox { owner };
        combo->setEditable(field.editable);
        combo->addItems(field.choices);
        const QString defaultValue = field.defaultValue.toString();
        if (!field.editable && !defaultValue.isEmpty() && !field.choices.contains(defaultValue))
        {
            combo->addItem(defaultValue);
        }
        combo->setObjectName(
            QStringLiteral("buildOption_%1_%2").arg(objectToken(optionPrefix()), objectToken(field.key)));
        QObject::connect(combo, &QComboBox::currentTextChanged, owner, [this](const QString&)
        {
            writeSettings();
        });
        editor = combo;
        break;
    }
    case SuBuildSettingKind::ToolchainChoice:
    case SuBuildSettingKind::InterpreterChoice:
    {
        auto* combo = new QComboBox { owner };
        combo->setObjectName(
            QStringLiteral("buildOption_%1_%2").arg(objectToken(optionPrefix()), objectToken(field.key)));
        combo->addItem(SuBuildSettingsPage::tr("System default (let the build system decide)"), QString());
        combo->setToolTip(field.toolTip);

        QObject::connect(combo, &QComboBox::currentIndexChanged, owner, [this, key = field.key](int)
        {
            for (OptionRow& row : options)
            {
                if (row.field.key == key)
                {
                    updateToolchainPreview(row);
                    break;
                }
            }
            writeSettings();
        });

        preview = new QLabel { owner };
        preview->setWordWrap(true);
        preview->setVisible(false);
        QFont previewFont = preview->font();
        previewFont.setItalic(true);
        previewFont.setPointSizeF(qMax(6.0, previewFont.pointSizeF() - 1.0));
        preview->setFont(previewFont);
        editor = combo;
        break;
    }
    case SuBuildSettingKind::StringList:
    case SuBuildSettingKind::File:
    case SuBuildSettingKind::Text:
    {
        auto* edit = new QLineEdit { owner };
        edit->setObjectName(
            QStringLiteral("buildOption_%1_%2").arg(objectToken(optionPrefix()), objectToken(field.key)));
        edit->setToolTip(field.toolTip);

        if (field.kind == SuBuildSettingKind::File)
        {
            auto* row = new QWidget { owner };
            auto* rowLayout = new QHBoxLayout { row };
            rowLayout->setContentsMargins(0, 0, 0, 0);
            rowLayout->setSpacing(4);
            rowLayout->addWidget(edit, 1);
            auto* browse = new QPushButton { SuBuildSettingsPage::tr("Browse..."), row };
            rowLayout->addWidget(browse);
            browseButton = browse;

            QObject::connect(browse, &QPushButton::clicked, owner, [this, edit, label = field.label]()
            {
                const QString chosen =
                    QFileDialog::getOpenFileName(owner, SuBuildSettingsPage::tr("Select %1").arg(label), edit->text());
                if (!chosen.isEmpty())
                {
                    edit->setText(chosen);
                }
            });
            editor = row;
        }
        else
        {
            editor = edit;
        }

        QObject::connect(edit, &QLineEdit::textChanged, owner, [this](const QString&)
        {
            writeSettings();
        });
        break;
    }
    }

    // A boolean reads as a checkbox with its label to the right, not as a separate left
    // label with a bare checkbox in the field column.
    form->addRow(field.kind == SuBuildSettingKind::Boolean ? QString {} : field.label, editor);
    options.append({ field, editor, preview, browseButton });
    if (preview)
    {
        form->addRow(QString {}, preview);
    }
}

void SuBuildSettingsPagePrivate::applyOptionValue(OptionRow& row, const QVariant& value)
{
    QWidget* editor = row.editor;
    if (!editor)
    {
        return;
    }

    switch (row.field.kind)
    {
    case SuBuildSettingKind::Boolean:
        if (auto* check = qobject_cast<QCheckBox*>(editor))
        {
            const QSignalBlocker blocker { check };
            check->setChecked(value.toBool());
        }
        break;
    case SuBuildSettingKind::Integer:
        if (auto* spin = qobject_cast<QSpinBox*>(editor))
        {
            const QSignalBlocker blocker { spin };
            spin->setValue(value.toInt());
        }
        break;
    case SuBuildSettingKind::Choice:
        if (auto* combo = qobject_cast<QComboBox*>(editor))
        {
            const QSignalBlocker blocker { combo };
            combo->setCurrentText(value.toString());
        }
        break;
    case SuBuildSettingKind::ToolchainChoice:
    case SuBuildSettingKind::InterpreterChoice:
        if (auto* combo = qobject_cast<QComboBox*>(editor))
        {
            const QSignalBlocker blocker { combo };
            const QString id = value.toString();
            int index = combo->findData(id);
            if (index < 0 && !id.isEmpty())
            {
                combo->addItem(id, id);
                index = combo->count() - 1;
            }
            combo->setCurrentIndex(index < 0 ? 0 : index);
        }
        break;
    case SuBuildSettingKind::StringList:
        if (auto* edit = lineEditOf(editor))
        {
            const QSignalBlocker blocker { edit };
            edit->setText(value.toStringList().join(QLatin1Char(' ')));
        }
        break;
    case SuBuildSettingKind::File:
    case SuBuildSettingKind::Text:
        if (auto* edit = lineEditOf(editor))
        {
            const QSignalBlocker blocker { edit };
            edit->setText(value.toString());
        }
        break;
    }
}

QVariant SuBuildSettingsPagePrivate::optionEditorValue(const OptionRow& row) const
{
    QWidget* editor = row.editor;
    if (!editor)
    {
        return {};
    }

    switch (row.field.kind)
    {
    case SuBuildSettingKind::Boolean:
        if (auto* check = qobject_cast<QCheckBox*>(editor))
        {
            return check->isChecked();
        }
        break;
    case SuBuildSettingKind::Integer:
        if (auto* spin = qobject_cast<QSpinBox*>(editor))
        {
            return spin->value();
        }
        break;
    case SuBuildSettingKind::Choice:
        if (auto* combo = qobject_cast<QComboBox*>(editor))
        {
            return combo->currentText();
        }
        break;
    case SuBuildSettingKind::ToolchainChoice:
    case SuBuildSettingKind::InterpreterChoice:
        if (auto* combo = qobject_cast<QComboBox*>(editor))
        {
            return combo->currentData().toString();
        }
        break;
    case SuBuildSettingKind::StringList:
        if (auto* edit = lineEditOf(editor))
        {
            return splitArguments(edit->text());
        }
        break;
    case SuBuildSettingKind::File:
    case SuBuildSettingKind::Text:
        if (auto* edit = lineEditOf(editor))
        {
            return edit->text();
        }
        break;
    }
    return {};
}

void SuBuildSettingsPagePrivate::updateToolStatus(const ToolRow& row)
{
    if (!row.status || !row.edit)
    {
        return;
    }

    switch (row.statusKind)
    {
    case ToolStatus::NotFound:
        row.status->setText(SuBuildSettingsPage::tr("Not found on PATH"));
        break;
    case ToolStatus::Detected:
        row.status->setText(row.detectedVersion.isEmpty() ?
                                SuBuildSettingsPage::tr("Detected: %1").arg(row.detectedPath) :
                                SuBuildSettingsPage::tr("Detected: %1 — %2")
                                    .arg(row.detectedVersion, row.detectedPath));
        break;
    case ToolStatus::Hint:
        row.status->setText(row.edit->text().isEmpty() ? SuBuildSettingsPage::tr("Use PATH") :
                                                         SuBuildSettingsPage::tr("Configured"));
        break;
    }
}

void SuBuildSettingsPagePrivate::updateToolchainPreview(OptionRow& row)
{
    if (!row.preview)
    {
        return;
    }

    if (row.field.kind == SuBuildSettingKind::InterpreterChoice)
    {
        const SuInterpreterEntry entry =
            SuInterpreterStore::entry(row.field.toolchainProviderId, optionEditorValue(row).toString());
        if (!entry.isValid())
        {
            row.preview->clear();
            row.preview->setVisible(false);
            return;
        }
        const QStringList arguments {
            SuBuildSettingsPage::tr("Interpreter: %1").arg(entry.executable),
            SuBuildSettingsPage::tr("Environment: %1%2").arg(
                entry.kind, entry.environmentPath.isEmpty() ? QString {} :
                                                                QStringLiteral(" at %1").arg(entry.environmentPath)),
        };
        row.preview->setText(arguments.join(QLatin1Char('\n')));
        row.preview->setVisible(true);
        return;
    }

    const SuCompilerEntry entry =
        SuCompilerStore::entry(row.field.toolchainProviderId, optionEditorValue(row).toString());
    if (!entry.isValid())
    {
        row.preview->clear();
        row.preview->setVisible(false);
        return;
    }

    QStringList arguments;
    if (descriptor.toolchainPreview)
    {
        arguments = descriptor.toolchainPreview(entry);
    }
    if (arguments.isEmpty())
    {
        arguments = { SuBuildSettingsPage::tr("C compiler: %1").arg(entry.cCompiler),
                      SuBuildSettingsPage::tr("C++ compiler: %1").arg(entry.cxxCompiler) };
    }
    row.preview->setText(arguments.join(QLatin1Char('\n')));
    row.preview->setVisible(true);
}

void SuBuildSettingsPagePrivate::refreshToolchainChoice(OptionRow& row)
{
    if (row.field.kind != SuBuildSettingKind::ToolchainChoice &&
        row.field.kind != SuBuildSettingKind::InterpreterChoice)
    {
        return;
    }

    auto* combo = qobject_cast<QComboBox*>(row.editor);
    if (!combo)
    {
        return;
    }

    // The Tool Chains page owns this list: it detects compilers when it loads and writes them to
    // SuCompilerStore. This page is usually built before that happens (the workspace page is
    // built at plugin start), so the items are re-read here - loadSettings() runs on every show -
    // instead of being captured once in addOptionRow(), which left the detected compilers
    // unselectable until the IDE restarted.
    const QString selected = combo->currentData().toString();
    const QSignalBlocker blocker { combo };
    combo->clear();
    combo->addItem(SuBuildSettingsPage::tr("System default (let the build system decide)"), QString());
    if (row.field.kind == SuBuildSettingKind::InterpreterChoice)
    {
        for (const SuInterpreterEntry& entry : SuInterpreterStore::entries(row.field.toolchainProviderId))
        {
            combo->addItem(entry.name, entry.id);
        }
    }
    else
    {
        for (const SuCompilerEntry& entry : SuCompilerStore::entries(row.field.toolchainProviderId))
        {
            combo->addItem(entry.name, entry.id);
        }
    }
    const int index = combo->findData(selected);
    combo->setCurrentIndex(index < 0 ? 0 : index);
}

void SuBuildSettingsPagePrivate::refreshToolchainChoices()
{
    for (OptionRow& row : options)
    {
        refreshToolchainChoice(row);
    }
}

void SuBuildSettingsPagePrivate::writeSettings()
{
    if (!projectScope)
    {
        QSettings store = owner->settings();
        for (const auto& row : options)
        {
            store.setValue(workspaceOptionKey(row.field.key), optionEditorValue(row));
        }
        for (const auto& row : tools)
        {
            store.setValue(workspaceToolKey(row.spec.id), row.edit->text());
        }
        return;
    }

    QSettings store = owner->settings();
    const bool overridden = override && override->isChecked();
    if (!overridden)
    {
        for (const auto& row : options)
        {
            store.remove(projectOptionKey(row.field.key));
        }
        for (const auto& row : tools)
        {
            store.remove(projectToolKey(row.spec.id));
        }
        return;
    }

    for (const auto& row : options)
    {
        store.setValue(projectOptionKey(row.field.key), optionEditorValue(row));
    }

    for (const auto& row : tools)
    {
        store.setValue(projectToolKey(row.spec.id), row.edit->text());
    }
}

void SuBuildSettingsPagePrivate::setFieldsEnabled(bool enabled)
{
    for (const auto& row : tools)
    {
        if (row.row)
        {
            row.row->setEnabled(enabled);
        }
    }
    for (const auto& row : options)
    {
        if (row.editor)
        {
            row.editor->setEnabled(enabled);
        }
    }
}

bool SuBuildSettingsPagePrivate::hasProjectOverride(QSettings& store) const
{
    for (const ToolRow& row : tools)
    {
        if (store.contains(projectToolKey(row.spec.id)))
        {
            return true;
        }
    }
    for (const OptionRow& row : options)
    {
        if (store.contains(projectOptionKey(row.field.key)))
        {
            return true;
        }
    }
    return false;
}

QString SuBuildSettingsPagePrivate::optionPrefix() const
{
    return QStringLiteral("%1/%2").arg(descriptor.toolchain ? QStringLiteral("toolchain") : QStringLiteral("build"),
                                       descriptor.namespaceId);
}

QString SuBuildSettingsPagePrivate::projectOptionKey(const QString& key) const
{
    return QStringLiteral("%1/%2").arg(optionPrefix(), key);
}

QString SuBuildSettingsPagePrivate::workspaceOptionKey(const QString& key) const
{
    return QStringLiteral("gusu/%1").arg(projectOptionKey(key));
}

QString SuBuildSettingsPagePrivate::projectToolKey(const QString& toolId) const
{
    return QStringLiteral("tools/%1").arg(toolId);
}

QString SuBuildSettingsPagePrivate::workspaceToolKey(const QString& toolId) const
{
    return QStringLiteral("gusu/tools/%1").arg(toolId);
}

QT_END_NAMESPACE
