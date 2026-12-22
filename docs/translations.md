# UI translations

gusu ships Simplified Chinese and Traditional Chinese catalogs for its own UI strings.
QCW and qcw-docking carry their own `qcw`/`qcwdocking` catalogs in the submodule.

## Catalog files

- `translations/gusu_zh_CN.ts` and `translations/gusu_zh_TW.ts` are the translation sources. The
  `.ts` files are the input for translators and are committed with the source.
- `translations/gusu_zh_CN.qm` and `translations/gusu_zh_TW.qm` are the compiled catalogs. They are
  committed too, because the build and the release packages do not require Qt Linguist tools.
- Every catalog is named `<base>_<locale>.qm`. The gusu base is `gusu`; Qt looks up the context of
  each `tr()` call and then the source string.

## Runtime

`SuWorkbench::configureResourcePaths()` registers the `gusu` catalog base before QCW applies the
stored language. `QcwWorkbench::initialize()` then installs the catalogs before plugins and
windows are created, so the startup language is complete.

The language choice is the QCW setting `appearance/language` (Appearance preferences); an empty
value follows the system locale. A live switch is delivered as `QEvent::LanguageChange`:

- `SuPreferencesPage` (core/common) routes the event to a virtual `retranslateUi()`; all gusu
  preference pages implement it, so labels, buttons, hints, statuses and step rows follow the
  new language without recreating the page or losing its current values.
- `SuWindow`/`SuIdeWindow` implement `QcwWindow::retranslateUi()`: they re-declare their command
  metadata, re-title their menus and tool bar, and keep the existing command handlers instead of
  leaking a new set on every switch. A re-declaration keeps the icon already attached to the
  catalogue entry, because the main tool bar stores glyphs there that the text registration does
  not carry. `SuCppWindow` adds its profile command metadata.
- `SuTextEditor`, the language editors, `SuFindBar`, `SuProcessStatusWidget`, `SuFindInFilesDialog`,
  the HTML/image viewers and the remaining views relabel their stored actions/labels and rerender
  state-derived status text. Active documents, search input, selections, process data and settings
  are preserved.
- The workbench refreshes the preference category labels and overview pages before allocating the
  event to widgets. Build-settings pages refresh tool/option descriptors from the live build-system
  adapter, so those provider-owned labels follow the switch too.

Modal dialogs (About, New File, VCS, Run Configuration, Debug, and similar) are constructed in the
current language. While one is open, its modal event loop prevents the user from opening Appearance
preferences to switch the language; they therefore pick up the current language when opened.
The modeless Find In Files dialog and the Preferences dialog are specifically retranslated.

Some data models and lazily produced status/result strings still resolve or refresh when their
own state next changes (for example counts in a search result or a model whose row text is rebuilt
on the next update). They need a model-level retranslation call only if an already-rendered row
must change without a state update; the widget-level language path is already in place.

CMake copies the catalogs to `share/gusu/translations` in the build tree. The install rules and
both package scripts use the same directory, beside QCW's and qcw-docking's catalogs.

## Updating the catalogs

Extraction and compilation are not part of the build. Run Qt Linguist's tools from the repository
root after adding or changing a `tr()` string:

```bash
lupdate -no-obsolete -locations relative -source-language en_US -target-language zh_CN \
    core plugins apps htmlview -ts translations/gusu_zh_CN.ts
lupdate -no-obsolete -locations relative -source-language en_US -target-language zh_TW \
    core plugins apps htmlview -ts translations/gusu_zh_TW.ts

lrelease translations/gusu_zh_CN.ts -qm translations/gusu_zh_CN.qm
lrelease translations/gusu_zh_TW.ts -qm translations/gusu_zh_TW.qm
```

`lupdate` keeps existing translations keyed by context and source; new messages are left
unfinished. Fill them in the `.ts` files, then rerun `lrelease`. Commit both the `.ts` and the
`.qm` changes.

## Source-string conventions

- A plain `QWidget`/`QDialog` subclass overrides `changeEvent()`, calls the base implementation,
  and calls its own `retranslateUi()` on `QEvent::LanguageChange`. A `QcwView` subclass only needs
  to override `retranslateUi()` (calling the base one); `QcwView::changeEvent()` routes the event.
- A gusu preference page derives from `SuPreferencesPage` and overrides `retranslateUi()`; do not
  duplicate `changeEvent()` routing. Use `QFormLayout::addRow(QLabel*, QWidget*)` when the form
  label itself must be retranslated later.
- A shared label table passed to a translation helper still needs literal extraction points.
  `SuPreferenceCategories.cpp` passes its labels through `QCoreApplication::translate("SuPreferences", label)`,
  so every category call wraps the literal in `QT_TRANSLATE_NOOP("SuPreferences", "...")`; without
  that, the preference-tree titles stay English even though the rest of the page is translated.

- A class with `tr()` needs `Q_OBJECT`, otherwise the runtime context is the plain `QObject`
  context while lupdate guesses the class name. The meta-object must match the context that
  `lupdate` writes.
- A private helper class that translates on behalf of an owner should declare
  `Q_DECLARE_TR_FUNCTIONS(OwnerClass)` and call `tr()`. Avoid `owner->tr()`: lupdate cannot
  extract it and the catalog entry is missing.
- Use `QT_TRANSLATE_NOOP("Context", "...")` for strings stored in static tables, and
  `QCoreApplication::translate("Context", "...")` when no class context is available.
- Keep placeholders such as `%1`, `%n`, HTML tags, newlines, and menu accelerators unchanged.
  `gusu_translations_test` checks that the catalogs are discovered, installed, resolve at runtime
  and relabel a real preference page on a language event; `gusu_rust_window_test` checks live
  retranslation of an open main window and that its tool-bar command icons survive repeated
  language switches; `gusu_type_hierarchy_view_test` checks a state-derived status and its empty
  hint follow a language event.
