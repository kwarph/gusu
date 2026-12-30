// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// A deterministic language server used by gusu's LSP integration tests. It speaks enough of
// LSP over stdio to drive the client: handshake, full-text didOpen/didChange/didSave/didClose,
// publishDiagnostics, hover, definition, documentSymbol, completion, references, a transcript
// (including its own arguments), and a crash mode.

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <cstdio>
#include <cstdlib>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#else
#include <cerrno>
#include <unistd.h>
#endif

namespace
{
QFile* g_transcript = nullptr;
bool g_crashOnOpen = false;
bool g_hoverContentModifiedFirst = false;
bool g_requestConfiguration = false;

QString argumentValue(const QStringList& arguments, const QString& name)
{
    const QString prefix = name + QLatin1Char { '=' };
    for (const QString& argument : arguments)
    {
        if (argument.startsWith(prefix))
        {
            return argument.mid(prefix.size());
        }
    }

    return {};
}

void log(const QString& line)
{
    if (!g_transcript)
    {
        return;
    }

    g_transcript->write(line.toUtf8());
    g_transcript->write("\n");
    g_transcript->flush();
}

qsizetype readInput(char* data, qsizetype capacity)
{
#if defined(Q_OS_WIN)
    DWORD read = 0;
    if (!ReadFile(GetStdHandle(STD_INPUT_HANDLE), data, DWORD(capacity), &read, nullptr))
    {
        return 0;
    }
    return qsizetype(read);
#else
    for (;;)
    {
        const ssize_t read = ::read(STDIN_FILENO, data, size_t(capacity));
        if (read < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return 0;
        }
        return qsizetype(read);
    }
#endif
}

bool writeOutput(const QByteArray& bytes)
{
    const char* data = bytes.constData();
    qsizetype remaining = bytes.size();
#if defined(Q_OS_WIN)
    const HANDLE handle = GetStdHandle(STD_OUTPUT_HANDLE);
    while (remaining > 0)
    {
        const DWORD chunk = DWORD(qMin<qsizetype>(remaining, 1024 * 1024));
        DWORD written = 0;
        if (!WriteFile(handle, data, chunk, &written, nullptr) || written == 0)
        {
            return false;
        }
        data += written;
        remaining -= qsizetype(written);
    }
#else
    while (remaining > 0)
    {
        const ssize_t written = ::write(STDOUT_FILENO, data, size_t(remaining));
        if (written < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }
            return false;
        }
        if (written == 0)
        {
            return false;
        }
        data += written;
        remaining -= qsizetype(written);
    }
#endif
    return true;
}

void send(const QJsonObject& message)
{
    const QByteArray body = QJsonDocument { message }.toJson(QJsonDocument::Compact);
    QByteArray frame;
    frame.append("Content-Length: ");
    frame.append(QByteArray::number(body.size()));
    frame.append("\r\n\r\n");
    frame.append(body);

    writeOutput(frame);
}

void sendResult(const QJsonValue& id, const QJsonValue& result)
{
    QJsonObject message;
    message.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    message.insert(QStringLiteral("id"), id);
    message.insert(QStringLiteral("result"), result);
    send(message);
}

void sendError(const QJsonValue& id, int code, const QString& text)
{
    QJsonObject error;
    error.insert(QStringLiteral("code"), code);
    error.insert(QStringLiteral("message"), text);

    QJsonObject message;
    message.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    message.insert(QStringLiteral("id"), id);
    message.insert(QStringLiteral("error"), error);
    send(message);
}

QJsonObject position(int line, int character)
{
    QJsonObject result;
    result.insert(QStringLiteral("line"), line);
    result.insert(QStringLiteral("character"), character);
    return result;
}

QJsonObject range(int startLine, int startCharacter, int endLine, int endCharacter)
{
    QJsonObject result;
    result.insert(QStringLiteral("start"), position(startLine, startCharacter));
    result.insert(QStringLiteral("end"), position(endLine, endCharacter));
    return result;
}

void publishDiagnostics(const QString& uri, const QJsonArray& diagnostics, int version)
{
    QJsonObject params;
    params.insert(QStringLiteral("uri"), uri);
    params.insert(QStringLiteral("diagnostics"), diagnostics);
    if (version >= 0)
    {
        params.insert(QStringLiteral("version"), version);
    }

    QJsonObject message;
    message.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    message.insert(QStringLiteral("method"), QStringLiteral("textDocument/publishDiagnostics"));
    message.insert(QStringLiteral("params"), params);
    send(message);
}

