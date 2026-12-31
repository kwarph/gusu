// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuDapClient.h"

#include "SuLspFrameParser.h"
#include "SuProcessRunner.h"
#include "SuProcessRegistry.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFileInfo>
#include <QJsonParseError>
#include <QHash>
#include <QTimer>

#include <memory>

QT_BEGIN_NAMESPACE

namespace
{
QJsonArray toJsonArray(const QStringList& values)
{
    QJsonArray array;
    for (const QString& value : values)
    {
        array.append(value);
    }
    return array;
}

QJsonObject toJsonObject(const QMap<QString, QString>& values)
{
    QJsonObject object;
    for (auto it = values.cbegin(); it != values.cend(); ++it)
    {
        object.insert(it.key(), it.value());
    }
    return object;
}

/// The initialize response body is the capability object itself. Some test adapters wrap it
/// as { "capabilities": {...} }; accept both so the client is not tied to one shape.
QJsonObject capabilitiesFromBody(const QJsonObject& body)
{
    return body.contains(QStringLiteral("capabilities")) ? body.value(QStringLiteral("capabilities")).toObject() : body;
}
} // namespace

class SuDapClientPrivate
{
public:
    struct PendingRequest
    {
        QString command;
        SuDapClient::ResponseHandler handler;
    };

    explicit SuDapClientPrivate(SuDapClient* owner) :
        owner(owner), runner(new SuProcessRunner { owner }), parser(new SuLspFrameParser)
    {
    }

    ~SuDapClientPrivate()
    {
        delete parser;
    }

    void onStdout(const QByteArray& bytes);
    void onFinished(const SuProcessRunner::Result& result);
    void onMessage(const QJsonObject& message);
    void onResponse(const QJsonObject& message);
    void onEvent(const QJsonObject& message);
    void beginInitialize();
    void maybeRequestLaunch();
    void maybeEmitInitialized();
    void startGdbPreloadIfNeeded();
    void requestGdbPreload();
    void requestLaunch();
    void sendConfigurationDone();
    void finishStartupIfReady();
    void fail(const QString& message);
    void finishPending(const QString& error);
    bool sendRequest(const QString& command, const QJsonObject& arguments, SuDapClient::ResponseHandler handler);
    void emitOutput(const QByteArray& bytes);

public:
    SuDapClient* owner { nullptr };
    SuProcessRunner* runner { nullptr };
    SuLspFrameParser* parser { nullptr };
    QHash<int, PendingRequest> pending;
    int nextSeq { 1 };
    SuDapClient::State state { SuDapClient::State::Stopped };
    QJsonObject capabilities;
    SuDebugLaunchRequest launchRequest;
    bool adapterStarted { false };
    bool initializeResponded { false };
    bool autoLaunch { false };
    bool launchSent { false };
    bool launchResponded { false };
    bool configurationDoneSent { false };
    bool configurationResponded { false };
    bool sessionStartedEmitted { false };
    bool deferConfiguration { false };
    bool stopping { false };
    bool shuttingDown { false };
    QString evaluateContext { QStringLiteral("repl") };
    bool gdbLike { false };
    bool initializedReceived { false };
    bool initializedEmitted { false };
    bool launchRequestedByService { false };
    bool preloadPending { false };
    bool preloadAttempted { false };
};

void SuDapClientPrivate::emitOutput(const QByteArray& bytes)
{
    if (bytes.isEmpty() || !owner)
    {
        return;
    }
    // The adapter process's own stderr is not the debuggee's output: keep it apart so the
    // Run console (debuggee stdout/stderr) does not show adapter diagnostics.
    emit owner->output(QStringLiteral("adapter"), QString::fromUtf8(bytes));
}

