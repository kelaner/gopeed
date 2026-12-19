# Gopeed Windows 桌面下载悬浮球

基于 Gopeed v2.0.0（8004950）的 Windows x64 定制预览版。保留原项目 GPL-3.0 许可证，源码位于个人 Fork 的 `feature/floating-ball` 分支。

## 使用

1. 将便携包完整解压到新的可写目录。先从托盘退出已有 Gopeed，再运行新目录的 `gopeed.exe`。同名主窗口可能唤醒旧版，两个实例也可能争用监听端口。
2. Windows 版把数据放在可执行文件旁的 `storage` 目录。保留原安装目录和数据，不要共享或覆盖正在使用的数据库。预览版不会自动迁移原有任务。
3. 打开设置，在「下载进度弹窗」旁开启「桌面下载悬浮球」。开关默认关闭，原有浏览器下载弹窗可以单独配置。悬浮球不需要额外 Token 或常驻进程。
4. 开始下载后拖动球体调整位置，悬停查看汇总，双击唤醒主窗口。位置保存在 `HKCU\Software\Gopeed\FloatingBall` 的 `Position`，屏幕布局变化后会限制在可用工作区内。

## 行为与限制

- 仅汇总正在下载的非等待任务。分组按成员计算，速度只累加正值，进度为已下载字节总数除以总大小。任务增减时百分比可能回退。
- 存在未知大小或已超出预计大小的任务时显示横线和中间水位。运行中最高显示 99%。只有上次活跃任务全部明确完成才显示 100%，约 2.7 秒后隐藏。暂停、取消、失败或关闭设置时隐藏。任务刷新周期约一秒，极短下载可能在两次采样之间完成。
- 使用 Windows 分层窗口和 GDI+，直径 90 逻辑像素，外缘渐隐，约 30 帧每秒。隐藏时停止绘制定时器。原生渲染与浏览器原型的字体和折射效果可能略有不同。
- 官方更新可能覆盖定制功能。请通过个人 Fork 获取后续定制版本，升级前备份数据。

## 从源码构建

准备 Flutter 3.41.6、Go 1.27.4、x64 MinGW 兼容编译器、NuGet、Visual Studio 2022 C++ 构建工具（含 ATL、CMake）和 Windows SDK。Flutter 插件需要符号链接权限，或在生成插件目录中建立对应的目录联接。在仓库根目录执行以下命令。

```powershell
go build -tags nosqlite -ldflags="-w -s -X github.com/GopeedLab/gopeed/pkg/base.Version=2.0.0-custom.2" -buildmode=c-shared -o ui/flutter/windows/libgopeed.dll github.com/GopeedLab/gopeed/bind/desktop
go build -ldflags="-w -s" -o ui/flutter/assets/exec/host.exe github.com/GopeedLab/gopeed/cmd/host
go build -ldflags="-w -s" -o ui/flutter/assets/exec/updater.exe github.com/GopeedLab/gopeed/cmd/updater
Set-Location ui/flutter
flutter pub get
flutter gen-l10n
flutter analyze --no-pub
flutter test --no-pub test/floating_ball_test.dart
flutter build windows --no-pub --dart-define=UPDATE_CHANNEL=windowsPortable
```

完整输出位于 `ui/flutter/build/windows/x64/runner/Release`。分发前按编译器实际依赖补齐运行库和许可证。仓库的 `.github/workflows/build.yml` 可供参考。不要打包运行后生成的 `storage`。

## 维护

`main` 跟踪上游。升级时从定制分支新建临时分支，合并 `upstream/main`，重点检查 `ExtraConfig`、任务状态映射、主窗口初始化和 Windows runner。重新验证下载、托盘、DPI 和退出行为后再合入 `custom`。不要在定制分支直接覆盖上游代码。
