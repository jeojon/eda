#include "HitTester.hpp"
#include "Graphicitem.hpp"
#include <algorithm>

namespace {
    // 判定图层的可见性
    bool IsLayerVisible (
        Layer layer,
        const vector<Layer> &visibleLayers
    ) {
        for (const Layer& visibleLayer : visibleLayers) {
            if (visibleLayer == layer) {
                return true;
            }
            return false;
        }
    }

    // 判定图元可见性
    bool IsItemVisible(const FootprintItem& item, const std::vector<Layer>& visibleLayers) {
        // 焊盘单独判断
        if (item.GetType() == ItemType::Pad) {
            const auto *pad = dynamic_cast<const PadItem*>(&item);

            if (pad == nullptr) return false;

            // 通孔焊盘：正反两面
            if (pad->kind == PadKind::ThroughHole) {
                return IsLayerVisible(Layer::F_Cu, visibleLayers) || IsLayerVisible(Layer::B_Cu, visibleLayers);
            }

            // SMD焊盘：单面
            const Layer padLayer = (pad->side == Side::Front) ? Layer::F_Cu : Layer::B_Cu;

            return IsLayerVisible(padLayer, visibleLayers);
        }

        // 其他图元
        const auto* graphic = dynamic_cast<const GraphicItem*>(&item);

        if (graphic == nullptr) return false;

        return IsLayerVisible(graphic->layer, visibleLayers);
    }
}

FootprintItem* HitTester::FindItemAt(
    Footprint &footprint,
    const ViewportTransform &viewport,
    const Point2D &screenPoint,
    const std::vector<Layer> &visibleLayers,
    double tolerancePixels
) {
    (void)visibleLayers;

    // 1. 检查缩放比例
    const double scale = viewport.GetScale();
    if (scale <= 0.0) return nullptr;

    // 2. 屏幕坐标(px)转换为模型坐标(mm)
    const Point2D modelPoint = viewport.ScreenToModel(screenPoint);

    // 3. 点击容差转换到模型尺度
    const double toleranceMm = (tolerancePixels > 0.0? tolerancePixels : 0.0) / scale;

    // 4. 遍历图元
    for (auto it = footprint.items.rbegin(); it != footprint.items.rend(); ++it) {
        FootprintItem *item = it -> get();
        if (item == nullptr) continue;
        if (!IsItemVisible(*item, visibleLayers)) continue;  // 避免隐藏图层图元被选中

        if (item->HitTest(modelPoint.x, modelPoint.y, toleranceMm)) {
            return item;
        }
    }
    return nullptr;    // 未命中任何图元
}