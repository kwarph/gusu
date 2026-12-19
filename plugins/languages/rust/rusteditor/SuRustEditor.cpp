// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuRustEditor.h"

#include "SuDocument.h"
#include "SuDocumentSyntax.h"
#include "SuEditorActionIds.h"
#include "SuEditorThemeManager.h"
#include "SuHighlighter.h"
#include "SuLanguageIds.h"
#include "SuLanguageService.h"
#include "SuLspEditorSupport.h"
#include "SuLspConversions.h"
#include "SuRustHighlighter.h"
#include "SuRustOutlineModel.h"
#include "SuRustOutlineProxyModel.h"
#include "SuRustSnapshotHighlighter.h"
#include "SuRustTreeSitter.h"
#include "SuServices.h"
#include "SuTypeHierarchyTypes.h"
#include "SuTextViewer.h"

#include <QcwLambdaCommandHandler.h>
#include <QcwTopicService.h>
#include <QcwWindow.h>

#include <QApplication>
#include <QEvent>
#include <QMenu>

#include <functional>
#include <memory>

QT_BEGIN_NAMESPACE

SuRustEditor::SuRustEditor(QWidget* parent) :
    SuTextEditor { parent }
{
    mTheme = SuEditorTheme::fromPalette(palette());
    installHighlighter();

    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->subscribe(QString(SuEditorThemeManager::ChangedTopic), this, [this](const QVariantMap&)
        {
            reloadTheme();
        });
    }

    const auto makeHandler = [this](const std::function<void()>& action)
    {
        auto* handler = new QcwLambdaCommandHandler { this };
        handler->onExecute([action](const QVariantMap&)
        {
            action();
        });
        handler->onEnabled([this]()
        {
            auto* service = mSupport ? mSupport->languageService() : nullptr;
            return service != nullptr && service->isAvailable() && mSupport->isSynchronizing();
        });
        return handler;
    };

    mDefinitionHandler = makeHandler([this]()
    {
        mSupport->goToDefinition();
    });
    mCompletionHandler = makeHandler([this]()
    {
        mSupport->triggerCompletion();
    });
    mReferencesHandler = makeHandler([this]()
    {
        mSupport->findReferences();
    });
    mTypeHierarchyHandler = makeHandler([this]()
    {
        requestTypeHierarchy();
    });
    mRenameHandler = makeHandler([this]()
    {
        mSupport->renameSymbol();
    });
    mCodeActionsHandler = makeHandler([this]()
    {
        mSupport->showCodeActions();
    });
    mFormatHandler = makeHandler([this]()
    {
        if (selectedText().isEmpty())
        {
            mSupport->formatDocument();
        }
        else
        {
            mSupport->formatSelection();
        }
    });
}

SuRustEditor::~SuRustEditor()
{
    if (mSupport)
    {
        QObject::disconnect(mSupport, nullptr, this, nullptr);
        delete mSupport;
        mSupport = nullptr;
    }
    delete mHighlighter;
    mHighlighter = nullptr;
}

void SuRustEditor::setLanguageContextPath(const QString& path)
{
    mLanguageContextPath = path;
}

void SuRustEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)

    if (!mSupport)
    {
        mSupport = new SuLspEditorSupport { textDocument(), textViewer(), this };
        QObject::connect(mSupport, &SuLspEditorSupport::occurrencesReady, this,
                         [this](const QList<SuDocumentHighlight>& highlights)
        {
            setSemanticOccurrences(highlights);
        });
    }

    auto* languageService = SuServices::get<SuLanguageService>(QString { SuLanguageIds::Rust });
    mSupport->setContextPath(mLanguageContextPath);
    mSupport->setLanguageService(languageService);
    setOccurrenceMode(languageService ? SuTextEditor::SuOccurrenceMode::Semantic :
                                        SuTextEditor::SuOccurrenceMode::Lexical);
    mSupport->documentOpened();
    installSyntaxForDocument();
}

void SuRustEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)

    // A historical snapshot is read-only and deliberately not attached to a language service.
    setOccurrenceMode(SuTextEditor::SuOccurrenceMode::Lexical);
    installSyntaxForDocument();
}

void SuRustEditor::installSyntaxForDocument()
{
    delete mHighlighter;
    mHighlighter = nullptr;
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suRustTreeSitterLanguage()));
    installHighlighter();

    if (auto* viewer = textViewer())
    {
        viewer->setFoldPreviewHighlighter([](const QString& text)
        {
            return suRustHighlightSnapshot(text);
        });
    }
}

void SuRustEditor::installHighlighter()
{
    delete mHighlighter;
    mHighlighter = nullptr;

    auto* syntax = documentSyntax();
    if (!syntax || !syntax->isAvailable())
    {
        return;
    }

    auto* candidate = new SuRustHighlighter { document(), syntax };
    if (candidate->isAvailable())
    {
        mHighlighter = candidate;
        mHighlighter->setTheme(mTheme);
        mThemeDirty = false;
    }
    else
    {
        delete candidate;
    }
}

