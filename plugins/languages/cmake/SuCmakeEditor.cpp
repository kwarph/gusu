// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuCmakeEditor.h"

#include "SuCmakeFileModel.h"
#include "SuCmakeHighlighter.h"
#include "SuCmakeOutlineModel.h"
#include "SuCmakeOutlineProxyModel.h"
#include "SuCmakeTreeSitter.h"

#include "SuBuildService.h"
#include "SuBuildSettings.h"
#include "SuBuildTypes.h"
#include "SuDocumentSyntax.h"
#include "SuEditorActionIds.h"
#include "SuEditorService.h"
#include "SuEditorThemeManager.h"
#include "SuHighlighter.h"
#include "SuProject.h"
#include "SuProjectCreator.h"
#include "SuProjectManager.h"
#include "SuServices.h"
#include "SuTreeSitterHighlighter.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPalette>
#include <QTextDocument>
#include <QTimer>

#include <QcwLambdaCommandHandler.h>
#include <QcwPluginManager.h>
#include <QcwTopicService.h>

QT_BEGIN_NAMESPACE

namespace
{

/// The settings the synchronizer and the configure trigger share with the CMake build page.
constexpr QLatin1String CmakeSettingPrefix { "build/cmake" };
constexpr QLatin1String ManageBuildFilesKey { "manageBuildFiles" };
constexpr QLatin1String ConfigureAfterSaveKey { "configureAfterSave" };

bool isCmakeBuildFile(const QString& path)
{
    // *.cmake.in files are configure_file templates, not active build files, so editing one
    // does not schedule a configure.
    const QFileInfo info { path };
    return info.fileName() == QLatin1String("CMakeLists.txt") ||
           info.suffix().compare(QLatin1String("cmake"), Qt::CaseInsensitive) == 0;
}

} // namespace

SuCmakeEditor::SuCmakeEditor(QWidget* parent) :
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

    mOutlineTimer = new QTimer { this };
    mOutlineTimer->setSingleShot(true);
    mOutlineTimer->setInterval(300);
    connect(mOutlineTimer, &QTimer::timeout, this, [this]()
    {
        if (mOutlineProxy && mOutlineProxy->isActive())
        {
            mOutlineProxy->refresh();
        }
    });

    mConfigureTimer = new QTimer { this };
    mConfigureTimer->setSingleShot(true);
    mConfigureTimer->setInterval(700);
    connect(mConfigureTimer, &QTimer::timeout, this, [this]()
    {
        runConfigure();
    });

    if (auto* viewport = textViewer() ? textViewer()->viewportWidget() : nullptr)
    {
        viewport->installEventFilter(this);
    }

    auto* definition = new QcwLambdaCommandHandler { this };
    definition->onExecute([this](const QVariantMap&)
    {
        openLinkAt(currentOffset());
    });
    definition->onEnabled([this]()
    {
        return !isSnapshot() && linkAt(currentOffset()).has_value();
    });
    mDefinitionHandler = definition;

    if (document())
    {
        connect(document(), &QTextDocument::contentsChanged, this, [this]()
        {
            if (mOutlineProxy)
            {
                mOutlineTimer->start();
            }
        });
    }
}

SuCmakeEditor::~SuCmakeEditor()
{
    delete mHighlighter;
    mHighlighter = nullptr;
}

const SuCmakeFileModel& SuCmakeEditor::parsedFileModel() const
{
    const int revision = document() ? document()->revision() : -1;
    if (!mFileModel || mFileModelRevision != revision)
    {
        mFileModel = std::make_unique<SuCmakeFileModel>(text());
        mFileModelRevision = revision;
    }
    return *mFileModel;
}

void SuCmakeEditor::documentOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuCmakeEditor::documentSnapshotOpened(const QString& path)
{
    Q_UNUSED(path)
    installSyntaxForDocument();
}

void SuCmakeEditor::installSyntaxForDocument()
{
    delete mHighlighter;
    mHighlighter = nullptr;
    setDocumentSyntax(std::make_unique<SuDocumentSyntax>(document(), suCmakeTreeSitterLanguage()));
    installHighlighter();

    textViewer()->setFoldPreviewHighlighter([](const QString& text)
    {
        return suCmakeHighlightSnapshot(text);
    });

    if (mOutlineProxy)
    {
        mOutlineProxy->refresh();
    }
}

