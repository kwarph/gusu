# File types and language support

The following table summarizes the default editor claims and the features each editor provides.
"LSP" means an attached language service; "Outline" means the side panel model. All editors
share the common save, find, session, and close behavior described in [Editors](editors.md).

| Editor | File claims | Highlighting / folding | Comments | Language service | Outline |
|---|---|---|---|---|---|
| C/C++ | C/C++ suffixes; extensionless C/C++ headers by content probe | tree-sitter, Outline, semantic navigation; lexical fallback above the syntax cap | `//`, `/* */` | clangd | yes |
| Rust | `.rs` | tree-sitter, syntax-tree fallback Outline; lexical fallback above the syntax cap | `//`, `/* */` | rust-analyzer | yes |
| Python | `.py`, `.pyi` | tree-sitter, syntax-tree fallback Outline; lexical fallback above the syntax cap | `#` | basedpyright / pyright / pyrefly / ty | yes |
| CMake | exact `CMakeLists.txt`, `.cmake`, `.cmake.in` | tree-sitter, folding | `#` | no | yes (syntax model) |
| Meson | exact `meson.build`, `meson.options`, `meson_options.txt` | tree-sitter, folding | `#` | no | no |
| Make | exact `GNUmakefile`, `Makefile`, `makefile`; `.mk` | tree-sitter, folding | `#` | no | no |
| TOML | `.toml`, exact `Cargo.lock` | tree-sitter, folding | `#` | no | no |
| JSON | `.json` | tree-sitter, folding, comments highlighted but no comment command | none | no | no |
| YAML | `.yaml`, `.yml` | tree-sitter, mapping/sequence folding | `#` | no | no |
| SQL | `.sql` | tree-sitter, folding | `--`, `/* */` | built-in DDL index, no database connection | yes |
| Markdown | `.md`, `.markdown` | lexical source highlighting, preview (three modes; Preview Only by default) | none exposed | no | heading Outline |
| XML | `.xml`, `.xsd`, `.xsl`, `.xslt`, `.plist` | tree-sitter, element/comment/CDATA folding | `<!-- -->` | no | no |
| HTML | `.html`, `.htm` | tree-sitter, element/script/style/comment folding; script/style bodies are raw text; static preview (three modes; Preview Only by default) | `<!-- -->` | no | no |
| CSS | `.css` | tree-sitter, block/comment folding | `/* */` | no | no |
| Shell | `.sh`, `.bash`, `.zsh`, `.ksh`; common dotfiles; extensionless shell shebangs | tree-sitter, function/control/heredoc folding | `#` | no | no |
| Image | `.png`, `.jpg`, `.jpeg`, `.gif`, `.bmp`, `.webp`, `.ico`, `.tif`, `.tiff`, `.svg` | image viewer | none | none | no |

Notes:

- SVG is owned by the image viewer. Use **Open With > Other...** to open it as text or XML.
- `.plist` is claimed by the XML editor even when the file is a binary property list; binary
  plists are not decoded and show as text.
- SCSS, Less, Fish and `.xhtml` are not claimed by CSS, Shell or HTML respectively.
- The exact file-name and suffix claims are held in the file-type registry; the four newest
  editors (XML, HTML, CSS, Shell) are also available through **Open With > Other...** for any
  text file.
- Larger files follow the large-file rules in [Editors](editors.md#large-files).
