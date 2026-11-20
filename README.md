# MHGU-Character-Render-Fix

适用于 MHGU Recomp 的自定义猎人模型渲染补丁。

## 功能

- 修复自定义猎人模型的 Alpha 透明贴图在任务中出现黑底的问题。
- 根据场景的色彩分级、混合渐变和泛光参数，自适应补偿纯 Base Color 材质的亮度，减轻过曝和偏色。v1.3 提亮了普通光照下的中间调，并保留高光纹理。
- 保留自定义猎人模型的地面投影。亮度补偿仅作用于匹配的纯 Base Color 材质。

## 安装

1. 关闭游戏。从 [GitHub Releases](https://github.com/Daozaa/MHGU-Character-Render-Fix/releases/latest) 下载 `MHGU_CharacterRenderFix_v1.3.zip`。
2. 将旧版补丁文件夹移出 `mods`，并停用此前单独安装的 Alpha 或亮度补丁。
3. 将下载包中的整个 `MHGU_CharacterRenderFix` 文件夹解压到游戏的 `mods` 目录。解压后应有 `mods/MHGU_CharacterRenderFix/romfs/nativeNX/plugins/character_render_fix.nro`。
4. 启动游戏。如果此前停用了这个补丁，在 Mods 菜单启用它，保存后重新启动。

补丁适用于 MHGU Recomp 0.17.9 和 MHGU 1.4.0 游戏数据，使用 Recomp 内置的 Forge。安装后自动生效，无需另装 Forge、运行批处理或手动生成着色器。

Windows 0.17.9 已实测。官方 Android 0.17.9 使用相同的插件加载接口，`mods` 位于 Android 设置指定的游戏文件目录下。Android 实机效果尚未验证。

## 源码

源码位于 [`src/`](src)，也包含在直装 ZIP 中。重新构建需要 Python 和 Zig 0.15.2，在仓库根目录运行 `python src/build.py --zig <zig 路径>`。
