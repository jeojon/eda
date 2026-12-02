#include "FootprintCanvas.hpp"
#include "HitTester.hpp"

#include <wx/dcbuffer.h>
#include <wx/graphics.h>

#include <cmath>
#include <algorithm>

FootprintCanvas::FootprintCanvas(wxWindow* parent)
    : wxPanel(parent, wxID_ANY) {
    // 设置 PAINT 背景
    SetBackgroundStyle(wxBG_STYLE_PAINT);

    // 初始化画布尺寸
    wxSize size  = GetClientSize();

    // 更新视图
    viewport_.SetCanvasSize(
        size.GetWidth(),
        size.GetHeight()
    );

    // 绑定绘图事件
    Bind(wxEVT_PAINT, &FootprintCanvas::OnPaint, this);

    // 绑定窗口尺寸调整事件
    Bind(wxEVT_SIZE, &FootprintCanvas::OnSize, this);

    // ================= 绑定鼠标事件 =================
    // 滚动鼠标
    Bind(wxEVT_MOUSEWHEEL, &FootprintCanvas::OnMouseWheel, this);
    // 移动鼠标
    Bind(wxEVT_MOTION, &FootprintCanvas::OnMouseMove, this);
    // 按下鼠标左键
    Bind(wxEVT_LEFT_DOWN, &FootprintCanvas::OnLeftDown, this);
    // 松开鼠标左键
    Bind(wxEVT_LEFT_UP, &FootprintCanvas::OnLeftUp, this);
    // 按下鼠标右键
    Bind(wxEVT_RIGHT_DOWN, &FootprintCanvas::OnRightDown, this);
    // 松开鼠标右键
    Bind(wxEVT_RIGHT_UP, &FootprintCanvas::OnRightUp, this);

    Bind(wxEVT_KEY_DOWN, &FootprintCanvas::OnKeyDown, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, &FootprintCanvas::OnMouseCaptureLost, this);
    Bind(wxEVT_LEAVE_WINDOW, &FootprintCanvas::OnMouseLeave, this);
};

// 设置当前正在编辑的封装
void FootprintCanvas::SetFootprint(Footprint* footprint)
{
    footprint_ = footprint != nullptr ? footprint : &localFootprint_;
    selectedIndex_ = NoSelection;
    hoveredIndex_ = NoSelection;
    pendingPoints_.clear();
    isDraggingItem_ = false;

    if (HasCapture()) ReleaseMouse();
    Refresh(false);
}

// 绘图入口
void FootprintCanvas::OnPaint(wxPaintEvent &event) {
    (void)event; // 先占位避免警告
    // 创建基础绘图接口
    wxAutoBufferedPaintDC dc(this); // 双缓冲
    dc.SetBackground(wxBrush(wxColor(30, 30, 30)));  // 设置背景色
    dc.Clear();                                      // 用背景色覆盖画布

    // 创建高级绘图接口
    wxGraphicsContext *gc = wxGraphicsContext::Create(dc);  // gc通过dc创建
    if (gc == nullptr) return;

    // 绘制网格
    DrawGrid(*gc);
    // 绘制坐标轴
    DrawAxes(*gc);
    // 绘制当前封装
    if (footprint_ != nullptr)
    {
        renderer_.DrawFootprint(
            *gc,
            *footprint_,
            viewport_,
            visibleLayers_,
            GetSelectedItem() != nullptr ? GetSelectedItem() 
            : (hoveredIndex_ < footprint_->items.size() ? footprint_->items[hoveredIndex_].get() : nullptr)
        );
    }
    // 释放Create()动态创建的指针
    DrawToolPreview(*gc);
    delete gc;
}

// 画布尺寸调整
void FootprintCanvas::OnSize(wxSizeEvent &event) {
    // 获取尺寸
    wxSize size = GetClientSize();

    // 更新ViewportTransform的尺寸
    viewport_.SetCanvasSize(
        size.GetWidth(),
        size.GetHeight()
    );

    // 重新绘制画布
    Refresh();

    // 允许继续处理其他尺寸事件，避免影响窗口布局等行为
    event.Skip();
}

