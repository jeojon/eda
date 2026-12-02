#pragma once

enum class CanvasTool
{
    Select,     // 选择、拖动图元
    Pad,        // 放置焊盘
    Line,       // 绘制直线(双击)
    Rect,       // 绘制矩形(双击)
    Arc,        // 绘制圆弧(依次点击圆心、起点、终点)
    Polygon,    // 绘制多边形(各个顶点逐个绘制，Enter 完成，Backspace 撤销)
    Text        // 输入文字(点击位置)
};