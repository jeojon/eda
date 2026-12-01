#include "FootprintRenderer.hpp"
#include "Graphicitem.hpp"

#include <wx/graphics.h>
#include <wx/pen.h>
#include <wx/brush.h>
#include <wx/font.h>

#include <cmath>
#include <algorithm>
#include <string>

namespace
{
    constexpr double PI = 3.14159265358979323846;

    // 将模型线宽转换为屏幕线宽，至少保留 1px
    int ToScreenLineWidth(double modelWidth, double scale)
    {
        return std::max(
            1,
            static_cast<int>(std::round(modelWidth * scale))
        );
    }
}

// 绘制整个封装
void FootprintRenderer::DrawFootprint(
    wxGraphicsContext &gc,
    const Footprint &footprint,
    const ViewportTransform &viewport,
    const std::vector<Layer>& visibleLayers,
    const FootprintItem* selectedItem
) {
    // 遍历封装中的所有图元
    for (const auto& item : footprint.items) {
        if (item == nullptr) continue;

        // 1. 判断当前图元所在图层是否可见
        bool visible = false;

        if (item->GetType() == ItemType::Pad)
        {
            const auto* pad = dynamic_cast<const PadItem*>(item.get());

            if (!pad) continue;

            // 通孔焊盘同时属于正反面铜层
            if (pad->kind == PadKind::ThroughHole)
            {
                visible = IsLayerVisible(Layer::F_Cu, visibleLayers) || IsLayerVisible(Layer::B_Cu, visibleLayers);
            } else {
                // SMD 焊盘根据正反面判断
                const Layer padLayer = (pad->side == Side::Front) ? Layer::F_Cu : Layer::B_Cu;
                visible = IsLayerVisible(padLayer, visibleLayers);
            }
        } else {
            // 普通图元通过 GraphicItem 的 layer 属性判断
            const auto* graphic = dynamic_cast<const GraphicItem*>(item.get());

            if (!graphic) continue;

            visible = IsLayerVisible(
                graphic->layer,
                visibleLayers
            );
        }

        // 不可见图层不进行绘制
        if (!visible) continue;

        // 2. 根据图元类型调用对应绘制函数
        const bool selected = (item.get() == selectedItem);
        switch (item ->GetType()) {
            case ItemType::Pad: {
                const auto* pad = dynamic_cast<const PadItem*>(item.get());
                if (pad) DrawPad(gc, *pad, viewport, selected);
                break;
            }

            case ItemType::Line:
            {
                const auto* line = dynamic_cast<const LineItem*>(item.get());
                if (line)
                    DrawLine(gc, *line, viewport, selected);
                break;
            }

            case ItemType::Rect:
            {
                const auto* rect = dynamic_cast<const RectItem*>(item.get());
                if (rect)
                    DrawRect(gc, *rect, viewport, selected);
                break;
            }

            case ItemType::Arc:
            {
                const auto* arc = dynamic_cast<const ArcItem*>(item.get());
                if (arc)
                    DrawArc(gc, *arc, viewport, selected);
                break;
            }

            case ItemType::Polygon:
            {
                const auto* polygon = dynamic_cast<const PolygonItem*>(item.get());
                if (polygon)
                    DrawPolygon(gc, *polygon, viewport, selected);
                break;
            }

            case ItemType::Text:
            {
                const auto* text = dynamic_cast<const TextItem*>(item.get());
                if (text)
                    DrawText(gc, *text, viewport, selected);
                break;
            }

            default:
                break;
        }
    }
}

