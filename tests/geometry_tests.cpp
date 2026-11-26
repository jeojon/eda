// Run from the repository root (C++17, no wxWidgets):
// g++ -std=c++17 -Iinclude tests/geometry_tests.cpp include/FootprintItem.cpp include/Graphicitem.cpp -o geometry_tests.exe
#include "Graphicitem.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <type_traits>

static_assert(std::is_abstract_v<FootprintItem>);
static_assert(std::is_abstract_v<GraphicItem>);
static_assert(std::has_virtual_destructor_v<FootprintItem>);

constexpr double PI = 3.14159265358979323846;
const double NaN = std::numeric_limits<double>::quiet_NaN();
const double Inf = std::numeric_limits<double>::infinity();

// A failed check reports its expression and leaves the other test groups runnable.
#define CHECK(expression) \
    do { if (!(expression)) throw std::runtime_error( \
        std::to_string(__LINE__) + ": " #expression); } while (false)

bool Near(double a, double b, double error = 1e-10)
{
    return std::abs(a - b) <= error;
}

void CheckBounds(Bounds b, double minX, double minY, double maxX, double maxY,
                 double error = 1e-10)
{
    CHECK(b.valid);
    CHECK(Near(b.minX, minX, error));
    CHECK(Near(b.minY, minY, error));
    CHECK(Near(b.maxX, maxX, error));
    CHECK(Near(b.maxY, maxY, error));
}

template<class Item>
void CheckInvalid(const Item& item)
{
    std::string error;
    CHECK(!item.Validate(&error));
    CHECK(!error.empty());
    CHECK(!item.GetBounds().valid);
    CHECK(!item.HitTest(0, 0, 0));
}

template<class Item>
std::unique_ptr<FootprintItem> CheckCloneAndTranslate(const Item& item, ItemType type)
{
    const FootprintItem& original = item;
    std::string error = "stale error";
    CHECK(original.Validate(&error));
    CHECK(error.empty());
    CHECK(original.GetType() == type);
    auto clone = original.Clone();
    CHECK(clone.get() != &original);
    CHECK(clone->GetType() == type);
    auto& copy = dynamic_cast<Item&>(*clone);
    const Bounds b = item.GetBounds();
    CheckBounds(copy.GetBounds(), b.minX, b.minY, b.maxX, b.maxY);
    if constexpr (std::is_base_of_v<GraphicItem, Item>)
        CHECK(copy.layer == item.layer);
    clone->Translate(3, -2);
    CheckBounds(copy.GetBounds(), b.minX+3, b.minY-2, b.maxX+3, b.maxY-2);
    CheckBounds(item.GetBounds(), b.minX, b.minY, b.maxX, b.maxY);
    return clone;
}

void CheckBadQuery(const FootprintItem& item)
{
    CHECK(!item.HitTest(0, 0, -0.01));
    CHECK(!item.HitTest(0, 0, NaN));
    CHECK(!item.HitTest(0, 0, Inf));
    CHECK(!item.HitTest(NaN, 0, 1));
    CHECK(!item.HitTest(0, Inf, 1));
}

PadItem MakePad()
{
    PadItem pad;
    pad.number = "01";
    pad.name = "Pin";
    return pad;
}

void TestPadGeometry()
{
    auto pad = MakePad();
    pad.x = 3;
    pad.y = 4;
    pad.width = 4;
    pad.height = 2;
    pad.shape = PadShape::Rect;
    CheckBounds(pad.GetBounds(), 1, 3, 5, 5);
    CHECK(pad.HitTest(3, 4, 0));
    CHECK(pad.HitTest(5, 5, 0));
    CHECK(!pad.HitTest(5.1, 5.1, 0.13));
    CHECK(pad.HitTest(5.1, 5.1, 0.15));
    pad.rotation = 90;
    CheckBounds(pad.GetBounds(), 2, 2, 4, 6);
    CHECK(pad.HitTest(3, 5.9, 0));
    CHECK(!pad.HitTest(4.1, 4, 0));

    pad.rotation = 45;
    pad.shape = PadShape::RoundedRect;
    // Local inset rectangle has half sizes 1.5 and 0.5, plus a radius of 0.5.
    double extent = 2*std::sqrt(0.5) + 0.5;
    CheckBounds(pad.GetBounds(), 3-extent, 4-extent, 3+extent, 4+extent);
    const double c = std::sqrt(0.5);
    CHECK(!pad.HitTest(3+c, 4+3*c, 0));
    CHECK(pad.HitTest(3+c, 4+3*c, 0.22));

    pad.shape = PadShape::Circle;
    pad.height = 4;
    CheckBounds(pad.GetBounds(), 1, 2, 5, 6);
    CHECK(pad.HitTest(5, 4, 0));
    CHECK(!pad.HitTest(5.1, 4, 0));
    CHECK(pad.HitTest(5.1, 4, 0.11));
    CheckBadQuery(pad);
}

void TestPadValidationAndClone()
{
    auto pad = MakePad();
    CHECK(pad.Validate());
    pad.drill = 0.5;
    CHECK(!pad.Validate());
    pad.kind = PadKind::ThroughHole;
    pad.x = 3;
    pad.y = -4;
    pad.width = 2;
    pad.rotation = 90;
    pad.maskExpansion = 0.3;
    pad.clearance = 0.4;
    auto clone = CheckCloneAndTranslate(pad, ItemType::Pad);
    auto& copy = dynamic_cast<PadItem&>(*clone);
    CHECK(Near(copy.x, 6) && Near(copy.y, -6));
    CHECK(copy.kind == pad.kind && copy.shape == pad.shape);
    CHECK(copy.number == pad.number && copy.name == pad.name);
    CHECK(Near(copy.width, pad.width) && Near(copy.height, pad.height));
    CHECK(Near(copy.rotation, pad.rotation) && Near(copy.drill, pad.drill));
    CHECK(Near(copy.maskExpansion, pad.maskExpansion) && Near(copy.clearance, pad.clearance));
    copy.number[0] = '2';
    copy.name[0] = 'S';
    CHECK(pad.number == "01" && pad.name == "Pin");
    copy.drill = copy.height;
    CHECK(!copy.Validate());
    copy.drill = Inf;
    CHECK(!copy.Validate());
    copy.kind = static_cast<PadKind>(99);
    CHECK(!copy.Validate());
    copy = pad;
    copy.maskExpansion = NaN;
    CHECK(!copy.Validate());
    copy.maskExpansion = 0;
    copy.clearance = -1;
    CHECK(!copy.Validate());
    copy.clearance = 0;
    copy.number.clear();
    CHECK(!copy.Validate());
    copy = pad;
    copy.shape = PadShape::Circle;
    CHECK(!copy.Validate());
    copy.shape = static_cast<PadShape>(99);
    CheckInvalid(copy);
    copy = pad;
    copy.width = 0;
    CheckInvalid(copy);
    copy.width = 1;
    copy.x = NaN;
    CheckInvalid(copy);
}

void TestLine()
{
    LineItem line;
    line.layer = Layer::Copper;
    line.start = {2, -4};
    line.end = {6, -4};
    line.lineWidth = 0.5;
    CheckBounds(line.GetBounds(), 1.75, -4.25, 6.25, -3.75);
    CHECK(line.HitTest(3, -4, 0));
    CHECK(line.HitTest(3, -3.75, 0));
    CHECK(line.HitTest(6.25, -4, 0));
    CHECK(!line.HitTest(6.25, -3.75, 0));
    CHECK(line.HitTest(6.25, -3.75, 0.11));
    CHECK(!line.HitTest(1, -4, 0));
    auto clone = CheckCloneAndTranslate(line, ItemType::Line);
    auto& copy = dynamic_cast<LineItem&>(*clone);
    CHECK(Near(copy.start.x, 5) && Near(copy.start.y, -6));
    CHECK(Near(copy.end.x, 9) && Near(copy.end.y, -6));
    CHECK(Near(copy.lineWidth, line.lineWidth));
    CheckBadQuery(line);
    line.end = line.start;
    CheckInvalid(line);
    line.end.x = Inf;
    CheckInvalid(line);
    line.end.x = 6;
    line.lineWidth = -1;
    CheckInvalid(line);
}

void TestLineScale()
{
    LineItem line;
    line.end = {1e-200, 0};
    line.lineWidth = 2e-202;
    CHECK(line.Validate());
    CHECK(line.HitTest(5e-201, 1e-202, 0));
    CHECK(!line.HitTest(5e-201, 2e-202, 0));
    line.end = {1e200, 0};
    CHECK(line.HitTest(5e199, 0, 0));
    CHECK(!line.HitTest(5e199, 1e190, 0));
    CHECK(!line.HitTest(5e199, 1e200, 2e199));
}

void TestRect()
{
    RectItem rect;
    rect.layer = Layer::Copper;
    rect.centre = {-3, 7};
    rect.width = 4;
    rect.height = 2;
    rect.lineWidth = 0.5;
    CheckBounds(rect.GetBounds(), -5.25, 5.75, -0.75, 8.25);
    CHECK(!rect.HitTest(-3, 7, 0));
    CHECK(rect.HitTest(-3, 8, 0));
    CHECK(rect.HitTest(-3, 7.75, 0));
    CHECK(rect.HitTest(-3, 8.25, 0));
    CHECK(!rect.HitTest(-0.75, 8.25, 0));
    CHECK(rect.HitTest(-0.75, 8.25, 0.11));
    rect.rotation = 45;
    double extent = 3*std::sqrt(0.5) + 0.25;
    CheckBounds(rect.GetBounds(), -3-extent, 7-extent, -3+extent, 7+extent);
    rect.rotation = 90;
    CheckBounds(rect.GetBounds(), -4.25, 4.75, -1.75, 9.25);
    CHECK(rect.HitTest(-2, 7, 0));
    auto clone = CheckCloneAndTranslate(rect, ItemType::Rect);
    const auto& copy = dynamic_cast<const RectItem&>(*clone);
    CHECK(Near(copy.centre.x, 0) && Near(copy.centre.y, 5));
    CHECK(Near(copy.width, rect.width) && Near(copy.height, rect.height));
    CHECK(Near(copy.rotation, rect.rotation) && Near(copy.lineWidth, rect.lineWidth));
    CheckBadQuery(rect);
    rect.width = NaN;
    CheckInvalid(rect);
    rect.width = 4;
    rect.rotation = 360;
    CheckInvalid(rect);
    rect.rotation = 0;
    rect.lineWidth = Inf;
    CheckInvalid(rect);
}

void TestPolygon()
{
    PolygonItem polygon;
    polygon.layer = Layer::Copper;
    polygon.points = {{-9,-7}, {-5,-7}, {-5,-3}, {-9,-3}};
    polygon.lineWidth = 0.5;
    CheckBounds(polygon.GetBounds(), -9.25, -7.25, -4.75, -2.75);
    CHECK(polygon.HitTest(-9, -5, 0)); // Closing edge.
    CHECK(polygon.HitTest(-9.25, -5, 0));
    CHECK(!polygon.HitTest(-9.375, -5, 0));
    CHECK(polygon.HitTest(-9.375, -5, 0.125));
    CHECK(!polygon.HitTest(-7, -5, 0));
    polygon.filled = true;
    CHECK(polygon.HitTest(-7, -5, 0));
    CHECK(!polygon.HitTest(-4, -5, 0));
    polygon.points = {{1,2}, {5,2}, {5,3}, {2,3}, {2,6}, {1,6}};
    CHECK(polygon.HitTest(1.5, 4, 0));
    CHECK(polygon.HitTest(3, 2.5, 0));
    CHECK(!polygon.HitTest(3, 4, 0));
    CHECK(!polygon.HitTest(0, 3, 0)); // Ray is level with vertices.
    auto clone = CheckCloneAndTranslate(polygon, ItemType::Polygon);
    auto& copy = dynamic_cast<PolygonItem&>(*clone);
    CHECK(copy.filled && Near(copy.lineWidth, polygon.lineWidth));
    CHECK(copy.points.size() == polygon.points.size());
    for (std::size_t i = 0; i < copy.points.size(); ++i)
    {
        CHECK(Near(copy.points[i].x, polygon.points[i].x+3));
        CHECK(Near(copy.points[i].y, polygon.points[i].y-2));
    }
    copy.points[0].x = 50;
    CHECK(Near(polygon.points[0].x, 1));
    CheckBadQuery(polygon);
    polygon.points.push_back(polygon.points.front());
    CheckInvalid(polygon);
    polygon.points = {{1,2}, {1,2}, {3,4}};
    CheckInvalid(polygon);
    polygon.points = {{1,2}, {2,3}, {3,NaN}};
    CheckInvalid(polygon);
    polygon.points.clear();
    CheckInvalid(polygon);
}

Point2D ArcPoint(const ArcItem& arc, double angle)
{
    double t = angle*(PI/180);
    double r = arc.rotation*(PI/180);
    return {arc.centre.x + arc.radiusX*std::cos(t)*std::cos(r)
                         - arc.radiusY*std::sin(t)*std::sin(r),
            arc.centre.y + arc.radiusX*std::cos(t)*std::sin(r)
                         + arc.radiusY*std::sin(t)*std::cos(r)};
}

void TestArcDirections()
{
    ArcItem arc;
    arc.layer = Layer::Copper;
    arc.centre = {3, -4};
    arc.radiusX = arc.radiusY = 2;
    arc.lineWidth = 0.25;
    CheckBounds(arc.GetBounds(), 2.875, -4.125, 5.125, -1.875);
    CHECK(arc.HitTest(5, -4, 0));
    CHECK(arc.HitTest(3, -2, 0));
    CHECK(arc.HitTest(5.125, -4, 0));
    CHECK(!arc.HitTest(5.25, -4, 0));
    CHECK(arc.HitTest(5.25, -4, 0.125));
    CHECK(!arc.HitTest(4, -3, 0)); // Midpoint of the unwanted closing chord.
    arc.sweepAngle = -90;
    CheckBounds(arc.GetBounds(), 2.875, -6.125, 5.125, -3.875);
    CHECK(arc.HitTest(3, -6, 0));
    CHECK(!arc.HitTest(3, -2, 0));

    for (double direction : {1.0, -1.0})
    {
        arc.startAngle = direction > 0 ? 350 : 10;
        arc.sweepAngle = direction*20;
        CHECK(arc.HitTest(5, -4, 0));
        CHECK(!arc.HitTest(1, -4, 0));
        CHECK(Near(arc.GetBounds().maxX, 5.125));
        arc.sweepAngle = direction*360;
        CheckBounds(arc.GetBounds(), 0.875, -6.125, 5.125, -1.875);
        CHECK(!arc.HitTest(3, -4, 0));
        CHECK(arc.HitTest(1, -4, 0));
    }
    arc.rotation = 45;
    auto clone = CheckCloneAndTranslate(arc, ItemType::Arc);
    const auto& copy = dynamic_cast<const ArcItem&>(*clone);
    CHECK(Near(copy.centre.x, 6) && Near(copy.centre.y, -6));
    CHECK(Near(copy.radiusX, arc.radiusX) && Near(copy.radiusY, arc.radiusY));
    CHECK(Near(copy.startAngle, arc.startAngle) && Near(copy.sweepAngle, arc.sweepAngle));
    CHECK(Near(copy.rotation, arc.rotation) && Near(copy.lineWidth, arc.lineWidth));
}

void TestArcAnalyticBounds()
{
    ArcItem arc;
    arc.centre = {-7, 19};
    arc.radiusX = 8;
    arc.radiusY = 1.25;
    arc.lineWidth = 0.08;
    for (double rotation : {0.0, 33.0, 45.0, 90.0, 279.0})
    {
        arc.rotation = rotation;
        for (double start : {0.0, 14.0, 176.0, 359.0})
        {
            arc.startAngle = start;
            for (double sweep : {-360.0, -231.0, -17.0, 0.001, 23.0, 267.0, 360.0})
            {
                arc.sweepAngle = sweep;
                const Bounds b = arc.GetBounds();
                CHECK(b.valid);
                const auto first = ArcPoint(arc, start);
                double minX = first.x, maxX = first.x, minY = first.y, maxY = first.y;
                const double half = arc.lineWidth/2;
                for (int i = 0; i <= 32000; ++i)
                {
                    const auto p = ArcPoint(arc, start + sweep*i/32000);
                    minX = std::min(minX, p.x);
                    maxX = std::max(maxX, p.x);
                    minY = std::min(minY, p.y);
                    maxY = std::max(maxY, p.y);
                }
                // Analytic bounds must contain the samples and track their extrema.
                CHECK(b.minX <= minX-half+1e-12 && b.maxX >= maxX+half-1e-12);
                CHECK(b.minY <= minY-half+1e-12 && b.maxY >= maxY+half-1e-12);
                CheckBounds(b, minX-half, minY-half, maxX+half, maxY+half, 5e-8);
            }
        }
    }
}

void TestArcApproximation()
{
    ArcItem arc;
    arc.centre = {3, -4};
    arc.radiusX = 13;
    arc.radiusY = 2;
    arc.rotation = 45;
    arc.startAngle = 352;
    arc.lineWidth = 0.000002;
    for (double sweep : {125.0, -125.0})
    {
        arc.sweepAngle = sweep;
        for (int i = 0; i <= 300; ++i)
        {
            const auto p = ArcPoint(arc, arc.startAngle + sweep*i/300);
            CHECK(arc.HitTest(p.x, p.y, 0)); // Exact arc, including both endpoints.
        }
    }
    arc.centre = {};
    arc.rotation = 0;
    arc.startAngle = 0;
    arc.sweepAngle = 90;
    arc.radiusX = arc.radiusY = 10;
    CHECK(arc.HitTest(10.0005, 0, 0)); // Within the discretization allowance.
    CHECK(!arc.HitTest(10.0011, 0, 0)); // Beyond the outward allowance.
    // The first chord's midpoint lies inward from the circle. Past 2*epsilon
    // plus half the stroke, neither sag nor the acceptance allowance can hit.
    const double halfStep = (PI/2)/56/2;
    CHECK(!arc.HitTest(9.9979*std::cos(halfStep), 9.9979*std::sin(halfStep), 0));
    CHECK(!arc.HitTest(7, 7, 0)); // Far inside the circle and away from the arc.
    CHECK(arc.HitTest(10.0011, 0, 0.002));

    arc.sweepAngle = 1e-6;
    auto end = ArcPoint(arc, arc.sweepAngle);
    CHECK(arc.HitTest(end.x, end.y, 0));
    CHECK(!arc.HitTest(10.0005, 0, 0)); // Tiny step needs much less than 0.001 mm.
    arc.startAngle = 180;
    arc.sweepAngle = 1e-16; // Both computed endpoints can coincide.
    end = ArcPoint(arc, 180);
    CHECK(arc.HitTest(end.x, end.y, 0));
}

void TestArcScalesAndValidation()
{
    ArcItem arc;
    arc.radiusX = arc.radiusY = 1e-200;
    arc.lineWidth = 2e-202;
    arc.sweepAngle = -360;
    CheckBounds(arc.GetBounds(), -1.01e-200, -1.01e-200, 1.01e-200, 1.01e-200, 1e-214);
    CHECK(arc.HitTest(1e-200, 0, 0));
    CHECK(!arc.HitTest(3e-200, 0, 0));
    arc.radiusX = arc.radiusY = 1e20; // Requested segment count exceeds INT_MAX.
    CHECK(arc.HitTest(1e20, 0, 0));
    CHECK(!arc.HitTest(0, 0, 0));
    CheckBadQuery(arc);
    arc.sweepAngle = 0;
    CheckInvalid(arc);
    arc.sweepAngle = -361;
    CheckInvalid(arc);
    arc.sweepAngle = NaN;
    CheckInvalid(arc);
    arc.sweepAngle = 90;
    arc.startAngle = Inf;
    CheckInvalid(arc);
    arc.startAngle = 0;
    arc.radiusX = -1;
    CheckInvalid(arc);
    arc.radiusX = 1;
    arc.centre.y = NaN;
    CheckInvalid(arc);
}

void TestTextGeometry()
{
    TextItem text;
    text.position = {5, 7};
    text.layer = Layer::Copper;
    text.text = u8"AB\u5f15";
    text.width = 2;
    text.height = 2;
    text.strokeWidth = 0.5;
    CheckBounds(text.GetBounds(), 1.75, 5.75, 8.25, 8.25);
    CHECK(text.HitTest(5, 7, 0));
    CHECK(text.HitTest(8.25, 7, 0));
    CHECK(!text.HitTest(8.25, 8.25, 0));
    CHECK(text.HitTest(8.25, 8.25, 0.11));
    text.rotation = 45;
    const double extent = 4*std::sqrt(0.5)+0.25;
    CheckBounds(text.GetBounds(), 5-extent, 7-extent, 5+extent, 7+extent);
    text.rotation = 90;
    CheckBounds(text.GetBounds(), 3.75, 3.75, 6.25, 10.25);
    CHECK(text.HitTest(5, 10, 0));
    CHECK(!text.HitTest(7, 7, 0));
    auto clone = CheckCloneAndTranslate(text, ItemType::Text);
    auto& copy = dynamic_cast<TextItem&>(*clone);
    CHECK(Near(copy.position.x, 8) && Near(copy.position.y, 5));
    CHECK(Near(copy.width, text.width) && Near(copy.height, text.height));
    CHECK(Near(copy.rotation, text.rotation) && Near(copy.strokeWidth, text.strokeWidth));
    CHECK(copy.text == text.text);
    copy.text[0] = 'S';
    CHECK(text.text[0] == 'A');
    CheckBadQuery(text);
}

void TestTextValidation()
{
    TextItem text;
    CheckInvalid(text);
    text.text = "A\nB";
    CheckInvalid(text);
    text.text = "ABC";
    text.width = std::numeric_limits<double>::max();
    CheckInvalid(text);
    text.width = 1;
    text.height = -1;
    CheckInvalid(text);
    text.height = 1;
    text.rotation = NaN;
    CheckInvalid(text);
    text.rotation = 0;
    text.strokeWidth = Inf;
    CheckInvalid(text);
}

int main()
{
    const struct { const char* name; void (*run)(); } tests[] = {
        {"Pad geometry", TestPadGeometry},
        {"Pad validation and clone", TestPadValidationAndClone},
        {"Line", TestLine},
        {"Line scale", TestLineScale},
        {"Rectangle", TestRect},
        {"Polygon", TestPolygon},
        {"Arc directions", TestArcDirections},
        {"Arc analytic bounds", TestArcAnalyticBounds},
        {"Arc approximation", TestArcApproximation},
        {"Arc scales and validation", TestArcScalesAndValidation},
        {"Text geometry", TestTextGeometry},
        {"Text validation", TestTextValidation},
    };
    int passed = 0;
    int failed = 0;
    for (const auto& test : tests)
    {
        try
        {
            test.run();
            ++passed;
            std::cout << "PASS " << test.name << '\n';
        }
        catch (const std::exception& error)
        {
            ++failed;
            std::cerr << "FAIL " << test.name << " (" << error.what() << ")\n";
        }
    }
    std::cout << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
