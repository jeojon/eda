#pragma once

#include "FootprintItem.hpp"
#include "ViewportTransform.hpp"

class wxGraphicsContext;

// PadItem已经在FootprintItem.hpp里有完整定义，所以不用再次声明
class LineItem;
class RectItem;
class ArcItem;
class PolygonItem;
class TextItem;

class FootprintRenderer {
public:
    // 绘制整个封装
    void DrawFootprint(
        wxGraphicsContext &gc,
        const Footprint &footprint,
        const ViewportTransform &viewport, 
        const std::vector<Layer>& visibleLayers,
        const FootprintItem* selectedItem = nullptr
    );

private:
    // ================= 6种图元的绘制函数 =================
    // 1. 焊盘绘制
    void DrawPad(
        wxGraphicsContext &gc,
        const PadItem &pad,
        const ViewportTransform &viewport,
        bool selected
    );

    // 2. 直线绘制
    void DrawLine(
        wxGraphicsContext &gc,
        const LineItem &pad,
        const ViewportTransform &viewport,
        bool selected
    );

    // 3. 矩形绘制
    void DrawRect(
        wxGraphicsContext &gc,
        const RectItem &pad,
        const ViewportTransform &viewport,
        bool selected
    );
    // 4. 弧形绘制
    void DrawArc(
        wxGraphicsContext &gc,
        const ArcItem &pad,
        const ViewportTransform &viewport,
        bool selected
    );

    // 5. 多边形绘制
    void DrawPolygon(
        wxGraphicsContext &gc,
        const PolygonItem &pad,
        const ViewportTransform &viewport,
        bool selected
    );

    // 6. 文字绘制    
    void DrawText(
        wxGraphicsContext &gc,
        const TextItem &pad,
        const ViewportTransform &viewport,
        bool selected
    );

    // 辅助函数：判断图层是否可见
    bool IsLayerVisible(
        Layer layer,
        const std::vector<Layer>& visibleLayers
    ) const;
};