void SuDapClientPrivate::onStdout(const QByteArray& bytes)
{
    if (shuttingDown)
    {
        return;
    }
    parser->append(bytes);
    if (parser->isBroken())
    {
        fail(parser->errorString());
        return;
    }

    const QList<QByteArray> messages = parser->takeMessages();
    for (const QByteArray& body : messages)
    {
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject())
        {
            fail(SuDapClient::tr("The adapter sent invalid JSON: %1").arg(parseError.errorString()));
            return;
        }
        onMessage(document.object());
        if (state == SuDapClient::State::Failed || shuttingDown)
        {
            return;
        }
    }
}

void SuDapClientPrivate::onMessage(const QJsonObject& message)
{
    if (message.value(QStringLiteral("type")).toString() == QStringLiteral("response"))
    {
        onResponse(message);
    }
    else if (message.value(QStringLiteral("type")).toString() == QStringLiteral("event"))
    {
        onEvent(message);
    }
    else if (message.value(QStringLiteral("type")).toString() == QStringLiteral("request"))
    {
        // DAP reverse requests (runInTerminal, startDebugging) are not advertised yet. Answer
        // with a protocol error instead of leaving the adapter waiting.
        QJsonObject response;
        response.insert(QStringLiteral("seq"), nextSeq++);
        response.insert(QStringLiteral("type"), QStringLiteral("response"));
        response.insert(QStringLiteral("request_seq"), message.value(QStringLiteral("seq")));
        response.insert(QStringLiteral("success"), false);
        response.insert(QStringLiteral("message"), QStringLiteral("gusu does not support this request"));
        const QByteArray json = QJsonDocument { response }.toJson(QJsonDocument::Compact);
        runner->write(QByteArray("Content-Length: ") + QByteArray::number(json.size()) + "\r\n\r\n" + json);
    }
}

void SuDapClientPrivate::onResponse(const QJsonObject& message)
{
    // DAP correlates a response with the request through request_seq; seq belongs to the
    // adapter's own response stream.
    int requestSeq = message.value(QStringLiteral("request_seq")).toInt(-1);
    if (requestSeq < 0)
    {
        requestSeq = message.value(QStringLiteral("seq")).toInt(-1);
    }
    auto it = pending.find(requestSeq);
    if (it == pending.end())
    {
        return;
    }

    const PendingRequest pendingRequest = it.value();
    pending.erase(it);

    const bool success = message.value(QStringLiteral("success")).toBool();
    const QJsonObject body = message.value(QStringLiteral("body")).toObject();
    QString errorText = message.value(QStringLiteral("message")).toString();
    if (errorText.isEmpty() && body.contains(QStringLiteral("error")))
    {
        errorText = body.value(QStringLiteral("error")).toObject().value(QStringLiteral("showUser")).toString();
    }

    if (pendingRequest.command == QStringLiteral("initialize") && success)
    {
        capabilities = capabilitiesFromBody(body);
        initializeResponded = true;
    }

    if (pendingRequest.handler)
    {
        pendingRequest.handler(success, body, errorText);
    }

    if (pendingRequest.command == QStringLiteral("initialize") && !success)
    {
        fail(errorText.isEmpty() ? SuDapClient::tr("The adapter rejected initialize.") : errorText);
        return;
    }
    if (pendingRequest.command == QStringLiteral("launch") || pendingRequest.command == QStringLiteral("attach"))
    {
        if (!success)
        {
            fail(errorText.isEmpty() ? SuDapClient::tr("The adapter rejected the debug request.") : errorText);
            return;
        }
        launchResponded = true;
        finishStartupIfReady();
    }
}

