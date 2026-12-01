#include "ViewportTransform.hpp"
#include <algorithm>
#include <cmath>

// 初始化
ViewportTransform::ViewportTransform(): 
    canvasWidth_(0.0),
    canvasHeight_(0.0), // 先创建Canvas，初始画布尺寸还没有设置，待后续SetCanvasSize()
    scale_(20.0),
    offsetX_(0.0),
    offsetY_(0.0)
{}

// 设置画布尺寸，单位px
void ViewportTransform::SetCanvasSize(double width, double height)
{
    if (width > 0.0 && height > 0.0)
    {
        canvasWidth_ = width;
        canvasHeight_ = height;
    }
}

// 坐标转换：模型坐标 -> 屏幕坐标
Point2D ViewportTransform::ModelToScreen(const Point2D& modelPoint) const
{
    Point2D result;
    result.x = canvasWidth_ / 2.0 + offsetX_ + modelPoint.x * scale_;
    result.y = canvasHeight_ / 2.0 + offsetY_ - modelPoint.y * scale_;
    return result;
}

// 坐标转换：屏幕坐标 -> 模型坐标
Point2D ViewportTransform::ScreenToModel(const Point2D& screenPoint) const
{
    Point2D result;
    result.x = (screenPoint.x - canvasWidth_ / 2.0 - offsetX_) / scale_;
    result.y = (canvasHeight_ / 2.0 + offsetY_ - screenPoint.y) / scale_;
    return result;
}

// 画布平移(单位为px)
void ViewportTransform::PanBy(double dx, double dy)
{
    offsetX_ += dx;
    offsetY_ += dy;
}

// 设置缩放比例
void ViewportTransform::SetScale(double scale)
{
    if (scale > 0.0)
    {
        scale_ = std::clamp(scale, 2.0, 200.0); // 限定缩放范围(具体数值可讨论，先取2-200之间)
    }
}

// 获取缩放比例
double ViewportTransform::GetScale() const
{
    return scale_;
}

// 以鼠标所在屏幕位置为中心进行缩放
void ViewportTransform::ZoomAt(
    const Point2D &screenPoint, // 鼠标所在原点
    double factor               // 本次缩放倍率
)
{
    if (factor <= 0.0 || canvasWidth_ <= 0.0 || canvasHeight_ <= 0.0) {return;}
    
    // 实现的核心思想：计算并修改状态量scale, offsetX和offsetY
    // 1. 计算鼠标位置的模型坐标
    Point2D modelPoint = ScreenToModel(screenPoint);

    // 2. 计算新的缩放比例(不要忘了原比例)
    double newScale = scale_ * factor;
    newScale = std::clamp(newScale, 2.0, 200.0); // 重新限制范围(同SetScale先暂取2-200)
    scale_ = newScale;

    // 3. 重新计算偏移量，保持鼠标指向的模型点不动
    offsetX_ = screenPoint.x - canvasWidth_ / 2.0 - modelPoint.x * scale_;
    offsetY_ = canvasHeight_ / 2.0 + modelPoint.y * scale_ - screenPoint.y;
}


// 将模型坐标吸附到最近的网格点，gridSpacing单位为mm
Point2D ViewportTransform::SnapToGrid(
    const Point2D &modelPoint,
    double gridSpacing
) const
{
    if (gridSpacing <= 0.0) {return modelPoint;}

    // 本质只负责计算坐标
    Point2D result;
    result.x = std::round(modelPoint.x / gridSpacing) * gridSpacing;
    result.y = std::round(modelPoint.y / gridSpacing) * gridSpacing;
    return result;
}