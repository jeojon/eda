#pragma once

#include <wx/panel.h>
#include <wx/gdicmn.h>

#include "ViewportTransform.hpp"
#include "FootprintItem.hpp"
#include "FootprintRenderer.hpp"
#include <vector>

class wxGraphicsContext;
class wxPaintEvent;
class wxMouseEvent;
class wxSizeEvent;

class FootprintCanvas : public wxPanel
{
public:
    FootprintCanvas(wxWindow *parent);
    // 设置当前正在编辑的封装
    void SetFootprint(Footprint* footprint);
    // 获取当前选中的图元(给C提供接口)
    FootprintItem* GetSelectedItem() const;
    // 取消当前选中状态
    void ClearSelection();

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

    // 辅助函数：绘制网格和数轴
    void DrawGrid(wxGraphicsContext &gc);
    void DrawAxes(wxGraphicsContext &gc);
    
    Footprint* footprint_ = nullptr;           // 当前正在编辑的封装
    FootprintItem* selectedItem_ = nullptr;    // 当前选中的图元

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