void SuDapClientPrivate::onEvent(const QJsonObject& message)
{
    const QString event = message.value(QStringLiteral("event")).toString();
    const QJsonObject body = message.value(QStringLiteral("body")).toObject();

    if (event == QStringLiteral("initialized"))
    {
        capabilities = capabilities.isEmpty() ? body : capabilities;
        initializedReceived = true;
        if (gdbLike)
        {
            maybeEmitInitialized();
        }
        else if (!initializedEmitted)
        {
            initializedEmitted = true;
            emit owner->initialized(capabilities);
        }
        maybeRequestLaunch();
    }
    else if (event == QStringLiteral("process"))
    {
        emit owner->processStarted();
    }
    else if (event == QStringLiteral("output"))
    {
        const QString category = body.value(QStringLiteral("category")).toString(QStringLiteral("console"));
        // DAP renamed OutputEvent.text to OutputEvent.output; GDB (and the current spec) send
        // `output`, older adapters and our fake adapter still send `text`.
        QString text = body.value(QStringLiteral("output")).toString();
        if (text.isEmpty())
        {
            text = body.value(QStringLiteral("text")).toString();
        }
        emit owner->output(category, text);
    }
    else if (event == QStringLiteral("stopped"))
    {
        emit owner->stopped(body.value(QStringLiteral("reason")).toString(), body);
    }
    else if (event == QStringLiteral("continued"))
    {
        emit owner->continued(body);
    }
    else if (event == QStringLiteral("terminated"))
    {
        emit owner->terminated();
        // The debuggee has exited. The adapter is allowed to stay alive for a restart, but
        // 1.0 has no restart: close the protocol and let the adapter process go away.
        if (!stopping && state != SuDapClient::State::Failed)
        {
            owner->stop(100);
        }
    }
    else if (event == QStringLiteral("exited"))
    {
        emit owner->exited(body.value(QStringLiteral("exitCode")).toInt());
    }
    else if (event == QStringLiteral("capabilities"))
    {
        const QJsonObject updated = capabilitiesFromBody(body);
        for (auto it = updated.begin(); it != updated.end(); ++it)
        {
            capabilities.insert(it.key(), it.value());
        }
    }
}

void SuDapClientPrivate::beginInitialize()
{
    if (state != SuDapClient::State::Starting || !adapterStarted)
    {
        return;
    }
    state = SuDapClient::State::Initializing;
    QJsonObject arguments;
    arguments.insert(QStringLiteral("clientID"), QStringLiteral("gusu"));
    arguments.insert(QStringLiteral("clientName"), QStringLiteral("gusu"));
    arguments.insert(QStringLiteral("adapterID"), QStringLiteral("gusu-dap"));
    arguments.insert(QStringLiteral("pathFormat"), QStringLiteral("path"));
    arguments.insert(QStringLiteral("linesStartAt1"), true);
    arguments.insert(QStringLiteral("columnsStartAt1"), true);
    arguments.insert(QStringLiteral("supportsRunInTerminalRequest"), false);
    arguments.insert(QStringLiteral("supportsStartDebuggingRequest"), false);
    // GDB only fills Variable.type (and therefore the Variables/Registers Type column) when the
    // client declares this capability.
    arguments.insert(QStringLiteral("supportsVariableType"), true);

    if (!sendRequest(QStringLiteral("initialize"), arguments,
                     [this](bool success, const QJsonObject& body, const QString& message)
    {
        if (!success)
        {
            fail(message.isEmpty() ? SuDapClient::tr("The adapter rejected initialize.") : message);
            return;
        }
        capabilities = capabilitiesFromBody(body);
        initializeResponded = true;
        // Do not wait for the initialized event here: LLDB's lldb-dap sends it only after the
        // launch/attach request, so waiting would deadlock. The initialized event still drives
        // breakpoint configuration for adapters that send it before launch (GDB).
        if (autoLaunch && !launchSent)
        {
            maybeRequestLaunch();
        }
    }))
    {
        fail(SuDapClient::tr("The initialize request could not be written to the adapter."));
    }
}

void SuDapClientPrivate::sendConfigurationDone()
{
    if (configurationDoneSent)
    {
        return;
    }
    configurationDoneSent = true;
    if (!sendRequest(QStringLiteral("configurationDone"), {},
                     [this](bool success, const QJsonObject&, const QString& message)
    {
        if (!success)
        {
            if (state == SuDapClient::State::Configuring)
            {
                fail(message.isEmpty() ? SuDapClient::tr("The adapter rejected configurationDone.") : message);
            }
            return;
        }
        configurationResponded = true;
        finishStartupIfReady();
    }))
    {
        fail(SuDapClient::tr("The configurationDone request could not be written to the adapter."));
    }
}

