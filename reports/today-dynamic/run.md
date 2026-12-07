# 动态今日穿搭验收：集成后运行

在 UI 与推荐引擎合入后运行，不要使用已存在的旧 exe。以下命令从仓库根目录执行，使用 Windows x64 MSVC + Qt 6 Widgets/Network/Test 开发环境，让对应 Qt `bin` 在 PATH 中，并使用可显示 1440×900 客户区的桌面。若 Qt 不在默认 CMake 查找路径，请给配置命令传入对应 `-DCMAKE_PREFIX_PATH=...`。

```powershell
$build = 'build-today-dynamic'
cmake -S . -B $build -A x64 -DCLOSETLAB_BUILD_ACCEPTANCE=ON
if ($LASTEXITCODE -ne 0) { throw '配置失败' }
cmake --build $build --config Release --target today_dynamic today_round2 asset_acceptance
if ($LASTEXITCODE -ne 0) { throw '构建失败' }
$bin = Join-Path $build Release
$run = Join-Path (Resolve-Path reports/today-dynamic) ('run-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $run | Out-Null
$env:CLOSETLAB_TODAY_REPORT = Join-Path $run 'dynamic'
$env:QT_SCALE_FACTOR = '1'
& "$bin/today_dynamic.exe" -o "$run/dynamic.log,txt"
if ($LASTEXITCODE -ne 0) { throw "A–F 未通过；查看 $run/dynamic.log" }
& "$bin/today_round2.exe" -o "$run/weather.log,txt"
if ($LASTEXITCODE -ne 0) { throw "天气回归未通过；查看 $run/weather.log" }
& "$bin/asset_acceptance.exe" "$run/assets" *> "$run/assets.log"
if ($LASTEXITCODE -ne 0) { throw "应用交互回归未通过；查看 $run/assets.log" }
```

- `dynamic/evidence.json` 写入运行时的真实单品 ID、核心组合、材质/季节/厚薄/标签、推荐理由。A 在 75 件可见衣橱上比较预设、实时组合与清空预设后的结果；B 每新增一件就重新生成并断言该 ID 入选；C 隐藏已推荐过的示例并检查可见/归档区别；D 在无鞋库存中检查缺口；E 比较手动/注入天气条件下的冷、热、温和、温差、降水、大风结果（不是网络实况）；F 从窗口读取每次点击后的 ID，测试换套、重生成、收藏持久化、清单开合、替换、编辑信号、更新和隐藏。
- `dynamic/after-1440x900.png` 与 `dynamic/after-1100x720.png` 是运行时 Qt 主窗口客户区抓图。与上级目录中两张 `before-*.png` 对照。JSON 的 `F.geometry.*` 是客户区逻辑坐标 `[x,y,width,height]`；程序另检查档案无需内嵌滚动、各字段在容器内且互不相交、换套和收藏均在首屏。请使用 Windows 100% 缩放以便逐像素对照基线。
- 每轮使用新的输出目录；衣橱、日历和 INI 均隔离。若某个断言失败，部分证据仍可能存在，**不能以存在 PNG 或 JSON 代替退出码和日志**。`asset_acceptance` 额外验证主窗口真实画布命中、详情、同类替换和跳转衣橱，配饰收藏从套内单品详情进入。