QJsonObject diagnosticsFor(const QString& text, int line)
{
    QJsonArray diagnostics;
    if (!text.contains(QStringLiteral("error_here")))
    {
        return QJsonObject { { QStringLiteral("diagnostics"), diagnostics } };
    }

    QJsonObject diagnostic;
    diagnostic.insert(QStringLiteral("range"), range(line, 0, line, 5));
    diagnostic.insert(QStringLiteral("severity"), 1);
    diagnostic.insert(QStringLiteral("message"), QStringLiteral("fake error"));
    diagnostic.insert(QStringLiteral("source"), QStringLiteral("fake-lsp"));
    diagnostic.insert(QStringLiteral("code"), QStringLiteral("fake"));
    diagnostics.append(diagnostic);
    return QJsonObject { { QStringLiteral("diagnostics"), diagnostics } };
}

void handleMessage(const QJsonObject& message)
{
    const QString method = message.value(QStringLiteral("method")).toString();
    const QJsonValue id = message.value(QStringLiteral("id"));
    const QJsonObject params = message.value(QStringLiteral("params")).toObject();

    if (method.isEmpty() && g_requestConfiguration && id.toInt() == 9001)
    {
        log(QStringLiteral("configuration-result %1")
                .arg(QString::fromUtf8(QJsonDocument(message.value(QStringLiteral("result")).toArray())
                                           .toJson(QJsonDocument::Compact))));
        return;
    }

    if (method == QStringLiteral("initialize"))
    {
        log(QStringLiteral("initialize"));
        QJsonObject sync;
        sync.insert(QStringLiteral("openClose"), true);
        sync.insert(QStringLiteral("change"), 1);
        sync.insert(QStringLiteral("save"), true);

        QJsonObject capabilities;
        capabilities.insert(QStringLiteral("textDocumentSync"), sync);
        capabilities.insert(QStringLiteral("completionProvider"),
                            QJsonObject { { QStringLiteral("resolveProvider"), true } });
        capabilities.insert(QStringLiteral("typeHierarchyProvider"), true);

        QJsonObject result;
        result.insert(QStringLiteral("capabilities"), capabilities);
        result.insert(QStringLiteral("serverInfo"),
                      QJsonObject { { QStringLiteral("name"), QStringLiteral("gusu-fake-lsp") } });
        sendResult(id, result);
        return;
    }

    if (method == QStringLiteral("initialized"))
    {
        log(QStringLiteral("initialized"));
        if (g_requestConfiguration)
        {
            QJsonObject item;
            item.insert(QStringLiteral("section"), QStringLiteral("python"));
            QJsonObject request;
            request.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
            request.insert(QStringLiteral("id"), 9001);
            request.insert(QStringLiteral("method"), QStringLiteral("workspace/configuration"));
            request.insert(QStringLiteral("params"), QJsonObject { { QStringLiteral("items"), QJsonArray { item } } });
            send(request);
        }
        return;
    }

    if (method == QStringLiteral("textDocument/didOpen"))
    {
        const QJsonObject document = params.value(QStringLiteral("textDocument")).toObject();
        const QString uri = document.value(QStringLiteral("uri")).toString();
        const int version = document.value(QStringLiteral("version")).toInt();
        const QString text = document.value(QStringLiteral("text")).toString();
        log(QStringLiteral("didOpen %1 v%2").arg(uri).arg(version));

        const QJsonObject result = diagnosticsFor(text, 1);
        publishDiagnostics(uri, result.value(QStringLiteral("diagnostics")).toArray(), version);

        if (g_crashOnOpen)
        {
            log(QStringLiteral("crash"));
            std::fflush(stdout);
            std::_Exit(1);
        }
        return;
    }

    if (method == QStringLiteral("textDocument/didChange"))
    {
        const QJsonObject document = params.value(QStringLiteral("textDocument")).toObject();
        const QString uri = document.value(QStringLiteral("uri")).toString();
        const int version = document.value(QStringLiteral("version")).toInt();
        const QJsonArray changes = params.value(QStringLiteral("contentChanges")).toArray();
        const QString text =
            changes.isEmpty() ? QString {} : changes.first().toObject().value(QStringLiteral("text")).toString();
        log(QStringLiteral("didChange %1 v%2").arg(uri).arg(version));

        const QJsonObject result = diagnosticsFor(text, 1);
        publishDiagnostics(uri, result.value(QStringLiteral("diagnostics")).toArray(), version);
        return;
    }

    if (method == QStringLiteral("textDocument/didSave"))
    {
        log(QStringLiteral("didSave %1")
                .arg(params.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString()));
        return;
    }

    if (method == QStringLiteral("textDocument/didClose"))
    {
        const QString uri =
            params.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString();
        log(QStringLiteral("didClose %1").arg(uri));
        publishDiagnostics(uri, {}, -1);
        return;
    }

    if (method == QStringLiteral("workspace/didChangeWatchedFiles"))
    {
        const QJsonArray changes = params.value(QStringLiteral("changes")).toArray();
        for (const QJsonValue& value : changes)
        {
            const QJsonObject change = value.toObject();
            log(QStringLiteral("didChangeWatchedFiles %1 type%2")
                    .arg(change.value(QStringLiteral("uri")).toString())
                    .arg(change.value(QStringLiteral("type")).toInt()));
        }
        return;
    }

    if (method == QStringLiteral("textDocument/hover"))
    {
        const QString uri =
            params.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString();
        static int hoverRequests = 0;
        ++hoverRequests;
        if (g_hoverContentModifiedFirst && hoverRequests == 1)
        {
            log(QStringLiteral("hover-content-modified %1").arg(uri));
            sendError(id, -32801, QStringLiteral("content modified"));
            return;
        }
        log(QStringLiteral("hover %1").arg(uri));

        QJsonObject contents;
        contents.insert(QStringLiteral("kind"), QStringLiteral("markdown"));
        contents.insert(QStringLiteral("value"), QStringLiteral("**int** main()"));

        QJsonObject result;
        result.insert(QStringLiteral("contents"), contents);
        result.insert(QStringLiteral("range"), range(0, 0, 0, 3));
        sendResult(id, result);
        return;
    }

    if (method == QStringLiteral("textDocument/definition"))
    {
        const QString uri =
            params.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString();
        log(QStringLiteral("definition %1").arg(uri));

        QJsonObject location;
        location.insert(QStringLiteral("uri"), uri);
        location.insert(QStringLiteral("range"), range(0, 0, 0, 3));
        sendResult(id, QJsonArray { location });
        return;
    }

    if (method == QStringLiteral("textDocument/documentSymbol"))
    {
        const QString uri =
            params.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString();
        log(QStringLiteral("documentSymbol %1").arg(uri));

        QJsonObject child;
        child.insert(QStringLiteral("name"), QStringLiteral("local"));
        child.insert(QStringLiteral("kind"), 13);
        child.insert(QStringLiteral("range"), range(0, 12, 0, 17));
        child.insert(QStringLiteral("selectionRange"), range(0, 12, 0, 17));

        QJsonObject mainSymbol;
        mainSymbol.insert(QStringLiteral("name"), QStringLiteral("main"));
        mainSymbol.insert(QStringLiteral("detail"), QStringLiteral("int()"));
        mainSymbol.insert(QStringLiteral("kind"), 12);
        mainSymbol.insert(QStringLiteral("range"), range(0, 0, 0, 27));
        mainSymbol.insert(QStringLiteral("selectionRange"), range(0, 4, 0, 8));
        mainSymbol.insert(QStringLiteral("children"), QJsonArray { child });

        sendResult(id, QJsonArray { mainSymbol });
        return;
    }

    if (method == QStringLiteral("textDocument/references"))
    {
        const QJsonObject textDocument = params.value(QStringLiteral("textDocument")).toObject();
        const QString uri = textDocument.value(QStringLiteral("uri")).toString();
        const QJsonObject positionJson = params.value(QStringLiteral("position")).toObject();
        const int line = positionJson.value(QStringLiteral("line")).toInt();
        const int character = positionJson.value(QStringLiteral("character")).toInt();
        const bool includeDeclaration =
            params.value(QStringLiteral("context")).toObject().value(QStringLiteral("includeDeclaration")).toBool();
        log(QStringLiteral("references %1 %2 %3 %4").arg(uri).arg(line).arg(character).arg(includeDeclaration ? 1 : 0));

        // The request line selects the answer so one session covers every shape.
        if (line == 1)
        {
            sendResult(id, QJsonValue {});
            return;
        }
        if (line == 2)
        {
            sendResult(id, QJsonArray {});
            return;
        }
        if (line == 3)
        {
            sendError(id, -32603, QStringLiteral("references failed"));
            return;
        }

        const int slash = uri.lastIndexOf(QLatin1Char { '/' });
        const QString otherUri = uri.left(slash + 1) + QStringLiteral("b.cpp");

        QJsonObject first;
        first.insert(QStringLiteral("uri"), uri);
        first.insert(QStringLiteral("range"), range(0, 0, 0, 3));

        QJsonObject second;
        second.insert(QStringLiteral("uri"), otherUri);
        second.insert(QStringLiteral("range"), range(1, 2, 1, 6));

        sendResult(id, QJsonArray { first, second });
        return;
    }

    if (method == QStringLiteral("textDocument/prepareTypeHierarchy"))
    {
        const QString uri =
            params.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString();
        const QJsonObject positionJson = params.value(QStringLiteral("position")).toObject();
        log(QStringLiteral("prepareTypeHierarchy %1 %2 %3")
                .arg(uri)
                .arg(positionJson.value(QStringLiteral("line")).toInt())
                .arg(positionJson.value(QStringLiteral("character")).toInt()));

        QJsonObject item;
        item.insert(QStringLiteral("name"), QStringLiteral("Derived"));
        item.insert(QStringLiteral("kind"), 5);
        item.insert(QStringLiteral("detail"), QStringLiteral("class Derived"));
        item.insert(QStringLiteral("uri"), uri);
        item.insert(QStringLiteral("range"), range(0, 0, 4, 1));
        item.insert(QStringLiteral("selectionRange"), range(0, 6, 0, 13));
        item.insert(QStringLiteral("data"), QJsonObject { { QStringLiteral("id"), QStringLiteral("derived") } });
        sendResult(id, QJsonArray { item });
        return;
    }

    if (method == QStringLiteral("typeHierarchy/supertypes")
        || method == QStringLiteral("typeHierarchy/subtypes"))
    {
        const bool supertypes = method == QStringLiteral("typeHierarchy/supertypes");
        const QJsonObject item = params.value(QStringLiteral("item")).toObject();
        const QString uri = item.value(QStringLiteral("uri")).toString();
        const QString name = item.value(QStringLiteral("name")).toString();
        log(QStringLiteral("%1 %2").arg(method, name));

        QJsonObject neighbour;
        neighbour.insert(QStringLiteral("name"), supertypes ? QStringLiteral("Base") : QStringLiteral("Child"));
        neighbour.insert(QStringLiteral("kind"), 5);
        neighbour.insert(QStringLiteral("detail"), supertypes ? QStringLiteral("class Base")
                                                             : QStringLiteral("class Child"));
        neighbour.insert(QStringLiteral("uri"), uri);
        neighbour.insert(QStringLiteral("range"), range(0, 0, 4, 1));
        neighbour.insert(QStringLiteral("selectionRange"), range(0, 6, 0, 13));
        neighbour.insert(QStringLiteral("data"), QJsonObject { { QStringLiteral("id"), name } });
        sendResult(id, QJsonArray { neighbour });
        return;
    }

    if (method == QStringLiteral("textDocument/completion"))
    {
        const QString uri =
            params.value(QStringLiteral("textDocument")).toObject().value(QStringLiteral("uri")).toString();
        log(QStringLiteral("completion %1").arg(uri));

        QJsonObject alpha;
        alpha.insert(QStringLiteral("label"), QStringLiteral("alpha"));
        alpha.insert(QStringLiteral("detail"), QStringLiteral("int"));
        alpha.insert(QStringLiteral("insertText"), QStringLiteral("alpha"));
        alpha.insert(QStringLiteral("filterText"), QStringLiteral("alpha"));
        alpha.insert(QStringLiteral("kind"), 6);
        alpha.insert(QStringLiteral("data"), QJsonObject { { QStringLiteral("origin"), QStringLiteral("alpha") } });

        QJsonObject beta;
        beta.insert(QStringLiteral("label"), QStringLiteral("beta()"));
        beta.insert(QStringLiteral("detail"), QStringLiteral("double"));
        beta.insert(QStringLiteral("insertText"), QStringLiteral("beta"));
        beta.insert(QStringLiteral("filterText"), QStringLiteral("beta"));

        sendResult(id, QJsonArray { alpha, beta });
        return;
    }

    if (method == QStringLiteral("completionItem/resolve"))
    {
        log(QStringLiteral("completionResolve"));
        QJsonObject item = params;

        QJsonObject edit;
        edit.insert(QStringLiteral("range"), range(0, 0, 0, 0));
        edit.insert(QStringLiteral("newText"), QStringLiteral("use fake;\n\n"));
        item.insert(QStringLiteral("additionalTextEdits"), QJsonArray { edit });
        item.insert(QStringLiteral("detail"), QStringLiteral("resolved detail"));
        sendResult(id, item);
        return;
    }

    if (method == QStringLiteral("textDocument/formatting")
        || method == QStringLiteral("textDocument/rangeFormatting"))
    {
        const QJsonObject options = params.value(QStringLiteral("options")).toObject();
        log(QStringLiteral("%1 tabSize=%2 insertSpaces=%3")
                .arg(method)
                .arg(options.value(QStringLiteral("tabSize")).toInt())
                .arg(options.value(QStringLiteral("insertSpaces")).toBool() ? 1 : 0));
        sendResult(id, QJsonArray {});
        return;
    }

    if (method == QStringLiteral("shutdown"))
    {
        log(QStringLiteral("shutdown"));
        sendResult(id, QJsonValue {});
        return;
    }

    if (method == QStringLiteral("exit"))
    {
        log(QStringLiteral("exit"));
        std::exit(0);
    }

    if (!method.isEmpty())
    {
        if (!id.isUndefined() && !id.isNull())
        {
            sendError(id, -32601, QStringLiteral("Method not found: %1").arg(method));
        }
        return;
    }
}

