# MHGU-Character-Render-Fix

MHGU 人物渲染修复 v1.6，适用于使用 Forge 的 MHGU Recomp 和 Relink。

## 功能

- 修复匹配的自定义猎人模型 Alpha 贴图在任务中出现黑底的问题，并让裁切材质按贴图轮廓投影。
- 根据场景参数补偿自定义猎人和随从猫的平光 Base Color 材质，减轻过曝和偏色。
- 工坊「半透明·平光」在村庄和任务使用兼容的 Alpha 混合，保留贴图透明度。
- 对匹配的猎人平光不透明和 Alpha 裁切材质启用双面绘制，并同步深度与阴影。

## 安装

1. 关闭游戏。从 [GitHub Releases](https://github.com/Daozaa/MHGU-Character-Render-Fix/releases/latest) 下载 `MHGU_CharacterRenderFix_v1.6.zip`。
2. 将旧版补丁文件夹移出 `mods`，并停用此前单独安装的 Alpha 或亮度补丁。
3. 将下载包中的整个 `MHGU_CharacterRenderFix` 文件夹解压到游戏的 `mods` 目录。解压后应有 `mods/MHGU_CharacterRenderFix/romfs/nativeNX/plugins/character_render_fix.nro`。
4. 启动游戏。如果此前停用了这个补丁，在 Mods 菜单启用它，保存后重新启动。

补丁随游戏内置 Forge 加载，亮度着色器在启动时准备。游戏数据版本为 MHGU 1.4.0。

- Windows Recomp 0.17.9 已验证村庄和任务 101 的随从猫曝光、Alpha 混合及裁切投影。
- Windows Relink 0.3.4 已验证 Forge 加载补丁并应用猎人亮度补偿，实测进入村庄和任务。
- Android Recomp 0.17.9 的 `mods` 位于游戏文件目录下，Android 实机效果待验证。

## 源码

源码位于 [`src/`](src)，也包含在直装 ZIP 中。重新构建需要 Python 和 Zig 0.15.2，在仓库根目录运行 `python src/build.py --zig <zig 路径>`。
