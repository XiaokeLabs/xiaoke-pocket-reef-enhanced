# Otto Robot

两种 PCB 共用 `otto-robot` 安装包。启动时固件先检测摄像头总线的上拉，再选择对应的屏幕和音频引脚。有摄像头的 PCB 使用双工 I²S，无摄像头的 PCB 使用独立的收、发时钟。

OV2640 和 OV3660 可提供鱼缸的左右光照采样。配 GC2145 的 PCB 使用昼夜或鱼缸灯模拟光照。屏幕、按键和音频按摄像头版 PCB 配置工作。

[上游板级源码](https://github.com/78/xiaozhi-esp32/tree/aef367f23bea76b31ba5e95ce29efd8ed9a81a8c/main/boards/otto-robot)