void SuDapClientPrivate::maybeRequestLaunch()
{
    if (!autoLaunch || !initializeResponded || launchSent || preloadPending)
    {
        return;
    }
    if (gdbLike)
    {
        startGdbPreloadIfNeeded();
        if (preloadPending)
        {
            return;
        }
        maybeEmitInitialized();
        // GDB starts the inferior as soon as it receives launch (GDB 15) and sends initialized
        // before launch. The owner configures breakpoints in between, so a GDB launch must wait
        // for launch() rather than being sent here.
        if (launchRequest.mode == SuDebugLaunchRequest::Mode::Launch &&
            (!launchRequestedByService || !initializedEmitted))
        {
            return;
        }
    }
    requestLaunch();
}

void SuDapClientPrivate::maybeEmitInitialized()
{
    if (!initializeResponded || !initializedReceived || initializedEmitted || preloadPending)
    {
        return;
    }
    initializedEmitted = true;
    emit owner->initialized(capabilities);
}

void SuDapClientPrivate::startGdbPreloadIfNeeded()
{
    if (!gdbLike || preloadAttempted || preloadPending || launchRequest.mode != SuDebugLaunchRequest::Mode::Launch ||
        launchRequest.program.trimmed().isEmpty())
    {
        return;
    }
    // GDB 15's DAP adapter does not run the `file` command until launch/configurationDone, and
    // source breakpoints set before the executable is known stay pending. Load the symbol file
    // with a REPL evaluate before the owner configures breakpoints. An adapter that rejects the
    // request still gets the normal ordering.
    preloadAttempted = true;
    requestGdbPreload();
}

void SuDapClientPrivate::requestGdbPreload()
{
    preloadPending = true;
    QString program = launchRequest.program;
    if (QDir::isRelativePath(program) && !launchRequest.workingDirectory.isEmpty())
    {
        program = QDir { launchRequest.workingDirectory }.absoluteFilePath(program);
    }
    QString escaped = program;
    escaped.replace(QLatin1Char { '\\' }, QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char { '"' }, QStringLiteral("\\\""));

    QJsonObject arguments;
    arguments.insert(QStringLiteral("expression"), QStringLiteral("file \"%1\"").arg(escaped));
    arguments.insert(QStringLiteral("context"), QStringLiteral("repl"));
    if (!sendRequest(QStringLiteral("evaluate"), arguments, [this](bool, const QJsonObject&, const QString&)
    {
        preloadPending = false;
        maybeEmitInitialized();
        maybeRequestLaunch();
    }))
    {
        preloadPending = false;
        maybeEmitInitialized();
        maybeRequestLaunch();
    }
}

