# Deskew

使用 C++ 和 OpenCV 把两张歪斜的图片摆正，同时保证背景不被拉伸变形。

两张原图（已复制到本文件夹）：

- `photo.png`：白色背景上的一张旋转照片。
- `book.jpg`：木纹桌面上的一本蓝色《实验室安全手册》。

## 结果

照片摆正（白底，去掉原图黑边）：

![照片摆正](output/02_photo_deskew.png)

手册摆正（未遮挡的桌面保持原方向，遮挡处以周边纹理近似修补）：

![手册摆正](output/04_book_deskew.png)

## 算法流程

两张图都采用「分割 → 轮廓 → 最小外接矩形 → 仿射旋转」的思路。
书本采用比例为 1 的刚性旋转，不做透视校正；背景不随书本一起旋转。

1. `photo.png`：灰度阈值（< 235）得到照片亮区，清除图片四周的细黑边，
   取最大轮廓的 `minAreaRect` 角度，绕图片中心旋转，四周用白色填充。
2. `book.jpg`：转 HSV，用蓝色范围掩膜分割手册，形态学开闭运算去噪，
   取最大轮廓的 `minAreaRect` 角度。
3. 对手册轮廓求凸包并填充，扩展掩膜覆盖原书及附近阴影。仅对书本图层和掩膜绕书本中心旋转。
4. 先用 `inpaint` 修补遮挡，再分块搜索未遮挡桌面中边界颜色相近的纹理，以 `seamlessClone` 融合；最后按新位置添加柔和接触阴影并合成书本。
5. 角度统一折算到 `[-45°, 45°]`：`minAreaRect` 给出接近 ±90° 时减去 90°。

纹理修补是对被遮挡区域的估计，不是真实恢复，接缝与光照可能仍有误差。
蓝色阈值、121 像素扩展范围、纹理块大小和合成阴影针对本例调节，不保证适用于其他图片；
刚性旋转也不会消除原图的透视造成的梯形。

## 在 VS Code 中运行

1. 用 VS Code 打开本文件夹。
2. 按 `F5`，自动使用 VS2022 MSVC 编译并运行。
3. 会弹出照片和手册两张摆正结果，按任意键关闭。

输出文件（`output/`）：

- `01_photo_mask.png`：照片分割掩膜。
- `02_photo_deskew.png`：照片摆正结果。
- `03_book_mask.png`：蓝色手册分割掩膜。
- `04_book_deskew.png`：手册摆正结果。
- `05_book_cleanup_mask.png`：原书及阴影的修补掩膜。
- `06_book_repaired_desk.png`：合成书本前的桌面修补结果。

命令行运行：

```powershell
.\build\Debug\Deskew.exe
.\build\Debug\Deskew.exe --no-window
```

也可以传入两张图片路径：

```powershell
.\build\Debug\Deskew.exe "D:\photo.png" "D:\book.jpg"
```
