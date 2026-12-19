// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuLspFrameParser.h"

QT_BEGIN_NAMESPACE

namespace
{
constexpr int MaximumHeaderBytes { 8 * 1024 };
constexpr char HeaderSeparator[] = "\r\n\r\n";
constexpr int HeaderSeparatorSize { 4 };
} // namespace

void SuLspFrameParser::append(const QByteArray& bytes)
{
    if (mBroken || bytes.isEmpty())
    {
        return;
    }

    mBuffer.append(bytes);
}

QList<QByteArray> SuLspFrameParser::takeMessages()
{
    QList<QByteArray> messages;
    if (mBroken)
    {
        return messages;
    }

    for (;;)
    {
        const int separator = mBuffer.indexOf(HeaderSeparator);
        if (separator < 0)
        {
            if (mBuffer.size() > MaximumHeaderBytes)
            {
                markBroken(QStringLiteral("LSP header exceeds %1 bytes").arg(MaximumHeaderBytes));
            }
            break;
        }

        const QByteArray header = mBuffer.left(separator);
        int contentLength = -1;
        const QList<QByteArray> lines = header.split('\n');
        for (const QByteArray& rawLine : lines)
        {
            const QByteArray line = rawLine.trimmed();
            const int colon = line.indexOf(':');
            if (colon <= 0)
            {
                continue;
            }

            const QByteArray name = line.left(colon).trimmed().toLower();
            if (name != "content-length")
            {
                continue;
            }

            bool ok = false;
            contentLength = line.mid(colon + 1).trimmed().toInt(&ok);
            if (!ok)
            {
                contentLength = -1;
            }
        }

        if (contentLength < 0)
        {
            markBroken(QStringLiteral("LSP frame has no valid Content-Length"));
            break;
        }

        if (contentLength > mMaximumBodyBytes)
        {
            markBroken(QStringLiteral("LSP body exceeds %1 bytes").arg(mMaximumBodyBytes));
            break;
        }

        const int bodyStart = separator + HeaderSeparatorSize;
        if (mBuffer.size() < bodyStart + contentLength)
        {
            break;
        }

        messages.append(mBuffer.mid(bodyStart, contentLength));
        mBuffer.remove(0, bodyStart + contentLength);
    }

    return messages;
}

bool SuLspFrameParser::isBroken() const
{
    return mBroken;
}

QString SuLspFrameParser::errorString() const
{
    return mError;
}

void SuLspFrameParser::reset()
{
    mBuffer.clear();
    mError.clear();
    mBroken = false;
}

void SuLspFrameParser::setMaximumBodyBytes(int bytes)
{
    mMaximumBodyBytes = qMax(0, bytes);
}

int SuLspFrameParser::maximumBodyBytes() const
{
    return mMaximumBodyBytes;
}

void SuLspFrameParser::markBroken(const QString& reason)
{
    mBroken = true;
    mError = reason;
    mBuffer.clear();
}

QT_END_NAMESPACE
