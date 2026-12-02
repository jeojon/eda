#include "FootprintCanvas.hpp"
#include "Graphicitem.hpp"
#include "HitTester.hpp"

#include <wx/graphics.h>
#include <wx/textdlg.h>
#include <wx/log.h>
#include <wx/pen.h>
#include <wx/brush.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>

namespace
{
    constexpr double PI = 3.14159265358979323846;

    double NormalizeDegrees(double degrees)
    {
        double value = std::fmod(degrees, 360.0);
        if (value < 0.0)
            value += 360.0;
        return value;
    }

    double AngleDegrees(const Point2D& from, const Point2D& to)
    {
        return NormalizeDegrees(std::atan2(to.y - from.y, to.x - from.x) * 180.0 / PI);
    }

    double Distance(const Point2D& a, const Point2D& b)
    {
        return std::hypot(a.x - b.x, a.y - b.y);
    }
}


Footprint* FootprintCanvas::GetFootprint() const
{
    return footprint_;
}

void FootprintCanvas::SetCurrentTool(CanvasTool tool)
{
    currentTool_ = tool;
    pendingPoints_.clear();
    if (tool != CanvasTool::Select)
        hoveredIndex_ = NoSelection;
    isDraggingItem_ = false;
    isPanning_ = false;
    hasRightDragged_ = false;
    if (HasCapture())
        ReleaseMouse();
    SetFocus();
    Refresh(false);
}

CanvasTool FootprintCanvas::GetCurrentTool() const
{
    return currentTool_;
}

void FootprintCanvas::SetCurrentLayer(Layer layer)
{
    switch (layer)
    {
    case Layer::F_Cu: case Layer::B_Cu:
    case Layer::F_Mask: case Layer::B_Mask:
    case Layer::F_Silkscreen: case Layer::B_Silkscreen:
    case Layer::F_Paste: case Layer::B_Paste:
        currentLayer_ = layer;
        Refresh(false);
        break;
    }
}

void FootprintCanvas::SetPadKind(PadKind kind)
{
    if (kind == PadKind::Smd || kind == PadKind::ThroughHole)
    {
        padKind_ = kind;
        Refresh(false);
    }
}

void FootprintCanvas::SetPadSide(Side side)
{
    if (side == Side::Front || side == Side::Back)
    {
        padSide_ = side;
        Refresh(false);
    }
}

void FootprintCanvas::SetPadShape(PadShape shape)
{
    if (shape == PadShape::Rect || shape == PadShape::RoundedRect || shape == PadShape::Circle)
    {
        padShape_ = shape;
        Refresh(false);
    }
}

void FootprintCanvas::SetPolygonFilled(bool filled)
{
    polygonFilled_ = filled;
    Refresh(false);
}

void FootprintCanvas::SetGridSpacing(double spacing)
{
    if (std::isfinite(spacing) && spacing > 0.0)
    {
        gridSpacing_ = spacing;
        Refresh(false);
    }
}

void FootprintCanvas::SetVisibleLayers(const std::vector<Layer>& layers)
{
    visibleLayers_ = layers;
    // 图层可见性变化时清除选择和悬停，避免隐藏图元仍保持高亮。
    selectedIndex_ = NoSelection;
    hoveredIndex_ = NoSelection;
    isDraggingItem_ = false;
    isPanning_ = false;
    hasRightDragged_ = false;
    if (HasCapture())
        ReleaseMouse();
    Refresh(false);
}

std::size_t FootprintCanvas::GetSelectedIndex() const
{
    return selectedIndex_;
}

bool FootprintCanvas::DeleteSelectedItem()
{
    if (footprint_ == nullptr || selectedIndex_ >= footprint_->items.size())
        return false;

    std::string error;
    if (!editorService_.RemoveItem(*footprint_, selectedIndex_, &error))
    {
        ReportEditError(error);
        return false;
    }

    selectedIndex_ = NoSelection;
    hoveredIndex_ = NoSelection;
    isDraggingItem_ = false;
    if (HasCapture())
        ReleaseMouse();
    Refresh(false);
    return true;
}