void SuCmakeEditor::installHighlighter()
{
    delete mHighlighter;
    mHighlighter = nullptr;

    auto* syntax = documentSyntax();
    if (!syntax || !syntax->isAvailable())
    {
        return;
    }
    auto* candidate = new SuCmakeHighlighter { document(), syntax };
    if (!candidate->isAvailable())
    {
        delete candidate;
        return;
    }
    mHighlighter = candidate;
    mHighlighter->setTheme(mTheme);
    mThemeDirty = false;
}

void SuCmakeEditor::reloadTheme()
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

void SuCmakeEditor::changeEvent(QEvent* event)
{
    SuTextEditor::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        reloadTheme();
    }
}

void SuCmakeEditor::showEvent(QShowEvent* event)
{
    SuTextEditor::showEvent(event);
    if (mThemeDirty && mHighlighter)
    {
        mHighlighter->setTheme(mTheme);
    }
    mThemeDirty = false;
}

SuOutlineProxyModel* SuCmakeEditor::createOutlineModel()
{
    auto* proxy = new SuCmakeOutlineProxyModel { this };
    auto* symbols = new SuCmakeOutlineModel { this };
    proxy->setSourceModel(symbols);
    proxy->setSymbolModel(symbols);
    proxy->setEditor(this);
    mOutlineProxy = proxy;
    mOutlineModel = symbols;
    return proxy;
}

void SuCmakeEditor::toggleLineComment()
{
    toggleSelectedLines(QStringLiteral("#"));
}

void SuCmakeEditor::toggleEndOfLineComment()
{
    toggleSelectedLineEnds(QStringLiteral("#"));
}

QHash<QString, QcwCommandHandler*> SuCmakeEditor::commandHandlers() const
{
    QHash<QString, QcwCommandHandler*> handlers = SuTextEditor::commandHandlers();
    if (mDefinitionHandler)
    {
        handlers.insert(QString(SuEditorActionIds::GoToDefinition), mDefinitionHandler);
    }
    return handlers;
}

std::optional<SuCmakeEditor::Link> SuCmakeEditor::linkAt(int offset) const
{
    if (offset < 0 || isSnapshot())
    {
        return std::nullopt;
    }
    const QString buildFile = filePath();
    if (buildFile.isEmpty())
    {
        return std::nullopt;
    }

    const std::optional<SuCmakeReference> reference = parsedFileModel().referenceAt(offset);
    if (!reference || reference->value.isEmpty())
    {
        return std::nullopt;
    }
    // Variables, generator expressions and configure_file placeholders need a configured build
    // to resolve; this editor opens only what is written literally.
    if (reference->value.contains(QLatin1String("${")) || reference->value.contains(QLatin1String("$<")) ||
        reference->value.contains(QLatin1Char('@')) || reference->value.contains(QLatin1Char(';')))
    {
        return std::nullopt;
    }

    const QDir base { QFileInfo { buildFile }.absolutePath() };
    QString path = QDir::cleanPath(base.filePath(reference->value));
    if (reference->kind == SuCmakeReference::Kind::Directory)
    {
        if (!QFileInfo { path }.isDir())
        {
            return std::nullopt;
        }
        path = QDir { path }.filePath(QStringLiteral("CMakeLists.txt"));
    }
    if (!QFileInfo { path }.isFile())
    {
        return std::nullopt;
    }

    Link link;
    link.path = path;
    link.start = reference->start;
    link.end = reference->end;
    return link;
}

bool SuCmakeEditor::openLinkAt(int offset)
{
    const std::optional<Link> link = linkAt(offset);
    if (!link)
    {
        return false;
    }
    auto* service = SuServices::get<SuEditorService>();
    if (!service)
    {
        return false;
    }
    service->openFile(this, link->path);
    return true;
}