void SuDapClientPrivate::requestLaunch()
{
    if (launchSent || !autoLaunch)
    {
        return;
    }
    launchSent = true;
    state = SuDapClient::State::Configuring;

    QJsonObject arguments;
    const bool attach = launchRequest.mode == SuDebugLaunchRequest::Mode::Attach;
    if (attach)
    {
        // DAP does not standardize attach arguments: GDB's DAP (and cdt-gdb-adapter) read `pid`
        // and reject a request that only carries the DAP's `processId`. Send both; an adapter
        // ignores the key it does not know.
        const double pid = static_cast<double>(launchRequest.processId);
        arguments.insert(QStringLiteral("pid"), pid);
        arguments.insert(QStringLiteral("processId"), pid);
    }
    else
    {
        if (!launchRequest.moduleName.isEmpty())
        {
            // debugpy accepts a module target instead of a program; the other DAP adapters
            // never set this field.
            arguments.insert(QStringLiteral("module"), launchRequest.moduleName);
        }
        else
        {
            arguments.insert(QStringLiteral("program"), launchRequest.program);
        }
        if (!launchRequest.interpreter.isEmpty())
        {
            // debugpy reads the runtime from `python`; gdb/lldb adapters ignore unknown keys.
            arguments.insert(QStringLiteral("python"), launchRequest.interpreter);
        }
        if (!launchRequest.arguments.isEmpty())
        {
            arguments.insert(QStringLiteral("args"), toJsonArray(launchRequest.arguments));
        }
        if (!launchRequest.workingDirectory.isEmpty())
        {
            arguments.insert(QStringLiteral("cwd"), launchRequest.workingDirectory);
        }
        if (!launchRequest.environment.isEmpty())
        {
            arguments.insert(QStringLiteral("env"), toJsonObject(launchRequest.environment));
        }
        arguments.insert(QStringLiteral("stopOnEntry"), launchRequest.stopOnEntry);
    }

    if (!sendRequest(attach ? QStringLiteral("attach") : QStringLiteral("launch"), arguments,
                     [this](bool success, const QJsonObject&, const QString& message)
    {
        if (!success)
        {
            fail(message.isEmpty() ? SuDapClient::tr("The adapter rejected the debug request.") : message);
        }
    }))
    {
        fail(SuDapClient::tr("The launch request could not be written to the adapter."));
        return;
    }

    // GDB 18 answers launch only after configurationDone, so configuration must not wait for the
    // launch response. GDB 15 answers launch immediately and starts the inferior; a GDB launch
    // therefore configures its breakpoints before reaching this point.
    if (capabilities.value(QStringLiteral("supportsConfigurationDoneRequest")).toBool())
    {
        if (deferConfiguration)
        {
            emit owner->launchAccepted();
        }
        else
        {
            sendConfigurationDone();
        }
    }
}

void SuDapClientPrivate::finishStartupIfReady()
{
    if (state != SuDapClient::State::Configuring || sessionStartedEmitted)
    {
        return;
    }
    if (!launchResponded)
    {
        return;
    }
    if (capabilities.value(QStringLiteral("supportsConfigurationDoneRequest")).toBool() && !configurationResponded)
    {
        return;
    }
    sessionStartedEmitted = true;
    state = SuDapClient::State::Running;
    emit owner->sessionStarted();
}

bool SuDapClientPrivate::sendRequest(const QString& command,
                                     const QJsonObject& arguments,
                                     SuDapClient::ResponseHandler handler)
{
    if (!runner->isRunning())
    {
        return false;
    }

    QJsonObject message;
    const int seq = nextSeq++;
    message.insert(QStringLiteral("seq"), seq);
    message.insert(QStringLiteral("type"), QStringLiteral("request"));
    message.insert(QStringLiteral("command"), command);
    if (!arguments.isEmpty())
    {
        message.insert(QStringLiteral("arguments"), arguments);
    }

    pending.insert(seq, PendingRequest { command, std::move(handler) });
    const QByteArray json = QJsonDocument { message }.toJson(QJsonDocument::Compact);
    const QByteArray frame = QByteArray("Content-Length: ") + QByteArray::number(json.size()) + "\r\n\r\n" + json;
    QString error;
    if (!runner->write(frame, &error))
    {
        pending.remove(seq);
        return false;
    }
    return true;
}

void SuDapClientPrivate::onFinished(const SuProcessRunner::Result& result)
{
    const bool wasStopping = stopping;
    state = SuDapClient::State::Terminated;
    finishPending(SuDapClient::tr("The debug adapter exited."));
    emit owner->sessionEnded(result.exitCode, result.status == SuProcessRunner::Status::Crash);
    if (!wasStopping && result.status == SuProcessRunner::Status::FailedToStart)
    {
        emit owner->errorOccurred(SuDapClient::tr("The debug adapter could not be started."));
    }
    else if (!wasStopping && result.status == SuProcessRunner::Status::Crash)
    {
        emit owner->errorOccurred(SuDapClient::tr("The debug adapter crashed."));
    }
}

