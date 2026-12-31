// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuTextEncoding.h"

#include "SuEditorSettings.h"
#include "SuProject.h"
#include "SuProjectManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QStringDecoder>
#include <QTextCodec>
#include <QcwSettings.h>

QT_BEGIN_NAMESPACE

namespace
{
const QStringList& curatedEncodings()
{
    static const QStringList encodings {
        QStringLiteral("UTF-8"),        QStringLiteral("UTF-16LE"),     QStringLiteral("UTF-16BE"),
        QStringLiteral("UTF-32LE"),     QStringLiteral("UTF-32BE"),     QStringLiteral("ISO-8859-1"),
        QStringLiteral("System"),       QStringLiteral("GB18030"),      QStringLiteral("GBK"),
        QStringLiteral("GB2312"),       QStringLiteral("Big5"),         QStringLiteral("Big5-HKSCS"),
        QStringLiteral("Shift-JIS"),    QStringLiteral("EUC-JP"),       QStringLiteral("EUC-KR"),
        QStringLiteral("windows-1252"), QStringLiteral("windows-1251"), QStringLiteral("KOI8-R"),
        QStringLiteral("IBM866"),       QStringLiteral("ISO-8859-2"),   QStringLiteral("ISO-8859-5"),
        QStringLiteral("ISO-8859-15"),  QStringLiteral("MacRoman"),
    };
    return encodings;
}

QTextCodec* codecFor(const QString& encoding)
{
    if (encoding == QLatin1String("System"))
    {
        return QTextCodec::codecForLocale();
    }
    return QTextCodec::codecForName(encoding.toLatin1());
}

QByteArray bomBytesFor(const QString& encoding)
{
    if (encoding == QLatin1String("UTF-8"))
    {
        return QByteArray::fromHex("efbbbf");
    }
    if (encoding == QLatin1String("UTF-16LE"))
    {
        return QByteArray::fromHex("fffe");
    }
    if (encoding == QLatin1String("UTF-16BE"))
    {
        return QByteArray::fromHex("feff");
    }
    if (encoding == QLatin1String("UTF-32LE"))
    {
        return QByteArray::fromHex("fffe0000");
    }
    if (encoding == QLatin1String("UTF-32BE"))
    {
        return QByteArray::fromHex("0000feff");
    }
    return {};
}

int bomLengthFor(const QByteArray& bytes, QString* encoding)
{
    // UTF-32LE starts with the UTF-16LE BOM; check the longer markers first.
    for (const QString& candidate : { QStringLiteral("UTF-32BE"), QStringLiteral("UTF-32LE"),
                                      QStringLiteral("UTF-16BE"), QStringLiteral("UTF-16LE"), QStringLiteral("UTF-8") })
    {
        const QByteArray bom = bomBytesFor(candidate);
        if (!bom.isEmpty() && bytes.startsWith(bom))
        {
            if (encoding)
            {
                *encoding = candidate;
            }
            return bom.size();
        }
    }
    return 0;
}

bool isPlainAscii(const QByteArray& bytes)
{
    for (const char byte : bytes)
    {
        const auto value = static_cast<unsigned char>(byte);
        if (value == 0 || value >= 0x80)
        {
            return false;
        }
    }
    return true;
}

bool isValidUtf8(const QByteArray& bytes)
{
    QStringDecoder decoder { QStringDecoder::Utf8 };
    decoder.decode(bytes);
    return !decoder.hasError();
}

QString likelyUtf16(const QByteArray& bytes)
{
    if (bytes.size() < 4 || (bytes.size() % 2) != 0)
    {
        return {};
    }

    const int samples = qMin(bytes.size(), 4096) / 2;
    int evenZeros = 0;
    int oddZeros = 0;
    for (int index = 0; index < samples; ++index)
    {
        if (bytes.at(index * 2) == 0)
        {
            ++evenZeros;
        }
        if (bytes.at(index * 2 + 1) == 0)
        {
            ++oddZeros;
        }
    }

    if (samples >= 2 && oddZeros * 4 >= samples && evenZeros * 10 < samples)
    {
        return QStringLiteral("UTF-16LE");
    }
    if (samples >= 2 && evenZeros * 4 >= samples && oddZeros * 10 < samples)
    {
        return QStringLiteral("UTF-16BE");
    }
    return {};
}

bool isUnicodeEncoding(const QString& encoding)
{
    return encoding == QLatin1String("UTF-8") || encoding == QLatin1String("UTF-16LE") ||
           encoding == QLatin1String("UTF-16BE") || encoding == QLatin1String("UTF-32LE") ||
           encoding == QLatin1String("UTF-32BE");
}

bool decodeWith(const QByteArray& bytes, const QString& encoding, QString* text)
{
    QTextCodec* codec = codecFor(encoding);
    if (!codec)
    {
        return false;
    }
    QTextCodec::ConverterState state;
    *text = codec->toUnicode(bytes.constData(), bytes.size(), &state);
    return state.invalidChars == 0;
}
} // namespace

