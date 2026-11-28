#pragma once

#include "IFootprintEditor.hpp"
#include "Graphicitem.hpp"

// 编辑接口的具体实现类。
// 服务不持有 Footprint，所有编辑操作均作用于调用方传入的封装。
// 添加时创建默认图元，统一校验后保存；修改时先校验再替换。
class FootprintEditorService : public IFootprintEditor
{
public:
    // 添加 SMD 焊盘或 THT 引脚，两种类型共用 PadItem。
    bool AddSmdPad(
        Footprint& footprint, double x, double y,
        Side side = Side::Front,
        std::string* error = nullptr
    ) const override;

    bool AddThroughHolePin(
        Footprint& footprint, double x, double y,
        std::string* error = nullptr
    ) const override;

    // 在指定图层添加普通图元，具体参数约定见 IFootprintEditor。
    bool AddLine(
        Footprint& footprint, Point2D start, Point2D end,
        Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const override;

    bool AddRect(
        Footprint& footprint, Point2D start, Point2D end,
        Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const override;

    bool AddArc(
        Footprint& footprint, Point2D centre,
        double radiusX, double radiusY,
        double startAngle = 0.0, double sweepAngle = 90.0,
        double rotation = 0.0, Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const override;

    bool AddPolygon(
        Footprint& footprint, const std::vector<Point2D>& points,
        bool filled = false, Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const override;

    bool AddText(
        Footprint& footprint, Point2D position, const std::string& text,
        Layer layer = Layer::F_Silkscreen,
        std::string* error = nullptr
    ) const override;

    // 统一修改、平移、删除及只读遍历接口。
    bool UpdateItem(
        Footprint& footprint, std::size_t index,
        std::unique_ptr<FootprintItem> item,
        std::string* error = nullptr
    ) const override;

    bool MoveItem(
        Footprint& footprint, std::size_t index, double dx, double dy,
        std::string* error = nullptr
    ) const override;

    bool RemoveItem(
        Footprint& footprint, std::size_t index,
        std::string* error = nullptr
    ) const override;

    const FootprintItem* GetItem(
        const Footprint& footprint, std::size_t index
    ) const override;

    std::size_t GetItemCount(const Footprint& footprint) const override;

private:
    // 遍历 SMD/THT 焊盘编号，暂按最小未使用的正整数字符串分配。
    std::string GeneratePadNumber(const Footprint& footprint) const;

    // 检查编号是否已被其他焊盘使用，修改时通过 ignoreIndex 排除原图元。
    // 默认不排除任何图元；第一版按普通封装的编号唯一规则处理。
    bool HasPadNumber(
        const Footprint& footprint, const std::string& number,
        std::size_t ignoreIndex = static_cast<std::size_t>(-1)
    ) const;

    // 统一检查新图元是否合法及焊盘编号是否冲突，再转移所有权。
    bool AddItem(
        Footprint& footprint, std::unique_ptr<FootprintItem> item,
        std::string* error = nullptr
    ) const;
};