void SuRustEditor::reloadTheme()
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
        mHighlighter->setTheme(mTheme);
        mThemeDirty = false;
    }
    else
    {
        mThemeDirty = true;
    }
}

void SuRustEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuRustEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty && mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
    }
    mThemeDirty = false;
}

SuOutlineProxyModel* SuRustEditor::createOutlineModel()
{
    auto* proxy = new SuRustOutlineProxyModel { this };
    auto* symbols = new SuRustOutlineModel { this, proxy };
    proxy->setSourceModel(symbols);
    proxy->setSymbolModel(symbols);
    proxy->setEditor(this);
    return proxy;
}

void SuRustEditor::populateContextMenu(QMenu* menu)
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

    const auto addCommand = [menu, this, &effectiveShortcut](QcwCommandHandler* handler, const QString& commandId,
                                                             const QString& text, const QKeySequence& fallback,
                                                             bool allowReadOnly = true)
    {
        if (!handler)
        {
            return;
        }

        QAction* action = menu->addAction(text);
        action->setShortcut(effectiveShortcut(commandId, fallback));
        action->setShortcutContext(Qt::WidgetShortcut);
        action->setEnabled(handler->isEnabled() && (allowReadOnly || !textDocument()->isReadOnly()));
        QObject::connect(action, &QAction::triggered, handler, [handler]()
        {
            handler->execute({});
        });
    };

    menu->addSeparator();
    addCommand(mDefinitionHandler, QString(SuEditorActionIds::GoToDefinition), tr("Go to Definition"),
               QKeySequence { QStringLiteral("F12") });
    addCommand(mReferencesHandler, QString(SuEditorActionIds::FindReferences), tr("Find References"),
               QKeySequence { QStringLiteral("Shift+F12") });
    addCommand(mTypeHierarchyHandler, QString(SuEditorActionIds::TypeHierarchy), tr("Open Type Hierarchy"),
               QKeySequence { Qt::Key_F4 });
    addCommand(mCompletionHandler, QString(SuEditorActionIds::Completion), tr("Complete Symbol"),
               QKeySequence { QStringLiteral("Ctrl+Space") });
    addCommand(mRenameHandler, QString(SuEditorActionIds::Rename), tr("Rename Symbol..."),
               QKeySequence { QStringLiteral("F2") }, false);
    addCommand(mCodeActionsHandler, QString(SuEditorActionIds::CodeActions), tr("Code Actions..."),
               QKeySequence { QStringLiteral("Ctrl+.") });
    menu->addSeparator();
    addCommand(mFormatHandler, QString(SuEditorActionIds::Format), tr("Format"),
               QKeySequence { QStringLiteral("Ctrl+Shift+I") }, false);
}

void SuRustEditor::requestTypeHierarchy()
{
    if (!mSupport || !mSupport->languageService() || !mSupport->languageService()->isAvailable() ||
        !mSupport->isSynchronizing())
    {
        return;
    }

    const QString path = filePath();
    if (path.isEmpty())
    {
        return;
    }
    auto* window = owningWindow();
    if (!window)
    {
        return;
    }

    const int offset = textViewer() ? textViewer()->textCursor().position() : 0;
    const SuTextPosition position =
        SuLspConversions::textPosition(textDocument() ? textDocument()->document() : nullptr, offset);

    QVariantMap payload;
    payload.insert(QString(SuTypeHierarchyTypes::Path), path);
    payload.insert(QString(SuTypeHierarchyTypes::Line), position.line);
    payload.insert(QString(SuTypeHierarchyTypes::Character), position.character);
    window->revealViewOfType(QString(SuTypeHierarchyTypes::View));
    if (auto* topics = window->topicService())
    {
        topics->publish(QString(SuTypeHierarchyTypes::RequestTopic), payload);
    }
}

QHash<QString, QcwCommandHandler*> SuRustEditor::commandHandlers() const
{
    QHash<QString, QcwCommandHandler*> handlers = SuTextEditor::commandHandlers();
    const auto add = [&handlers](QcwCommandHandler* handler, QLatin1String id)
    {
        if (handler)
        {
            handlers.insert(QString(id), handler);
        }
    };
    add(mDefinitionHandler, SuEditorActionIds::GoToDefinition);
    add(mCompletionHandler, SuEditorActionIds::Completion);
    add(mReferencesHandler, SuEditorActionIds::FindReferences);
    add(mTypeHierarchyHandler, SuEditorActionIds::TypeHierarchy);
    add(mRenameHandler, SuEditorActionIds::Rename);
    add(mCodeActionsHandler, SuEditorActionIds::CodeActions);
    add(mFormatHandler, SuEditorActionIds::Format);
    return handlers;
}

QT_END_NAMESPACE