// ================== 6 种图元的绘制函数 ==================
// 1) 绘制焊盘
void FootprintRenderer::DrawPad(
    wxGraphicsContext &gc,
    const PadItem &pad,
    const ViewportTransform &viewport,
    bool selected
)
{
    // 1. 检查焊盘尺寸是否合法
    if (pad.width <= 0.0 || pad.height <= 0.0) return;

    // 2. 获取焊盘中心的屏幕坐标
    const Point2D center = viewport.ModelToScreen({
        pad.x,
        pad.y
    });

    // 3. 模型尺寸 -> 屏幕尺寸
    const double scale = viewport.GetScale();

    const double width = pad.width * scale;
    const double height = pad.height * scale;

    // 4. 设置焊盘颜色
    wxColor padColor = selected ? wxColor(40, 220, 210) : wxColor(210, 160, 80);
    wxColor outlineColor = selected ? wxColor(180, 255, 245) : wxColor(245, 195, 110);

    gc.SetPen(wxPen(outlineColor, 1));
    gc.SetBrush(wxBrush(padColor));

    // 5. 保存当前绘图状态
    gc.PushState();

    // 6. 将绘图原点移动到焊盘中心
    gc.Translate(center.x, center.y);

    // 7. 将角度从角度转换为弧度
    const double angle = pad.rotation * PI / 180.0;
    gc.Rotate(-angle); // 注意方向

    // 8. 根据焊盘形状绘制
    switch (pad.shape) {
        // 矩形
        case PadShape::Rect:
        {
            gc.DrawRectangle(
                -width / 2.0,
                -height / 2.0,
                width,
                height
            );
            break;
        }

        // 圆角矩形
        case PadShape::RoundedRect:
        {
            const double radius =
                std::min(width, height) / 4.0;

            gc.DrawRoundedRectangle(
                -width / 2.0,
                -height / 2.0,
                width,
                height,
                radius
            );
            break;
        }

        // 圆形
        case PadShape::Circle:
        {
            const double diameter = std::min(width, height);

            gc.DrawEllipse(
                -diameter / 2.0,
                -diameter / 2.0,
                diameter,
                diameter
            );
            break;
        }

        default:
            break;
        }

    // 9. 如果是通孔焊盘，绘制中心钻孔
    if (pad.kind == PadKind::ThroughHole && pad.drill > 0.0)
    {
        // 钻孔直径：模型尺寸 -> 屏幕尺寸
        const double drillDiameter = pad.drill * scale;

        // 设置钻孔颜色（暂时使用画布背景色）
        const wxColour drillColor(30, 30, 30);

        gc.SetPen(wxPen(drillColor, 1));
        gc.SetBrush(wxBrush(drillColor));

        // 在焊盘中心绘制圆形钻孔
        gc.DrawEllipse(
            -drillDiameter / 2.0,
            -drillDiameter / 2.0,
            drillDiameter,
            drillDiameter
        );
    }    

    // 10. 恢复之前的绘图状态
    gc.PopState();
}


// 2) 绘制直线
void FootprintRenderer::DrawLine(
    wxGraphicsContext &gc,
    const LineItem &line,
    const ViewportTransform &viewport,
    bool selected
) {
    // 1. 模型坐标转换为屏幕坐标
    const Point2D screenStart = viewport.ModelToScreen(line.start);

    const Point2D screenEnd = viewport.ModelToScreen(line.end);

    // 2. 将模型线宽转换为屏幕线宽
    const int screenWidth = ToScreenLineWidth(line.lineWidth, viewport.GetScale());

    // 3. 设置线条颜色和宽度
    wxColor color = selected ? wxColor(40, 220, 210) : wxColor(220, 220, 220);
    gc.SetPen(wxPen(color, screenWidth));

    // 不需要填充
    gc.SetBrush(wxBrush(
        wxColor(0, 0, 0),
        wxBRUSHSTYLE_TRANSPARENT
    ));

    // 4. 绘制直线
    gc.StrokeLine(
        screenStart.x, screenStart.y,
        screenEnd.x, screenEnd.y
    );
}

