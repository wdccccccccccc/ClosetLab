# ClosetLab · 第一阶段

C++17 / Qt 6 Widgets / Windows x64。原产品方案保留；本阶段不依赖网络、数据库或推理库。

## 构建与启动

本机使用 Windows 11 x64 build 26300、CMake 4.4.3、MSVC 19.44.35230.0 和 SDK 10.0.26100.0。已安装 Qt Base 6.8.3（MSVC 2022 x64，含 Widgets），CMake 配置与 Debug、Release 构建均成功。Release 已显示应用主窗口；Debug 启动仍触发 Qt 容器越界断言。尚未完成页面交互验收。

以下命令无需修改系统 PATH：

```powershell
$qt = "$env:USERPROFILE\.local\share\Qt\6.8.3\msvc2022_64"
Test-Path "$qt\lib\cmake\Qt6Widgets\Qt6WidgetsConfig.cmake"
cmake -S . -B build-msvc -G 'Visual Studio 17 2022' -A x64 "-DCMAKE_PREFIX_PATH=$qt"
cmake --build build-msvc --config Debug
cmake --build build-msvc --config Release
$env:Path = "$qt\bin;$env:Path"
& .\build-msvc\Debug\ClosetLab.exe
& .\build-msvc\Release\ClosetLab.exe
```

如使用 MinGW，Qt 和编译器必须来自同一匹配 Kit；不要将 MSVC 版 Qt 与本机 MSYS2 GCC 混用。若要将 Release 复制到其他机器，在该 Kit 环境下对复制出的 EXE 运行 `windeployqt --release`，并保留同级 `resources/catalog/`。

## 工程与新增文件清单

```text
ClosetLab/
├─ 产品方案.docx                     原件，只读参考
├─ CMakeLists.txt、README.md、.gitignore
├─ src/
│  ├─ main.cpp、MainWindow.h/.cpp
│  ├─ data/Catalog.h/.cpp
│  ├─ widgets/Sidebar.h/.cpp、GarmentItem.h/.cpp
│  └─ pages/TodayPage.h/.cpp、WardrobePage.h/.cpp、StudioPage.h/.cpp、
│           CalendarPage.h/.cpp、StylePage.h/.cpp
└─ resources/
   ├─ styles.qrc、styles/main.qss
   └─ catalog/catalog.json、images/
      └─ dress.png、jacket.png、jeans.png、loafers.png、satchel.png、scarf.png、
         shirt.png、skirt.png、sneakers.png、stripe.png、tote.png、trench.png
```

上表仅列本阶段应用使用的文件。除原方案外，表内均为本阶段新建。未改写其他素材或文档。

## 数据与页面

- 应用启动时从 **EXE 同级** `resources/catalog/catalog.json` 读取衣物和搭配。资源随构建复制，不依赖当前工作目录。开发时请修改源码资源目录，避免下一次构建覆盖输出目录内的手工改动。
- 新增衣物：图片放入 `images/`，在 `garments` 数组追加唯一 `id`、`name`、`category`、`color`、`brand`、相对 `image` 路径。`outfits` 通过 `items` 中的 ID 引用单品；重启读取更新。当前支持 Qt 能解码的文件，建议透明 PNG。重复 ID 跳过，缺失引用的搭配跳过，缺图或解码失败显示统一衣架占位。
- 今日：静态天气示例、平铺推荐、换套、会话收藏、将当前推荐传给编辑器。
- 衣橱：搜索、分类与品牌组合筛选、响应式图片网格。添加入口提供目录扩展说明，尚无图形化导入或持久化编辑。
- 创作：素材分类、按钮或双击添加；独立图形项可点选、拖动、缩放、旋转和删除。直接进入创作页显示示例搭配；从首页编辑会替换画布。本阶段不保存画布。
- 日历：按月点选，标记今天与演示记录；风格页：示例标签、衣橱色板、搭配出现次数和分析预留区。不是实际用户行为统计。

## 本机验证及补验清单

已独立解码 12 张 600×600 示例 PNG，检查衣物 ID 唯一及 4 套搭配引用。以上不等于 Qt 运行测试。

安装 Kit 后分别启动 Debug/Release，检查首页默认选中；在 1440×900、1100×720 两种尺寸遍历五页，检查控件可达、无重叠。筛选衣物并恢复全部；切换首页搭配后进入编辑器，双击新增素材，点选拖动并验证位置与属性同步；切换月份及返回今天。临时将**构建目录副本**中一张 PNG 改名，重启并确认相关页面均显示衣架占位，随后复原。最后保留实际截图及运行日志，再判定本阶段验收。

下一阶段优先将用户图片与随程序分发的示例库分离，补上本地导入、SQLite 持久化及可重开的搭配工程，再接入 PNG 导出和天气推荐。
