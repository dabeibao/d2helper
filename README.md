# D2工具箱

仅用于客户端（Diablo II 1.13c 及 PD2）。配置文件是 dll 所在目录的 d2ext.ini。

本插件仅供研究学习与离线单机游戏使用。  
**严禁将本项目用于任何商业用途或在线作弊行为。**

## 安装

1. 把 `d2helper.dll` 和 `d2ext.ini` 放到同一个插件目录（例如 D2HD 的 `D2HD` 目录），由加载器加载。
2. 配置和日志都按 dll 所在目录定位：`d2ext.ini`、`d2helper.log`、`D2RegSim.ini`。
3. 修改配置后按 `[helper.key] reload`（默认 `CTRL+L`）重新加载，无需重启游戏。

PD2（Project Diablo 2）使用单独的 `pd2helper.dll`：部署时改名为 `d2helper.dll`。它会检测 `ProjectDiablo.dll` 并使用 PD2 的按键表；原版 1.13c 直接用 `d2helper.dll`。

## 全局配置

``` ini
[helper.config]
;;; 打开调试信息
debug = 0

;;; 更多打印信息
verbose = 0
```

## 快捷键合成

``` ini
[helper.key]
;; 按下CTRL和L重新加载配置
reload = CTRL+L

;;; 游戏窗口在激活时置顶（可压在任务栏之上），失焦自动取消；默认关闭
always_on_top = 0

[helper.transmute]
;;; 是否开启合成快捷键
enable = true
;; 合成快捷键 (需打开盒子界面才生效)
key = space

;;; 保护盒子里的物品。默认关闭
;;; 开启后, 盒子中存在匹配 keepSafeStats 的物品时, 直接按 key 不会合成,
;;; 需要同时按住 keepSafeMod 再按 key
keepSafe = false

;;; 需要保护的物品。多个规则用 $ 隔开(分号在ini里是注释)
;;; 格式: 物品代码:条件|条件|...       条件之间是"或"
;;;       条件内用 & 连接多个属性       属性之间是"且"
;;;       属性只写编号  = 有该属性(不看数值)
;;;       属性@param    = 只匹配该层(layer), 例如 oskill(97) 的 param 是技能Id
;;;       属性,数值     = 该属性合计 >= 数值; 与 @ 连用则只算该层
;;; 同一物品代码可以写多条($ 隔开), 等同于用 | 合并
;;; 物品代码支持 * 通配: cm* 匹配 cm1/cm2/cm3, * 匹配所有物品
;;; 例如 cm3:188|39,14&41,14|22,10
;;;   超大护身符有188属性, 或 火抗>=14且电抗>=14, 或 最大伤害>=10
;;; 例如 *:97@276,3   带有 276 号 oskill(Death Sentry) 且等级 >= 3 的物品
;;; 例如 *:97@65|97@61|97@63   带冰/火/电支配(oskill 65/61/63)的物品
;;; 属性编号来自 ItemStatCost.txt 的 ID 列, 数值按物品 stat 原始值比较
keepSafeStats = cm3:188

;;; 保护时额外按住的键, 可以是 shift/ctrl/alt 或它们的组合
;;; 留空则不注册组合键, 保护时只能点盒子界面的合成按钮继续
keepSafeMod = shift
```

## 快捷施法（类似重置版）

``` ini
[helper.fastcast]
;;; 默认开启/关闭
enable = true
;;; 开启/关闭切换热键。格式类似是CTRL+ALT+SHIFT+G
;;;   例如: toggleKey = CTRL        ;;; 按CTRL时切换
;;;        toggleKey = CTRL+ALT+G   ;;; 同时按下CTRL ALT和G时切换
toggleKey = CTRL+G

;; 急速切回原技能。需要打两处补丁
;; quickSwapBack = true

;; attackSkills = xxx
;;    左手释放时, 模拟近战攻击, 鼠标点空地人物会移动过去
;;    例如:  attackSkills = 0
;;;attackSkills =

;; castSkills = xxx
;;    左手释放时，模拟法术攻击，鼠标点空地人物保持不动（需要配置站立不动键)
;;    例如: castSkils = 12
;;;castSkills =


;; 灵气技能
;;; 不复位灵气技能。默认开启
;;; keepAuraSkills = true
;;; 灵气技能列表。默认已经加入了所有灵气技能，无需设置。前面加-表示移除出默认列表
;;; auraSkills = 99,100


;;; 键盘按住时自动重复释放技能。默认开启
;;; repeatOnDown = true
;;; repeatOnDownDelay = 100

```
技能id参见 [skills.md](https://github.com/dabeibao/d2helper/blob/main/examples/skills.md)

## 连续施法
夜妖风群给的正式名字O(∩_∩)O
需要开启快捷施法才能生效

``` ini
[helper.autorepeat]
;; 连续施法
;;; 开启/关闭。默认开启。需设置skills后才生效
;;; enable = true

;;; 开启/关闭连续施法快捷键
;;; toggleKey = CTRL+R

;;; 连续施法技能列表, 默认空
;;; 盾击，热诚启用连续施法
;;; skills = 97,106


;;; 连续施法延迟，单位毫秒。默认100
;;; delay = 100

;;; 如何停止连续施法。默认是7
;;;   1: 按任意其他技能键关闭
;;;   2: 按鼠标左键关闭
;;;   4: 按鼠标右键关闭
;;;   8: 再次按该技能键关闭
;;; 可组合。例如，选择9 表示按其他技能键和该技能键都会停止; 6表示按任意鼠标键停止
;;; stopMode = 7
```


## 注册表沙盒

``` ini
[helper.regsim]
;;; 注册表沙盒。注册表读写将定向到dll目录的D2RegSimPre.ini和D2RegSim.ini。
;;;   其中D2RegSimPre.ini为预设值的配置，不会被修改。可用于保存战网IP之类的

;;; 开启/关闭。默认开启
enable = true

;;; 如果在D2RegSim未找到，从注册表获取
;;; enableFallback = false

;;; 支持命令行 -regdir xxx 指定D2RegSimPre的路径
;;; enableCommandLine = true
```
注册表格式参见
   [D2RegSim.ini](https://github.com/dabeibao/d2helper/blob/main/examples/D2RegSim.ini)

## 加载d2hack.script

``` ini
[helper.hackscript]
;;; 开启/关闭。默认关闭
enable = false

;;; 加载的脚本名字。默认d2hack.script
;; file = d2hack.script
```

## 从源码构建

需要 Visual Studio 2022 的 x86 工具链、CMake 3.18+ 和 Ninja。源码在发布包的 `src/` 目录（仓库根目录同构，下文的 `<源码目录>` 在包内是 `src`，在仓库里是 `.`）。

``` bat
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat"
cmake -S <源码目录> -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

产物：

- `build\d2helper.dll`：原版 1.13c
- `build\pd2helper.dll`：PD2 版本，部署时改名为 `d2helper.dll`
- `build\loadscript.dll`：独立的 d2hack.script 加载器（可选）
- `build\test_helper.exe`：加载测试程序

`-DWITH_REGSIM=OFF` 可关闭注册表沙盒（默认开启）。

## 发布包内容

- `d2helper.dll` / `pd2helper.dll`：运行时
- `d2ext.ini`：带注释的配置模板
- `examples/`：`D2RegSim.ini` 示例与技能 id 表
- `src/`：完整源码，可直接按上一节构建
