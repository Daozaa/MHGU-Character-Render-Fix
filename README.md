# MHGU-Character-Render-Fix

MHGU 人物渲染修复 v2，使用游戏内置 Forge，目标游戏数据版本为 MHGU 1.4.0。

## v2 平光曝光

平光材质的中间调按原色还原，去掉原有的 1.24 倍提亮。根据地图调色、渐变叠层和泛光阈值预留亮部空间，逐渐压缩高光，按相同比例缩放 RGB，保留浅色衣物和饱和色布料的层次。处理对象限于识别到的装备材质，场景曝光设置保持原样。

村庄与任务的兼容半透明平光材质也在混合前补偿颜色，保留原 Alpha。可以单独安装。搭配 Anime Toon v8.15 时，卡通着色由 Anime Toon 完成曝光补偿，原版平光由本补丁处理。外观 ARC 和贴图无需重做。

## 功能

- 支持猎人衣橱 1.1 保留的标准猎人和武器材质路径，可与 [Anime Toon v8.15](https://github.com/Daozaa/MHGU-Anime-Toon/releases/tag/v8.15) 同时加载。无需额外安装兼容补丁。

- 支持武器模型目录中绑定本地 Base Color 的平光材质。武器可单独使用本补丁获得场景亮度补偿，也可与 Anime Toon 一起使用。

- 修复匹配的自定义猎人材质在任务中的透明黑底。屏幕阴影按实际使用贴图 Alpha 的深度通道裁切，覆盖使用默认透明参数的平光材质。
- 根据场景参数补偿自定义猎人、随从猫和武器的平光 Base Color 材质，减轻过曝和偏色。
- 修正匹配的猎人及武器平光半透明材质在任务地图的额外减色，保留原有 Alpha 混合和双面显示。
- 工坊「半透明·平光」在村庄和任务使用兼容的 Alpha 混合，保留贴图透明度。
- 对匹配的猎人及武器平光不透明和 Alpha 裁切材质启用双面绘制，并同步深度与阴影。
- 工坊「半透明·常规」和「半透明·平光」的匹配猎人及武器材质在颜色通道双面显示，保留贴图的 Alpha 混合。
- 镜头拉远时，彼此贴近的半透明层与不透明表面可能落在同一个深度值。匹配的半透明材质只在深度比已有表面更近时混合，避免同深度时穿出遮挡面。

## 安装

推荐 Windows Recomp 0.22.3。Android 尚未实机验证。

1. 关闭游戏，准备好 `MHGU_CharacterRenderFix_v2.zip`。
2. 将旧版补丁文件夹移出 `mods`，并停用此前单独安装的 Alpha 或亮度补丁。
3. 将下载包中的整个 `MHGU_CharacterRenderFix` 文件夹解压到游戏的 `mods` 目录。解压后应有 `mods/MHGU_CharacterRenderFix/romfs/nativeNX/plugins/character_render_fix.nro`。
4. 启动游戏。如果此前停用了这个补丁，在 Mods 菜单启用它，保存后重新启动。

补丁随游戏内置 Forge 加载，亮度着色器在启动时准备。游戏数据版本为 MHGU 1.4.0。

- v1.11 在 Windows Recomp 0.20.5 验证。同深度的半透明覆盖会被挡住，较近的半透明表面继续混合。验证覆盖村庄、任务 101 和同时启用 Anime Toon v8 的情况。
- Recomp 0.17.9 和 Relink 0.3.4 可使用 [v1.6 发布页](https://github.com/Daozaa/MHGU-Character-Render-Fix/releases/tag/v1.6) 的安装包。

## 源码

源码位于 [`src/`](src)，也包含在直装 ZIP 中。重新构建需要 Python 和 Zig 0.15.2，在仓库根目录运行 `python src/build.py --zig <zig 路径>`。

## 许可

MIT，见 LICENSE。