bool FootprintCanvas::RotateSelectedItem(double degrees)
{
    if (footprint_ == nullptr || selectedIndex_ >= footprint_->items.size() ||
        !std::isfinite(degrees))
    {
        return false;
    }

    const FootprintItem* original = footprint_->items[selectedIndex_].get();
    if (original == nullptr)
        return false;

    std::unique_ptr<FootprintItem> copy = original->Clone();
    if (!copy)
        return false;

    switch (copy->GetType())
    {
    case ItemType::Pad:
    {
        auto* item = dynamic_cast<PadItem*>(copy.get());
        if (!item) return false;
        item->rotation = NormalizeDegrees(item->rotation + degrees);
        break;
    }
    case ItemType::Rect:
    {
        auto* item = dynamic_cast<RectItem*>(copy.get());
        if (!item) return false;
        item->rotation = NormalizeDegrees(item->rotation + degrees);
        break;
    }
    case ItemType::Arc:
    {
        auto* item = dynamic_cast<ArcItem*>(copy.get());
        if (!item) return false;
        item->rotation = NormalizeDegrees(item->rotation + degrees);
        break;
    }
    case ItemType::Text:
    {
        auto* item = dynamic_cast<TextItem*>(copy.get());
        if (!item) return false;
        item->rotation = NormalizeDegrees(item->rotation + degrees);
        break;
    }
    case ItemType::Line:
    {
        auto* item = dynamic_cast<LineItem*>(copy.get());
        if (!item) return false;
        const double cx = (item->start.x + item->end.x) / 2.0;
        const double cy = (item->start.y + item->end.y) / 2.0;
        const double radians = degrees * PI / 180.0;
        const double c = std::cos(radians);
        const double s = std::sin(radians);
        auto rotatePoint = [&](Point2D& point)
        {
            const double dx = point.x - cx;
            const double dy = point.y - cy;
            point.x = cx + dx * c - dy * s;
            point.y = cy + dx * s + dy * c;
        };
        rotatePoint(item->start);
        rotatePoint(item->end);
        break;
    }
    case ItemType::Polygon:
    {
        auto* item = dynamic_cast<PolygonItem*>(copy.get());
        if (!item || item->points.empty()) return false;
        Point2D centre{};
        for (const Point2D& point : item->points)
        {
            centre.x += point.x;
            centre.y += point.y;
        }
        centre.x /= static_cast<double>(item->points.size());
        centre.y /= static_cast<double>(item->points.size());
        const double radians = degrees * PI / 180.0;
        const double c = std::cos(radians);
        const double s = std::sin(radians);
        for (Point2D& point : item->points)
        {
            const double dx = point.x - centre.x;
            const double dy = point.y - centre.y;
            point.x = centre.x + dx * c - dy * s;
            point.y = centre.y + dx * s + dy * c;
        }
        break;
    }
    default:
        return false;
    }

    std::string error;
    if (!editorService_.UpdateItem(*footprint_, selectedIndex_, std::move(copy), &error))
    {
        ReportEditError(error);
        return false;
    }

    Refresh(false);
    return true;
}

Point2D FootprintCanvas::EventToModel(const wxMouseEvent& event, bool snap) const
{
    const Point2D screen{
        static_cast<double>(event.GetX()),
        static_cast<double>(event.GetY())
    };
    const Point2D model = viewport_.ScreenToModel(screen);
    return snap ? viewport_.SnapToGrid(model, gridSpacing_) : model;
}

void FootprintCanvas::UpdateHoverAt(const Point2D& screenPoint)
{
    if (footprint_ == nullptr || currentTool_ != CanvasTool::Select || isDraggingItem_)
        return;

    FootprintItem* hit = HitTester::FindItemAt(
        *footprint_, viewport_, screenPoint, visibleLayers_, 6.0
    );

    std::size_t newHoveredIndex = NoSelection;
    if (hit != nullptr)
    {
        for (std::size_t i = 0; i < footprint_->items.size(); ++i)
        {
            if (footprint_->items[i].get() == hit)
            {
                newHoveredIndex = i;
                break;
            }
        }
    }

    if (newHoveredIndex != hoveredIndex_)
    {
        hoveredIndex_ = newHoveredIndex;
        if (selectedIndex_ == NoSelection)
            Refresh(false);
    }
}

void FootprintCanvas::SelectLastCreatedItem()
{
    if (footprint_ != nullptr && !footprint_->items.empty())
        selectedIndex_ = footprint_->items.size() - 1;
    else
        selectedIndex_ = NoSelection;
    Refresh(false);
}

