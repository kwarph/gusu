// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Manual benchmark (not a ctest): real editor open latency for the language editors.
//
// Usage:
//   QT_QPA_PLATFORM=offscreen XDG_CONFIG_HOME=/tmp/gusu-editor-bench \
//       gusu_editor_open_bench [--scroll] <file> [<file> ...]
//
// --scroll additionally jumps to the end and measures 120 three-line frame steps and 20 page
// steps as GUI-thread CPU and wall time.
//
// The editor plugins are loaded from the build tree. Language servers are deliberately not
// loaded: this measures document/editor construction and the syntax path, not LSP startup.

#include "SuEditor.h"
#include "SuEditorService.h"
#include "SuDocumentSyntax.h"
#include "SuServices.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"
#include "SuWindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileInfo>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextDocument>
#include <QTextStream>
#include <QcwPluginLoader.h>
#include <QcwTabFolder.h>

#include <ctime>
#include <memory>
#include <time.h>

QT_BEGIN_NAMESPACE

class BenchWindow : public QcwWindow
{
public:
    QcwTabFolder* createSharedFolder() override
    {
        return new QcwTabFolder { this };
    }
};

qint64 threadCpuMs()
{
#if defined(Q_OS_UNIX)
    timespec now {};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now) == 0)
    {
        return qint64 { now.tv_sec } * 1000 + qint64 { now.tv_nsec } / 1000000;
    }
#endif
    return static_cast<qint64>(1000.0 * static_cast<double>(std::clock()) / CLOCKS_PER_SEC);
}

struct ScrollResult
{
    qint64 wallMs { -1 };
    qint64 cpuMs { -1 };
    int singleStep { 0 };
    int pageStep { 0 };
};

ScrollResult measureScroll(SuTextEditor* editor, bool page, int steps)
{
    ScrollResult result;
    SuTextViewer* viewer = editor ? editor->findChild<SuTextViewer*>() : nullptr;
    auto* edit = viewer ? qobject_cast<QPlainTextEdit*>(viewer->inputWidget()) : nullptr;
    if (!edit)
    {
        return result;
    }

    QScrollBar* bar = edit->verticalScrollBar();
    result.singleStep = bar->singleStep();
    result.pageStep = bar->pageStep();
    bar->setValue(bar->maximum());
    QCoreApplication::processEvents();

    const qint64 cpuStart = threadCpuMs();
    QElapsedTimer timer;
    timer.start();
    for (int index = 0; index < steps; ++index)
    {
        const int amount = page ? bar->pageStep() : bar->singleStep() * 3;
        bar->setValue(qMax(0, bar->value() - qMax(1, amount)));
        QCoreApplication::processEvents();
    }
    result.wallMs = timer.elapsed();
    result.cpuMs = threadCpuMs() - cpuStart;
    return result;
}

class BenchApplication : public QApplication
{
public:
    using QApplication::QApplication;

    bool notify(QObject* receiver, QEvent* event) override
    {
        const int eventType = event->type();
        QElapsedTimer timer;
        timer.start();
        const bool handled = QApplication::notify(receiver, event);
        const qint64 elapsed = timer.elapsed();
        if (elapsed >= 20)
        {
            QTextStream { stderr } << "slow event " << eventType << " on "
                                   << (receiver ? receiver->metaObject()->className() : "null")
                                   << " name=" << (receiver ? receiver->objectName() : QString {}) << " parent="
                                   << (receiver && receiver->parent() ? receiver->parent()->metaObject()->className() :
                                                                        "null")
                                   << ": " << elapsed << " ms\n";
        }
        return handled;
    }
};

QT_END_NAMESPACE

int main(int argc, char** argv)
{
    BenchApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-editor-open-bench"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QString pluginDirectory = QStringLiteral(GUSU_PLUGIN_DIR);
    for (const QString& name : { QStringLiteral("libgseditorservice.so"), QStringLiteral("libgsgenericeditor.so"),
                                 QStringLiteral("libgscppeditor.so"), QStringLiteral("libgscppsupport.so"),
                                 QStringLiteral("libgsjsoneditor.so"), QStringLiteral("libgsyamleditor.so") })
    {
        if (!QcwPluginLoader::loadPlugin(pluginDirectory + QLatin1Char { '/' } + name))
        {
            QTextStream { stderr } << "cannot load " << name << '\n';
            return 2;
        }
    }

    SuServices::add<SuEditorService>(std::make_unique<SuEditorService>());
    QString error;
    if (!SuServices::startEager(&error))
    {
        QTextStream { stderr } << "cannot start services: " << error << '\n';
        return 2;
    }
    auto* service = SuServices::get<SuEditorService>();
    if (!service)
    {
        QTextStream { stderr } << "editor service unavailable\n";
        return 2;
    }

    BenchWindow window;
    window.setId(QStringLiteral("gusu-editor-open-bench"));
    window.setupUi();
    window.resize(1200, 800);
    window.show();
    QCoreApplication::processEvents();

    bool scrollBench = false;
    QStringList files;
    for (int index = 1; index < argc; ++index)
    {
        const QString argument = QString::fromLocal8Bit(argv[index]);
        if (argument == QLatin1String("--scroll"))
        {
            scrollBench = true;
            continue;
        }
        if (argument == QLatin1String("--help"))
        {
            QTextStream(stdout) << "Usage: gusu_editor_open_bench [--scroll] <file> [<file> ...]\n";
            return 0;
        }
        files.append(argument);
    }

    for (const QString& path : files)
    {
        if (!QFileInfo { path }.isFile())
        {
            QTextStream { stderr } << "not a file: " << path << '\n';
            continue;
        }

        QElapsedTimer timer;
        timer.start();
        SuEditor* editor = service->openFile(&window, path);
        const qint64 openMs = timer.elapsed();
        QCoreApplication::processEvents();
        const qint64 settledMs = timer.elapsed();

        int blocks = 0;
        bool syntaxAvailable = false;
        bool sizeCapped = false;
        if (auto* textEditor = qobject_cast<SuTextEditor*>(editor))
        {
            if (auto* document = textEditor->document())
            {
                blocks = document->blockCount();
            }
            if (auto* syntax = textEditor->documentSyntax())
            {
                syntaxAvailable = syntax->isAvailable();
                sizeCapped = syntax->isSizeCapped();
            }
        }
        QTextStream(stdout) << QFileInfo { path }.fileName() << " open_ms=" << openMs << " settled_ms=" << settledMs
                            << " blocks=" << blocks << " syntax=" << (syntaxAvailable ? "tree-sitter" : "fallback")
                            << " capped=" << (sizeCapped ? "yes" : "no") << '\n';
        if (scrollBench)
        {
            if (auto* textEditor = qobject_cast<SuTextEditor*>(editor))
            {
                const ScrollResult line = measureScroll(textEditor, false, 120);
                const ScrollResult page = measureScroll(textEditor, true, 20);
                QTextStream(stdout) << "  scroll singleStep=" << line.singleStep << " pageStep=" << line.pageStep
                                    << " line_up_cpu_ms=" << line.cpuMs << " line_up_wall_ms=" << line.wallMs
                                    << " page_up_cpu_ms=" << page.cpuMs << " page_up_wall_ms=" << page.wallMs << '\n';
            }
        }
    }
    return 0;
}