// 网格绘制
void FootprintCanvas::DrawGrid(wxGraphicsContext &gc) {
    // 获取画布尺寸
    const wxSize size = GetClientSize();
    const double width = size.GetWidth();
    const double height = size.GetHeight();

    if (width <= 0 || height <= 0) return;

    // 计算当前屏幕可见范围的坐标
    const Point2D topLeft = viewport_.ScreenToModel({0.0, 0.0});
    const Point2D bottomRight = viewport_.ScreenToModel({width, height});

    double spacing = gridSpacing_;
    const double scale = viewport_.GetScale();
    // 根据缩放比例调整实际绘制网格间距，相邻网格线在屏幕上至少相隔12px(成比例增大原间距)
    while (spacing * scale < 12.0) {
        spacing *= 2.0;
    }

    // 设置网格线属性
    gc.SetPen(wxPen(wxColor(55, 55, 55), 1));

    // 绘制竖直网格线
    const double startX = std::ceil(topLeft.x / spacing) * spacing;    // 计算第一条竖直网格线的横坐标
    for (double x = startX; x <= bottomRight.x; x += spacing) {
        const Point2D screen = viewport_.ModelToScreen({x, 0.0});
        gc.StrokeLine(
            screen.x, 0.0,
            screen.x, height
        );
    }

    // 绘制水平网格线
    const double startY = std::ceil(bottomRight.y / spacing) * spacing;    // 计算第一条水平网格线的纵坐标
    for (double y = startY; y <= topLeft.y; y += spacing) {
        const Point2D screen = viewport_.ModelToScreen({0.0, y});
        gc.StrokeLine(
            0.0, screen.y,
            width, screen.y
        );
    }
}

// 坐标轴绘制
void FootprintCanvas::DrawAxes(wxGraphicsContext &gc) {
    // 获取画布尺寸
    const wxSize size = GetClientSize();
    const double width = size.GetWidth();
    const double height = size.GetHeight();

    if (width <= 0 || height <= 0) return;

    // 计算原点对应屏幕位置
    const Point2D origin = viewport_.ModelToScreen({0.0, 0.0});

    // 绘制 x 轴(红色)
    gc.SetPen(wxPen(wxColor(200, 70, 70), 2));
    gc.StrokeLine(
        0.0, origin.y,
        width, origin.y
    );

    // 绘制 y 轴(绿色)
    gc.SetPen(wxPen(wxColor(70, 180, 100), 2));
    gc.StrokeLine(
        origin.x, 0.0,
        origin.x, height
    );
}

// 鼠标滚轮缩放
void FootprintCanvas::OnMouseWheel(wxMouseEvent& event) {
    // 1. 获取滚轮转动方向和幅度
    // 获取转动角度
    const int rotation = event.GetWheelRotation();
    const int delta = event.GetWheelDelta();
    if (delta == 0) return;

    // 根据角度计算转动幅度
    const double steps = static_cast<double>(rotation) / delta;

    // 2. 通过幅度计算缩放倍率 factor
    const double factor = std::pow(1.1, steps);  // 规定：每个刻度放大或缩小10%

    // 3. 获取鼠标在 Canvas 中的屏幕坐标
    const Point2D mousePosition{
        static_cast<double>(event.GetX()),
        static_cast<double>(event.GetY())
    };

    // 4. 调用 viewport_.ZoomAt()，然后请求重绘
    viewport_.ZoomAt(mousePosition, factor);
    Refresh(false);
}

// 鼠标移动: 会涉及画布平移、图元拖动、悬停高亮、绘图预览
void FootprintCanvas::OnMouseMove(wxMouseEvent &event) {
    // 1. 右键平移
    if (HasCapture() && event.RightIsDown()) {
        const wxPoint currentPosition = event.GetPosition();

        // 计算相对最初按下位置的移动距离
        const int totalDx = currentPosition.x - rightDownPosition_.x;
        const int totalDy = currentPosition.y - rightDownPosition_.y;

        // 阈值判断：如果超过4px就当做右键拖动处理，否则为点击
        if (!hasRightDragged_) {
            if (totalDx * totalDx + totalDy * totalDy < 16) return;
            hasRightDragged_ = true;
            isPanning_ = true;
        }

        // 计算相对上一次鼠标位置的移动举例
        const double dx = currentPosition.x - lastMousePosition_.x;
        const double dy = currentPosition.y - lastMousePosition_.y;

        // 平移画布
        viewport_.PanBy(dx, dy);
        // 操作结束，更新上一次鼠标位置
        lastMousePosition_ = currentPosition;

        Refresh(false);
        return;
    }
    // 2. 左键拖动图元
    if (isDraggingItem_ && event.LeftIsDown() &&
        selectedIndex_ < footprint_->items.size()) {
        const Point2D model = EventToModel(event, true);
        const double dx = model.x - lastDragModel_.x;
        const double dy = model.y - lastDragModel_.y;

        if (dx != 0.0 || dy != 0.0) {
            std::string error;

            if (editorService_.MoveItem(
                    *footprint_, selectedIndex_, dx, dy, &error)) {
                lastDragModel_ = model;
                Refresh(false);
            } else {
                ReportEditError(error);
                isDraggingItem_ = false;
                if (HasCapture()) ReleaseMouse();
            }
        }
        return;
    }

    // 更新鼠标位置
    cursorModel_ = EventToModel(event, true);
    cursorValid_ = true;

    if (currentTool_ == CanvasTool::Select) {
        UpdateHoverAt({
            static_cast<double>(event.GetX()),
            static_cast<double>(event.GetY())
        });
    } else {
        Refresh(false);
    }
}

