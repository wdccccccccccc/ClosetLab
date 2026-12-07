# 今日穿搭改动前基线

## 取证条件

使用现有 `build-remediation/Release/asset_acceptance.exe`（SHA-256 `8e212f1b025c179ed39be0a9c2ae0e5c43232644088306b249a5532f58b85368`），未重编译。该驱动构造产品的 `MainWindow`、加载原有 QSS，以 Qt 6.8.3 Windows 平台、Fusion 样式、1 倍缩放显示窗口，实际导航到 Today 后抓取客户区。验证进程退出码 0。`tests/asset_acceptance.cpp:487–499,550–580` 使用 `QTemporaryDir` 隔离衣橱和 INI，未读写真实用户收藏或衣橱。截图取自本次运行，不是旧截图副本、重绘图或裁切图。

- [1440×900 原图](before-1440x900.png) · [1100×720 原图](before-1100x720.png)。PNG 尺寸已验证。两张都为未选城市、天气不可用、日常、不限风格、示例 1/4「格纹通勤」、外层滚动位置为顶端。

## 四套从哪里来

`resources/catalog/catalog.json` 的 `outfits[]` 是有序预设，不是四次实时生成。Release 同路径资源中的逐套记录如下：

|预设|顺序中的单品 ID|
|---|---|
|格纹通勤|top-450259、pants-457973、shoes-11561810700、pack-481359|
|周末散步|top-444998、pants-482280、jacket-489026、shoes-12249921025、bag-479281|
|午后茶座|top-450510、skirt-453595、shoes-13556810850、bag-481610|
|夏日街角|top-465185、shorts-483914、shoes-11629710800、cap-478306|

`Catalog` 读入目录、校验单品 ID、保留非空预设为 `originalOutfits_`；`Catalog::rebuild()` 过滤含隐藏示例单品的整套，形成 `catalog_.outfits`（`src/data/Catalog.cpp:130–181,204–211`）。`TodayPage` 默认 `loadLook(0)`；`current_ >= 0` 表示预设索引，换一套按索引取模，底部 `todayAlternative` 直接跳索引；“我的搭配”才调用 `loadLook(-1)`。

## 个人生成、缓存与刷新

- `todayPersonalOutfit()`（`src/data/Weather.cpp:112–180`）只看 `Catalog::isPersonal()`。先按槽位和天气硬条件筛选，再按季节、厚薄、材质、场景、风格和已选颜色打分；同分按 ID 排序，`variant % tied` 在最高分候选间轮换。无基础单品时保留缺口；非严寒时可用符合条件的连衣裙替代上下装。包袋、配饰为独立可选槽。
- `TodayPage::refreshInventory()` 每次重算 `personal_`。`originalIds_` 记录上次源清单，`ids_` 是当前展示清单；源不变时保留手动替换，源变化时覆盖。`loadLook()` 清掉两者和配饰浏览记录。这里没有持久的推荐结果池；`refresh()` 还试算 `variant_+1` 来决定按钮是否可用。收藏另存 `today/outfits/{personal|example}/<有序 ID 列表 SHA-256>`，不能当作推荐缓存。
- `WeatherService::request()` 的 INI 键 `today/weather/<纬度四位小数>,<经度四位小数>` 存天气响应，不存穿搭。按观测时间接受年龄 −15 分钟至 2 小时；请求失败或响应不新鲜时尝试同坐标缓存，过期恢复为无效天气。手动输入标明非实况。城市另存 `today/city`、`today/latitude`、`today/longitude`。
- 衣橱修改发 `WardrobePage::inventoryChanged → TodayPage::refreshInventory`，不主动切离正在浏览的示例。场景/风格的 `currentIndexChanged` 重置 variant 并选择个人或示例；`WeatherService::changed` 先更新天气卡，有效则走同一重选逻辑，否则只刷新库存。`editRequested`、`viewGarmentRequested` 和 `calendarSaveRequested` 分别送往工作室、衣橱和日历，最后一项仅个人非空搭配启用（`src/pages/TodayPage.cpp:170–190,214–258`；`src/MainWindow.cpp`）。

## 配饰到底扮演什么角色

`todayPersonalOutfit()` 已可将一件配饰写入整套 ID；下方 `TodayPage::refreshAccessories()` **另行**挑选展示候选，换一件不会改整套 ID。个人模式仅查个人配饰，示例模式查当前可见目录所有配饰。候选按已在本套 +10、匹配标签 +4、同色 +2、同季 +1 稳定排序；`seenAccessories_` 管轮换，独立收藏不影响分数。包袋不算配饰候选。平铺图 `EditorialFlatLay::roleOf/chooseMode/compose` 区分 `Bag` 与 `Accent`，两者同时出现时有各自的位置，处于外套与主体之上（`src/widgets/EditorialFlatLay.cpp:19–64,154–163`）。

## 首屏实际占用（客户区像素，y 自 0 起，区间含首尾）

|区域|1440×900|1100×720|
|---|---:|---:|
|条件行按钮|y=64–95，32 px|同左|
|天气卡 `todayWeatherCard`（含边框）|y=105–220，116 px|同左|
|页面顶部至平铺主卡开始|229 px|229 px|
|平铺 + 右档案主卡|y=229–854，626 px|y=229–719 可见 491 px，下沿不在首屏|
|右栏档案概览 `notes_`（搭配档案至点选提示）|y=241–600，360 px|同左|
|默认展开的单品清单 `pieces_`|y=617–698，82 px|同左，横向容量减少|
|独立配饰卡|从 y=863 开始，仅可见 37 px|完全在首屏以下|

几何由两张原始 PNG 的背景/边框像素直接测得，而非将小窗图缩放估算。天气卡依次显示主天气行、三项指标行、建议行；外层布局间距 8 px。主卡按 5:3 分配平铺/档案列；档案中 `todayAnalysis` 嵌套滚动区（最小高 120 px）依次渲染理由、颜色分析、完整天气规则；点选单品由 `QStackedWidget` 替换为单品档案。小窗不滚动就看不见完整编辑按钮、换一套和保存到日历；大窗可见这些按钮，但示例切换仍在首屏外。
