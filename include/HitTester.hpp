#pragma once

#include "FootprintItem.hpp"
#include "ViewportTransform.hpp"

#include <vector>

class HitTester
{
public:
    // 根据鼠标屏幕坐标查找被点击图元
    static FootprintItem* FindItemAt(
        Footprint &footprint,
        const ViewportTransform &viewport,
        const Point2D &screenPoint,
        const std::vector<Layer> &visibleLayers,
        double tolerancePixels = 6.0    // 容差6px, 避免特别难选中
    );
};