#pragma once

#include "GeometryTypes.hpp"

class ViewportTransform
{
public:
    ViewportTransform();

    // 设置画布尺寸，单位px
    void SetCanvasSize(double width, double height);

    // 坐标转换: 模型坐标(mm) <-> 屏幕坐标(px)
    Point2D ModelToScreen(const Point2D &modelPoint) const;
    Point2D ScreenToModel(const Point2D &screenPoint) const;

    // 缩放和平移    
    // 画布平移(单位为px)
    void PanBy(double dx, double dy);
    
    // 缩放比例(比如20px/mm)设置和获取
    void SetScale(double scale);
    double GetScale() const;

    // 以鼠标所在屏幕位置为中心进行缩放
    void ZoomAt(
        const Point2D &screenPoint, // 鼠标所在原点
        double factor               // 本次缩放倍率
    );


    // 将模型坐标吸附到最近的网格点，gridSpacing单位为mm
    Point2D SnapToGrid(
        const Point2D &modelPoint,
        double gridSpacing // 网格间距
    ) const;

private:
    // 画布尺寸
    double canvasWidth_;
    double canvasHeight_;

    // 视图状态
    double scale_;   // 缩放比例
    double offsetX_; // 偏移量X(平移画布后)
    double offsetY_; // 偏移量Y(平移画布后)
};