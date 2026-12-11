# computer-vision-class

机器视觉课程中的 OpenCV（C++）小项目。每个子文件夹都是独立、可直接在 VS Code 中按 `F5` 运行的工程。

| 项目 | 说明 | 示例结果 |
| --- | --- | --- |
| [CoinCounter](CoinCounter) | 二值化 + 形态学 + 轮廓检测，统计硬币数量 | 10 枚硬币 |
| [PaperclipCounter](PaperclipCounter) | Otsu 反向二值化 + 闭运算 + 轮廓检测，统计回形针数量 | 13 个回形针 |
| [HoleCounter](HoleCounter) | 高斯滤波 + Canny + 霍夫圆变换，识别圆形孔 | 4 个孔 |
| [LineDetect](LineDetect) | Canny + HoughLines，检测两条长边和五条轮廓线 | 2 条 / 5 条线 |
| [Deskew](Deskew) | 阈值/颜色分割 + minAreaRect + 仿射旋转，摆正歪斜图片 | 2 张摆正图 |
| [Week11Enhancement](Week11Enhancement) | Gamma 校正、三通道直方图均衡和欠曝光图片文字增强 | 逐像素与查表结果一致，显示隐藏文字 |

## 运行方式

用 VS Code 单独打开某个子文件夹（例如 `CoinCounter`），按 `F5` 自动编译并运行。
需要本机已安装 VS2022 的 MSVC 编译器和 OpenCV 4.x，具体见各子文件夹内的 `README.md`。
