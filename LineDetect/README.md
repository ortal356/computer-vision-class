# LineDetect

使用 C++ 和 OpenCV 完成第二次作业的两个效果：

- 练习 3：Canny 边缘 + `HoughLines` 检测两条长直线（零件上、下长边）。
- 练习 4：检测出 5 条轮廓线（外轮廓上边、下边、右端竖边，内槽上边、下边）。

原始图片是 `第二次作业原图.jpg`（108×48，已复制为 `part.jpg`）。
程序先把图片放大 6 倍，便于检测和观察。

## 练习 3 效果

![两条直线](output/02_hough_lines.png)

左图 Canny 边缘：

![Canny 边缘](output/01_canny.png)

## 练习 4 效果（5 条线）

![五条线](output/03_five_lines.png)

## 算法流程

1. 读取 `part.jpg`，用双三次插值放大 6 倍。
2. 转灰度，5×5 高斯滤波。
3. 用 Canny（30/90）提取边缘。
4. 练习 3：`HoughLines` 得到直线，取投票最高的两条，画成横贯画面的黄线。
5. 练习 4：对图像做 Otsu 二值化得到零件亮区，最大外轮廓即零件本体。
6. 用 `minAreaRect` 拟合外轮廓的旋转矩形，取其两条长边和右侧短边。
7. 用零件填充区域配合暗区阈值分离出内槽，再用 `minAreaRect` 取内槽上下两条边。
8. 合计画 5 条黄线并保存输出。

## 在 VS Code 中运行

1. 用 VS Code 打开本文件夹。
2. 按 `F5`，自动调用 VS2022 MSVC 编译并运行。
3. 会弹出 `canny`、`src (2 lines)`、`src (5 lines)` 三个窗口，按任意键关闭。

输出文件（`output/`）：

- `01_canny.png`：Canny 边缘。
- `02_hough_lines.png`：HoughLines 检测的两条直线。
- `03_five_lines.png`：练习 4 的 5 条轮廓线。

也可以命令行运行：

```powershell
.\build\Debug\LineDetect.exe
.\build\Debug\LineDetect.exe --no-window
```
