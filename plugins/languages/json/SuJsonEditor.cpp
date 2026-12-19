// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuJsonEditor.h"

#include "SuJsonTreeSitter.h"

#include "SuDocumentSyntax.h"
#include "SuEditorThemeManager.h"
#include "SuHighlighter.h"
#include "SuJsonHighlighter.h"
#include "SuTreeSitterHighlighter.h"
#include "SuTextViewer.h"
#include "SuViewportHighlighter.h"

#include <QApplication>
#include <QEvent>
#include <QTextDocument>

#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

SuJsonEditor::SuJsonEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());

    // The lexical fallback is created while the document is still empty. QSyntaxHighlighter
    // schedules a full document pass when it is attached to a non-empty document; creating it
    // before the load and managing the viewport pass ourselves avoids that pass for large JSON.
    // The automatic contentsChange reformat is disconnected for the same reason.
    mHighlighter = new SuJsonHighlighter { document() };
    QObject::disconnect(document(), nullptr, mHighlighter, nullptr);
    mHighlighter->setThemeWithoutRehighlight(mTheme);
    QObject::connect(document(), &QTextDocument::contentsChange, this, [this](int, int, int)
    {
        if (mHighlighter)
        {
            mHighlighter->invalidateViewportFormatCache();
        }
        if (mViewportHighlighter)
        {
            mViewportHighlighter->scheduleRefresh();
        }
    });

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorThemeManager::ChangedTopic), this, [this](const QVariantMap&)
        {
            reloadTheme();
        });
    }
}

SuJsonEditor::~SuJsonEditor()
{
    SuHighlighter* highlighter = mHighlighter;
    mHighlighter = nullptr;
    delete highlighter;
}

void SuJsonEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuJsonEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuJsonEditor::installSyntaxForDocument()
{
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suJsonTreeSitterLanguage()));
    installHighlighter();

    if (auto* viewer = textViewer())
    {
        viewer->setFoldPreviewHighlighter([](const QString& text)
        {
            return suJsonHighlightSnapshot(text);
        });
    }
}

void SuJsonEditor::installHighlighter()
{
    delete mViewportHighlighter;
    mViewportHighlighter = nullptr;

    bool treeSitterActive = false;
    auto* syntax = documentSyntax();
    if (syntax && syntax->isAvailable())
    {
        // A tree-sitter pass is required before the highlighter is framed as a tree-sitter one;
        // the constructor's lexical fallback is only for the capped/no-grammar case.
        SuHighlighter* oldHighlighter = mHighlighter;
        mHighlighter = nullptr;
        delete oldHighlighter;
        auto* candidate = new SuTreeSitterHighlighter { document(), syntax };
        if (candidate->isAvailable())
        {
            mHighlighter = candidate;
            treeSitterActive = true;
        }
        else
        {
            delete candidate;
        }
    }
    if (!treeSitterActive && !qobject_cast<SuJsonHighlighter*>(mHighlighter))
    {
        SuHighlighter* oldHighlighter = mHighlighter;
        mHighlighter = nullptr;
        delete oldHighlighter;
        mHighlighter = new SuJsonHighlighter { document() };
        QObject::disconnect(document(), nullptr, mHighlighter, nullptr);
    }
    if (qobject_cast<SuJsonHighlighter*>(mHighlighter))
    {
        mViewportHighlighter = new SuViewportHighlighter { mHighlighter, textViewer(), this };
        mViewportHighlighter->updateRangeNow();
    }
    applyThemeToHighlighter();
}

void SuJsonEditor::applyThemeToHighlighter()
{
    if (!mHighlighter)
    {
        mThemeDirty = false;
        return;
    }
    if (mViewportHighlighter)
    {
        // The stateless fallback has no document-wide state to establish; a full rehighlight
        // would format every block. Refresh only the current viewport range instead.
        mHighlighter->setThemeWithoutRehighlight(mTheme);
        mHighlighter->refreshVisibleBlocks();
    }
    else
    {
        mHighlighter->setTheme(mTheme);
    }
    mThemeDirty = false;
}

void SuJsonEditor::reloadTheme()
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
        applyThemeToHighlighter();
    }
    else
    {
        mThemeDirty = true;
    }
}

void SuJsonEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuJsonEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty)
    {
        applyThemeToHighlighter();
    }
}

QT_END_NAMESPACE
