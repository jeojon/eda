#pragma once

#include <wx/panel.h>
#include <wx/gdicmn.h>

#include "CanvasTool.hpp"
#include "FootprintEditorService.hpp"
#include "FootprintRenderer.hpp"
#include "ViewportTransform.hpp"

#include <cstddef>
#include <vector>
#include <string>

class wxGraphicsContext;
class wxPaintEvent;
class wxMouseEvent;
class wxSizeEvent;
class wxKeyEvent;
class wxMouseCaptureLostEvent;

class FootprintCanvas : public wxPanel
{
public:
    FootprintCanvas(wxWindow *parent);
    // 设置当前正在编辑的封装
    void SetFootprint(Footprint* footprint);
    // 获取当前正在编辑的封装
    Footprint* GetFootprint() const;
    // 获取当前选中的图元(给C提供接口)
    FootprintItem* GetSelectedItem() const;
    
    // 工具栏接口切换工具(与C对接)
    void SetCurrentTool(CanvasTool tool);
    CanvasTool GetCurrentTool() const;

    // 绘图层和焊盘属性
    void SetCurrentLayer(Layer layer);
    void SetPadKind(PadKind kind);
    void SetPadSide(Side side);
    void SetPadShape(PadShape shape);
    void SetPolygonFilled(bool filled);
    void SetGridSpacing(double spacing);
    void SetVisibleLayers(const std::vector<Layer>& layers);

    // 当前选中图元
    std::size_t GetSelectedIndex() const;
    void ClearSelection();
    bool DeleteSelectedItem();
    bool RotateSelectedItem(double degrees = 90.0);

private:
    // 视图管理
    ViewportTransform viewport_;

    // 行为：平移画布判断
    bool isPanning_ = false;

    // 上一次鼠标位置
    wxPoint lastMousePosition_;

    // 当前网格间距，单位mm
    double gridSpacing_ = 0.1;

    // 事件处理
    // 绘图事件
    void OnPaint(wxPaintEvent &event);
    // 窗口尺寸调整事件
    void OnSize(wxSizeEvent &event);
    // 鼠标事件
    void OnMouseWheel(wxMouseEvent &event); // 鼠标滚轮
    void OnMouseMove(wxMouseEvent &event);  // 鼠标移动
    void OnLeftDown(wxMouseEvent &event);   // 按下左键
    void OnLeftUp(wxMouseEvent &event);     // 松开左键
    void OnRightDown(wxMouseEvent &event);  // 按下右键
    void OnRightUp(wxMouseEvent &event);    // 松开右键
    // 右键操作状态(区分拖动和点击)
    wxPoint rightDownPosition_;    // 记录右键最初按下的位置
    bool hasRightDragged_ = false; // 判断右键是否为拖动

    void OnKeyDown(wxKeyEvent &event);
    void OnMouseCaptureLost(wxMouseCaptureLostEvent &event);
    void OnMouseLeave(wxMouseEvent &event);

    // 辅助函数：绘制网格和数轴
    void DrawGrid(wxGraphicsContext &gc);
    void DrawAxes(wxGraphicsContext &gc);

    void DrawToolPreview(wxGraphicsContext &gc);

    Point2D EventToModel(const wxMouseEvent &event, bool snap) const;
    void HandleToolClick(const Point2D &modelPoint);
    void UpdateHoverAt(const Point2D &screenPoint);
    void SelectLastCreatedItem();
    void FinishPolygon();
    void CancelCurrentOperation();
    bool AddTextAt(const Point2D &position);
    void ReportEditError(const std::string &error) const;
    
    Footprint localFootprint_;
    Footprint* footprint_ = &localFootprint_;
    FootprintEditorService editorService_;

    // 当前绘图工具
    CanvasTool currentTool_ = CanvasTool::Select;
    Layer currentLayer_ = Layer::F_Silkscreen;

    PadKind padKind_ = PadKind::Smd;
    Side padSide_ = Side::Front;
    PadShape padShape_ = PadShape::RoundedRect;

    bool polygonFilled_ = false;

    // 尚未完成的绘图点
    std::vector<Point2D> pendingPoints_;
    Point2D cursorModel_{};
    bool cursorValid_ = false;

    // 选择和拖动状态
    static constexpr std::size_t NoSelection = static_cast<std::size_t>(-1);
    std::size_t selectedIndex_ = NoSelection;
    std::size_t hoveredIndex_ = NoSelection;

    bool isDraggingItem_ = false;
    Point2D lastDragModel_{};

    FootprintRenderer renderer_;

    // 当前可见图层，默认全部显示
    std::vector<Layer> visibleLayers_ = {
        Layer::F_Cu,
        Layer::B_Cu,
        Layer::F_Mask,
        Layer::B_Mask,
        Layer::F_Silkscreen,
        Layer::B_Silkscreen,
        Layer::F_Paste,
        Layer::B_Paste
    };
};