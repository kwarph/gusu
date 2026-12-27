// SPDX-FileCopyrightText: 2026 Cheng Lei <kwarph@users.noreply.github.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "SuEditorThemeManager.h"

#include <QcwSettings.h>
#include <QcwTopicService.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSettings>
#include <QCoreApplication>
#include <QStandardPaths>

QT_BEGIN_NAMESPACE

namespace
{
SuHighlightRole roleForName(const QString& name, bool* ok)
{
    static const QMap<QString, SuHighlightRole> roles {
        { QStringLiteral("normal"), SuHighlightRole::Normal },
        { QStringLiteral("keyword"), SuHighlightRole::Keyword },
        { QStringLiteral("type"), SuHighlightRole::Type },
        { QStringLiteral("builtin"), SuHighlightRole::Builtin },
        { QStringLiteral("number"), SuHighlightRole::Number },
        { QStringLiteral("string"), SuHighlightRole::String },
        { QStringLiteral("comment"), SuHighlightRole::Comment },
        { QStringLiteral("preprocessor"), SuHighlightRole::Preprocessor },
        { QStringLiteral("function"), SuHighlightRole::Function },
        { QStringLiteral("field"), SuHighlightRole::Field },
        { QStringLiteral("variable"), SuHighlightRole::Variable },
        { QStringLiteral("namespace"), SuHighlightRole::Namespace },
        { QStringLiteral("macro"), SuHighlightRole::Macro },
        { QStringLiteral("operator"), SuHighlightRole::Operator },
    };
    const auto found = roles.constFind(name);
    if (found == roles.constEnd())
    {
        if (ok)
        {
            *ok = false;
        }
        return SuHighlightRole::Normal;
    }
    if (ok)
    {
        *ok = true;
    }
    return found.value();
}

QColor colorValue(const QJsonValue& value, const QColor& fallback)
{
    if (value.isString())
    {
        const QColor color { value.toString() };
        return color.isValid() ? color : fallback;
    }
    if (value.isObject())
    {
        const QColor color { value.toObject().value(QStringLiteral("color")).toString() };
        return color.isValid() ? color : fallback;
    }
    return fallback;
}

void applyEditorColors(SuEditorTheme& theme, const QJsonObject& editor)
{
    if (editor.contains(QStringLiteral("background")))
    {
        theme.setBackground(colorValue(editor.value(QStringLiteral("background")), theme.background()));
    }
    if (editor.contains(QStringLiteral("foreground")))
    {
        theme.setForeground(colorValue(editor.value(QStringLiteral("foreground")), theme.foreground()));
    }
    if (editor.contains(QStringLiteral("selectionBackground")))
    {
        theme.setSelectionBackground(
            colorValue(editor.value(QStringLiteral("selectionBackground")), theme.selectionBackground()));
    }
    if (editor.contains(QStringLiteral("selectionForeground")))
    {
        theme.setSelectionForeground(
            colorValue(editor.value(QStringLiteral("selectionForeground")), theme.selectionForeground()));
    }
    if (editor.contains(QStringLiteral("currentLine")))
    {
        theme.setCurrentLine(colorValue(editor.value(QStringLiteral("currentLine")), theme.currentLine()));
    }
    if (editor.contains(QStringLiteral("lineNumber")))
    {
        theme.setLineNumber(colorValue(editor.value(QStringLiteral("lineNumber")), theme.lineNumber()));
    }
    if (editor.contains(QStringLiteral("gutterBackground")))
    {
        theme.setGutterBackground(
            colorValue(editor.value(QStringLiteral("gutterBackground")), theme.gutterBackground()));
    }
    if (editor.contains(QStringLiteral("rulerBackground")))
    {
        theme.setRulerBackground(colorValue(editor.value(QStringLiteral("rulerBackground")), theme.rulerBackground()));
    }
}

void applySyntaxColors(SuEditorTheme& theme, const QJsonObject& syntax)
{
    for (auto it = syntax.constBegin(); it != syntax.constEnd(); ++it)
    {
        bool ok = false;
        const SuHighlightRole role = roleForName(it.key(), &ok);
        if (!ok)
        {
            continue;
        }

        const QJsonValue value = it.value();
        if (value.isString())
        {
            const QColor color { value.toString() };
            if (color.isValid())
            {
                theme.setColor(role, color);
            }
            continue;
        }
        if (!value.isObject())
        {
            continue;
        }

        const QJsonObject entry = value.toObject();
        const QColor color { entry.value(QStringLiteral("color")).toString() };
        if (color.isValid())
        {
            theme.setColor(role, color);
        }
        SuEditorThemeStyle style = theme.style(role);
        style.bold = entry.value(QStringLiteral("bold")).toBool(style.bold);
        style.italic = entry.value(QStringLiteral("italic")).toBool(style.italic);
        style.underline = entry.value(QStringLiteral("underline")).toBool(style.underline);
        const QJsonValue strikeThrough = entry.contains(QStringLiteral("strikeThrough")) ?
                                             entry.value(QStringLiteral("strikeThrough")) :
                                             entry.value(QStringLiteral("strike-through"));
        style.strikeThrough = strikeThrough.toBool(style.strikeThrough);
        theme.setStyle(role, style);
    }
}

QString migrateThemeName(const QString& name, QLatin1String fallback)
{
    if (name.isEmpty())
    {
        return QString(fallback);
    }
    // The first implementation used these names; keep old workspace settings working.
    if (name == QLatin1String("Default Light"))
    {
        return QStringLiteral("Gusu Light");
    }
    if (name == QLatin1String("Default Dark"))
    {
        return QStringLiteral("Gusu Dark");
    }
    return name;
}

QString settingsValue(QLatin1String key, QLatin1String fallback)
{
    return migrateThemeName(QcwSettings::get().value(key, QString(fallback)).toString(), fallback);
}

/// The installation prefix containing @p applicationDirectory, or its parent for a layout
/// without a bin directory. Multi-config builds put the executable in bin/<config>.
QString prefixFromApplicationDirectory(const QString& applicationDirectory)
{
    QDir directory { applicationDirectory };
    for (;;)
    {
        if (directory.dirName() == QStringLiteral("bin"))
        {
            return QDir { directory.absoluteFilePath(QStringLiteral("..")) }.absolutePath();
        }
        const QString path = directory.absolutePath();
        if (!directory.cdUp() || directory.absolutePath() == path)
        {
            break;
        }
    }
    return QDir { applicationDirectory }.absoluteFilePath(QStringLiteral(".."));
}
} // namespace