void FootprintCanvas::HandleToolClick(const Point2D& modelPoint)
{
    if (footprint_ == nullptr) return;
    cursorModel_ = modelPoint;
    cursorValid_ = true;
    hoveredIndex_ = NoSelection;
    std::string error;
    bool created = false;

    switch (currentTool_)
    {
    case CanvasTool::Pad:
        if (padKind_ == PadKind::ThroughHole)
        {
            created = editorService_.AddThroughHolePin(*footprint_, modelPoint.x, modelPoint.y, &error);
        }
        else
        {
            created = editorService_.AddSmdPad(*footprint_, modelPoint.x, modelPoint.y, padSide_, &error);
            if (created && padShape_ != PadShape::RoundedRect)
            {
                // A 的 AddSmdPad 使用默认圆角矩形；需要其他形状时通过 Clone + UpdateItem 修改并校验。
                const std::size_t index = footprint_->items.size() - 1;
                auto copy = footprint_->items[index]->Clone();
                auto* pad = dynamic_cast<PadItem*>(copy.get());
                if (pad != nullptr)
                {
                    pad->shape = padShape_;
                    if (padShape_ == PadShape::Circle)
                    {
                        const double diameter = std::min(pad->width, pad->height);
                        pad->width = diameter;
                        pad->height = diameter;
                    }
                    created = editorService_.UpdateItem(*footprint_, index, std::move(copy), &error);
                }
            }
        }
        if (created)
            SelectLastCreatedItem();
        break;

    case CanvasTool::Line:
        if (pendingPoints_.empty())
        {
            pendingPoints_.push_back(modelPoint);
        }
        else
        {
            created = editorService_.AddLine(
                *footprint_, pendingPoints_.front(), modelPoint, currentLayer_, &error
            );
            pendingPoints_.clear();
            if (created)
                SelectLastCreatedItem();
        }
        break;

    case CanvasTool::Rect:
        if (pendingPoints_.empty())
        {
            pendingPoints_.push_back(modelPoint);
        }
        else
        {
            created = editorService_.AddRect(
                *footprint_, pendingPoints_.front(), modelPoint, currentLayer_, &error
            );
            pendingPoints_.clear();
            if (created)
                SelectLastCreatedItem();
        }
        break;

    case CanvasTool::Arc:
        if (pendingPoints_.size() < 2)
        {
            pendingPoints_.push_back(modelPoint);
        }
        else
        {
            const Point2D centre = pendingPoints_[0];
            const Point2D start = pendingPoints_[1];
            const double radius = Distance(centre, start);
            const double startAngle = AngleDegrees(centre, start);
            const double endAngle = AngleDegrees(centre, modelPoint);
            double sweepAngle = NormalizeDegrees(endAngle - startAngle);
            if (sweepAngle < 0.1)
                sweepAngle = 360.0;

            if (radius > 0.0)
            {
                created = editorService_.AddArc(
                    *footprint_, centre, radius, radius,
                    startAngle, sweepAngle, 0.0, currentLayer_, &error
                );
            }
            else
            {
                error = "Arc radius must be greater than zero.";
            }
            pendingPoints_.clear();
            if (created)
                SelectLastCreatedItem();
        }
        break;

    case CanvasTool::Polygon:
        if (!pendingPoints_.empty() &&
            Distance(pendingPoints_.front(), modelPoint) <= gridSpacing_ * 8.0 &&
            pendingPoints_.size() >= 3)
        {
            FinishPolygon();
        }
        else if (pendingPoints_.empty() ||
                 Distance(pendingPoints_.back(), modelPoint) > 1e-9)
        {
            pendingPoints_.push_back(modelPoint);
        }
        break;

    case CanvasTool::Text:
        created = AddTextAt(modelPoint);
        if (created)
            SelectLastCreatedItem();
        break;

    case CanvasTool::Select:
        break;
    }

    if (!created && !error.empty())
        ReportEditError(error);

    Refresh(false);
}