// 3) 绘制矩形
void FootprintRenderer::DrawRect(
    wxGraphicsContext &gc,
    const RectItem &rect,
    const ViewportTransform &viewport,
    bool selected
) {
    // 1. 检查矩形尺寸
    if (rect.width <= 0.0 || rect.height <= 0.0) return;

    // 2. 获取矩形中心的屏幕坐标
    const Point2D center = viewport.ModelToScreen(rect.centre);

    // 3. 模型尺寸 -> 屏幕尺寸
    const double scale = viewport.GetScale();

    const double width = rect.width * scale;
    const double height = rect.height * scale;
    const int lineWidth = ToScreenLineWidth(rect.lineWidth, viewport.GetScale());

    // 4. 设置画笔和透明画刷
    wxColor color = selected ? wxColor(40, 220, 210) : wxColor(220, 220, 220);
    gc.SetPen(wxPen(color, lineWidth));

    gc.SetBrush(wxBrush(
        wxColor(0, 0, 0),
        wxBRUSHSTYLE_TRANSPARENT
    ));

    // 5. 保存绘图状态
    gc.PushState();

    // 6. 将绘图原点移动到矩形中心
    gc.Translate(center.x, center.y);

    // 7. 旋转矩形（模型角度为逆时针）
    const double angle = rect.rotation * PI / 180.0;
    gc.Rotate(-angle);

    // 8. 绘制以中心为原点的空心矩形
    gc.DrawRectangle(
        -width / 2.0,
        -height / 2.0,
        width,
        height
    );

    // 9. 恢复绘图状态
    gc.PopState();
}

// 4) 绘制圆弧
void FootprintRenderer::DrawArc(
    wxGraphicsContext &gc,
    const ArcItem &arc,
    const ViewportTransform &viewport,
    bool selected
) {
    // 1. 检查椭圆弧参数是否合法
    if (arc.radiusX <= 0.0 || arc.radiusY <= 0.0 || arc.lineWidth <= 0.0 || arc.sweepAngle == 0.0) return;

    // 2. 角度 -> 弧度
    const double startAngle = arc.startAngle * PI / 180.0;
    const double sweepAngle = arc.sweepAngle * PI / 180.0;
    const double rotation = arc.rotation * PI / 180.0;

    // 3. 计算椭圆旋转角度的三角函数值
    const double cosRotation = std::cos(rotation);
    const double sinRotation = std::sin(rotation);

    // 4. 计算离散线段数量
    const int segments = std::clamp(static_cast<int>(std::ceil(std::abs(arc.sweepAngle) / 5.0)), 1, 720);    // 每段最多约 5 度，最多 720 段
    // 5. 创建路径
    wxGraphicsPath path = gc.CreatePath();

    // 6. 逐点计算椭圆弧
    for (int i = 0; i <= segments; ++i)
    {
        const double t = startAngle + sweepAngle * i / segments;    // 当前参数角度
        // 椭圆局部坐标
        const double localX = arc.radiusX * std::cos(t);
        const double localY = arc.radiusY * std::sin(t);

        // 根据 rotation 旋转椭圆
        const double rotatedX = localX * cosRotation - localY * sinRotation;
        const double rotatedY = localX * sinRotation + localY * cosRotation;

        // 得到模型坐标
        const Point2D modelPoint{
            arc.centre.x + rotatedX,
            arc.centre.y + rotatedY
        };

        // 模型坐标 -> 屏幕坐标
        const Point2D screenPoint = viewport.ModelToScreen(modelPoint);

        // 第一个点为起点，其余点依次连接
        if (i == 0)
        {
            path.MoveToPoint(
                screenPoint.x,
                screenPoint.y
            );
        }
        else
        {
            path.AddLineToPoint(
                screenPoint.x,
                screenPoint.y
            );
        }
    }

    // 7. 设置线条外观
    const int screenWidth = ToScreenLineWidth(arc.lineWidth, viewport.GetScale());
    wxColor color = selected ? wxColor(40, 220, 210) : wxColor(220, 220, 220);
    gc.SetPen(wxPen(color, screenWidth));

    // 8. 绘制路径
    gc.StrokePath(path);
}

