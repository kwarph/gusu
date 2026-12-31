// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

// SuEditorSettings persistence and its application to SuTextEditor, plus the generic Editor page.

#include "SuClangdPreferencesPage.h"
#include "SuVcsColorsPreferencesPage.h"
#include "SuClangdSettings.h"
#include "SuColorScheme.h"
#include "SuEditorAppearancePreferencesPage.h"
#include "SuCppFileHeaderPreferencesPage.h"
#include "SuCppEditorPreferencesPage.h"
#include "SuEditorPreferencesPage.h"
#include "SuProjectEncodingPreferencesPage.h"
#include "SuEditorSettings.h"
#include "SuTextEncoding.h"
#include "SuEditorThemeManager.h"
#include "SuFileHeader.h"
#include "SuProblemVisuals.h"
#include "SuTextEditor.h"
#include "SuTextViewer.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGroupBox>
#include <QLabel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QStandardPaths>
#include <QTextCursor>
#include <QProcess>
#include <QTextStream>
#include <QTemporaryDir>

#include <QcwTranslations.h>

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

void setText(SuTextEditor& editor, const QString& text)
{
    QTextCursor cursor { editor.document() };
    cursor.select(QTextCursor::Document);
    cursor.insertText(text);
}

void sendTab(SuTextEditor& editor)
{
    auto* viewer = editor.findChild<SuTextViewer*>();
    QKeyEvent event { QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier, QStringLiteral("\t") };
    QApplication::sendEvent(viewer->inputWidget(), &event);
}
} // namespace