// ================= 右键操作 =================
// 按下右键
void FootprintCanvas::OnRightDown(wxMouseEvent &event) {
    // 记录按下位置
    rightDownPosition_ = event.GetPosition();
    lastMousePosition_ = rightDownPosition_;

    // 初始化拖动状态
    isPanning_ = false;
    hasRightDragged_ = false;

    // 捕获鼠标，保证即使鼠标移出了Canvas也能接收事件
    if (!HasCapture()) CaptureMouse();
}

// 松开右键
void FootprintCanvas::OnRightUp(wxMouseEvent &event) {
    (void)event; // 先占位避免警告，目前用不到，以后增加右键菜单可能用
    // 结束平移状态
    isPanning_ = false;

    // 释放鼠标捕获
    if (HasCapture()) ReleaseMouse();

    // 没有发生拖动则表明为右键单击
    if (!hasRightDragged_) {
        // TODO: 右键弹出菜单(尚未确认弹出菜单列表，故留空)
    }

    hasRightDragged_ = false;
}

// ================= 左键操作 =================
// 按下左键
void FootprintCanvas::OnLeftDown(wxMouseEvent &event) {
    // 涉及左键时要及时更改键盘焦点
    SetFocus();

    if (footprint_ == nullptr) return;    // 如果当前没有封装，直接结束
    
    // 绘图工具单独处理
    if (currentTool_ != CanvasTool::Select) {
        HandleToolClick(EventToModel(event, true));
        Refresh(false);
        return;
    }

    // 记录鼠标点击位置
    const wxPoint clickPosition = event.GetPosition();

    // 屏幕坐标 -> 模型坐标
    const Point2D modelPosition = viewport_.ScreenToModel({
        // 注意类型转换
        static_cast<double>(clickPosition.x), 
        static_cast<double>(clickPosition.y)
    });

    // 将 wxPoint 转换为 Point2D
    const Point2D screenPosition{
        static_cast<double>(clickPosition.x),
        static_cast<double>(clickPosition.y)
    };

    FootprintItem* hit = HitTester::FindItemAt(
        *footprint_,
        viewport_,
        screenPosition,
        visibleLayers_,
        6.0
    );

    // 把命中的图元转为下标
    selectedIndex_ = NoSelection;

    for (std::size_t i = 0; i < footprint_->items.size(); ++i) {
        if (hit != nullptr && footprint_->items[i].get() == hit) {
            selectedIndex_ = i;
            break;
        }
    }

    hoveredIndex_ = selectedIndex_;
    isDraggingItem_ = selectedIndex_ != NoSelection;

    if (isDraggingItem_) {
        lastDragModel_ = viewport_.SnapToGrid(
            modelPosition, gridSpacing_
        );

        if (!HasCapture()) CaptureMouse();
    }

    Refresh(false);
}

// 松开左键
void FootprintCanvas::OnLeftUp(wxMouseEvent &event) {
    (void)event;
    isDraggingItem_ = false;
    if (HasCapture()) ReleaseMouse();
}

// 获取当前选中的图元
FootprintItem* FootprintCanvas::GetSelectedItem() const {
    if (footprint_ == nullptr || selectedIndex_ >= footprint_->items.size()) {
            return nullptr;
        }

        return footprint_->items[selectedIndex_].get();
}

// 取消当前选中状态
void FootprintCanvas::ClearSelection() {
    selectedIndex_ = NoSelection;
    hoveredIndex_ = NoSelection;
    isDraggingItem_ = false;
    
    if (HasCapture()) ReleaseMouse();
    Refresh(false);
}