// 5) 绘制多边形
void FootprintRenderer::DrawPolygon(
    wxGraphicsContext &gc,
    const PolygonItem &polygon,
    const ViewportTransform &viewport,
    bool selected
) {
    // 1. 前提：>= 3个顶点
    if (polygon.points.size() < 3) return;

    // 2. 创建路径
    wxGraphicsPath path = gc.CreatePath();

    // 3. 指定路径起点并转换为屏幕坐标
    Point2D firstPoint = viewport.ModelToScreen(polygon.points[0]);
    path.MoveToPoint(firstPoint.x, firstPoint.y);

    // 4. 依次连接剩余顶点
    for (size_t i = 1; i < polygon.points.size(); ++i)
    {
        const Point2D screenPoint =
            viewport.ModelToScreen(polygon.points[i]);

        path.AddLineToPoint(
            screenPoint.x,
            screenPoint.y
        );
    }

    // 5. 闭合路径
    path.CloseSubpath();

    // 6. 设置边框颜色和宽度
    const int screenWidth = ToScreenLineWidth(polygon.lineWidth, viewport.GetScale());
    wxColor color = selected ? wxColor(40, 220, 210) : wxColor(220, 220, 220);
    gc.SetPen(wxPen(color, screenWidth));

    // 7. 根据 filled 决定是否填充
    if (polygon.filled)
    {
        wxColor fillColor = selected ? wxColor(40, 150, 145) : wxColor(210, 160, 80);
        gc.SetBrush(wxBrush(fillColor));

        // 先填充再绘制边框
        gc.FillPath(path);
        gc.StrokePath(path);
    }
    else
    {
        // 不填充，只绘制轮廓
        gc.SetBrush(wxBrush(
            wxColor(0, 0, 0),
            wxBRUSHSTYLE_TRANSPARENT
        ));

        gc.StrokePath(path);
    }
}

// 6) 绘制文字
void FootprintRenderer::DrawText(
    wxGraphicsContext &gc,
    const TextItem &text,
    const ViewportTransform &viewport,
    bool selected
) {
    // 1. 检查传入参数
    if (text.text.empty() || text.height <= 0.0 || text.width <= 0.0) return;

    // 2. 获取文字中心的屏幕坐标
    const Point2D center = viewport.ModelToScreen(text.position);

    // 3. 文字高度转换为屏幕尺寸
    const double scale = viewport.GetScale();
    const double fontHeight = text.height * scale;

    // 4. 将 UTF-8 转换为对应 wxString
    const wxString content = wxString::FromUTF8(text.text.c_str());

    // 5. 创建字体
    wxColor color = selected ? wxColor(40, 220, 210) : wxColor(220, 220, 220);
    const wxGraphicsFont font = gc.CreateFont(fontHeight, "Arial", wxFONTFLAG_DEFAULT, color);

    // 6. 设置字体
    gc.SetFont(font);

    // 7. 获取文字实际显示尺寸
    double textWidth = 0.0;
    double textHeight = 0.0;

    gc.GetTextExtent(
        content,
        &textWidth,
        &textHeight
    );

    // 8. 保存绘图状态
    gc.PushState();

    // 9. 将绘图原点移动到文字中心
    gc.Translate(center.x, center.y);

    // 10. 旋转文字
    const double angle = text.rotation * PI / 180.0;
    gc.Rotate(-angle);

    // 11. 以文字中心为基准绘制
    gc.DrawText(content, -textWidth / 2.0, -textHeight / 2.0);

    // 12. 恢复绘图状态
    gc.PopState();
}

// 辅助函数：判断图层是否可见
bool FootprintRenderer::IsLayerVisible(
    Layer layer,
    const std::vector<Layer>& visibleLayers
) const {
    for (const Layer& visibleLayer : visibleLayers) {
        if (layer == visibleLayer) return true;            
    }

    return false;
}