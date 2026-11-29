# Deskew

使用 C++ 和 OpenCV 把两张歪斜的图片摆正，同时保证背景不被拉伸变形。

两张原图（已复制到本文件夹）：

- `photo.png`：白色背景上的一张旋转照片。
- `book.jpg`：木纹桌面上的一本蓝色《实验室安全手册》。

## 结果

照片摆正（白底，去掉原图黑边）：

![照片摆正](output/02_photo_deskew.png)

手册摆正（木纹背景保持真实、不失真）：

![手册摆正](output/04_book_deskew.png)

## 算法流程

两张图都采用「分割 → 轮廓 → 最小外接矩形 → 仿射旋转」的思路，只做刚性旋转，
不做透视拉伸，因此背景不会被压扁或拉长。

1. `photo.png`：灰度阈值（< 235）得到照片亮区，清除图片四周的细黑边，
   取最大轮廓的 `minAreaRect` 角度，绕图片中心旋转，四周用白色填充。
2. `book.jpg`：转 HSV，用蓝色范围掩膜分割手册，形态学开闭运算去噪，
   取最大轮廓的 `minAreaRect` 角度。
3. 手册同样绕中心刚性旋转，并把画布放大以容纳旋转后的完整图像。
4. 旋转后用 `BORDER_REPLICATE` 临时补边，再居中裁回原尺寸，
   这样最终画面全部来自原始木纹背景，没有拉伸或涂抹痕迹。
5. 角度统一折算到 `[-45°, 45°]`：`minAreaRect` 给出接近 ±90° 时减去 90°。

## 在 VS Code 中运行

1. 用 VS Code 打开本文件夹。
2. 按 `F5`，自动使用 VS2022 MSVC 编译并运行。
3. 会弹出照片和手册两张摆正结果，按任意键关闭。

输出文件（`output/`）：

- `01_photo_mask.png`：照片分割掩膜。
- `02_photo_deskew.png`：照片摆正结果。
- `03_book_mask.png`：蓝色手册分割掩膜。
- `04_book_deskew.png`：手册摆正结果。

命令行运行：

```powershell
.\build\Debug\Deskew.exe
.\build\Debug\Deskew.exe --no-window
```

也可以传入两张图片路径：

```powershell
.\build\Debug\Deskew.exe "D:\photo.png" "D:\book.jpg"
```
