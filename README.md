# 清芽连线

一个使用 raylib C++ 制作的自由画线配对解谜游戏。玩家长按左键从彩色点出发，拖动鼠标画出任意形状的路线，连接到同色点即可完成一组配对。路线碰到边框或与已有路线交叉会立即断开，右键点击已连接路线可以删除重画。

## 已实现内容

- 自由曲线连接与采样绘制
- 线段交叉检测、边框触碰断线、右键删线
- 100 个难度递增的曲线解关卡，后期稳定达到 20 对点（40 个点）并制造更多直线交叉
- 菜单、关卡选择、新手教程、设置、通关结算
- 计时与三星评价，最佳成绩持久化到 `progress.txt`
- Q 弹按钮/节点动画，小清新 UI
- GPT-image 生成的柔和背景图，位于 `assets/images/pastel_background.png`
- 本地可爱中文字体，位于 `assets/fonts/cute_cn.ttf`

## 构建

本项目使用 MSYS2 UCRT64 + raylib 5.5。当前机器已安装：

```powershell
D:\msys64\usr\bin\pacman.exe -S --needed --noconfirm mingw-w64-ucrt-x86_64-raylib
```

配置并编译：

```powershell
cmake --preset ucrt64-debug
cmake --build --preset debug
```

`CMakePresets.json` 会把 `D:\msys64\ucrt64\bin` 和 `D:\msys64\usr\bin` 放到构建 PATH 前面，避免系统 PATH 里的其他 `g++` 干扰。构建后会自动把 `assets/` 和运行时 DLL 拷贝到可执行文件旁边。

运行：

```powershell
.\build\ucrt64-debug\connecting.exe
```

默认启动不会打开控制台。需要调试控制台时，可以带 `--console` 参数启动：

```powershell
.\build\ucrt64-debug\connecting.exe --console
```

发布版：

```powershell
cmake --preset ucrt64-release
cmake --build --preset release
.\build\ucrt64-release\connecting.exe
```

## 操作

- 左键长按彩色点并拖动：开始画线
- 松开在同色点上：完成连接
- 右键点击已有线：删除该线
- 碰到棋盘边框或交叉已有线：当前线立即断开
