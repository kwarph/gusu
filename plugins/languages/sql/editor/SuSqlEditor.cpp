// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuSqlEditor.h"

#include "SuDocumentSyntax.h"
#include "SuEditorActionIds.h"
#include "SuEditorThemeManager.h"
#include "SuHighlighter.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuLspEditorSupport.h"
#include "SuServices.h"
#include "SuSqlHighlighter.h"
#include "SuSqlOutlineModel.h"
#include "SuSqlOutlineProxyModel.h"
#include "SuSqlTreeSitter.h"
#include "SuTextViewer.h"
#include "SuTreeSitterHighlighter.h"
#include "SuViewportHighlighter.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

#include <QAction>
#include <QApplication>
#include <QEvent>
#include <QMenu>
#include <QTextDocument>

#include <memory>

QT_BEGIN_NAMESPACE

SuSqlEditor::SuSqlEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());

    // The lexical fallback is created while the document is still empty, so attaching it does
    // not schedule a full-document pass. The viewport driver takes over after the file loads.
    mHighlighter = new SuSqlHighlighter { document() };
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

    auto* definitionHandler = new QcwLambdaCommandHandler { this };
    definitionHandler->onExecute([this](const QVariantMap&)
    {
        if (mSupport)
        {
            mSupport->goToDefinition();
        }
    });
    definitionHandler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mDefinitionHandler = definitionHandler;

    auto* completionHandler = new QcwLambdaCommandHandler { this };
    completionHandler->onExecute([this](const QVariantMap&)
    {
        if (mSupport)
        {
            mSupport->triggerCompletion();
        }
    });
    completionHandler->onEnabled([this]()
    {
        auto* service = mSupport ? mSupport->languageService() : nullptr;
        return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
    });
    mCompletionHandler = completionHandler;

    const auto makeAction = [this](QcwCommandHandler* handler, const QString& text)
    {
        auto* action = new QAction { text, this };
        if (handler)
        {
            QObject::connect(action, &QAction::triggered, handler, [handler]()
            {
                handler->execute({});
            });
        }
        return action;
    };

    mDefinitionAction = makeAction(mDefinitionHandler, tr("Go to Definition"));
    mCompletionAction = makeAction(mCompletionHandler, tr("Complete Symbol"));
}

SuSqlEditor::~SuSqlEditor()
{
    if (mSupport)
    {
        QObject::disconnect(mSupport, nullptr, this, nullptr);
        delete mSupport;
        mSupport = nullptr;
    }
    SuHighlighter* highlighter = mHighlighter;
    mHighlighter = nullptr;
    delete highlighter;
}

void SuSqlEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)

    if (!mSupport)
    {
        mSupport = new SuLspEditorSupport { textDocument(), textViewer(), this };
    }
    auto* languageService = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Sql });
    mSupport->setLanguageService(languageService);
    mSupport->documentOpened();
    installSyntaxForDocument();
}

void SuSqlEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)

    // A historical snapshot is read-only and not attached to a language service.
    installSyntaxForDocument();
}

void SuSqlEditor::installSyntaxForDocument()
{
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suSqlTreeSitterLanguage()));
    installHighlighter();

    if (auto* viewer = textViewer())
    {
        viewer->setFoldPreviewHighlighter([](const QString& text)
        {
            return suSqlHighlightSnapshot(text);
        });
    }
}

void SuSqlEditor::installHighlighter()
{
    delete mViewportHighlighter;
    mViewportHighlighter = nullptr;

    bool treeSitterActive = false;
    auto* syntax = documentSyntax();
    if (syntax && syntax->isAvailable())
    {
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
    if (!treeSitterActive && !qobject_cast<SuSqlHighlighter*>(mHighlighter))
    {
        SuHighlighter* oldHighlighter = mHighlighter;
        mHighlighter = nullptr;
        delete oldHighlighter;
        mHighlighter = new SuSqlHighlighter { document() };
        QObject::disconnect(document(), nullptr, mHighlighter, nullptr);
    }
    if (qobject_cast<SuSqlHighlighter*>(mHighlighter))
    {
        mViewportHighlighter = new SuViewportHighlighter { mHighlighter, textViewer(), this };
        mViewportHighlighter->updateRangeNow();
    }
    applyThemeToHighlighter();
}

void SuSqlEditor::applyThemeToHighlighter()
{
    if (!mHighlighter)
    {
        mThemeDirty = false;
        return;
    }
    if (mViewportHighlighter)
    {
        mHighlighter->setThemeWithoutRehighlight(mTheme);
        mHighlighter->refreshVisibleBlocks();
    }
    else
    {
        mHighlighter->setTheme(mTheme);
    }
    mThemeDirty = false;
}

void SuSqlEditor::reloadTheme()
{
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

void SuSqlEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuSqlEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty)
    {
        applyThemeToHighlighter();
    }
}

SuOutlineProxyModel* SuSqlEditor::createOutlineModel()
{
    auto* proxy = new SuSqlOutlineProxyModel { this };
    auto* symbols = new SuSqlOutlineModel { this, proxy };
    proxy->setSourceModel(symbols);
    proxy->setSymbolModel(symbols);
    proxy->setEditor(this);
    return proxy;
}

QHash<QString, QcwCommandHandler*> SuSqlEditor::commandHandlers() const
{
    QHash<QString, QcwCommandHandler*> handlers = SuTextEditor::commandHandlers();
    if (mDefinitionHandler)
    {
        handlers.insert(QString(SuEditorActionIds::GoToDefinition), mDefinitionHandler);
    }
    if (mCompletionHandler)
    {
        handlers.insert(QString(SuEditorActionIds::Completion), mCompletionHandler);
    }
    return handlers;
}

void SuSqlEditor::populateContextMenu(QMenu* menu)
{
    SuTextEditor::populateContextMenu(menu);
    if (!menu)
    {
        return;
    }

    const auto effectiveShortcut = [this](const QString& commandId, const QKeySequence& fallback)
    {
        QcwWindow* window = owningWindow();
        QAction* commandAction = window ? window->commandAction(commandId) : nullptr;
        return commandAction ? commandAction->shortcut() : fallback;
    };
    const auto addCommand = [menu, &effectiveShortcut](QAction* action, QcwCommandHandler* handler,
                                                       const QString& commandId, const QKeySequence& fallback)
    {
        if (!action || !handler)
        {
            return;
        }
        action->setShortcut(effectiveShortcut(commandId, fallback));
        action->setShortcutContext(Qt::WidgetShortcut);
        action->setEnabled(handler->isEnabled());
        menu->addAction(action);
    };

    menu->addSeparator();
    addCommand(mDefinitionAction, mDefinitionHandler, QString(SuEditorActionIds::GoToDefinition),
               QKeySequence { QStringLiteral("F12") });
    addCommand(mCompletionAction, mCompletionHandler, QString(SuEditorActionIds::Completion),
               QKeySequence { QStringLiteral("Ctrl+Space") });
}

void SuSqlEditor::retranslateUi()
{
    SuTextEditor::retranslateUi();

    if (mDefinitionAction)
    {
        mDefinitionAction->setText(tr("Go to Definition"));
    }
    if (mCompletionAction)
    {
        mCompletionAction->setText(tr("Complete Symbol"));
    }
}

QT_END_NAMESPACE
