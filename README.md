# ClosetLab · 本地衣橱与穿搭手记

ClosetLab 是一个 C++17 / Qt 6 Widgets 桌面应用。内置搭配用于浏览和创作，个人衣物保存在本机，不需要账号、数据库服务或联网。

## 构建与启动（Windows x64）

需要 Visual Studio 2022 的 C++ 桌面工作负载、CMake ≥ 3.21 和匹配的 MSVC x64 Qt 6 Kit（含 Widgets；构建验收工具还需 Qt Test）。在工程根目录打开 PowerShell，按实际安装位置修改 `$qt`。以下命令仅修改当前终端的 PATH。

```powershell
$qt = "$env:USERPROFILE\.local\share\Qt\6.8.3\msvc2022_64"
$env:Path = "$qt\bin;$env:Path"
cmake -S . -B build-phase2 -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$qt" -DCLOSETLAB_BUILD_ACCEPTANCE=ON
cmake --build build-phase2 --config Debug
cmake --build build-phase2 --config Release
& .\build-phase2\Debug\ClosetLab.exe
```

如需启动 Release，将最后一行的 `Debug` 换为 `Release`。打包时使用该 Kit 的 `windeployqt --release` 部署 Release EXE，并保留 EXE 同级的 `resources/catalog/`。MinGW 和 MSVC 的 Qt Kit 不能混用。

## 数据保存在哪里？

| 数据 | 位置与用途 |
| --- | --- |
| 内置单品、图片和搭配 | 从 EXE 同级的 `resources/catalog/catalog.json` 和 `resources/catalog/images/` 读取。要调整示例库，编辑源码中的资源后重新构建。 |
| 新增个人单品 | 写入 Qt 的 `AppLocalDataLocation`（Windows 通常为 `%LOCALAPPDATA%\ClosetLab`）下的 `wardrobe.json`。个人衣物与内置目录分开，重启时重新读取。 |
| 用户选择的衣物图片 | 转为 PNG，保存在个人数据目录的 `imports/` 下。备份或迁移衣橱时，同时复制 `wardrobe.json` 和 `imports/`。 |

## 五个页面

- **今日**：浏览内置搭配的平铺图、单品与搭配思路，换一套或送到创作画布继续编辑。天气不是实时数据。
- **衣橱**：搜索及筛选单品，按分类添加个人衣物，可附本地图片。包袋、配饰分别有子类别。
- **创作**：从素材列表添加衣物，在画布中选择、拖动、缩放、旋转或删除。衣橱 JSON 保存的是单品记录，不是画布工程。
- **日历**：按日期浏览已收录的搭配、安排计划。计划与实际穿着记录应分别理解。
- **风格**：查看目录中的色彩、标签与搭配信息；示例搭配不能代表个人的实际穿着频率。

`src/data/` 负责目录读写；`src/pages/` 实现五个页面；`src/widgets/` 包含导航、平铺图及可编辑画布单品。主程序与验收工具共享 `resources/styles/main.qss`，字体从系统已安装的字族回退，无需下载字体。

## 验收

在可显示窗口的 Windows 桌面会话中，沿用上面的 Qt 环境和构建目录。输出目录是参数，不依赖 EXE 的当前工作目录；两个配置分别保存截图，以免互相覆盖。

```powershell
foreach ($cfg in 'Debug','Release') {
    & ".\build-phase2\$cfg\asset_acceptance.exe" ".\screenshots\acceptance\$cfg"
    if ($LASTEXITCODE -ne 0) { throw "$cfg 验收失败（退出码 $LASTEXITCODE）" }
}
```

工具覆盖 1100×720 与 1440×900 两种窗口尺寸、页面导航、搭配切换、衣橱筛选和创作画布交互。只检查本机 Qt 图像编解码支持时，可运行 `& .\build-phase2\Debug\asset_acceptance.exe --probe-only`；此模式不是页面验收。

建议人工补验：添加一件带图的包袋，关闭并重启后核对名称、子类别与图片；检查两种尺寸下的标题换行、按钮可达性及页面截图。构建命令和检查项不是通过记录；以对应配置的退出码、实际日志和截图为准。
