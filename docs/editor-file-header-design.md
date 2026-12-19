# File header insertion

新文件可自动加上版权/许可证头，配置页为 **C/C++ > File Header**（`cpp/file-header`）。

## 1. 设置

| 键 | 类型 | 默认 |
|---|---|---|
| `gusu/cpp/fileHeader/enabled` | bool | `false` |
| `gusu/cpp/fileHeader/template` | string | `// Copyright (C) ${year} ${user}\n` |

- 关闭时新文件完全按文件模板生成；
- 模板为空时使用内置默认；
- 页面 `cpp/file-header`（`SuCppFileHeaderPreferencesPage`，`gscppsupport` 注册）；
- 清空模板删除模板键；Restore Defaults 删除两个键。

## 2. 占位符

与模板系统共用 `SuTextTemplate`：

| 占位符 | 值 |
|---|---|
| `${year}` | 当前年份 |
| `${user}` | 登录名（`USER`，为空时回退 `USERNAME`） |
| `${project}` | 文件所属项目名 |
| `${name}` | 文件名去扩展名 |
| `${filename}` | 完整文件名（含扩展名） |

## 3. 应用顺序

`SuCppNewFile` 先展开文件模板，再由 `SuFileHeader::prepend()` 加头：

```text
<展开后的 header>
<空行>
<展开后的文件模板>
```

- 类文件（.h/.cpp）两份都加；
- 单文件 Header/Source 也加；
- 头模板没有末尾换行时会补一个；
- 只覆盖 `File > New` 的 C/C++ 文件；其他语言的新建器不调用
  `SuFileHeader::prepend()`。

不修改已存在的文件；没有给当前文件插入头的命令。

## 4. 测试

- `gusu_cpp_new_file_test`：开启/关闭、占位符展开、空行分隔；
- `gusu_editor_settings_test`：页面控件、键写入、Restore Defaults、`cpp/file-header` 页面注册。