int main(int argc, char** argv)
{
    QApplication app { argc, argv };
    QCoreApplication::setApplicationName(QStringLiteral("gusu-editor-settings-test"));
    QCoreApplication::setOrganizationName(QStringLiteral("gusu"));
    QcwTranslations::setCatalogDirectories({ QStringLiteral(GUSU_TRANSLATIONS_DIR) });
    QcwTranslations::registerCatalogBase(QStringLiteral("gusu"));

    {
        QSettings settings;
        settings.remove(QStringLiteral("gusu/editor"));
        settings.remove(QStringLiteral("gusu/colors"));
        settings.remove(QStringLiteral("gusu/lsp/clangd"));
        settings.remove(QStringLiteral("gusu/cpp/fileHeader"));
        settings.remove(QStringLiteral("gusu/editor/cpp"));
        settings.remove(QStringLiteral("gusu/editor/theme"));
        settings.remove(QStringLiteral("gusu/editor/theme/followUi"));
        settings.remove(QStringLiteral("gusu/editor/theme/light"));
        settings.remove(QStringLiteral("gusu/editor/theme/dark"));
        settings.remove(QStringLiteral("gusu/editor/theme/current"));
        settings.sync();
    }

    const QStringList themeNames = SuEditorThemeManager::instance().themeNames();
    check(themeNames.contains(QStringLiteral("Gusu Light")) && themeNames.contains(QStringLiteral("Gusu Dark")),
          QStringLiteral("the built-in editor themes are registered"));

    // One file per theme, and the user's config directory is scanned last: a user file with the
    // same stem as a theme deployed in the resource prefix must win. Both fixtures use a unique
    // name so parallel tests and a developer's real themes are not touched.
    {
        const QString precedenceName = QStringLiteral("gusu-precedence-%1").arg(QCoreApplication::applicationPid());
        const QString appRoot = QDir { QDir { QApplication::applicationDirPath() }.absoluteFilePath(QStringLiteral("..")) }
                                    .filePath(QStringLiteral("share/gusu/themes/editor"));
        const QString userRoot = QDir { QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) }.filePath(
            QStringLiteral("themes/editor"));
        QDir().mkpath(appRoot);
        QDir().mkpath(userRoot);
        const QString appTheme = QDir { appRoot }.filePath(precedenceName + QStringLiteral(".theme"));
        const QString userTheme = QDir { userRoot }.filePath(precedenceName + QStringLiteral(".theme"));
        const auto writeTheme = [](const QString& path, const QByteArray& content)
        {
            QFile file { path };
            if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            {
                return false;
            }
            return file.write(content) == content.size();
        };
        const bool fixturesWritten =
            writeTheme(appTheme, QByteArray { R"({"variant":"dark","editor":{"background":"#111111"}})" }) &&
            writeTheme(userTheme, QByteArray {
                R"({"variant":"dark","editor":{"background":"#222222"},"syntax":{"comment":{"color":"#123456","underline":true,"strike-through":true}}})"
            });
        check(fixturesWritten, QStringLiteral("the theme precedence fixtures are written"));
        SuEditorThemeManager::instance().reload();
        const SuEditorTheme precedenceTheme = SuEditorThemeManager::instance().theme(precedenceName);
        check(precedenceTheme.background() == QColor(QStringLiteral("#222222")),
              QStringLiteral("a user theme overrides the same-named theme in the resource prefix"));
        check(precedenceTheme.style(SuHighlightRole::Comment).underline &&
                  precedenceTheme.style(SuHighlightRole::Comment).strikeThrough,
              QStringLiteral("the theme JSON carries underline and strike-through styles"));
        QFile::remove(appTheme);
        QFile::remove(userTheme);
        SuEditorThemeManager::instance().reload();
    }
    const SuEditorTheme darkEditorTheme = SuEditorThemeManager::instance().theme(QStringLiteral("Gusu Dark"));
    check(darkEditorTheme.background() == QColor(QStringLiteral("#1e1e1e")) &&
              darkEditorTheme.style(SuHighlightRole::Comment).italic,
          QStringLiteral("the theme JSON supplies editor colors and role styles"));
    const auto colorDistance = [](const QColor& left, const QColor& right)
    {
        return qAbs(left.red() - right.red()) + qAbs(left.green() - right.green()) +
               qAbs(left.blue() - right.blue());
    };
    const SuEditorTheme lightEditorTheme = SuEditorTheme::light();
    const SuEditorTheme loadedLightTheme = SuEditorThemeManager::instance().theme(QStringLiteral("Gusu Light"));
    check(lightEditorTheme.selectionBackground() == QColor(QStringLiteral("#add6ff")) &&
              loadedLightTheme.selectionBackground() == QColor(QStringLiteral("#add6ff")),
          QStringLiteral("Gusu Light uses the stronger selection background in the default and the theme file"));
    check(colorDistance(darkEditorTheme.gutterBackground(), darkEditorTheme.background()) >= 12 &&
              colorDistance(SuEditorTheme::dark().gutterBackground(), SuEditorTheme::dark().background()) >= 12,
          QStringLiteral("the Gusu Dark gutter is visually distinct from the editor background"));
    const SuEditorTheme solarizedDark = SuEditorThemeManager::instance().theme(QStringLiteral("Solarized Dark"));
    check(solarizedDark.background() == QColor(QStringLiteral("#002b36")) &&
              solarizedDark.selectionBackground() == QColor(QStringLiteral("#073642")) &&
              solarizedDark.selectionForeground() == QColor(QStringLiteral("#93a1a1")) &&
              solarizedDark.color(SuHighlightRole::Namespace) == QColor(QStringLiteral("#268bd2")) &&
              solarizedDark.color(SuHighlightRole::Macro) == QColor(QStringLiteral("#cb4b16")),
          QStringLiteral("Solarized Dark uses the canonical base/selection and blue/orange roles"));
    const SuEditorTheme solarizedLight = SuEditorThemeManager::instance().theme(QStringLiteral("Solarized Light"));
    check(solarizedLight.background() == QColor(QStringLiteral("#fdf6e3")) &&
              solarizedLight.selectionBackground() == QColor(QStringLiteral("#eee8d5")) &&
              solarizedLight.selectionForeground() == QColor(QStringLiteral("#586e75")) &&
              solarizedLight.color(SuHighlightRole::Namespace) == QColor(QStringLiteral("#268bd2")) &&
              solarizedLight.color(SuHighlightRole::Macro) == QColor(QStringLiteral("#cb4b16")),
          QStringLiteral("Solarized Light uses the canonical base/selection and blue/orange roles"));
    check(colorDistance(lightEditorTheme.selectionBackground(), lightEditorTheme.background()) >= 60,
          QStringLiteral("the Gusu Light selection is visibly stronger than the background"));
    check(colorDistance(lightEditorTheme.currentLine(), lightEditorTheme.background()) >= 40 &&
              colorDistance(darkEditorTheme.currentLine(), darkEditorTheme.background()) >= 40,
          QStringLiteral("the current-line tint is visible in both themes: light=%1 dark=%2")
              .arg(colorDistance(lightEditorTheme.currentLine(), lightEditorTheme.background()))
              .arg(colorDistance(darkEditorTheme.currentLine(), darkEditorTheme.background())));
    check(SuEditorThemeManager::instance().followUi(),
          QStringLiteral("the editor theme follows the UI theme by default"));
    QPalette lightPalette;
    lightPalette.setColor(QPalette::Base, Qt::white);
    QPalette darkPalette;
    darkPalette.setColor(QPalette::Base, QColor(30, 30, 30));
    check(!SuEditorThemeManager::instance().current(lightPalette).isDark() &&
              SuEditorThemeManager::instance().current(darkPalette).isDark(),
          QStringLiteral("following the UI picks the light/dark theme by palette"));
    SuEditorThemeManager::instance().setFollowUi(false);
    SuEditorThemeManager::instance().setCurrentThemeName(QStringLiteral("Gusu Dark"));
    check(SuEditorThemeManager::instance().current(lightPalette).isDark(),
          QStringLiteral("a pinned dark theme is independent of the UI palette"));
    SuEditorThemeManager::instance().restoreDefaults();
    check(SuEditorThemeManager::instance().followUi() &&
              SuEditorThemeManager::instance().current(lightPalette).isDark() == false,
          QStringLiteral("the theme policy restores its defaults"));

    const QColor expectedInitialBackground =
        SuEditorThemeManager::instance().current(QApplication::palette()).background();
    SuTextEditor themeEditor;
    auto* themePlain = themeEditor.findChild<QPlainTextEdit*>();
    check(themePlain && themePlain->palette().color(QPalette::Base) == expectedInitialBackground,
          QStringLiteral("the generic editor applies the editor theme background at startup"));
    SuEditorThemeManager::instance().setFollowUi(false);
    SuEditorThemeManager::instance().setCurrentThemeName(QStringLiteral("Gusu Dark"));
    check(themePlain && themePlain->palette().color(QPalette::Base) == QColor(QStringLiteral("#1e1e1e")),
          QStringLiteral("the generic editor follows a pinned dark editor theme"));

    // Regression: the viewer palette carries the pinned dark colors. Re-enabling "Follow the
    // UI theme" must consult the UI palette, not that stale viewer palette, or a generic editor
    // stays dark while the C/C++ editor (which reads its own palette) returns to light.
    const QPalette savedUiPalette = QApplication::palette();
    QPalette lightUiPalette = savedUiPalette;
    lightUiPalette.setColor(QPalette::Base, Qt::white);
    lightUiPalette.setColor(QPalette::Window, Qt::white);
    QApplication::setPalette(lightUiPalette);
    SuEditorThemeManager::instance().setFollowUi(false);
    SuEditorThemeManager::instance().setCurrentThemeName(QStringLiteral("Gusu Dark"));
    check(themePlain && themePlain->palette().color(QPalette::Base) == QColor(QStringLiteral("#1e1e1e")),
          QStringLiteral("the generic editor is pinned to the dark theme"));
    SuEditorThemeManager::instance().setFollowUi(true);
    const QColor lightBackground = SuEditorThemeManager::instance().theme(QStringLiteral("Gusu Light")).background();
    check(themePlain && themePlain->palette().color(QPalette::Base) == lightBackground,
          QStringLiteral("re-enabling Follow the UI theme returns a generic editor to light"));
    QApplication::setPalette(savedUiPalette);
    SuEditorThemeManager::instance().restoreDefaults();

    const SuEditorSettings defaults = SuEditorSettings::defaults();
    check(defaults.font.isEmpty() && defaults.onlyMonospacedFonts && !defaults.vim && defaults.tabWidth == 4 &&
              defaults.insertSpaces && !defaults.wordWrap && !defaults.showWhitespace &&
              defaults.lineNumbers && defaults.overviewRuler && defaults.autoCompletion &&
              defaults.completionMinChars == 3 && defaults.problemsInline && defaults.problemGutter &&
              !defaults.problemLines && !defaults.informationProblems,
          QStringLiteral("the defaults preserve the previous editor behavior"));

    SuEditorSettings custom;
    QFont chosenFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    chosenFont.setPointSize(20);
    custom.font = chosenFont.toString();
    custom.onlyMonospacedFonts = false;
    custom.tabWidth = 3;
    custom.insertSpaces = false;
    custom.wordWrap = true;
    custom.showWhitespace = true;
    custom.lineNumbers = false;
    custom.overviewRuler = false;
    custom.autoCompletion = false;
    custom.completionMinChars = 5;
    custom.problemsInline = false;
    custom.problemGutter = false;
    custom.problemLines = true;
    custom.informationProblems = true;
    custom.defaultEncoding = QStringLiteral("GBK");
    custom.newFileBom = true;
    custom.newFileLineEnding = QStringLiteral("CRLF");
    SuEditorSettings::save(custom);
    const SuEditorSettings loaded = SuEditorSettings::load();
    check(loaded.font == custom.font && !loaded.onlyMonospacedFonts && loaded.tabWidth == 3 &&
              !loaded.insertSpaces && loaded.wordWrap && loaded.showWhitespace &&
              !loaded.lineNumbers && !loaded.overviewRuler && !loaded.autoCompletion &&
              loaded.completionMinChars == 5 && !loaded.problemsInline && !loaded.problemGutter &&
              loaded.problemLines && loaded.informationProblems && loaded.defaultEncoding == QStringLiteral("GBK") &&
              loaded.newFileBom && loaded.newFileLineEnding == QStringLiteral("CRLF"),
          QStringLiteral("editor settings round-trip through QcwSettings"));

    SuEditorSettings vimSettings = custom;
    vimSettings.vim = true;
    SuEditorSettings::save(vimSettings);
    check(SuEditorSettings::load().vim, QStringLiteral("the Vim mode setting round-trips through QcwSettings"));
    SuEditorSettings::save(custom);

    SuTextEditor editor;
    auto* viewer = editor.findChild<SuTextViewer*>();
    auto* plainEdit = viewer ? viewer->findChild<QPlainTextEdit*>() : nullptr;
    check(viewer != nullptr && plainEdit != nullptr, QStringLiteral("the editor has a viewer"));
    if (!viewer || !plainEdit)
    {
        return 1;
    }

    check(viewer->font().pointSize() == 20, QStringLiteral("the configured font size is applied"));
    check(loaded.resolvedFont().pointSize() == 20 && loaded.resolvedFont().family() == chosenFont.family(),
          QStringLiteral("the configured font resolves back to the chosen family and size"));
    check(!viewer->lineNumbersVisible(), QStringLiteral("the line-number setting is applied"));
    check(!viewer->isOverviewRulerVisible(), QStringLiteral("the overview-ruler setting is applied"));
    check(plainEdit->lineWrapMode() == QPlainTextEdit::WidgetWidth, QStringLiteral("the word-wrap setting is applied"));
    check(viewer->whitespaceVisible(), QStringLiteral("the whitespace setting is applied"));

    setText(editor, QStringLiteral("int x;\n"));
    editor.revealPosition(0);
    sendTab(editor);
    check(editor.text() == QStringLiteral("\tint x;\n"), QStringLiteral("Tab inserts a tab when insert-spaces is off"));

    custom.insertSpaces = true;
    custom.tabWidth = 3;
    SuEditorSettings::save(custom);
    SuTextEditor spacesEditor;
    setText(spacesEditor, QStringLiteral("int x;\n"));
    spacesEditor.revealPosition(0);
    sendTab(spacesEditor);
    check(spacesEditor.text() == QStringLiteral("   int x;\n"),
          QStringLiteral("Tab inserts the configured number of spaces"));

    SuEditorPreferencesPage page;
    const QList<QSpinBox*> spins = page.findChildren<QSpinBox*>();
    const QList<QCheckBox*> boxes = page.findChildren<QCheckBox*>();
    auto* defaultEncoding = page.findChild<QComboBox*>(QStringLiteral("defaultEncoding"));
    auto* newFileBom = page.findChild<QCheckBox*>(QStringLiteral("newFileBom"));
    auto* newFileLineEnding = page.findChild<QComboBox*>(QStringLiteral("newFileLineEnding"));
    auto* fontEdit = page.findChild<QLineEdit*>(QStringLiteral("mFontEdit"));
    auto* fontButton = page.findChild<QPushButton*>(QStringLiteral("fontButton"));
    auto* systemFontButton = page.findChild<QPushButton*>(QStringLiteral("defaultFontButton"));
    auto* onlyMonospaced =
        page.findChild<QCheckBox*>(QStringLiteral("onlyMonospacedFonts"));
    auto* fontGroup = page.findChild<QGroupBox*>(QStringLiteral("fontGroupBox"));
    check(fontEdit && fontButton && systemFontButton && onlyMonospaced && fontGroup &&
              fontGroup->isAncestorOf(fontEdit),
          QStringLiteral("the Editor page groups the font controls"));
    check(spins.size() == 2, QStringLiteral("the Editor page has tab width and completion threshold fields"));
    bool hasFormatOnSave = false;
    for (const QCheckBox* box : boxes)
    {
        if (box->text().contains(QStringLiteral("Format")))
        {
            hasFormatOnSave = true;
        }
    }
    check(boxes.size() == 13 && !hasFormatOnSave,
          QStringLiteral("the generic Editor page has presentation, completion, Vim and Problems controls"));
    check(fontEdit && fontEdit->text().contains(QStringLiteral("20")),
          QStringLiteral("the page shows the configured font family and size: %1")
              .arg(fontEdit ? fontEdit->text() : QString {}));
    check(onlyMonospaced && !onlyMonospaced->isChecked(),
          QStringLiteral("the page loads the monospaced-only filter"));
    check(defaultEncoding && defaultEncoding->findData(QStringLiteral("UTF-8")) >= 0 && newFileBom &&
              newFileLineEnding && defaultEncoding->findData(QStringLiteral("GBK")) >= 0,
          QStringLiteral("the Editor page offers text encoding and new-file defaults"));
    if (defaultEncoding && newFileBom && newFileLineEnding)
    {
        defaultEncoding->setCurrentIndex(defaultEncoding->findData(QStringLiteral("GBK")));
        newFileBom->setChecked(true);
        newFileLineEnding->setCurrentIndex(newFileLineEnding->findData(QStringLiteral("CRLF")));
        check(SuEditorSettings::load().defaultEncoding == QStringLiteral("GBK") &&
                  SuEditorSettings::load().newFileBom && SuEditorSettings::load().newFileLineEnding == QStringLiteral("CRLF"),
              QStringLiteral("encoding and new-file defaults are persisted"));
    }
    auto* vimBox = page.findChild<QCheckBox*>(QStringLiteral("enableVimMode"));
    check(vimBox && !vimBox->isChecked(), QStringLiteral("the page starts with Vim mode off"));
    auto* whitespaceBox = page.findChild<QCheckBox*>(QStringLiteral("mShowWhitespace"));
    check(whitespaceBox && whitespaceBox->isChecked(),
          QStringLiteral("the page loads the show-whitespace setting"));
    if (vimBox)
    {
        vimBox->setChecked(true);
        check(SuEditorSettings::load().vim, QStringLiteral("turning Vim mode on writes gusu/editor/vim"));
        vimBox->setChecked(false);
        check(!SuEditorSettings::load().vim, QStringLiteral("turning Vim mode off writes gusu/editor/vim"));
    }
    if (whitespaceBox)
    {
        whitespaceBox->setChecked(false);
        check(!SuEditorSettings::load().showWhitespace,
              QStringLiteral("turning whitespace display off writes gusu/editor/showWhitespace"));
        whitespaceBox->setChecked(true);
        check(SuEditorSettings::load().showWhitespace,
              QStringLiteral("turning whitespace display on writes gusu/editor/showWhitespace"));
    }
    if (spins.size() == 2)
    {
        check(spins.at(0)->value() == 3 && spins.at(1)->value() == 5,
              QStringLiteral("the page loads the stored values"));
        bool autoCompletionChecked = true;
        bool problemsInlineChecked = true;
        bool problemsGutterChecked = true;
        bool problemLinesChecked = false;
        bool informationChecked = false;
        for (const QCheckBox* box : boxes)
        {
            if (box->text().contains(QStringLiteral("completion suggestions")))
            {
                autoCompletionChecked = box->isChecked();
            }
            else if (box->text().contains(QStringLiteral("problems in the editor")))
            {
                problemsInlineChecked = box->isChecked();
            }
            else if (box->text().contains(QStringLiteral("markers in the gutter")))
            {
                problemsGutterChecked = box->isChecked();
            }
            else if (box->text().contains(QStringLiteral("error lines")))
            {
                problemLinesChecked = box->isChecked();
            }
            else if (box->text().contains(QStringLiteral("information")))
            {
                informationChecked = box->isChecked();
            }
        }
        check(!autoCompletionChecked, QStringLiteral("the page loads the auto-completion value"));
        check(!problemsInlineChecked && !problemsGutterChecked && problemLinesChecked && informationChecked,
              QStringLiteral("the page loads the Problems display values"));
        spins.at(0)->setValue(2);
        spins.at(1)->setValue(4);
        check(SuEditorSettings::load().tabWidth == 2 && SuEditorSettings::load().completionMinChars == 4,
              QStringLiteral("editing the page persists the values"));
    }

    if (systemFontButton)
    {
        systemFontButton->click();
        check(SuEditorSettings::load().font.isEmpty(),
              QStringLiteral("System Default clears the custom font"));
        check(fontEdit && fontEdit->text().contains(QFontInfo(SuEditorSettings::systemFont()).family()),
              QStringLiteral("System Default shows the system fixed font"));
    }
    page.restoreDefaults();
    const SuEditorSettings restored = SuEditorSettings::load();
    check(restored.tabWidth == 4 && restored.font.isEmpty() && restored.onlyMonospacedFonts && !restored.vim &&
              restored.autoCompletion && !restored.showWhitespace &&
              restored.completionMinChars == 3 && restored.problemsInline && restored.problemGutter &&
              !restored.problemLines && !restored.informationProblems &&
              restored.defaultEncoding == QStringLiteral("UTF-8") && !restored.newFileBom &&
              restored.newFileLineEnding == QStringLiteral("LF"),
          QStringLiteral("Restore Defaults writes the defaults back"));

    {
        QTemporaryDir projectStore;
        const QString storePath = projectStore.path() + QStringLiteral("/project.ini");
        SuProjectEncodingPreferencesPage projectEncodingPage;
        projectEncodingPage.setSettingsProvider([storePath]()
        {
            return QSettings { storePath, QSettings::IniFormat };
        });
        projectEncodingPage.loadSettings();
        auto* projectEncoding = projectEncodingPage.findChild<QComboBox*>(QStringLiteral("projectEncoding"));
        check(projectEncoding && projectEncoding->currentData().toString().isEmpty() &&
                  projectEncoding->findData(QStringLiteral("GBK")) >= 0,
              QStringLiteral("the project File Encodings page starts by inheriting the workspace default"));
        if (projectEncoding)
        {
            projectEncoding->setCurrentIndex(projectEncoding->findData(QStringLiteral("GBK")));
            QSettings stored { storePath, QSettings::IniFormat };
            check(stored.value(QStringLiteral("gusu/editor/encoding/project")).toString() == QStringLiteral("GBK"),
                  QStringLiteral("the project File Encodings page writes the project override"));
            projectEncodingPage.restoreDefaults();
            check(!stored.value(QStringLiteral("gusu/editor/encoding/project")).isValid(),
                  QStringLiteral("Restore Defaults removes the project encoding override"));
        }

        QSettings rulesSeed { storePath, QSettings::IniFormat };
        rulesSeed.setValue(
            QStringLiteral("gusu/editor/encoding/rules"),
            QStringLiteral(
                R"([{"pattern":"legacy/**/*.c","encoding":"GB18030"},{"pattern":"*.bat","encoding":"GBK"}])"));
        projectEncodingPage.loadSettings();
        auto* ruleTable = projectEncodingPage.findChild<QTableWidget*>(QStringLiteral("encodingRulesTable"));
        auto* addRule = projectEncodingPage.findChild<QPushButton*>(QStringLiteral("encodingRuleAdd"));
        auto* removeRule = projectEncodingPage.findChild<QPushButton*>(QStringLiteral("encodingRuleRemove"));
        auto* ruleUp = projectEncodingPage.findChild<QPushButton*>(QStringLiteral("encodingRuleUp"));
        auto* ruleDown = projectEncodingPage.findChild<QPushButton*>(QStringLiteral("encodingRuleDown"));
        check(ruleTable && addRule && removeRule && ruleUp && ruleDown,
              QStringLiteral("the project File Encodings page offers path rule controls"));
        if (ruleTable && addRule && removeRule && ruleUp)
        {
            auto* firstEncoding = qobject_cast<QComboBox*>(ruleTable->cellWidget(0, 1));
            check(ruleTable->rowCount() == 2 && ruleTable->item(0, 0)->text() == QStringLiteral("legacy/**/*.c") &&
                      firstEncoding && firstEncoding->currentData().toString() == QStringLiteral("GB18030"),
                  QStringLiteral("the rule table loads patterns and encodings"));
            addRule->click();
            check(ruleTable->rowCount() == 3 && ruleTable->item(2, 0)->text().isEmpty(),
                  QStringLiteral("Add Rule appends an empty row"));
            ruleTable->setCurrentCell(2, 0);
            ruleTable->item(2, 0)->setText(QStringLiteral("docs/*.txt"));
            QSettings storedRules { storePath, QSettings::IniFormat };
            QList<SuTextEncoding::Rule> rules =
                SuTextEncoding::parseRules(storedRules.value(QStringLiteral("gusu/editor/encoding/rules")).toString());
            check(rules.size() == 3 && rules.last().pattern == QStringLiteral("docs/*.txt"),
                  QStringLiteral("editing a rule row writes the JSON rule list"));
            ruleTable->setCurrentCell(2, 0);
            ruleUp->click();
            check(ruleTable->item(1, 0)->text() == QStringLiteral("docs/*.txt") &&
                      ruleTable->item(2, 0)->text() == QStringLiteral("*.bat"),
                  QStringLiteral("Move Up reorders the rule table"));
            ruleTable->item(1, 0)->setText(QStringLiteral("/"));
            rules =
                SuTextEncoding::parseRules(storedRules.value(QStringLiteral("gusu/editor/encoding/rules")).toString());
            check(rules.size() == 2, QStringLiteral("an invalid rule pattern is not persisted"));
            ruleTable->setCurrentCell(0, 0);
            removeRule->click();
            check(ruleTable->rowCount() == 2, QStringLiteral("Remove drops the selected rule row"));
            projectEncodingPage.restoreDefaults();
            check(!storedRules.value(QStringLiteral("gusu/editor/encoding/rules")).isValid() &&
                      ruleTable->rowCount() == 0,
                  QStringLiteral("Restore Defaults clears the path rules"));
        }
    }

    // Semantic color roles are shared by Problems, VCS and editor marks; the appearance page
    // edits the subset that belongs to the editor.
    check(SuProblemVisuals::color(SuProblemSeverity::Error) == SuColorScheme::defaultColor(SuColorRole::ProblemError),
          QStringLiteral("the problem colors start on the shared defaults"));
    SuColorScheme::setColor(SuColorRole::ProblemError, QColor { 210, 20, 20 });
    check(SuProblemVisuals::color(SuProblemSeverity::Error) == QColor(210, 20, 20),
          QStringLiteral("the shared color override reaches the Problems surfaces"));

    SuEditorAppearancePreferencesPage appearancePage;
    auto* errorButton = appearancePage.findChild<QPushButton*>(QStringLiteral("colorButton_problem-error"));
    auto* errorLabel = appearancePage.findChild<QLabel*>(QStringLiteral("colorLabel_problem-error"));
    check(errorButton != nullptr && errorButton->text() == QStringLiteral("#d21414"),
          QStringLiteral("the appearance page shows the effective semantic color"));
    auto* colorsGroup = appearancePage.findChild<QGroupBox*>(QStringLiteral("semanticColorsGroup"));
    auto* colorsHint = appearancePage.findChild<QLabel*>(QStringLiteral("semanticColorsHint"));
    check(colorsGroup && colorsHint && !colorsHint->text().isEmpty() && colorsGroup->isAncestorOf(errorButton) &&
              errorButton->cursor().shape() == Qt::PointingHandCursor,
          QStringLiteral("the appearance colors live in an explained group with clickable swatches"));
    QcwTranslations::setLanguage(QStringLiteral("zh_CN"));
    QEvent languageChange { QEvent::LanguageChange };
    QCoreApplication::sendEvent(&appearancePage, &languageChange);
    check(errorLabel && errorLabel->text() == SuColorScheme::label(SuColorRole::ProblemError) &&
              errorLabel->text() != QStringLiteral("Errors"),
          QStringLiteral("the appearance color labels follow a live language switch"));
    QcwTranslations::setLanguage(QStringLiteral("en"));
    QCoreApplication::sendEvent(&appearancePage, &languageChange);
    check(errorLabel && errorLabel->text() == QStringLiteral("Errors"),
          QStringLiteral("the appearance color labels return to English"));
    auto* followUi = appearancePage.findChild<QCheckBox*>(QStringLiteral("followUiTheme"));
    auto* lightTheme = appearancePage.findChild<QComboBox*>(QStringLiteral("editorLightTheme"));
    auto* darkTheme = appearancePage.findChild<QComboBox*>(QStringLiteral("editorDarkTheme"));
    auto* currentTheme = appearancePage.findChild<QComboBox*>(QStringLiteral("editorCurrentTheme"));
    check(followUi && lightTheme && darkTheme && currentTheme,
          QStringLiteral("the Appearance page has the theme controls"));
    if (followUi && lightTheme && darkTheme && currentTheme)
    {
        check(followUi->isChecked() && lightTheme->isEnabled() && darkTheme->isEnabled() && !currentTheme->isEnabled(),
              QStringLiteral("the Appearance page starts by following the UI theme"));
        followUi->setChecked(false);
        currentTheme->setCurrentText(QStringLiteral("Gusu Dark"));
        check(!SuEditorThemeManager::instance().followUi() &&
                  SuEditorThemeManager::instance().currentThemeName() == QStringLiteral("Gusu Dark"),
              QStringLiteral("the Appearance page writes the theme policy"));
        appearancePage.restoreDefaults();
        check(SuEditorThemeManager::instance().followUi(),
              QStringLiteral("the Appearance page Restore Defaults restores follow-ui"));
    }
    appearancePage.restoreDefaults();
    check(!SuColorScheme::hasOverride(SuColorRole::ProblemError) &&
              SuProblemVisuals::color(SuProblemSeverity::Error) ==
                  SuColorScheme::defaultColor(SuColorRole::ProblemError),
          QStringLiteral("the appearance page Restore Defaults clears the override"));

    SuVcsColorsPreferencesPage vcsColorsPage;
    auto* vcsGroup = vcsColorsPage.findChild<QGroupBox*>(QStringLiteral("vcsColorsGroup"));
    auto* vcsHint = vcsColorsPage.findChild<QLabel*>(QStringLiteral("vcsColorsHint"));
    auto* vcsButton = vcsColorsPage.findChild<QPushButton*>(QStringLiteral("vcsColorButton_vcs-modified"));
    check(vcsGroup && vcsHint && !vcsHint->text().isEmpty() && vcsButton && vcsGroup->isAncestorOf(vcsButton) &&
              vcsButton->cursor().shape() == Qt::PointingHandCursor,
          QStringLiteral("the Version Control colors live in an explained group with clickable swatches"));

    SuClangdPreferencesPage clangdPage;
    auto* clangdExecutable = clangdPage.findChild<QLineEdit*>(QStringLiteral("clangdExecutable"));
    auto* clangdArguments = clangdPage.findChild<QLineEdit*>(QStringLiteral("clangdExtraArguments"));
    auto* clangdFallbackStyle = clangdPage.findChild<QComboBox*>(QStringLiteral("clangdFallbackStyle"));
    auto* clangdBackground = clangdPage.findChild<QCheckBox*>(QStringLiteral("clangdBackgroundIndex"));
    check(clangdExecutable && clangdArguments && clangdFallbackStyle && clangdBackground,
          QStringLiteral("the clangd page has its controls"));
    if (clangdExecutable && clangdArguments && clangdFallbackStyle && clangdBackground)
    {
        check(clangdExecutable->text().isEmpty() && clangdArguments->text().isEmpty() &&
                  clangdFallbackStyle->currentText() == QStringLiteral("LLVM") && clangdBackground->isChecked(),
              QStringLiteral("the clangd page starts on the defaults"));
        clangdExecutable->setText(QStringLiteral("/opt/clangd"));
        clangdArguments->setText(QStringLiteral("--log=error --pch-storage=memory"));
        clangdFallbackStyle->setCurrentText(QStringLiteral("Google"));
        clangdBackground->setChecked(false);
        {
            const QSettings stored = QcwSettings::get();
            check(stored.value(SuClangdSettings::ExecutableKey).toString() == QStringLiteral("/opt/clangd") &&
                      stored.value(SuClangdSettings::ExtraArgumentsKey).toStringList() ==
                          QStringList { QStringLiteral("--log=error"), QStringLiteral("--pch-storage=memory") } &&
                      stored.value(SuClangdSettings::FallbackStyleKey).toString() == QStringLiteral("Google") &&
                      !stored.value(SuClangdSettings::BackgroundIndexKey).toBool(),
                  QStringLiteral("the clangd page writes its keys"));
        }
        clangdPage.restoreDefaults();
        const QSettings restored = QcwSettings::get();
        check(restored.value(SuClangdSettings::BackgroundIndexKey, true).toBool() &&
                  restored.value(SuClangdSettings::ExecutableKey).toString().isEmpty() &&
                  SuClangdSettings::load().fallbackStyle == QStringLiteral("LLVM"),
              QStringLiteral("the clangd page Restore Defaults removes the overrides"));
    }
    {
        QSettings settings;
        settings.setValue(SuClangdSettings::FallbackStyleKey, QStringLiteral("NotAStyle"));
        check(SuClangdSettings::load().fallbackStyle == QStringLiteral("LLVM"),
              QStringLiteral("an unknown clang-format fallback style falls back to LLVM"));
        settings.remove(SuClangdSettings::FallbackStyleKey);
    }

    {
        SuCppEditorPreferencesPage cppPage;
        auto* formatOnSave = cppPage.findChild<QCheckBox*>(QStringLiteral("cppFormatOnSave"));
        check(formatOnSave != nullptr, QStringLiteral("the Editor > C/C++ page has the format-on-save switch"));
        if (formatOnSave)
        {
            formatOnSave->setChecked(true);
            check(QcwSettings::get().value(QStringLiteral("gusu/editor/cpp/formatOnSave")).toBool(),
                  QStringLiteral("the C/C++ page writes gusu/editor/cpp/formatOnSave"));
            cppPage.restoreDefaults();
            check(!QcwSettings::get().contains(QStringLiteral("gusu/editor/cpp/formatOnSave")),
                  QStringLiteral("the C/C++ page Restore Defaults removes the switch"));
        }
    }

    SuCppFileHeaderPreferencesPage insertPage;
    auto* insertEnabled = insertPage.findChild<QCheckBox*>(QStringLiteral("insertHeaderEnabled"));
    auto* insertTemplate = insertPage.findChild<QPlainTextEdit*>(QStringLiteral("insertHeaderTemplate"));
    check(insertEnabled && insertTemplate, QStringLiteral("the File Header page has its controls"));
    if (insertEnabled && insertTemplate)
    {
        check(!insertEnabled->isChecked() && !insertTemplate->isEnabled() &&
                  insertTemplate->toPlainText().contains(QStringLiteral("${year}")),
              QStringLiteral("the File Header page starts disabled with the default template"));
        insertEnabled->setChecked(true);
        insertTemplate->setPlainText(QStringLiteral("// SPDX-FileCopyrightText: ${year} ${user}\n"));
        {
            const QSettings stored = QcwSettings::get();
            check(stored.value(SuFileHeader::EnabledKey).toBool() &&
                      stored.value(SuFileHeader::TemplateKey).toString().contains(QStringLiteral("SPDX")),
                  QStringLiteral("the File Header page writes its keys"));
        }
        insertPage.restoreDefaults();
        check(!SuFileHeader::enabled() && SuFileHeader::templateText().contains(QStringLiteral("${year}")),
              QStringLiteral("the File Header page Restore Defaults removes the overrides"));
    }

    return failures == 0 ? 0 : 1;
}
