#pragma once

#include "FootprintItem.hpp"
#include "GeometryTypes.hpp"
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

// 封装编辑接口：只修改封装数据，不处理鼠标事件、画布绘制和文件读写。
// 坐标使用封装局部坐标，长度单位 mm，角度单位为度，Y 轴向上。
// 所有 index 都是 Footprint.items 的下标，不是某类图元的单独编号。
// 编辑操作成功返回 true；参数或数据校验失败返回 false，原封装保持不变。
// error 可选，用于返回失败原因；成功时清空。
class IFootprintEditor
{
public:
    virtual ~IFootprintEditor() = default;

    // 在指定面和中心位置添加默认表面贴装焊盘，自动分配编号，drill 为 0。
    virtual bool AddSmdPad(
        Footprint& footprint, double x, double y,
        Side side = Side::Front,
        std::string* error = nullptr
    ) const = 0;

    // 在指定中心位置添加默认通孔引脚，自动分配编号，drill 为正。
    virtual bool AddThroughHolePin(
        Footprint& footprint, double x, double y,
        std::string* error = nullptr
    ) const = 0;

    // 根据两个端点在指定图层添加线段，使用默认线宽。
    virtual bool AddLine(
        Footprint& footprint, Point2D start, Point2D end,
        Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const = 0;

    // 根据两个对角点添加未旋转的空心矩形，点的先后顺序不限。
    virtual bool AddRect(
        Footprint& footprint, Point2D start, Point2D end,
        Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const = 0;

    // 根据中心、两个半径及角度添加椭圆弧。
    // startAngle 为局部参数角，sweepAngle 为扫角（正值逆时针），
    // rotation 为椭圆整体绕中心的旋转角，不连接圆弧的两个端点。
    virtual bool AddArc(
        Footprint& footprint, Point2D centre,
        double radiusX, double radiusY,
        double startAngle = 0.0, double sweepAngle = 90.0,
        double rotation = 0.0, Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const = 0;

    // 顶点按边界顺序排列，至少三个，不重复保存首点。
    // filled 为 true 时绘制实心多边形，否则只绘制轮廓。
    virtual bool AddPolygon(
        Footprint& footprint, const std::vector<Point2D>& points,
        bool filled = false, Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const = 0;

    // 在指定中心位置添加单行 UTF-8 文本，使用默认字符尺寸及笔画宽度。
    virtual bool AddText(
        Footprint& footprint, Point2D position, const std::string& text,
        Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const = 0;

    // 使用修改后的同类型图元替换指定位置的原图元。
    // 建议先 Clone 原图元，再修改副本；校验失败时保留原图元。
    // item 的所有权在调用时转入服务，无论成功或失败均不返还。
    virtual bool UpdateItem(
        Footprint& footprint, std::size_t index,
        std::unique_ptr<FootprintItem> item,
        std::string* error = nullptr
    ) const = 0;

    // 按局部坐标增量 dx、dy 平移指定图元，不是设置绝对坐标。
    virtual bool MoveItem(
        Footprint& footprint, std::size_t index, double dx, double dy,
        std::string* error = nullptr
    ) const = 0;

    // 删除指定图元；删除后其后面的图元下标会前移。
    virtual bool RemoveItem(
        Footprint& footprint, std::size_t index,
        std::string* error = nullptr
    ) const = 0;

    // 只读获取指定图元，越界或空指针时返回 nullptr，不转移所有权。
    // 返回指针仅供临时读取；编辑后应重新查询，不长期保存。
    virtual const FootprintItem* GetItem(
        const Footprint& footprint, std::size_t index
    ) const = 0;

    // 返回 items 容器大小，配合 GetItem 遍历整个封装。
    virtual std::size_t GetItemCount(const Footprint& footprint) const = 0;
};