void FootprintCanvas::OnKeyDown(wxKeyEvent& event)
{
    // Ctrl/Alt 快捷键交给 MainFrame 的菜单处理
    if (event.ControlDown() || event.AltDown() || event.MetaDown()) {
        event.Skip();
        return;
    }
    const int key = event.GetKeyCode();

    if (key == WXK_ESCAPE)
    {
        CancelCurrentOperation();
        return;
    }
    if (key == WXK_RETURN || key == WXK_NUMPAD_ENTER)
    {
        if (currentTool_ == CanvasTool::Polygon)
            FinishPolygon();
        else
            event.Skip();
        return;
    }
    if (key == WXK_BACK)
    {
        if (currentTool_ == CanvasTool::Polygon && !pendingPoints_.empty())
        {
            pendingPoints_.pop_back();
            Refresh(false);
        }
        else
        {
            event.Skip();
        }
        return;
    }
    if (key == WXK_DELETE)
    {
        DeleteSelectedItem();
        return;
    }
    if (key == 'R' || key == 'r')
    {
        RotateSelectedItem(90.0);
        return;
    }
    if (key == 'T' || key == 't')
    {
        padKind_ = padKind_ == PadKind::Smd ? PadKind::ThroughHole : PadKind::Smd;
        Refresh(false);
        return;
    }
    if (key == 'S' || key == 's')
    {
        if (padShape_ == PadShape::RoundedRect) padShape_ = PadShape::Rect;
        else if (padShape_ == PadShape::Rect) padShape_ = PadShape::Circle;
        else padShape_ = PadShape::RoundedRect;
        Refresh(false);
        return;
    }
    if (key == 'F' || key == 'f')
    {
        polygonFilled_ = !polygonFilled_;
        Refresh(false);
        return;
    }

    switch (key)
    {
    case '1': SetCurrentTool(CanvasTool::Select); return;
    case '2': SetCurrentTool(CanvasTool::Pad); return;
    case '3': SetCurrentTool(CanvasTool::Line); return;
    case '4': SetCurrentTool(CanvasTool::Rect); return;
    case '5': SetCurrentTool(CanvasTool::Arc); return;
    case '6': SetCurrentTool(CanvasTool::Polygon); return;
    case '7': SetCurrentTool(CanvasTool::Text); return;
    default:
        event.Skip();
        return;
    }
}

void FootprintCanvas::OnMouseCaptureLost(wxMouseCaptureLostEvent& event)
{
    (void)event;
    isPanning_ = false;
    hasRightDragged_ = false;
    isDraggingItem_ = false;
}

void FootprintCanvas::OnMouseLeave(wxMouseEvent& event)
{
    if (currentTool_ == CanvasTool::Select && selectedIndex_ == NoSelection &&
        hoveredIndex_ != NoSelection)
    {
        hoveredIndex_ = NoSelection;
        Refresh(false);
    }
    event.Skip();
}