void SuCmakeEditor::updateLinkHover(int offset, bool controlPressed)
{
    const std::optional<Link> link = controlPressed ? linkAt(offset) : std::nullopt;
    if (!link)
    {
        clearLinkHover();
        return;
    }

    auto* viewer = textViewer();
    if (!viewer)
    {
        return;
    }
    if (!mLinkHoverActive || link->start != mLinkHoverStart || link->end != mLinkHoverEnd)
    {
        QColor color = viewer->palette().color(QPalette::Link);
        if (!color.isValid())
        {
            color = viewer->palette().color(QPalette::Highlight);
        }
        SuTextDecoration decoration;
        decoration.start = link->start;
        decoration.length = link->end - link->start;
        decoration.foreground = color;
        decoration.underline = SuUnderlineStyle::Single;
        decoration.underlineColor = color;
        viewer->setDecorations(QStringLiteral("cmake/link-hover"), { decoration });
        mLinkHoverStart = link->start;
        mLinkHoverEnd = link->end;
    }
    if (!mLinkHoverActive)
    {
        mLinkHoverCursor = viewer->viewportWidget()->cursor();
        mLinkHoverActive = true;
    }
    viewer->viewportWidget()->setCursor(Qt::PointingHandCursor);
}

void SuCmakeEditor::clearLinkHover()
{
    if (!mLinkHoverActive)
    {
        return;
    }
    mLinkHoverActive = false;
    mLinkHoverStart = -1;
    mLinkHoverEnd = -1;
    if (auto* viewer = textViewer())
    {
        viewer->clearDecorations(QStringLiteral("cmake/link-hover"));
        if (auto* viewport = viewer->viewportWidget())
        {
            viewport->setCursor(mLinkHoverCursor);
        }
    }
}

bool SuCmakeEditor::eventFilter(QObject* watched, QEvent* event)
{
    auto* viewer = textViewer();
    if (viewer && watched == viewer->viewportWidget())
    {
        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton && mouse->modifiers().testFlag(Qt::ControlModifier) &&
                openLinkAt(viewer->positionAt(mouse->position().toPoint())))
            {
                clearLinkHover();
                return true;
            }
            break;
        }
        case QEvent::MouseMove:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            updateLinkHover(viewer->positionAt(mouse->position().toPoint()),
                            mouse->modifiers().testFlag(Qt::ControlModifier));
            break;
        }
        case QEvent::Leave:
        case QEvent::Wheel:
            // The modifier may still be held; the next move re-evaluates the hover.
            clearLinkHover();
            break;
        default:
            break;
        }
    }
    return SuTextEditor::eventFilter(watched, event);
}

void SuCmakeEditor::documentSaved(const QString& path)
{
    if (isCmakeBuildFile(path))
    {
        scheduleConfigure(path);
    }
}

void SuCmakeEditor::scheduleConfigure(const QString& path)
{
    mConfigurePath = path;
    mConfigureTimer->start();
}

void SuCmakeEditor::runConfigure()
{
    auto* manager = SuProjectManager::instance();
    auto* project = manager ? manager->containingProject(mConfigurePath) : nullptr;
    if (!project)
    {
        return;
    }

    // "Do not participate" also means "do not reconfigure behind the user's back".
    if (!SuBuildSettings::option(project, CmakeSettingPrefix, ManageBuildFilesKey, true).toBool() ||
        !SuBuildSettings::option(project, CmakeSettingPrefix, ConfigureAfterSaveKey, true).toBool())
    {
        return;
    }

    // Only a CMake project reconfigures because a CMake file changed.
    auto* creator = pluginManager->getPluginT<SuProjectCreator>(project->type());
    if (!creator || creator->buildSystemId() != QLatin1String("cmake"))
    {
        return;
    }

    auto* buildService = SuServices::get<SuBuildService>();
    if (!buildService)
    {
        return;
    }
    // A background configure must never cancel a running build.
    if (buildService->stateForProject(project->name()) != SuBuildState::Idle)
    {
        return;
    }

    QString error;
    const SuBuildRequest request = buildService->requestForProject(project->name(), SuBuildAction::Configure, &error);
    if (!error.isEmpty())
    {
        return;
    }
    // Preflight failures (missing tool, unwritable build dir) are already shown in the Build
    // console by the build service; a background configure does not add a dialog.
    buildService->build(request);
}

QT_END_NAMESPACE