SuEditorThemeManager& SuEditorThemeManager::instance()
{
    static SuEditorThemeManager manager;
    return manager;
}

void SuEditorThemeManager::ensureLoaded() const
{
    if (!mLoaded)
    {
        scan();
    }
}

void SuEditorThemeManager::scan() const
{
    mThemes.clear();
    mLoaded = true;

    // Built-in themes come from the resource, bundled themes from the resource prefix, and user
    // themes from the config directory. Later roots override an earlier theme with the same
    // name, so the user stays in control of a theme shipped with the application.
    const auto scanRoot = [this](const QString& root)
    {
        const QDir directory { root };
        const QStringList entries = directory.entryList({ "*.theme" }, QDir::Files, QDir::Name);
        for (const QString& name : entries)
        {
            const QString themeName = QFileInfo { name }.completeBaseName();
            if (themeName.isEmpty())
            {
                continue;
            }
            addThemeFromFile(themeName, directory.filePath(name));
        }
    };

    scanRoot(QStringLiteral(":/gusu/editor-themes"));

    // A library consumer may create the manager without a QCoreApplication instance, in which
    // case applicationDirPath() is empty. Do not turn that into a scan of a relative
    // "share/gusu/themes/editor" under whatever the process working directory happens to be.
    const QString applicationDirectory = QCoreApplication::applicationDirPath();
    if (!applicationDirectory.isEmpty())
    {
        const QString prefix = prefixFromApplicationDirectory(applicationDirectory);
        scanRoot(QDir { prefix }.filePath(QStringLiteral("share/gusu/themes/editor")));
    }

    // Scan the user root last: it may override a built-in or a theme deployed next to the
    // executable, which is what the Appearance page promises.
    const QString userRoot = QDir { QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) }.filePath(
        QStringLiteral("themes/editor"));
    scanRoot(userRoot);

    if (mThemes.isEmpty())
    {
        mThemes.insert(DefaultLightTheme, SuEditorTheme::light());
        mThemes.insert(DefaultDarkTheme, SuEditorTheme::dark());
    }
}

