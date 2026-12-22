// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCppTemplatesPreferencesPage.h"

#include "SuCppTemplates.h"

#include <QFontDatabase>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

QT_BEGIN_NAMESPACE

namespace
{
QPlainTextEdit* makeTemplateEditor(QWidget* parent, const QString& objectName)
{
    auto* editor = new QPlainTextEdit { parent };
    editor->setObjectName(objectName);
    editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    editor->setTabChangesFocus(true);
    editor->setMinimumHeight(120);
    return editor;
}

QGroupBox* makeGroup(const QString& title, QPlainTextEdit* editor, QPushButton* restore, QWidget* parent)
{
    auto* group = new QGroupBox { title, parent };
    auto* layout = new QVBoxLayout { group };
    layout->setSpacing(6);
    layout->addWidget(editor, 1);
    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(restore);
    layout->addLayout(buttons);
    return group;
}
} // namespace

SuCppTemplatesPreferencesPage::SuCppTemplatesPreferencesPage(QWidget* parent) :
    SuPreferencesPage { parent },
    mClassHeader { makeTemplateEditor(this, QStringLiteral("cppTemplateClassHeader")) },
    mClassSource { makeTemplateEditor(this, QStringLiteral("cppTemplateClassSource")) },
    mHeaderFile { makeTemplateEditor(this, QStringLiteral("cppTemplateHeaderFile")) },
    mSourceFile { makeTemplateEditor(this, QStringLiteral("cppTemplateSourceFile")) },
    mRestoreClassHeader { new QPushButton { tr("Restore Default"), this } },
    mRestoreClassSource { new QPushButton { tr("Restore Default"), this } },
    mRestoreHeaderFile { new QPushButton { tr("Restore Default"), this } },
    mRestoreSourceFile { new QPushButton { tr("Restore Default"), this } },
    mHint { new QLabel { this } }
{
    auto* layout = new QVBoxLayout { this };
    layout->setContentsMargins(9, 9, 9, 9);
    layout->setSpacing(9);

    mHint->setWordWrap(true);
    mHint->setText(tr("Placeholders: %1. An empty template falls back to the built-in one.")
                       .arg(SuCppTemplates::placeholderNames().join(QStringLiteral(", "))));

    layout->addWidget(mHint);
    mClassHeaderGroup = makeGroup(tr("C++ Class &header"), mClassHeader, mRestoreClassHeader, this);
    mClassSourceGroup = makeGroup(tr("C++ Class &source"), mClassSource, mRestoreClassSource, this);
    mHeaderFileGroup = makeGroup(tr("C/C++ &Header File"), mHeaderFile, mRestoreHeaderFile, this);
    mSourceFileGroup = makeGroup(tr("C/C++ &Source File"), mSourceFile, mRestoreSourceFile, this);
    layout->addWidget(mClassHeaderGroup);
    layout->addWidget(mClassSourceGroup);
    layout->addWidget(mHeaderFileGroup);
    layout->addWidget(mSourceFileGroup);
    layout->addStretch(1);

    const auto connectTemplate = [this](QPlainTextEdit* editor, const QString& key, QPushButton* restore)
    {
        QObject::connect(editor, &QPlainTextEdit::textChanged, this, [this, editor, key]()
        {
            writeTemplate(key, editor);
        });
        QObject::connect(restore, &QPushButton::clicked, this, [this, editor, key]()
        {
            restoreTemplate(key, editor);
        });
    };

    connectTemplate(mClassHeader, QString(SuCppTemplates::ClassHeaderKey), mRestoreClassHeader);
    connectTemplate(mClassSource, QString(SuCppTemplates::ClassSourceKey), mRestoreClassSource);
    connectTemplate(mHeaderFile, QString(SuCppTemplates::HeaderFileKey), mRestoreHeaderFile);
    connectTemplate(mSourceFile, QString(SuCppTemplates::SourceFileKey), mRestoreSourceFile);

    loadSettings();
}

void SuCppTemplatesPreferencesPage::retranslateUi()
{
    mHint->setText(tr("Placeholders: %1. An empty template falls back to the built-in one.")
                       .arg(SuCppTemplates::placeholderNames().join(QStringLiteral(", "))));
    mClassHeaderGroup->setTitle(tr("C++ Class &header"));
    mClassSourceGroup->setTitle(tr("C++ Class &source"));
    mHeaderFileGroup->setTitle(tr("C/C++ &Header File"));
    mSourceFileGroup->setTitle(tr("C/C++ &Source File"));
    mRestoreClassHeader->setText(tr("Restore Default"));
    mRestoreClassSource->setText(tr("Restore Default"));
    mRestoreHeaderFile->setText(tr("Restore Default"));
    mRestoreSourceFile->setText(tr("Restore Default"));
}

QString SuCppTemplatesPreferencesPage::settingsGroup() const
{
    return QStringLiteral("cpp/file-templates");
}

QString SuCppTemplatesPreferencesPage::name() const
{
    return tr("File Templates");
}

bool SuCppTemplatesPreferencesPage::matchesFilter(const QString& filterText) const
{
    return QStringList { name(),
                         tr("Class header"),
                         tr("Class source"),
                         tr("Header file"),
                         tr("Source file"),
                         mHint->text() }
        .join(QLatin1Char(' '))
        .contains(filterText, Qt::CaseInsensitive);
}

void SuCppTemplatesPreferencesPage::restoreDefaults()
{
    for (const QLatin1String& key : { SuCppTemplates::ClassHeaderKey, SuCppTemplates::ClassSourceKey,
                                      SuCppTemplates::HeaderFileKey, SuCppTemplates::SourceFileKey })
    {
        SuCppTemplates::setText(QString(key), {});
    }
    loadSettings();
}

void SuCppTemplatesPreferencesPage::loadSettings()
{
    const auto load = [](QPlainTextEdit* editor, const QString& key)
    {
        const QSignalBlocker blocker { editor };
        editor->setPlainText(SuCppTemplates::text(key));
    };

    load(mClassHeader, QString(SuCppTemplates::ClassHeaderKey));
    load(mClassSource, QString(SuCppTemplates::ClassSourceKey));
    load(mHeaderFile, QString(SuCppTemplates::HeaderFileKey));
    load(mSourceFile, QString(SuCppTemplates::SourceFileKey));
}

void SuCppTemplatesPreferencesPage::writeTemplate(const QString& key, const QPlainTextEdit* editor)
{
    // The built-in text equals the editor content only right after loadSettings(); writing it
    // back would store a pointless override, so compare against the default first.
    const QString text = editor->toPlainText();
    if (text == SuCppTemplates::defaultText(key))
    {
        SuCppTemplates::setText(key, {});
        return;
    }
    SuCppTemplates::setText(key, text);
}

void SuCppTemplatesPreferencesPage::restoreTemplate(const QString& key, QPlainTextEdit* editor)
{
    SuCppTemplates::setText(key, {});
    const QSignalBlocker blocker { editor };
    editor->setPlainText(SuCppTemplates::defaultText(key));
}

QT_END_NAMESPACE