void SuDapClientPrivate::fail(const QString& message)
{
    if (state == SuDapClient::State::Failed || shuttingDown)
    {
        return;
    }
    state = SuDapClient::State::Failed;
    stopping = true;
    finishPending(message);
    emit owner->errorOccurred(message);
    runner->kill();
}

void SuDapClientPrivate::finishPending(const QString& error)
{
    const auto callbacks = pending;
    pending.clear();
    for (const PendingRequest& request : callbacks)
    {
        if (request.handler)
        {
            request.handler(false, {}, error);
        }
    }
}

SuDapClient::SuDapClient(QObject* parent) :
    QObject { parent }, impl { new SuDapClientPrivate { this } }
{
    QObject::connect(impl->runner, &SuProcessRunner::started, this, [this]()
    {
        if (!impl || impl->shuttingDown)
        {
            return;
        }
        impl->adapterStarted = true;
        emit adapterStarted();
        if (impl->autoLaunch)
        {
            impl->beginInitialize();
        }
    });
}

SuDapClient::~SuDapClient()
{
    if (impl)
    {
        SuDapClientPrivate* old = impl;
        impl = nullptr;
        old->shuttingDown = true;
        if (old->runner->isRunning())
        {
            old->runner->kill();
            old->runner->waitForFinished(500);
        }
        delete old;
    }
}

bool SuDapClient::start(const SuDebugAdapterConfig& config, QString* error)
{
    if (impl->state != State::Stopped && impl->state != State::Terminated && impl->state != State::Failed)
    {
        if (error)
        {
            *error = tr("A debug adapter is already running.");
        }
        return false;
    }
    if (config.program.trimmed().isEmpty())
    {
        if (error)
        {
            *error = tr("The debug adapter command is empty.");
        }
        return false;
    }

    impl->parser->reset();
    impl->pending.clear();
    impl->nextSeq = 1;
    impl->capabilities = {};
    impl->adapterStarted = false;
    impl->initializeResponded = false;
    impl->autoLaunch = false;
    impl->launchSent = false;
    impl->launchResponded = false;
    impl->configurationDoneSent = false;
    impl->configurationResponded = false;
    impl->sessionStartedEmitted = false;
    impl->stopping = false;
    impl->evaluateContext = evaluateContextForProgram(config.program);
    impl->gdbLike = impl->evaluateContext == QLatin1String { "watch" };
    impl->initializedReceived = false;
    impl->initializedEmitted = false;
    impl->launchRequestedByService = false;
    impl->preloadPending = false;
    impl->preloadAttempted = false;
    impl->launchRequest = {};
    impl->state = State::Starting;

    SuProcessRunner::Command command;
    command.program = config.program;
    command.arguments = config.arguments;
    command.workingDirectory = config.workingDirectory;
    command.environment = config.environment;
    command.stdinOpen = true;
    command.processKind = SuProcessKind::Debug;
    command.processLabel =
        tr("Debug adapter: %1")
            .arg(QFileInfo { config.program }.fileName().isEmpty() ? config.program :
                                                                     QFileInfo { config.program }.fileName());

    const bool started = impl->runner->start(command,
                                             [this](SuProcessRunner::Channel channel, const QByteArray& bytes)
    {
        if (!impl || impl->shuttingDown)
        {
            return;
        }
        if (channel == SuProcessRunner::Channel::Stdout)
        {
            impl->onStdout(bytes);
        }
        else
        {
            impl->emitOutput(bytes);
        }
    }, [this](const SuProcessRunner::Result& result)
    {
        if (!impl || impl->shuttingDown)
        {
            return;
        }
        impl->onFinished(result);
    }, error);
    if (!started)
    {
        impl->state = State::Failed;
        return false;
    }
    return true;
}