class SuTextStreamDecoderPrivate
{
public:
    explicit SuTextStreamDecoderPrivate(const QString& requested)
    {
        const QString canonical = SuTextEncoding::canonicalName(requested);
        encoding = canonical.isEmpty() ? QStringLiteral("System") : canonical;
        codec = codecFor(encoding);
        if (!codec)
        {
            encoding = QStringLiteral("System");
            codec = codecFor(encoding);
        }
        reset();
    }

    void reset()
    {
        decoder = codec ? std::make_unique<QTextDecoder>(codec) : nullptr;
    }

    QString encoding;
    QTextCodec* codec { nullptr };
    std::unique_ptr<QTextDecoder> decoder;
};

QStringList SuTextEncoding::availableEncodings()
{
    QStringList result;
    for (const QString& encoding : curatedEncodings())
    {
        if (encoding == QLatin1String("System") || codecFor(encoding))
        {
            result.append(encoding);
        }
    }
    return result;
}

QString SuTextEncoding::canonicalName(const QString& name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
    {
        return {};
    }
    if (trimmed.compare(QLatin1String("System Default"), Qt::CaseInsensitive) == 0)
    {
        return QStringLiteral("System");
    }
    for (const QString& encoding : availableEncodings())
    {
        if (trimmed.compare(encoding, Qt::CaseInsensitive) == 0)
        {
            return encoding;
        }
    }
    return {};
}

QString SuTextEncoding::displayName(const QString& name)
{
    const QString encoding = canonicalName(name);
    if (encoding == QLatin1String("System"))
    {
        const QTextCodec* codec = QTextCodec::codecForLocale();
        return QCoreApplication::translate("SuTextEncoding", "System Default (%1)")
            .arg(codec ? QString::fromLatin1(codec->name()) : QStringLiteral("Locale"));
    }
    return encoding.isEmpty() ? name : encoding;
}

QString SuTextEncoding::bomEncoding(const QByteArray& bytes)
{
    QString encoding;
    return bomLengthFor(bytes, &encoding) > 0 ? encoding : QString {};
}

SuTextEncoding::Decoded
SuTextEncoding::decode(const QByteArray& bytes, const QString& fallbackEncoding, bool forceEncoding)
{
    Decoded result;
    const QString fallback =
        canonicalName(fallbackEncoding).isEmpty() ? QStringLiteral("UTF-8") : canonicalName(fallbackEncoding);
    QByteArray payload = bytes;

    if (!forceEncoding)
    {
        QString bomEncoding;
        const int bomLength = bomLengthFor(bytes, &bomEncoding);
        if (bomLength > 0)
        {
            result.encoding = bomEncoding;
            result.hasBom = true;
            payload = bytes.mid(bomLength);
        }
        else if (bytes.isEmpty())
        {
            result.encoding = fallback;
            result.hasBom = defaultBomForNewFile(fallback);
        }
        else
        {
            QString detected = likelyUtf16(bytes);
            if (!detected.isEmpty())
            {
                result.encoding = detected;
            }
            else if (isPlainAscii(bytes))
            {
                // A plain ASCII file is compatible with every ASCII-based encoding. Honour the
                // project's declared encoding so typing non-ASCII text keeps it; UTF-16/32
                // defaults cannot describe plain bytes without a BOM.
                result.encoding = isUnicodeEncoding(fallback) && fallback != QLatin1String("UTF-8") ?
                                      QStringLiteral("UTF-8") :
                                      fallback;
            }
            else if (fallback != QLatin1String("UTF-8"))
            {
                // A project/workspace encoding other than UTF-8 is an explicit policy. Some
                // legacy byte pairs are also valid UTF-8 by coincidence, so detection must not
                // silently override the declared encoding; the editor can still reopen the
                // file with another encoding explicitly.
                result.encoding = fallback;
            }
            else if (isValidUtf8(bytes))
            {
                result.encoding = QStringLiteral("UTF-8");
            }
            else
            {
                result.encoding = fallback;
            }
        }
    }
    else
    {
        result.encoding = fallback;
        QString bomEncoding;
        const int bomLength = bomLengthFor(bytes, &bomEncoding);
        if (bomLength > 0 && bomEncoding.compare(result.encoding, Qt::CaseInsensitive) == 0)
        {
            result.hasBom = true;
            payload = bytes.mid(bomLength);
        }
    }

    result.ok = decodeWith(payload, result.encoding, &result.text);
    return result;
}

