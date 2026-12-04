# 抽屉简拼搜索

为小米澎湃 OS 4 原生桌面的应用抽屉增加拼音首字母搜索。首字母可以从应用名中间开始，按顺序连续输入，大小写均可。模块保留桌面原有的搜索结果和顺序，再追加简拼命中的应用。

| 在抽屉输入 | 真机搜索结果举例 |
| --- | --- |
| `tb` | 淘宝、百度贴吧、淘宝闪购 |
| `qxs` | 幻梦轻小说、哔哩轻小说 |
| `Adobe` | Adobe Photoshop Mix、Adobe Acrobat |

## 下载与安装

1. 下载并安装 v0.2.1 的 APK。它与 v0.2.0 使用相同的 debug 签名，支持覆盖升级。[下载 APK](https://github.com/sw1313/HyperOS-Drawer-Initials/releases/download/v0.2.1/HyperOS-Drawer-Initials-v0.2.1.apk) · [版本记录与校验值](https://github.com/sw1313/HyperOS-Drawer-Initials/releases)
2. 在支持 HYOS 原生模块的 LSPosed 中启用「抽屉简拼搜索」，确认作用域为「系统桌面」`com.miui.home`，然后重新启动桌面。
3. 打开桌面的应用抽屉，在「搜索本地应用」中输入首字母。停用时在 LSPosed 中关闭本模块并重新启动桌面即可。

## 已验证的桌面版本

v0.2.1 在启动时自动识别抽屉搜索实现。其他构建只要采用相同的搜索逻辑和数据布局，也可以启用。

| 小米系统桌面 | v0.2.1 验证情况 |
| --- | --- |
| `8.01.03.311`（`801030311`） | APK 离线回放及真机验证。Xiaomi 17 Pro Max、澎湃 OS 4.0.8.0、Android 17、LSPosed 2.2.2（7954），通过上表三组搜索。 |
| `8.01.02.9248`（`801029248`） | ROM 原版 APK 离线验证，定位到抽屉入口并通过 16 组搜索回放和 5 项兼容检查。此版本尚待真机交互验证。 |

## 实现与适配范围

入口位于 Flutter AOT 的 `AllAppsSearchGetXController.getTitleMatchResult`。模块在原生搜索完成后重新遍历同一次查询使用的抽屉列表，按原应用对象去重，复用宿主的结果追加、扩容和 GC 写屏障。它优先使用与标题逐字对应的桌面拼音数据，缺失时使用 Unicode 17.0 的普通话读音。多音字回退时采用字典的首选读音。

模块在 `libapp.so` 中识别抽屉搜索函数、获取抽屉列表的调用和拼音匹配使用的字符串布局。函数整体移动、直接调用地址或部分常量表位置变化均可通过识别。只有一个入口满足全部检查时才启用，避免把相似的笔记本搜索入口识别成抽屉。遇到未知布局会跳过加载，桌面继续使用原有搜索。框架加载日志的标签为 `DrawerInitials`。

v0.2.1 使用 `mlock` 保留抽屉搜索入口所在的内存页，防止桌面转入后台后丢失简拼匹配。实测机型上仅锁定 4 KB。若系统拒绝锁页，模块会记录原因并继续提供搜索，此时仍可能出现后台返回后简拼失效。[HYOS 冷页回收分析](https://github.com/5ec1cff/MyInjector/blob/master/docs/miuihome-madvise.md)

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
