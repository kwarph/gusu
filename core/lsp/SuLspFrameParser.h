// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "SuGlobal.h"

#include <QByteArray>
#include <QList>
#include <QString>

QT_BEGIN_NAMESPACE

/**
 * @class SuLspFrameParser
 * @brief Splits a byte stream into the Content-Length framed messages of a language server.
 *
 * @details The parser is incremental: a caller appends whatever a QProcess read and takes
 * the complete bodies. Header names are matched case-insensitively, unknown headers are
 * ignored, and several frames in one read are all returned. A malformed frame or one above
 * the configured body limit marks the parser broken instead of throwing or growing without
 * bound; the owner should then stop the session.
 *
 * The parser never interprets JSON and never touches the event loop.
 */
class GUSU_EXPORT SuLspFrameParser
{
public:
    SuLspFrameParser() = default;
    ~SuLspFrameParser() = default;

    SuLspFrameParser(const SuLspFrameParser&) = delete;
    SuLspFrameParser& operator=(const SuLspFrameParser&) = delete;

    /// Appends raw bytes read from the server.
    void append(const QByteArray& bytes);

    /// Removes and returns every complete body currently buffered.
    QList<QByteArray> takeMessages();

    /// True after a malformed or oversized frame; the buffer is dropped and no further
    /// messages are produced until reset().
    bool isBroken() const;

    /// A human-readable reason for isBroken(), or an empty string.
    QString errorString() const;

    /// Drops all buffered data and clears the broken state.
    void reset();

    /// The largest body accepted, in bytes; the default is 64 MiB.
    void setMaximumBodyBytes(int bytes);
    int maximumBodyBytes() const;

private:
    void markBroken(const QString& reason);

private:
    QByteArray mBuffer;
    QString mError;
    int mMaximumBodyBytes { 64 * 1024 * 1024 };
    bool mBroken { false };
};

QT_END_NAMESPACE
