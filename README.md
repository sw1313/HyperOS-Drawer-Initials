# 抽屉简拼搜索

为小米澎湃 OS 4 原生桌面的应用抽屉增加拼音首字母搜索。首字母可以从应用名中间开始，按顺序连续输入，大小写均可。模块保留桌面原有的搜索结果和顺序，再追加简拼命中的应用。

| 在抽屉输入 | 真机搜索结果举例 |
| --- | --- |
| `tb` | 淘宝、百度贴吧、淘宝闪购 |
| `qxs` | 幻梦轻小说、哔哩轻小说 |
| `Adobe` | Adobe Photoshop Mix、Adobe Acrobat |

## 下载与安装

1. 在系统桌面的「应用信息」中核对版本。v0.1.0 适配 `RELEASE-8.01.03.311-261102-11302004-R`（versionCode `801030311`）。真机验证环境为 Xiaomi 17 Pro Max、澎湃 OS 4.0.8.0、Android 17 和 LSPosed 2.2.2（7954）。
2. 下载并安装 `HyperOS-Drawer-Initials-v0.1.0.apk`。此版本沿用真机测试的 debug 签名。[下载 APK](https://github.com/sw1313/HyperOS-Drawer-Initials/releases/download/v0.1.0/HyperOS-Drawer-Initials-v0.1.0.apk) · [版本记录与校验值](https://github.com/sw1313/HyperOS-Drawer-Initials/releases)
3. 在支持 HYOS 原生模块的 LSPosed 中启用「抽屉简拼搜索」，确认作用域为「系统桌面」`com.miui.home`，然后重新启动桌面。
4. 打开桌面的应用抽屉，在「搜索本地应用」中输入首字母。停用时在 LSPosed 中关闭本模块并重新启动桌面即可。

## 实现与适配范围

入口位于 Flutter AOT 的 `AllAppsSearchGetXController.getTitleMatchResult`。模块在原生搜索完成后重新遍历同一次查询使用的抽屉列表，按原应用对象去重，复用宿主的结果追加、扩容和 GC 写屏障。它优先使用与标题逐字对应的桌面拼音数据，缺失时使用 Unicode 17.0 的普通话读音。多音字回退时采用字典的首选读音。

模块核对 `libapp.so` 的 GNU Build ID 和完整搜索函数的指令校验值。桌面更新后如果任一项变化，模块跳过加载。框架加载日志的标签为 `DrawerInitials`。

原生模块入口和 Dart 托管栈处理参考了已有的 HyperOS 4 桌面项目。[MyInjector 的 HYOS 适配说明](https://github.com/5ec1cff/MyInjector/blob/master/docs/miuihome-hyos.md) · [HyperOS4SmallWindowInputFilter 的模块结构](https://github.com/zilewang7/HyperOS4SmallWindowInputFilter)

## 构建与离线验证

使用 JDK 17、Android SDK 36、NDK 28.2.13676358 和 CMake 3.22.1。设置 `ANDROID_HOME` 后在项目根目录运行以下命令。

```powershell
.\gradlew.bat :app:assembleDebug
python -m pip install lief unicorn
python tools/check_drawer.py "系统桌面.apk"
```

APK 位于 `app/build/outputs/apk/debug/app-debug.apk`。离线验证会核对打包后的代码，用模拟的抽屉数据运行模块 ARM64 指令和提取自原版桌面的结果追加循环。Dart 堆扩容使用测试桩。

拼音回退表已包含在工程内，可用 `python tools/generate_initials.py <Unihan.zip路径>` 从固定版本重新生成。[Unicode 17.0 Unihan 数据](https://www.unicode.org/Public/17.0.0/ucd/Unihan.zip) · [Unicode 许可证](app/src/main/assets/licenses/Unicode.txt)

## 许可证

本项目的原创代码和文档采用 GNU General Public License v3.0（`GPL-3.0-only`）。Unicode 数据与 Gradle Wrapper 各自保留上游许可证。[GPL-3.0 全文](LICENSE) · [第三方声明](THIRD_PARTY_NOTICES.md)
