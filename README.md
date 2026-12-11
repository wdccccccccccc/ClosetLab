# ClosetLab · 个人数字衣橱

早上出门前，看看今天的气温，从自己的衣橱里挑一套适合通勤或上课的搭配。ClosetLab 会给出整套穿搭供你比较。你可以挑一件首饰、在画布上试试不同的组合，也可以把满意的一套收进作品集，留到下次直接使用。

ClosetLab 使用 C++17 和 Qt 6 Widgets 开发，面向 Windows x64。衣物照片、搭配作品和日历记录都保存在本机。

[查看版本与下载](https://github.com/wdccccccccccc/ClosetLab/releases) · [从源码构建](#从源码构建) · [反馈问题](https://github.com/wdccccccccccc/ClosetLab/issues)

## 第一次使用

1. 打开 **今日穿搭**，选择城市获取天气，或手动填写天气条件。按当天的场景浏览几套搭配，选好衣服后再挑配饰。
2. 想换一件上衣或调整搭配图时，进入 **工作室**。把单品放到画布上，拖动、缩放或旋转，直到满意为止。
3. 把搭配保存到 **个人风格** 的作品集，或安排到 **穿搭日历** 的某一天。下次打开同一套穿搭，可以继续编辑。

## 六个页面能做什么

| 页面 | 可以完成的事 |
| --- | --- |
| 今日穿搭 | 根据天气、场景和当前衣橱推荐整套衣服，切换候选，查看平铺效果，自主选择首饰。 |
| 我的衣橱 | 导入衣物图片，录入类别、品牌等资料，通过搜索和筛选找到单品。内置示例可用于初次体验。 |
| 搭配工作室 | 在多标签画布上试搭多套方案，调整单品的位置、大小、角度和前后顺序，保存后可再次编辑。 |
| 穿搭日历 | 把搭配安排到指定日期，查看当天的穿搭和日记，从日期详情返回工作室修改。 |
| 个人风格 | 浏览已保存的搭配作品，回顾衣橱的颜色和品牌分布，查看哪些单品经常出现在自己的作品里。 |
| 穿搭灵感 | 浏览和收藏已收录的参考造型，查看造型说明和单品拆解。公开版的参考图库初始为空，开发者本地的品牌研究照片不随仓库分发。 |

## 版本与下载

[下载 ClosetLab v0.1.0（Windows x64）](https://github.com/wdccccccccccc/ClosetLab/releases/download/v0.1.0/ClosetLab-v0.1.0-windows-x64.zip) · [查看版本说明和 SHA-256](https://github.com/wdccccccccccc/ClosetLab/releases/tag/v0.1.0)

完整解压 ZIP 后，双击 `ClosetLab.exe`。压缩包附带 Qt 和 Visual C++ 运行库，请保留解压后的目录结构。GitHub 的 **Source code** 附件供自行构建使用。

这个公开版本有 75 张目录引用的商品图未随包提供，部分示例单品会缺图。你可以导入自己的衣物照片体验搭配功能。穿搭灵感图库初始为空。

## 从源码构建

在 Windows x64 上准备 Visual Studio 2022（勾选「使用 C++ 的桌面开发」）、CMake 3.21 或更高版本、Python 3，以及匹配的 Qt 6 **MSVC x64** 套件（Widgets、Network）。以下命令在 PowerShell 中执行，按安装位置调整 `$qt`。

```powershell
git clone https://github.com/wdccccccccccc/ClosetLab.git
cd ClosetLab
$qt = 'C:\Qt\6.8.3\msvc2022_64'
$env:Path = "$qt\bin;$env:Path"
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$qt"
cmake --build build --config Release
& .\build\Release\ClosetLab.exe
```

构建步骤会复制应用所需的目录和公开素材。开发时若安装了 Qt Test，还可以构建并运行桌面验收工具。它会在指定目录生成界面截图，需在能显示窗口的桌面会话中运行。

```powershell
cmake -S . -B build -DCLOSETLAB_BUILD_ACCEPTANCE=ON
cmake --build build --config Release --target asset_acceptance
& .\build\Release\asset_acceptance.exe .\screenshots\acceptance\Release
```

## 本地数据与天气

| 想保留的内容 | 备份时要找的内容 |
| --- | --- |
| 自己添加的衣物和照片 | 应用的本地数据目录中的 `wardrobe.json` 和 `imports/`，两者一起备份。 |
| 搭配作品、画布布局和日期安排 | 应用数据目录中的 `calendar-journal.json`。恢复作品时也要保留其中引用的个人衣物。 |

天气查询会把所选地点的坐标发送给 [Open-Meteo](https://open-meteo.com/)。网络不可用时，可使用界面标明的近期缓存，或手动设置天气。整理衣橱和编辑画布均可离线进行。

## 源码导航

- [src/pages](src/pages) 包含六个页面，页面导航与跨页编辑在 [MainWindow.cpp](src/MainWindow.cpp) 中连接。
- [src/data](src/data) 负责衣橱目录、作品存储、天气和灵感资料，[src/widgets](src/widgets) 包含搭配平铺与画布图层。
- [resources](resources) 保存随项目提供的示例、界面样式与城市资料，[tests](tests) 包含桌面验收与专项测试。