QByteArray SuTextEncoding::encode(const QString& text, const QString& encoding, bool hasBom, bool* ok, QString* error)
{
    const QString canonical = canonicalName(encoding);
    QTextCodec* codec = codecFor(canonical);
    if (!codec)
    {
        if (error)
        {
            *error = QCoreApplication::translate("SuTextEncoding", "Unknown text encoding: %1").arg(encoding);
        }
        if (ok)
        {
            *ok = false;
        }
        return {};
    }

    QTextCodec::ConverterState state;
    QByteArray bytes = codec->fromUnicode(text.constData(), text.size(), &state);
    if (state.invalidChars != 0)
    {
        if (error)
        {
            *error = QCoreApplication::translate("SuTextEncoding",
                                                 "The text contains characters that cannot be encoded as %1.")
                         .arg(displayName(canonical));
        }
        if (ok)
        {
            *ok = false;
        }
        return {};
    }

    const QByteArray bom = isUnicodeEncoding(canonical) ? bomBytesFor(canonical) : QByteArray {};
    if (hasBom && !bom.isEmpty())
    {
        bytes.prepend(bom);
    }
    if (ok)
    {
        *ok = true;
    }
    if (error)
    {
        error->clear();
    }
    return bytes;
}

QList<SuTextEncoding::Rule> SuTextEncoding::parseRules(const QString& json)
{
    QList<Rule> rules;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray())
    {
        return rules;
    }
    for (const QJsonValue& value : document.array())
    {
        if (!value.isObject())
        {
            continue;
        }
        const QJsonObject object = value.toObject();
        QString pattern = object.value(QStringLiteral("pattern")).toString().trimmed();
        pattern.replace(QLatin1Char('\\'), QLatin1Char('/'));
        const QString encoding = canonicalName(object.value(QStringLiteral("encoding")).toString());
        if (pattern.isEmpty() || encoding.isEmpty())
        {
            continue;
        }
        SuPathGlob glob;
        if (!SuPathGlob::compile(pattern, &glob))
        {
            continue;
        }
        rules.append(Rule { pattern, encoding, glob });
    }
    return rules;
}

QString SuTextEncoding::serializeRules(const QList<Rule>& rules)
{
    QJsonArray array;
    for (const Rule& rule : rules)
    {
        QString pattern = rule.pattern.trimmed();
        pattern.replace(QLatin1Char('\\'), QLatin1Char('/'));
        const QString encoding = canonicalName(rule.encoding);
        if (pattern.isEmpty() || encoding.isEmpty())
        {
            continue;
        }
        SuPathGlob glob;
        if (!SuPathGlob::compile(pattern, &glob))
        {
            continue;
        }
        QJsonObject object;
        object.insert(QStringLiteral("pattern"), pattern);
        object.insert(QStringLiteral("encoding"), encoding);
        array.append(object);
    }
    return QString::fromUtf8(QJsonDocument { array }.toJson(QJsonDocument::Compact));
}

QString SuTextEncoding::encodingForRules(const QList<Rule>& rules, const QString& relativePath)
{
    for (const Rule& rule : rules)
    {
        if (rule.glob.matches(relativePath, false))
        {
            return rule.encoding;
        }
    }
    return {};
}

bool SuTextEncoding::isWideEncoding(const QString& encoding)
{
    const QString canonical = canonicalName(encoding);
    return canonical == QLatin1String("UTF-16LE") || canonical == QLatin1String("UTF-16BE") ||
           canonical == QLatin1String("UTF-32LE") || canonical == QLatin1String("UTF-32BE");
}

