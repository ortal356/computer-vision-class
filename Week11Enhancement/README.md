# 第十一周课堂练习：Gamma 校正与直方图均衡

根据 `11周课堂.pptx` 的三道练习，使用 C++17、OpenCV 和 VS Code 实现。`assets/hidden.jpg` 是从课件第 5 页提取的原始图片；默认用它作为三道题的输入，方便直接运行和比较。

## 练习一：Gamma 校正

课件公式是 `Output = Input^gamma`，其中 Input 和 Output 范围为 `[0, 1]`。程序对每个 8 位 BGR 通道分别计算：

```text
output = round(255 * (input / 255.0)^gamma)
```

- `gammaPixel` 遍历各个像素通道，直接计算幂运算。
- `gammaLookup` 先构造 256 项查找表，再逐通道用像素值索引表。
- 使用 `cv::saturate_cast` 对输出取整并限制在 8 位范围。
- `gamma < 1` 通常提亮暗部，`gamma > 1` 通常压暗，`gamma = 1` 保持不变；变换不能恢复原图没有记录下来的细节。

输出 `01_gamma_pixel.png` 和 `02_gamma_lut.png`。程序对全部 256 个灰度值做自检，并比较同一输入图片的两种输出，要求最大差异为 0。

## 练习二：三通道直方图均衡

OpenCV 的 `equalizeHist` 只处理 8 位单通道图像。`equalizeBgr` 先用 `split` 分离 B、G、R 三个通道，再对每个通道分别 `equalizeHist`，最后用 `merge` 合成三通道图像。

结果为 `03_equalized_bgr.png`。三个颜色通道分别均衡可能改变原有颜色比例、产生偏色，这是此实现的特点；不是将整张三通道图直接传给 `equalizeHist`。如果追求更自然的颜色，可另行研究只对亮度通道均衡。

## 练习三：提亮隐藏文字

默认使用 `gamma = 0.15`，输出 `04_hidden_revealed.png`。课件原图中的隐藏文字为 **“李竹老师超级帅”**。`05_hidden_text_zoom.png` 是这张课件原图的文字区域放大图，不是对其他输入图片通用的自动文字定位。

![放大后的文字](output/05_hidden_text_zoom.png)

暗部提亮也会放大 JPEG 压缩痕迹、噪声和色块。数值太小会使画面发灰或亮部过曝，因此可尝试不同参数比较。

## VS Code 运行

1. 在 VS Code 中打开本目录 `Week11Enhancement`。
2. 按 `F5`：先运行 `build_vscode.cmd`，再启动程序并展示原图、Gamma 校正图和三通道直方图均衡图。
3. 在图像窗口按任意键退出。结果图片保存在 `output/`。

命令行运行（工作目录为本项目目录）：

```powershell
.\build_vscode.cmd
.\build\Debug\Week11Enhancement.exe --no-window
.\build\Debug\Week11Enhancement.exe --gamma 0.3 --no-window
.\build\Debug\Week11Enhancement.exe --input "D:\images\test.jpg" --gamma 0.5
```

`--gamma` 必须是大于 0 的有限数字；`--input` 替换输入图，`--no-window` 用于只保存结果、不弹出窗口。不同参数运行会覆盖相同名称的输出图片。文字局部放大只针对默认课件原图；换图不会重新生成该文件。

本机使用 VS2022 MSVC 和 OpenCV 4.5.2，路径分别在 `build_vscode.cmd` 和 `CMakeLists.txt` 中配置，换电脑时需要修改或传入 `OpenCV_DIR`。

## 验证

- 程序自检：全部 256 个灰度值、四组 Gamma 值，以及三通道输入，逐像素法和查表法一致；Gamma 为 1 时保持原值。
- 三通道均衡自检：分别与单通道 `equalizeHist` 的结果比较。
- 原图上两种 Gamma 实现的最大像素差为 0；输出图片和隐藏文字已人工查看。
