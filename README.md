# JfzPdfReader

异想家 PDF 阅读器，一款纯净的 Windows PDF 阅读器。基于原生 C++17 / Win32 + [PDFium](https://pdfium.googlesource.com/pdfium/)，不依赖任何第三方 UI 框架、不联网，运行时只需要 `JfzPdfReader.exe` + `pdfium.dll`。

### 截图

![](./_pic/ui.webp)

### 说明

| 功能 | 说明 |
| --- | --- |
| 打开 | 工具栏「打开」/Ctrl+O/拖放/命令行/欢迎页「最近打开」（最多 8 条） |
| 多标签 | 每次打开都新建标签页（同一文件已打开则切换到已有标签）；点击标签切换；鼠标中键关闭标签，关闭前弹框确认，默认按钮为「否」 |
| 浏览 | 连续滚动 + 单页模式；上一页/下一页/首页/末页；页码输入跳转 |
| 缩放 | 25%–800%、适合宽度、适合页面、实际大小、Ctrl+滚轮以光标为中心缩放 |
| 旋转 | 左旋/右旋 90°（仅视图，不改文件） |
| 目录 | 读取 PDF outline，树形展开/折叠，点击跳转 |
| 缩略图 | 左侧按需异步渲染，点击跳页，当前页高亮 |
| 文本 | 拖选文本（黄色高亮）、双击选词、Ctrl+A 全选当前页、Ctrl+C 复制（带剪贴板换行规范化） |
| 查找 | Ctrl+F 查找栏，边输边搜（后台线程），全部匹配高亮，上下切换，计数显示 |
| 链接 | 内部跳转 + 外部 URL（`ShellExecute` 打开浏览器） |
| 加密 | 打开加密 PDF 时弹出密码框，最多重试 3 次 |
| 打印 | 系统打印对话框，逐页按可打印区域等比适配（`FPDF_RenderPage` 直接输出到打印机 DC） |
| 另存 | 工具栏「另存」保存副本（`FPDF_SaveAsCopy`） |
| 其它 | 全屏 F11、工具栏「属性」/「关于」、拖放打开、窗口位置/最近文件记忆、Per-Monitor V2 高 DPI |

其它细节：

- 支持系统：Windows 10 1809+ / Windows 11，x64；
- 免安装：不写系统目录、不需要管理员权限；
- 卸载：直接删除目录，并可选删除 `HKCU\Software\JfzPdfReader`。
- 未打开文档时显示欢迎页，左右栏自动隐藏；
- 关闭窗口会记住位置/大小（`HKCU\Software\JfzPdfReader\WindowPlacement`）；
- 最近打开记录保存在同键的 `Recent0..Recent7`，并在欢迎页「最近打开」中列出；
- 打开一个已经在标签里存在的文件时，直接切换到该标签，不会重复打开；
- 全屏为无边框覆盖当前显示器，再按 F11 还原。

### 命令行

```text
JfzPdfReader.exe <file.pdf>                 打开指定文件
JfzPdfReader.exe --password=123456 <file>   首次打开尝试使用该密码（不弹框）
JfzPdfReader.exe --dump-links=<out.txt> <file>   解析页面/链接/文本坐标后写出并退出（排查用）
JfzPdfReader.exe --save-copy=<out.pdf> <file>    直接另存副本后退出，成功返回 0（脚本/验证用）
```

### 从源码编译（开发者）

PDFium SDK（已随仓库提供）来源：[bblanchon/pdfium-binaries](https://github.com/bblanchon/pdfium-binaries)。使用官方 PDFium 的预编译包，只用到稳定的 C API。

替换/升级：下载新的 `pdfium-win-x64.tgz`，解压覆盖 `third_party\pdfium` 中的文件即可，代码无需改动（如新版本有 API 变更，编译器会报错提示）。

一键编译：

```powershell
# 在仓库根目录
.\build.ps1

# 可选参数
#   -Clean            先删除 build 目录
#   -OutDir <目录>    指定成品输出目录（默认 output）
```

脚本步骤：

```text
1) vswhere 定位 VS → VC\Tools\MSVC\<ver>\bin\Hostx64\x64\cl.exe
2) 读取 Windows Kits\10\Include 下最高版本 SDK
3) 设置 INCLUDE / LIB / PATH（本进程内）
4) rc.exe /c65001 编译 src\app.rc（图标、清单、版本信息）
5) cl.exe 编译全部 src\*.cpp → build\JfzPdfReader.exe
6) 复制 exe + pdfium.dll + 许可证到 output\
```

### 更新日志

#### 2026-12-13 发布v1.0
* 支持多标签功能、缩略图等界面排版微调
* 升级 PDFium 161.0.8206.0

#### 2026-12-09
* 提交初版，AI辅助编程，完成基础功能
