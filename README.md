# HyperFile
专为Youdao词典笔设备设计的文件管理App.

支持局域网 Web 端文件上传与下载、本地文件管理和应用管理。网页的“应用管理”可启动已安装应用、按应用清单权限卸载，以及上传并安装 AMR；设备端的“应用”板块提供 HyperMail 快捷启动（App ID `8026111800000003`）和已安装应用管理，每个应用均可快速打开其 MiniApp 包目录。卸载入口仅对清单明确支持卸载的应用开放。应用列表从 `/userdisk/miniapp/data/mini_app/pkg/packages.json` 读取，安装、启动和卸载均通过 `miniapp_cli` 执行。

- 图片文件可在独立查看页等比适配与缩放；任意文件均可打开有大小上限的文本/十六进制预览，JSON/XML 支持结构树，常见代码格式提供语法着色。TXT 的分页阅读器和书架入口保持独立。

(C)2026, CoraTech Workspace