void SuDapClient::startSession(const SuDebugLaunchRequest& request)
{
    if (impl->state != State::Starting && impl->state != State::Initializing)
    {
        emit errorOccurred(tr("The debug adapter is not ready for a session."));
        return;
    }
    impl->launchRequest = request;
    impl->autoLaunch = true;
    if (impl->adapterStarted)
    {
        impl->beginInitialize();
    }
    if (impl->initializeResponded && !impl->launchSent)
    {
        impl->maybeRequestLaunch();
    }
}

bool SuDapClient::sendRequest(const QString& command, const QJsonObject& arguments, ResponseHandler handler)
{
    return impl->sendRequest(command, arguments, std::move(handler));
}

void SuDapClient::setDeferConfiguration(bool defer)
{
    impl->deferConfiguration = defer;
}

bool SuDapClient::deferConfiguration() const
{
    return impl->deferConfiguration;
}

bool SuDapClient::configurationBeforeLaunch() const
{
    return impl && impl->gdbLike && impl->launchRequest.mode == SuDebugLaunchRequest::Mode::Launch;
}

bool SuDapClient::launch()
{
    if (!impl)
    {
        return false;
    }
    impl->launchRequestedByService = true;
    impl->maybeRequestLaunch();
    return impl->launchSent;
}

bool SuDapClient::setBreakpoints(const QString& path, const QList<SuBreakpoint>& breakpoints, ResponseHandler handler)
{
    QJsonObject source;
    source.insert(QStringLiteral("path"), path);
    source.insert(QStringLiteral("name"), QFileInfo { path }.fileName());

    QJsonArray lines;
    for (const SuBreakpoint& breakpoint : breakpoints)
    {
        if (!breakpoint.enabled || breakpoint.line <= 0)
        {
            continue;
        }
        QJsonObject item;
        item.insert(QStringLiteral("line"), breakpoint.line);
        if (!breakpoint.condition.isEmpty())
        {
            item.insert(QStringLiteral("condition"), breakpoint.condition);
        }
        if (!breakpoint.hitCondition.isEmpty())
        {
            item.insert(QStringLiteral("hitCondition"), breakpoint.hitCondition);
        }
        lines.append(item);
    }

    QJsonObject arguments;
    arguments.insert(QStringLiteral("source"), source);
    arguments.insert(QStringLiteral("breakpoints"), lines);
    return sendRequest(
        QStringLiteral("setBreakpoints"), arguments,
        [this, path, handler = std::move(handler)](bool success, const QJsonObject& body, const QString& message)
    {
        if (success)
        {
            emit breakpointsSet(path, body.value(QStringLiteral("breakpoints")).toArray());
        }
        if (handler)
        {
            handler(success, body, message);
        }
    });
}

bool SuDapClient::setFunctionBreakpoints(const QStringList& functionNames, ResponseHandler handler)
{
    QJsonArray breakpoints;
    for (const QString& name : functionNames)
    {
        QJsonObject item;
        item.insert(QStringLiteral("name"), name);
        breakpoints.append(item);
    }
    QJsonObject arguments;
    arguments.insert(QStringLiteral("breakpoints"), breakpoints);
    return sendRequest(QStringLiteral("setFunctionBreakpoints"), arguments, std::move(handler));
}

bool SuDapClient::configurationDone(ResponseHandler handler)
{
    if (impl->configurationDoneSent)
    {
        return false;
    }
    impl->configurationDoneSent = true;
    return sendRequest(
        QStringLiteral("configurationDone"), {},
        [this, handler = std::move(handler)](bool success, const QJsonObject& body, const QString& message)
    {
        if (success && impl->state == State::Configuring)
        {
            impl->state = State::Running;
            emit sessionStarted();
        }
        if (!success && impl->state == State::Configuring)
        {
            impl->fail(message.isEmpty() ? tr("The adapter rejected configurationDone.") : message);
        }
        if (handler)
        {
            handler(success, body, message);
        }
    });
}