void FootprintCanvas::DrawToolPreview(wxGraphicsContext& gc)
{
    if (!cursorValid_ || currentTool_ == CanvasTool::Select)
        return;

    gc.PushState();
    const wxColour previewColor(50, 220, 210);
    gc.SetPen(wxPen(previewColor, 1, wxPENSTYLE_SHORT_DASH));
    gc.SetBrush(wxBrush(wxColour(50, 220, 210, 35)));

    const Point2D cursor = viewport_.ModelToScreen(cursorModel_);
    const double scale = viewport_.GetScale();

    switch (currentTool_)
    {
    case CanvasTool::Pad:
        if (padKind_ == PadKind::ThroughHole)
        {
            const double diameter = 1.6 * scale;
            gc.DrawEllipse(cursor.x - diameter / 2.0, cursor.y - diameter / 2.0,
                           diameter, diameter);
            const double drill = 0.8 * scale;
            gc.SetBrush(wxBrush(wxColour(30, 30, 30)));
            gc.DrawEllipse(cursor.x - drill / 2.0, cursor.y - drill / 2.0,
                           drill, drill);
        }
        else
        {
            const double width = scale;
            const double height = scale;
            if (padShape_ == PadShape::Circle)
                gc.DrawEllipse(cursor.x - width / 2.0, cursor.y - height / 2.0, width, height);
            else if (padShape_ == PadShape::Rect)
                gc.DrawRectangle(cursor.x - width / 2.0, cursor.y - height / 2.0, width, height);
            else
                gc.DrawRoundedRectangle(cursor.x - width / 2.0, cursor.y - height / 2.0,
                                        width, height, std::min(width, height) / 4.0);
        }
        break;

    case CanvasTool::Line:
        if (!pendingPoints_.empty())
        {
            const Point2D start = viewport_.ModelToScreen(pendingPoints_.front());
            gc.StrokeLine(start.x, start.y, cursor.x, cursor.y);
        }
        break;

    case CanvasTool::Rect:
        if (!pendingPoints_.empty())
        {
            const Point2D start = viewport_.ModelToScreen(pendingPoints_.front());
            const double left = std::min(start.x, cursor.x);
            const double top = std::min(start.y, cursor.y);
            gc.DrawRectangle(left, top, std::abs(cursor.x - start.x),
                             std::abs(cursor.y - start.y));
        }
        break;

    case CanvasTool::Arc:
        if (pendingPoints_.size() == 1)
        {
            const Point2D centre = viewport_.ModelToScreen(pendingPoints_[0]);
            gc.StrokeLine(centre.x, centre.y, cursor.x, cursor.y);
        }
        else if (pendingPoints_.size() >= 2)
        {
            const Point2D centreModel = pendingPoints_[0];
            const Point2D startModel = pendingPoints_[1];
            const double radius = Distance(centreModel, startModel);
            if (radius > 0.0)
            {
                const double startAngle = AngleDegrees(centreModel, startModel);
                const double endAngle = AngleDegrees(centreModel, cursorModel_);
                double sweep = NormalizeDegrees(endAngle - startAngle);
                if (sweep < 0.1) sweep = 360.0;
                wxGraphicsPath path = gc.CreatePath();
                const int segments = std::max(8, static_cast<int>(std::ceil(sweep / 5.0)));
                for (int i = 0; i <= segments; ++i)
                {
                    const double angle = (startAngle + sweep * i / segments) * PI / 180.0;
                    const Point2D model{
                        centreModel.x + radius * std::cos(angle),
                        centreModel.y + radius * std::sin(angle)
                    };
                    const Point2D screen = viewport_.ModelToScreen(model);
                    if (i == 0) path.MoveToPoint(screen.x, screen.y);
                    else path.AddLineToPoint(screen.x, screen.y);
                }
                gc.StrokePath(path);
            }
        }
        break;

    case CanvasTool::Polygon:
        if (!pendingPoints_.empty())
        {
            wxGraphicsPath path = gc.CreatePath();
            for (std::size_t i = 0; i < pendingPoints_.size(); ++i)
            {
                const Point2D point = viewport_.ModelToScreen(pendingPoints_[i]);
                if (i == 0) path.MoveToPoint(point.x, point.y);
                else path.AddLineToPoint(point.x, point.y);
            }
            path.AddLineToPoint(cursor.x, cursor.y);
            gc.StrokePath(path);
            for (const Point2D& modelPoint : pendingPoints_)
            {
                const Point2D point = viewport_.ModelToScreen(modelPoint);
                gc.DrawEllipse(point.x - 2.0, point.y - 2.0, 4.0, 4.0);
            }
        }
        break;

    case CanvasTool::Text:
    {
        const wxGraphicsFont font = gc.CreateFont(
            std::max(10.0, scale), "Arial", wxFONTFLAG_DEFAULT, previewColor
        );
        gc.SetFont(font);
        gc.DrawText("Text", cursor.x, cursor.y);
        break;
    }

    case CanvasTool::Select:
        break;
    }

    gc.PopState();
}

void FootprintCanvas::FinishPolygon()
{
    if (currentTool_ != CanvasTool::Polygon || pendingPoints_.size() < 3)
        return;

    std::string error;
    if (editorService_.AddPolygon(*footprint_, pendingPoints_, polygonFilled_, currentLayer_, &error))
    {
        pendingPoints_.clear();
        SelectLastCreatedItem();
    }
    else
    {
        ReportEditError(error);
    }
    Refresh(false);
}

void FootprintCanvas::CancelCurrentOperation()
{
    if (!pendingPoints_.empty())
    {
        pendingPoints_.clear();
        Refresh(false);
        return;
    }
    if (currentTool_ != CanvasTool::Select)
    {
        SetCurrentTool(CanvasTool::Select);
        return;
    }
    ClearSelection();
}

bool FootprintCanvas::AddTextAt(const Point2D& position)
{
    wxTextEntryDialog dialog(this, wxString::FromUTF8("请输入文字内容"),
                             wxString::FromUTF8("添加文字"));
    if (dialog.ShowModal() != wxID_OK)
        return false;

    const wxScopedCharBuffer utf8 = dialog.GetValue().ToUTF8();
    const std::string text = utf8.data() != nullptr ? utf8.data() : "";
    if (text.empty())
        return false;

    std::string error;
    const bool ok = editorService_.AddText(*footprint_, position, text, currentLayer_, &error);
    if (!ok)
        ReportEditError(error);
    return ok;
}

void FootprintCanvas::ReportEditError(const std::string& error) const
{
    if (!error.empty())
        wxLogWarning("%s", wxString::FromUTF8(error.c_str()).c_str());
}