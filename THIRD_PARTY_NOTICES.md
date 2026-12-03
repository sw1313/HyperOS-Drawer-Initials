# 第三方声明

| 组件 | 用途与授权 |
| --- | --- |
| Unicode 17.0 Unihan | `initials.bin` 派生自 `Unihan_Readings.txt` 的 `kMandarin` 字段。仓库附带生成脚本，APK 随附 Unicode License v3。[数据来源](https://www.unicode.org/Public/17.0.0/ucd/Unihan.zip) · [许可证](app/src/main/assets/licenses/Unicode.txt) |
| Gradle Wrapper 8.13 | `gradlew`、`gradlew.bat` 和 `gradle-wrapper.jar` 用于启动构建，按 Apache License 2.0 分发。[Gradle](https://github.com/gradle/gradle/tree/v8.13.0) · [随 Wrapper 提供的许可证](gradle/wrapper/LICENSE) |
| libxposed API 102 | 模块编译时使用 `io.github.libxposed:api:102.0.0`，运行时由设备上的框架提供。[上游项目](https://github.com/libxposed/api) |

适配 HYOS 原生模块时参考了 MyInjector 的加载说明和 HyperOS4SmallWindowInputFilter 的工程结构。[MyInjector](https://github.com/5ec1cff/MyInjector/blob/master/docs/miuihome-hyos.md) · [HyperOS4SmallWindowInputFilter](https://github.com/zilewang7/HyperOS4SmallWindowInputFilter)