bool takeFrame(QByteArray& buffer, QByteArray* body)
{
    const int terminator = buffer.indexOf("\r\n\r\n");
    if (terminator < 0)
    {
        return false;
    }

    int length = -1;
    for (const QByteArray& line : buffer.left(terminator).split('\n'))
    {
        const QByteArray trimmed = line.trimmed();
        if (trimmed.toLower().startsWith("content-length:"))
        {
            length = trimmed.mid(int(QByteArrayLiteral("content-length:").size())).trimmed().toInt();
        }
    }

    if (length < 0)
    {
        log(QStringLiteral("bad header"));
        std::exit(2);
    }

    const int headerEnd = terminator + 4;
    if (buffer.size() < headerEnd + length)
    {
        return false;
    }

    *body = buffer.mid(headerEnd, length);
    buffer.remove(0, headerEnd + length);
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    // LSP frames are binary even though they contain CRLF separators. The protocol uses the
    // OS standard handles directly below; also switch the CRT streams to binary so any
    // incidental stdio output cannot rewrite the frame headers on Windows.
#if defined(Q_OS_WIN)
    const int previousInputMode = _setmode(_fileno(stdin), _O_BINARY);
    const int previousOutputMode = _setmode(_fileno(stdout), _O_BINARY);
    const int previousErrorMode = _setmode(_fileno(stderr), _O_BINARY);
#endif

    QCoreApplication app { argc, argv };
    const QStringList arguments = app.arguments();
    const QString transcriptPath = argumentValue(arguments, QStringLiteral("--transcript"));
    if (!transcriptPath.isEmpty())
    {
        g_transcript = new QFile { transcriptPath };
        if (g_transcript->open(QIODevice::Append | QIODevice::WriteOnly | QIODevice::Text))
        {
            log(QStringLiteral("start %1").arg(QCoreApplication::applicationPid()));
        }
    }

    g_crashOnOpen = argumentValue(arguments, QStringLiteral("--crash")) == QStringLiteral("always");
    g_hoverContentModifiedFirst =
        argumentValue(arguments, QStringLiteral("--hover-content-modified")) == QStringLiteral("first");
    g_requestConfiguration =
        argumentValue(arguments, QStringLiteral("--request-configuration")) == QStringLiteral("always");

    // The transcript records the command line, so a test can assert the arguments gusu passed.
    for (const QString& argument : arguments)
    {
        log(QStringLiteral("arg %1").arg(argument));
    }

    // A marker in the transcript tells a failing integration test which helper binary ran.
#if defined(Q_OS_WIN)
    log(QStringLiteral("fake-lsp binary stdio %1 %2 %3")
            .arg(previousInputMode)
            .arg(previousOutputMode)
            .arg(previousErrorMode));
#else
    log(QStringLiteral("fake-lsp binary stdio"));
#endif

    QByteArray buffer;
    char chunk[4096];
    for (;;)
    {
        const qsizetype got = readInput(chunk, qsizetype(sizeof(chunk)));
        if (got <= 0)
        {
            break;
        }

        buffer.append(chunk, int(got));

        QByteArray body;
        while (takeFrame(buffer, &body))
        {
            const QJsonDocument document = QJsonDocument::fromJson(body);
            if (document.isObject())
            {
                handleMessage(document.object());
            }
        }
    }

    log(QStringLiteral("eof"));
    return 0;
}