void SuEditorThemeManager::addThemeFromFile(const QString& name, const QString& path) const
{
    QFile file { path };
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return;
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
    {
        return;
    }

    const QJsonObject root = document.object();
    const QString variant = root.value(QStringLiteral("variant")).toString();
    const bool dark = variant.compare(QStringLiteral("dark"), Qt::CaseInsensitive) == 0 ||
                      (variant.isEmpty() && name.contains(QStringLiteral("Dark"), Qt::CaseInsensitive));
    SuEditorTheme theme = dark ? SuEditorTheme::dark() : SuEditorTheme::light();
    theme.setIsDark(dark);

    applyEditorColors(theme, root.value(QStringLiteral("editor")).toObject());
    applySyntaxColors(theme, root.value(QStringLiteral("syntax")).toObject());
    mThemes.insert(name, theme);
}

QStringList SuEditorThemeManager::themeNames() const
{
    ensureLoaded();
    return mThemes.keys();
}

bool SuEditorThemeManager::hasTheme(const QString& name) const
{
    ensureLoaded();
    return mThemes.contains(name);
}

SuEditorTheme SuEditorThemeManager::theme(const QString& name) const
{
    ensureLoaded();
    const auto found = mThemes.constFind(name);
    if (found != mThemes.constEnd())
    {
        return found.value();
    }
    return mThemes.value(DefaultLightTheme, SuEditorTheme::light());
}

bool SuEditorThemeManager::followUi() const
{
    return QcwSettings::get().value(FollowUiKey, true).toBool();
}

QString SuEditorThemeManager::lightThemeName() const
{
    return settingsValue(LightThemeKey, DefaultLightTheme);
}

QString SuEditorThemeManager::darkThemeName() const
{
    return settingsValue(DarkThemeKey, DefaultDarkTheme);
}

QString SuEditorThemeManager::currentThemeName() const
{
    return settingsValue(CurrentThemeKey, DefaultDarkTheme);
}

void SuEditorThemeManager::setFollowUi(bool follow)
{
    QcwSettings::get().setValue(FollowUiKey, follow);
    publishChanged();
}

void SuEditorThemeManager::setLightThemeName(const QString& name)
{
    QcwSettings::get().setValue(LightThemeKey, name);
    publishChanged();
}

void SuEditorThemeManager::setDarkThemeName(const QString& name)
{
    QcwSettings::get().setValue(DarkThemeKey, name);
    publishChanged();
}

void SuEditorThemeManager::setCurrentThemeName(const QString& name)
{
    QcwSettings::get().setValue(CurrentThemeKey, name);
    publishChanged();
}

void SuEditorThemeManager::restoreDefaults()
{
    QSettings settings = QcwSettings::get();
    settings.remove(FollowUiKey);
    settings.remove(LightThemeKey);
    settings.remove(DarkThemeKey);
    settings.remove(CurrentThemeKey);
    publishChanged();
}

QString SuEditorThemeManager::resolvedThemeName(const QPalette& palette) const
{
    if (!followUi())
    {
        return currentThemeName();
    }
    return palette.color(QPalette::Base).lightness() < 128 ? darkThemeName() : lightThemeName();
}

SuEditorTheme SuEditorThemeManager::current(const QPalette& palette) const
{
    return theme(resolvedThemeName(palette));
}

void SuEditorThemeManager::reload()
{
    mLoaded = false;
    ensureLoaded();
}

void SuEditorThemeManager::publishChanged()
{
    if (auto* topics = QcwTopicService::forApplication())
    {
        topics->publish(QString { ChangedTopic });
    }
}

QT_END_NAMESPACE
