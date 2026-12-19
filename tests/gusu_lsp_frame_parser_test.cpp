// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuLspFrameParser: incremental Content-Length framing, multiple frames, malformed input.

#include "SuLspFrameParser.h"

#include <QCoreApplication>
#include <QTextStream>

namespace
{
int failures = 0;

void check(bool condition, const QString& message)
{
    QTextStream stream { condition ? stdout : stderr };
    stream << (condition ? "ok: " : "FAIL: ") << message << '\n';
    if (!condition)
    {
        ++failures;
    }
}

QByteArray frame(const QByteArray& body, const QByteArray& header = "Content-Length: ")
{
    QByteArray result = header + QByteArray::number(body.size()) + "\r\n\r\n" + body;
    return result;
}
} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app { argc, argv };

    SuLspFrameParser parser;

    parser.append(frame("{\"jsonrpc\":\"2.0\"}"));
    const QList<QByteArray> first = parser.takeMessages();
    check(first.size() == 1, QStringLiteral("one complete frame is returned"));
    check(first.value(0) == QByteArray { "{\"jsonrpc\":\"2.0\"}" }, QStringLiteral("the body is preserved"));

    const QByteArray whole = frame("one") + frame("two");
    parser.append(whole.left(5));
    check(parser.takeMessages().isEmpty(), QStringLiteral("a partial header waits"));
    parser.append(whole.mid(5, 10));
    check(parser.takeMessages().isEmpty(), QStringLiteral("a partial body waits"));
    parser.append(whole.mid(15));
    const QList<QByteArray> two = parser.takeMessages();
    check(two.size() == 2, QStringLiteral("two frames in one stream are returned"));
    check(two.value(0) == QByteArray { "one" } && two.value(1) == QByteArray { "two" },
          QStringLiteral("both bodies are preserved in order"));

    parser.append(frame("extra", "content-length: "));
    check(parser.takeMessages().size() == 1, QStringLiteral("the header name is case-insensitive"));

    parser.append("Content-Type: application/vscode-jsonrpc\r\nContent-Length: 3\r\n\r\nabc");
    check(parser.takeMessages().size() == 1, QStringLiteral("unknown headers are ignored"));

    parser.reset();
    parser.append("Content-Length: nope\r\n\r\n");
    parser.takeMessages();
    check(parser.isBroken(), QStringLiteral("an invalid Content-Length marks the parser broken"));
    check(!parser.errorString().isEmpty(), QStringLiteral("the broken parser reports a reason"));
    parser.append(frame("ignored"));
    check(parser.takeMessages().isEmpty(), QStringLiteral("a broken parser ignores further data"));

    parser.reset();
    check(!parser.isBroken(), QStringLiteral("reset clears the broken state"));
    parser.setMaximumBodyBytes(3);
    parser.append(frame("four"));
    parser.takeMessages();
    check(parser.isBroken(), QStringLiteral("a body above the configured limit marks the parser broken"));

    return failures == 0 ? 0 : 1;
}