bool SuDapClient::continueExecution(int threadId, ResponseHandler handler)
{
    QJsonObject arguments;
    if (threadId > 0)
    {
        arguments.insert(QStringLiteral("threadId"), threadId);
    }
    return sendRequest(QStringLiteral("continue"), arguments, std::move(handler));
}

bool SuDapClient::pauseExecution(int threadId, ResponseHandler handler)
{
    QJsonObject arguments;
    if (threadId > 0)
    {
        arguments.insert(QStringLiteral("threadId"), threadId);
    }
    return sendRequest(QStringLiteral("pause"), arguments, std::move(handler));
}

bool SuDapClient::stepOver(int threadId, ResponseHandler handler)
{
    QJsonObject arguments;
    if (threadId > 0)
    {
        arguments.insert(QStringLiteral("threadId"), threadId);
    }
    return sendRequest(QStringLiteral("next"), arguments, std::move(handler));
}

bool SuDapClient::stepInto(int threadId, ResponseHandler handler)
{
    QJsonObject arguments;
    if (threadId > 0)
    {
        arguments.insert(QStringLiteral("threadId"), threadId);
    }
    return sendRequest(QStringLiteral("stepIn"), arguments, std::move(handler));
}

bool SuDapClient::stepOut(int threadId, ResponseHandler handler)
{
    QJsonObject arguments;
    if (threadId > 0)
    {
        arguments.insert(QStringLiteral("threadId"), threadId);
    }
    return sendRequest(QStringLiteral("stepOut"), arguments, std::move(handler));
}

QString SuDapClient::evaluateContextForProgram(const QString& program)
{
    // DAP leaves "repl" to the adapter: GDB-type adapters execute it as a CLI command, so a
    // console expression there must use an expression context. The basename covers gdb, gdb-15,
    // arm-none-eabi-gdb and cdt-gdb-adapter; lldb-dap's REPL already evaluates expressions.
    const QString base = QFileInfo { program }.fileName().toLower();
    return base.contains(QStringLiteral("gdb")) ? QStringLiteral("watch") : QStringLiteral("repl");
}

QString SuDapClient::evaluateContext() const
{
    return impl->evaluateContext;
}

bool SuDapClient::evaluate(const QString& expression, int frameId, const QString& context, ResponseHandler handler)
{
    QJsonObject arguments;
    arguments.insert(QStringLiteral("expression"), expression);
    if (frameId >= 0)
    {
        arguments.insert(QStringLiteral("frameId"), frameId);
    }
    arguments.insert(QStringLiteral("context"), context);
    return sendRequest(QStringLiteral("evaluate"), arguments, std::move(handler));
}

void SuDapClient::stop(int graceMs)
{
    if (impl->stopping)
    {
        return;
    }
    if (!impl->runner->isRunning())
    {
        impl->state = State::Terminated;
        return;
    }
    impl->stopping = true;
    impl->state = State::Terminated;

    // Give the adapter a chance to answer disconnect, then fall back to the runner's graceful
    // termination. The fallback also covers an adapter that ignores the request.
    QJsonObject arguments;
    arguments.insert(QStringLiteral("terminateDebuggee"), true);
    impl->sendRequest(QStringLiteral("disconnect"), arguments, [this](bool, const QJsonObject&, const QString&)
    {
        if (impl && !impl->shuttingDown && impl->runner->isRunning())
        {
            impl->runner->requestTerminate(0);
        }
    });
    QTimer::singleShot(qMax(100, graceMs), this, [this]()
    {
        if (impl && !impl->shuttingDown && impl->runner->isRunning())
        {
            impl->runner->requestTerminate(0);
        }
    });
}

bool SuDapClient::isRunning() const
{
    return impl->runner->isRunning() && impl->state != State::Terminated && impl->state != State::Failed;
}

SuDapClient::State SuDapClient::state() const
{
    return impl->state;
}

QJsonObject SuDapClient::capabilities() const
{
    return impl->capabilities;
}

QT_END_NAMESPACE