SuTextEncoding::Snapshot SuTextEncoding::snapshot()
{
    Snapshot result;
    result.workspaceDefaultEncoding = workspaceDefaultEncoding();
    if (SuProjectManager* manager = SuProjectManager::instance())
    {
        for (SuProject* project : manager->allProjects())
        {
            if (!project)
            {
                continue;
            }
            ProjectRules entry;
            entry.root = QDir::cleanPath(project->location());
            if (entry.root.isEmpty())
            {
                continue;
            }
            const QString projectEncoding =
                canonicalName(project->settingValue(QString(SuEditorSettings::ProjectEncodingKey)).toString());
            entry.fallbackEncoding = projectEncoding.isEmpty() ? result.workspaceDefaultEncoding : projectEncoding;
            entry.rules = parseRules(project->settingValue(QString(SuEditorSettings::EncodingRulesKey)).toString());
            result.projects.append(entry);
        }
    }
    return result;
}

QString SuTextEncoding::encodingForPath(const Snapshot& snapshot, const QString& path)
{
    const QString absolute = QDir::cleanPath(path);
    const ProjectRules* best = nullptr;
    int bestLength = -1;
    for (const ProjectRules& project : snapshot.projects)
    {
        const QString root = QDir::cleanPath(project.root);
        if (root.isEmpty())
        {
            continue;
        }
        const QString prefix = root.endsWith(QLatin1Char('/')) ? root : root + QLatin1Char('/');
        if (absolute != root && !absolute.startsWith(prefix))
        {
            continue;
        }
        if (root.size() > bestLength)
        {
            best = &project;
            bestLength = root.size();
        }
    }
    if (!best)
    {
        return snapshot.workspaceDefaultEncoding;
    }

    const QString relative = QDir::fromNativeSeparators(QDir { best->root }.relativeFilePath(absolute));
    if (relative.isEmpty() || relative.startsWith(QLatin1String("..")))
    {
        return best->fallbackEncoding;
    }
    const QString matched = encodingForRules(best->rules, relative);
    return matched.isEmpty() ? best->fallbackEncoding : matched;
}

QString SuTextEncoding::defaultForPath(const QString& path)
{
    return encodingForPath(snapshot(), path);
}

QString SuTextEncoding::workspaceDefaultEncoding()
{
    const QString configured = canonicalName(SuEditorSettings::load().defaultEncoding);
    return configured.isEmpty() ? QStringLiteral("UTF-8") : configured;
}

bool SuTextEncoding::defaultBomForNewFile(const QString& encoding)
{
    const QString canonical = canonicalName(encoding);
    if (canonical == QLatin1String("UTF-8"))
    {
        return SuEditorSettings::load().newFileBom;
    }
    return canonical == QLatin1String("UTF-16LE") || canonical == QLatin1String("UTF-16BE") ||
           canonical == QLatin1String("UTF-32LE") || canonical == QLatin1String("UTF-32BE");
}

QString SuTextEncoding::newFileLineEnding()
{
    const QString configured = SuEditorSettings::load().newFileLineEnding;
    return configured.compare(QLatin1String("CRLF"), Qt::CaseInsensitive) == 0 ? QStringLiteral("CRLF") :
                                                                                 QStringLiteral("LF");
}

QString SuTextEncoding::toolEncoding()
{
    const QString configured = QcwSettings::get().value(ToolEncodingKey).toString();
    const QString canonical = canonicalName(configured);
    return canonical.isEmpty() ? QStringLiteral("System") : canonical;
}

QString SuTextEncoding::decodeToolOutput(const QByteArray& bytes)
{
    return SuTextEncoding::decode(bytes, toolEncoding(), true).text;
}

SuTextStreamDecoder::SuTextStreamDecoder(const QString& encoding) :
    impl { std::make_unique<SuTextStreamDecoderPrivate>(encoding) }
{
}

SuTextStreamDecoder::~SuTextStreamDecoder() = default;

void SuTextStreamDecoder::reset()
{
    if (impl)
    {
        impl->reset();
    }
}

QString SuTextStreamDecoder::decode(const QByteArray& bytes)
{
    if (!impl || !impl->decoder)
    {
        return {};
    }
    return impl->decoder->toUnicode(bytes);
}

QString SuTextStreamDecoder::encoding() const
{
    return impl ? impl->encoding : QString {};
}

QT_END_NAMESPACE
