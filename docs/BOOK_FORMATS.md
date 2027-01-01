# 本地电子书格式支持

HyperFile 将电子书提取为统一 UTF-8 文本，再交给现有原生 `hyperfile_local_ops.buildPages()` 分页。分页算法、字号和行距计算不因文件格式而分叉。

## TXT

保持现有文本读取流程。书架缓存保存为 `original.txt` 和分页 chunk。

## UMD

支持文本类 UMD（文件类型标志为 1）：

- 读取 UTF-16LE 元数据、章节偏移和章节标题。
- 在 QuickJS 侧解压正文 zlib 数据块。
- 根据章节偏移将目录标题插入正文，供现有分页器生成可跳转目录。
- 漫画类 UMD 暂不支持。

## EPUB

EPUB 提取由独立原生 C 解析器执行，解析任务运行在 pthread 后台线程，JS 侧轮询任务状态，不在页面主线程同步解包。

- 读取 ZIP 中央目录，支持 stored 和 raw DEFLATE 条目。
- 读取 `META-INF/container.xml`、OPF manifest 和 spine，按 spine 顺序提取 XHTML。
- 过滤 head、script、style 和标签，解码常见 XML 实体。
- 将章节标题和正文转换为纯文本，再交给现有原生分页器。

当前不读取 EPUB Navigation/NCX 目录；章节名取 XHTML 的 `<title>`，缺少标题时使用章节序号。暂不渲染图片、CSS、字体和复杂排版；加密 ZIP 项、ZIP64 暂不支持。

## 运行时要求与限制

- 原生 EPUB 解析器位于 `native/epub_parser.c`，压缩解码使用 vendored miniz（Unlicense），不依赖设备系统的 libz。
- EPUB 独立加载 `hyperfile_file_ext_epub`，提供 `startEpubParse(path)` 和 `pollEpubParse(taskId)`；其 pthread/miniz 依赖不进入 `hyperfile_local_ops`。
- `hyperfile_local_ops` 只保留原生分页 `buildPages()` 和应用任务接口；文件系统操作统一由 `fs` 提供，包括 `readFile()`、`readBinary()`、`readRange()`、`stat()`、`copyPath()` 和 `renamePath()`。
- 原生 EPUB 解析限制：ZIP 文件最大 64 MiB，单个解压条目最大 32 MiB，正文最大 8 MiB。
- UMD 仍由 JS 解析器处理，并通过统一的 `fs.readBinary(path)` 读取二进制数据。
- 书架保存解析后的文本和分页缓存，调整字号/行距时不必再次解包原始 EPUB/UMD。
