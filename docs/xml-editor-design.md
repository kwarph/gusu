# XML editor

`gsxmleditor` (`SuXmlEditor`) is the language plugin for XML-family files:

- suffixes `xml`, `xsd`, `xsl`, `xslt` and `plist`, matched case-insensitively; SVG is
  deliberately not claimed because `gsimageeditor` owns image files and its editor is the right
  default (Open With offers XML for an SVG). Binary property lists (`bplist00`) are matched by
  the `.plist` suffix and open as text with XML highlighting; they are not decoded or validated;
- vendored `tree-sitter-xml` v0.7.0 (MIT), target `treesitterxml`, XML grammar only (the DTD
  grammar is not built);
- curated predicate-free highlights for comments, tags, attributes, entities, declarations and
  DTD keywords; folds for elements, comments, CDATA sections and declaration bodies;
- `<!--`/`-->` block comments; XML has no line-comment syntax;
- snapshot highlighting for diff/History through `SuSyntaxHighlightProvider`;
- no XML language service, schema validation, formatting or Outline. Above the 128 KiB
  tree-sitter cap the file opens as plain text; folding uses the shared indentation fallback.

The vendored `src/scanner.c` defines `TS_XML` before including the upstream `common/scanner.h`
(kept under `common/` next to gusu's flattened `src/` layout), selecting the XML grammar's token
set.

Tests: `gusu_xml_editor_plugin_test`; `gusu_file_type_registry_test` covers the Open With
text-editor list.
