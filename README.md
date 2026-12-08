# JfzPdfReader

一个**纯净**的 Windows PDF 阅读器：原生 C++17 / Win32 + [PDFium](https://pdfium.googlesource.com/pdfium/)，不依赖任何第三方 UI 框架、不联网，运行时只需要 `JfzPdfReader.exe` + `pdfium.dll`。

### 功能范围

| 功能 | 说明 |
| --- | --- |
| 打开 | 菜单/工具栏/Ctrl+O/拖放/命令行/最近文件（最多 10 条） |
| 浏览 | 连续滚动 + 单页模式；上一页/下一页/首页/末页；页码输入跳转 |
| 缩放 | 25%–800%、适合宽度、适合页面、实际大小、Ctrl+滚轮以光标为中心缩放 |
| 旋转 | 左旋/右旋 90°（仅视图，不改文件） |
| 目录 | 读取 PDF outline，树形展开/折叠，点击跳转 |
| 缩略图 | 左侧按需异步渲染，点击跳页，当前页高亮 |
| 文本 | 拖选文本（黄色高亮）、双击选词、Ctrl+A 全选当前页、Ctrl+C 复制（带剪贴板换行规范化） |
| 查找 | Ctrl+F 查找栏，边输边搜（后台线程），全部匹配高亮，上下切换，计数显示 |
| 链接 | 内部跳转 + 外部 URL |
| 加密 | 打开加密 PDF 时弹出密码框，最多重试 3 次 |
| 打印 | 系统打印对话框，逐页按可打印区域等比适配 |
| 另存 | 菜单“另存为”保存副本 |
| 其它 | 全屏 F11、文档属性、关于、拖放打开、窗口位置/最近文件记忆、Per-Monitor V2 高 DPI |

### 行为说明

- 未打开文档时显示欢迎页，左右栏自动隐藏；
- 关闭窗口会记住位置/大小（`HKCU\Software\JfzPdfReader\WindowPlacement`）；
- 最近打开记录保存在同键的 `Recent0..Recent9`；
- 全屏为无边框覆盖当前显示器，再按 F11 还原。

### 命令行（含开发者选项）

```text
JfzPdfReader.exe <file.pdf>                 打开指定文件
JfzPdfReader.exe --password=123456 <file>   首次打开尝试使用该密码（不弹框）
JfzPdfReader.exe --dump-links=<out.txt> <file>   解析页面/链接/文本坐标后写出并退出（排查用）
JfzPdfReader.exe --save-copy=<out.pdf> <file>    直接另存副本后退出，成功返回 0（脚本/验证用）
```

