// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// Text encoding names, BOM/UTF detection, codec round trips and the project/workspace defaults.

#include "SuDocument.h"
#include "SuEditorSettings.h"
#include "SuGlobalPreferencesPage.h"
#include "SuProject.h"
#include "SuProjectManager.h"
#include "SuSearchResultApplier.h"
#include "SuTextEncoding.h"
#include "SuWorkspacePaths.h"
#include "TestProjectCreator.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTextStream>

#include <QcwPluginManager.h>
#include <QcwSettings.h>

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

bool writeBytes(const QString& path, const QByteArray& bytes)
{
    QFile file { path };
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(bytes) == bytes.size();
}

QByteArray readBytes(const QString& path)
{
    QFile file { path };
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray {};
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-text-encoding-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));

    const QStringList encodings = SuTextEncoding::availableEncodings();
    check(encodings.contains(QStringLiteral("UTF-8")) && encodings.contains(QStringLiteral("UTF-16LE")) &&
              encodings.contains(QStringLiteral("GBK")) && encodings.contains(QStringLiteral("windows-1252")) &&
              encodings.contains(QStringLiteral("System")),
          QStringLiteral("the common text encodings are offered"));
    check(SuTextEncoding::canonicalName(QStringLiteral("gbk")) == QStringLiteral("GBK"),
          QStringLiteral("encoding names are matched case-insensitively"));
    check(!SuTextEncoding::displayName(QStringLiteral("System")).isEmpty(),
          QStringLiteral("the System encoding has a display name"));
    check(SuTextEncoding::bomEncoding(QByteArray::fromHex("efbbbf61")) == QStringLiteral("UTF-8"),
          QStringLiteral("a BOM names the encoding it declares"));
    check(SuTextEncoding::isWideEncoding(QStringLiteral("UTF-16LE")) &&
              SuTextEncoding::isWideEncoding(QStringLiteral("UTF-32BE")) &&
              !SuTextEncoding::isWideEncoding(QStringLiteral("UTF-8")),
          QStringLiteral("only UTF-16/UTF-32 are wide encodings"));

    // Project path rules: JSON round trips, invalid entries, first-match order and glob shape.
    check(SuTextEncoding::parseRules(QStringLiteral("[]")).isEmpty() &&
              SuTextEncoding::parseRules(QStringLiteral("not json")).isEmpty(),
          QStringLiteral("an empty or malformed rule list yields no rules"));
    const QList<SuTextEncoding::Rule> parsedRules = SuTextEncoding::parseRules(QStringLiteral(
        R"([{"pattern":"dir\\*.c","encoding":"gbk"},{"pattern":"/","encoding":"UTF-8"},{"pattern":"x","encoding":"bogus"},{"pattern":"*.txt"}])"));
    check(parsedRules.size() == 1 && parsedRules.first().pattern == QStringLiteral("dir/*.c") &&
              parsedRules.first().encoding == QStringLiteral("GBK"),
          QStringLiteral("invalid patterns and encodings are skipped and separators are normalized"));
    const QList<SuTextEncoding::Rule> firstMatchRules = SuTextEncoding::parseRules(QStringLiteral(
        R"([{"pattern":"*.c","encoding":"UTF-8"},{"pattern":"legacy/**/*.c","encoding":"GBK"},{"pattern":"/root/*.h","encoding":"UTF-16LE"}])"));
    check(SuTextEncoding::encodingForRules(firstMatchRules, QStringLiteral("legacy/old.c")) == QStringLiteral("UTF-8"),
          QStringLiteral("a basename rule matches nested files and the first matching rule wins"));
    check(SuTextEncoding::encodingForRules(firstMatchRules, QStringLiteral("root/x.h")) == QStringLiteral("UTF-16LE") &&
              SuTextEncoding::encodingForRules(firstMatchRules, QStringLiteral("a/root/x.h")).isEmpty(),
          QStringLiteral("a leading slash anchors a rule to the project root"));
    const QList<SuTextEncoding::Rule> specificFirst = SuTextEncoding::parseRules(
        QStringLiteral(R"([{"pattern":"legacy/**/*.c","encoding":"GBK"},{"pattern":"*.c","encoding":"UTF-8"}])"));
    check(SuTextEncoding::encodingForRules(specificFirst, QStringLiteral("legacy/old.c")) == QStringLiteral("GBK") &&
              SuTextEncoding::encodingForRules(specificFirst, QStringLiteral("legacy/a/b/old.c")) ==
                  QStringLiteral("GBK") &&
              SuTextEncoding::encodingForRules(specificFirst, QStringLiteral("src/old.c")) == QStringLiteral("UTF-8"),
          QStringLiteral("** matches zero or more directories and a specific first rule wins"));
    QList<SuTextEncoding::Rule> serializedInput;
    SuTextEncoding::Rule slashRule;
    slashRule.pattern = QStringLiteral("legacy\\*.txt");
    slashRule.encoding = QStringLiteral("gbk");
    serializedInput.append(slashRule);
    SuTextEncoding::Rule invalidRule;
    invalidRule.pattern = QStringLiteral("/");
    invalidRule.encoding = QStringLiteral("UTF-8");
    serializedInput.append(invalidRule);
    const QList<SuTextEncoding::Rule> serializedRoundTrip =
        SuTextEncoding::parseRules(SuTextEncoding::serializeRules(serializedInput));
    check(serializedRoundTrip.size() == 1 && serializedRoundTrip.first().pattern == QStringLiteral("legacy/*.txt") &&
              serializedRoundTrip.first().encoding == QStringLiteral("GBK"),
          QStringLiteral("rule serialization normalizes paths and skips invalid entries"));

    const auto checkBom = [](const QByteArray& bytes, const QString& expectedEncoding, const QString& expectedText,
                             const QString& message)
    {
        const SuTextEncoding::Decoded decoded = SuTextEncoding::decode(bytes, QStringLiteral("UTF-8"));
        check(decoded.ok && decoded.hasBom && decoded.encoding == expectedEncoding && decoded.text == expectedText,
              message);
    };
    checkBom(QByteArray::fromHex("efbbbf61"), QStringLiteral("UTF-8"), QStringLiteral("a"),
             QStringLiteral("a UTF-8 BOM is detected and stripped"));
    checkBom(QByteArray::fromHex("fffe6100"), QStringLiteral("UTF-16LE"), QStringLiteral("a"),
             QStringLiteral("a UTF-16LE BOM is detected and stripped"));
    checkBom(QByteArray::fromHex("feff0061"), QStringLiteral("UTF-16BE"), QStringLiteral("a"),
             QStringLiteral("a UTF-16BE BOM is detected and stripped"));
    checkBom(QByteArray::fromHex("fffe000061000000"), QStringLiteral("UTF-32LE"), QStringLiteral("a"),
             QStringLiteral("a UTF-32LE BOM is detected and stripped"));
    checkBom(QByteArray::fromHex("0000feff00000061"), QStringLiteral("UTF-32BE"), QStringLiteral("a"),
             QStringLiteral("a UTF-32BE BOM is detected and stripped"));

    const SuTextEncoding::Decoded gbk = SuTextEncoding::decode(QByteArray::fromHex("d6d0cec4"), QStringLiteral("GBK"));
    check(gbk.ok && gbk.encoding == QStringLiteral("GBK") && gbk.text == QString::fromUtf8("中文"),
          QStringLiteral("a GBK file decodes through the legacy codec"));
    const SuTextEncoding::Decoded declared =
        SuTextEncoding::decode(QStringLiteral("中文").toUtf8(), QStringLiteral("GBK"));
    check(declared.encoding == QStringLiteral("GBK"),
          QStringLiteral("a declared non-UTF-8 fallback wins over UTF-8-looking bytes"));
    const SuTextEncoding::Decoded ascii = SuTextEncoding::decode(QByteArrayLiteral("abc"), QStringLiteral("GBK"));
    check(ascii.ok && ascii.encoding == QStringLiteral("GBK") && ascii.text == QStringLiteral("abc"),
          QStringLiteral("plain ASCII honours the project fallback encoding"));
    const SuTextEncoding::Decoded utf16WithoutBom =
        SuTextEncoding::decode(QByteArray::fromHex("61006c00700068006100"), QStringLiteral("UTF-8"));
    check(utf16WithoutBom.ok && utf16WithoutBom.encoding == QStringLiteral("UTF-16LE") &&
              utf16WithoutBom.text == QStringLiteral("alpha"),
          QStringLiteral("UTF-16 without a BOM is recognized by its NUL pattern"));

    bool encodedOk = false;
    QString error;
    check(SuTextEncoding::encode(QString::fromUtf8("中文"), QStringLiteral("GBK"), false, &encodedOk, &error) ==
                  QByteArray::fromHex("d6d0cec4") &&
              encodedOk,
          QStringLiteral("GBK encodes non-ASCII text"));
    const QByteArray utf8Bom = SuTextEncoding::encode(QStringLiteral("a"), QStringLiteral("UTF-8"), true, &encodedOk);
    check(encodedOk && utf8Bom == QByteArray::fromHex("efbbbf61"),
          QStringLiteral("UTF-8 encoding writes a BOM when requested"));
    check(SuTextEncoding::encode(QString::fromUtf8("中文"), QStringLiteral("ISO-8859-1"), false, &encodedOk, &error)
                  .isEmpty() &&
              !encodedOk && !error.isEmpty(),
          QStringLiteral("an unrepresentable character reports an encoding error"));

    // --- Tool output encoding: the setting, a stateful chunk decoder and tool input -------------
    QSettings toolStore { QcwSettings::get() };
    const QVariant previousToolEncoding = toolStore.value(SuTextEncoding::ToolEncodingKey);
    toolStore.remove(SuTextEncoding::ToolEncodingKey);
    check(SuTextEncoding::toolEncoding() == QStringLiteral("System"),
          QStringLiteral("tool output follows the system locale by default"));
    toolStore.setValue(SuTextEncoding::ToolEncodingKey, QStringLiteral("gbk"));
    check(SuTextEncoding::toolEncoding() == QStringLiteral("GBK"),
          QStringLiteral("the tool output encoding setting is canonicalized"));
    check(SuTextEncoding::decodeToolOutput(QByteArray::fromHex("d6d0cec4")) == QString::fromUtf8("中文"),
          QStringLiteral("tool output is decoded with the configured encoding"));
    toolStore.setValue(SuTextEncoding::ToolEncodingKey, QStringLiteral("not-a-codec"));
    check(SuTextEncoding::toolEncoding() == QStringLiteral("System"),
          QStringLiteral("an unknown tool output encoding falls back to the system locale"));

    SuTextStreamDecoder utf8Decoder { QStringLiteral("UTF-8") };
    const QByteArray utf8Text = QString::fromUtf8("中文测试").toUtf8();
    QString reassembled;
    for (const char byte : utf8Text)
    {
        reassembled.append(utf8Decoder.decode(QByteArray(1, byte)));
    }
    check(reassembled == QString::fromUtf8("中文测试"),
          QStringLiteral("a multi-byte UTF-8 character split across chunks is decoded"));

    SuTextStreamDecoder gbkDecoder { QStringLiteral("GBK") };
    const QByteArray gbkText = QByteArray::fromHex("d6d0cec4");
    const QString gbkFirst = gbkDecoder.decode(gbkText.left(3));
    const QString gbkSecond = gbkDecoder.decode(gbkText.mid(3));
    check(gbkFirst + gbkSecond == QString::fromUtf8("中文"),
          QStringLiteral("a GBK character split across chunks is decoded"));

    SuTextStreamDecoder resetDecoder { QStringLiteral("GBK") };
    resetDecoder.decode(QByteArray::fromHex("d6"));
    resetDecoder.reset();
    check(resetDecoder.decode(gbkText) == QString::fromUtf8("中文"),
          QStringLiteral("reset discards the incomplete multi-byte state"));

    SuTextStreamDecoder unknownDecoder { QStringLiteral("not-a-codec") };
    check(unknownDecoder.encoding() == QStringLiteral("System"),
          QStringLiteral("an unknown decoder encoding falls back to System"));

    {
        QSettings store { QcwSettings::get() };
        store.remove(SuTextEncoding::ToolEncodingKey);
        SuGlobalPreferencesPage page;
        auto* encodingCombo = page.findChild<QComboBox*>(QStringLiteral("globalToolEncoding"));
        check(encodingCombo != nullptr, QStringLiteral("the Global page offers a tool output encoding combo"));
        if (encodingCombo)
        {
            check(encodingCombo->currentData().toString() == QStringLiteral("System"),
                  QStringLiteral("the Global page defaults the tool output encoding to System"));
            encodingCombo->setCurrentIndex(encodingCombo->findData(QStringLiteral("GBK")));
            check(SuTextEncoding::toolEncoding() == QStringLiteral("GBK"),
                  QStringLiteral("changing the combo stores the tool output encoding"));
        }
    }

    if (previousToolEncoding.isValid() && !previousToolEncoding.toString().isEmpty())
    {
        toolStore.setValue(SuTextEncoding::ToolEncodingKey, previousToolEncoding);
    }
    else
    {
        toolStore.remove(SuTextEncoding::ToolEncodingKey);
    }

    const SuEditorSettings defaults = SuEditorSettings::defaults();
    SuEditorSettings settings = defaults;
    settings.defaultEncoding = QStringLiteral("UTF-16LE");
    settings.newFileLineEnding = QStringLiteral("CRLF");
    SuEditorSettings::save(settings);
    check(SuTextEncoding::workspaceDefaultEncoding() == QStringLiteral("UTF-16LE"),
          QStringLiteral("the workspace default encoding is read from the editor settings"));
    check(SuTextEncoding::newFileLineEnding() == QStringLiteral("CRLF"),
          QStringLiteral("the new-file line ending is read from the editor settings"));
    check(SuTextEncoding::defaultBomForNewFile(QStringLiteral("UTF-16LE")) &&
              !SuTextEncoding::defaultBomForNewFile(QStringLiteral("GBK")),
          QStringLiteral("UTF-16 new files default to a BOM and legacy encodings do not"));

    const QString workspaceName = QStringLiteral("text-encoding-test-%1").arg(QCoreApplication::applicationPid());
    QString workspaceError;
    check(SuWorkspacePaths::ensure(workspaceName, &workspaceError),
          QStringLiteral("the workspace is created: %1").arg(workspaceError));
    check(SuProjectManager::instance()->initialize(workspaceName, &workspaceError),
          QStringLiteral("the project manager initializes: %1").arg(workspaceError));
    QTemporaryDir temporary;
    TestProjectCreator creator;
    check(QcwPluginManager::instance()->registerPlugin(&creator),
          QStringLiteral("the test project creator is registered"));
    SuProject* project =
        creator.create(QStringLiteral("encapp"), temporary.path() + QStringLiteral("/encapp"), &workspaceError);
    check(project != nullptr, QStringLiteral("the test project is created: %1").arg(workspaceError));
    if (project)
    {
        check(SuProjectManager::instance()->add(project).first, QStringLiteral("the test project is added"));
        const QString source = project->location() + QStringLiteral("/main.cpp");
        check(SuTextEncoding::defaultForPath(source) == QStringLiteral("UTF-16LE"),
              QStringLiteral("a project without an override inherits the workspace default"));
        check(project->setSettingValue(QString(SuEditorSettings::ProjectEncodingKey), QStringLiteral("GBK")),
              QStringLiteral("the project encoding override is stored"));
        check(SuTextEncoding::defaultForPath(source) == QStringLiteral("GBK"),
              QStringLiteral("the project encoding override wins for project files"));
        check(SuTextEncoding::defaultForPath(temporary.path() + QStringLiteral("/outside.cpp")) ==
                  QStringLiteral("UTF-16LE"),
              QStringLiteral("files outside the project keep the workspace default"));

        const QString legacyPath = project->location() + QStringLiteral("/legacy/old.txt");
        check(QDir {}.mkpath(project->location() + QStringLiteral("/legacy")),
              QStringLiteral("the legacy directory is created"));
        check(project->setSettingValue(
                  QString(SuEditorSettings::EncodingRulesKey),
                  QStringLiteral(
                      R"([{"pattern":"legacy/**","encoding":"GB18030"},{"pattern":"*.bat","encoding":"gbk"}])")),
              QStringLiteral("the project path rules are stored"));
        check(SuTextEncoding::defaultForPath(legacyPath) == QStringLiteral("GB18030"),
              QStringLiteral("a project path rule overrides the project encoding"));
        check(SuTextEncoding::defaultForPath(project->location() + QStringLiteral("/scripts/build.bat")) ==
                  QStringLiteral("GBK"),
              QStringLiteral("a basename rule applies in every project directory"));
        check(SuTextEncoding::defaultForPath(source) == QStringLiteral("GBK"),
              QStringLiteral("a file without a matching rule keeps the project encoding"));
        const SuTextEncoding::Decoded ruledBom = SuTextEncoding::decode(
            QByteArray::fromHex("efbbbf") + QString::fromUtf8("旧").toUtf8(), QStringLiteral("GB18030"));
        check(ruledBom.ok && ruledBom.encoding == QStringLiteral("UTF-8") && ruledBom.text == QString::fromUtf8("旧"),
              QStringLiteral("a BOM still selects the encoding for a ruled path"));

        bool documentEncoded = false;
        QString documentError;
        const QByteArray legacyBytes = SuTextEncoding::encode(QString::fromUtf8("旧文件\n"), QStringLiteral("GB18030"),
                                                              false, &documentEncoded, &documentError);
        check(documentEncoded && writeBytes(legacyPath, legacyBytes),
              QStringLiteral("the ruled GB18030 fixture is written: %1").arg(documentError));
        SuDocument ruledDocument;
        check(ruledDocument.load(legacyPath) && ruledDocument.encoding() == QStringLiteral("GB18030") &&
                  !ruledDocument.isReadOnly() &&
                  ruledDocument.document()->toPlainText() == QString::fromUtf8("旧文件\n"),
              QStringLiteral("the editor opens a ruled file with the path encoding"));
        ruledDocument.document()->setPlainText(QString::fromUtf8("新内容\n"));
        QString saveError;
        check(ruledDocument.save(&saveError) &&
                  readBytes(legacyPath) ==
                      SuTextEncoding::encode(QString::fromUtf8("新内容\n"), QStringLiteral("GB18030"), false, nullptr),
              QStringLiteral("saving the ruled document keeps its encoding: %1").arg(saveError));

        const SuTextEncoding::Snapshot snapshot = SuTextEncoding::snapshot();
        check(SuTextEncoding::encodingForPath(snapshot, legacyPath) == QStringLiteral("GB18030"),
              QStringLiteral("a rule snapshot resolves the project path"));
        check(project->setSettingValue(QString(SuEditorSettings::EncodingRulesKey),
                                       QStringLiteral(R"([{"pattern":"legacy/**","encoding":"GBK"}])")),
              QStringLiteral("the project path rules are changed"));
        check(SuTextEncoding::encodingForPath(snapshot, legacyPath) == QStringLiteral("GB18030"),
              QStringLiteral("an existing snapshot stays stable after a rule change"));
        check(SuTextEncoding::defaultForPath(legacyPath) == QStringLiteral("GBK"),
              QStringLiteral("a new snapshot sees the changed rule"));

        check(project->setSettingValue(QString(SuEditorSettings::EncodingRulesKey),
                                       QStringLiteral(R"([{"pattern":"legacy/**","encoding":"GB18030"}])")),
              QStringLiteral("the GB18030 rule is stored for the replace round trip"));
        SuSearchMatch replacement;
        replacement.path = legacyPath;
        replacement.range = { { 0, 0 }, { 0, 3 } };
        replacement.lineText = QString::fromUtf8("新内容");
        const SuSearchApplyResult replaced =
            SuSearchResultApplier::apply({ replacement }, QString::fromUtf8("替换"), false);
        check(replaced.editsApplied == 1 && replaced.filesChanged == 1 &&
                  readBytes(legacyPath) ==
                      SuTextEncoding::encode(QString::fromUtf8("替换\n"), QStringLiteral("GB18030"), false),
              QStringLiteral("Replace in Files keeps the path encoding on the closed file"));
    }
    SuEditorSettings::save(defaults);

    return failures == 0 ? 0 : 1;
}
