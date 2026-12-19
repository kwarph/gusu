// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuXmlEditor.h"

#include "SuXmlTreeSitter.h"

#include "SuDocumentSyntax.h"
#include "SuEditorThemeManager.h"
#include "SuHighlighter.h"
#include "SuTreeSitterHighlighter.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QEvent>
#include <QTextDocument>

#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

SuXmlEditor::SuXmlEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorThemeManager::ChangedTopic), this, [this](const QVariantMap&)
        {
            reloadTheme();
        });
    }
}

SuXmlEditor::~SuXmlEditor()
{
    SuHighlighter* highlighter = mHighlighter;
    mHighlighter = nullptr;
    delete highlighter;
}

void SuXmlEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuXmlEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuXmlEditor::installSyntaxForDocument()
{
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suXmlTreeSitterLanguage()));
    installHighlighter();

    if (auto* viewer = textViewer())
    {
        viewer->setFoldPreviewHighlighter([](const QString& text)
        {
            return suXmlHighlightSnapshot(text);
        });
    }
}

void SuXmlEditor::installHighlighter()
{
    delete mHighlighter;
    mHighlighter = nullptr;

    auto* syntax = documentSyntax();
    if (!syntax || !syntax->isAvailable())
    {
        return;
    }
    auto* candidate = new SuTreeSitterHighlighter { document(), syntax };
    if (!candidate->isAvailable())
    {
        delete candidate;
        return;
    }
    mHighlighter = candidate;
    mHighlighter->setTheme(mTheme);
    mThemeDirty = false;
}

void SuXmlEditor::reloadTheme()
{
    // The viewer palette is overwritten by the editor theme, so the UI palette is the source.
    mTheme = SuEditorTheme::fromPalette(QApplication::palette());
    if (auto* viewer = textViewer())
    {
        viewer->setEditorTheme(mTheme);
    }
    if (!mHighlighter)
    {
        return;
    }
    if (isVisible())
    {
        mHighlighter->setTheme(mTheme);
        mThemeDirty = false;
    }
    else
    {
        mThemeDirty = true;
    }
}

void SuXmlEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuXmlEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty && mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
        mThemeDirty = false;
    }
}

QT_END_NAMESPACE
