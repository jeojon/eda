#include "GraphicItem.hpp"
#include <cmath>
#include <algorithm>

static bool IsValidLayer(Layer layer)
{
    switch (layer)
    {
        case Layer::F_Cu:
        case Layer::B_Cu:
        case Layer::F_Mask:
        case Layer::B_Mask:
        case Layer::F_Silkscreen:
        case Layer::B_Silkscreen:
        case Layer::F_Paste:
        case Layer::B_Paste:
            return true;
    }
    return false;
}

static std::size_t TextCharacterCount(const std::string& text)
{
    // UTF-8 后续字节以 10 开头，只把每个码点的首字节计入宽度。
    return std::count_if(text.begin(), text.end(), [](unsigned char byte)
    {
        return (byte & 0xc0) != 0x80;
    });
}

// 复制构造会复制 GraphicItem 的图层以及图元自己的成员。
std::unique_ptr<FootprintItem> LineItem::Clone() const
{
    return std::make_unique<LineItem>(*this);
}

//矩形的克隆函数
std::unique_ptr<FootprintItem> RectItem::Clone() const
{
    return std::make_unique<RectItem>(*this);
}

//弧线的克隆函数
std::unique_ptr<FootprintItem> ArcItem::Clone() const
{
    return std::make_unique<ArcItem>(*this);
}

// vector 按值复制，修改副本的顶点不会影响原件。
std::unique_ptr<FootprintItem> PolygonItem::Clone() const
{
    return std::make_unique<PolygonItem>(*this);
}

// 复制文本内容及位置、尺寸等属性。
std::unique_ptr<FootprintItem> TextItem::Clone() const
{
    return std::make_unique<TextItem>(*this);
}






// 平移两个端点，保持线段的长度和方向。
void LineItem::Translate(double dx, double dy)
{
    start.x+= dx;
    start.y+=dy;
    end.x+=dx;
    end.y+=dy;
}
void ArcItem::Translate(double dx, double dy)
{
    centre.x+= dx;
    centre.y+=dy;

}
// 每个顶点都加相同的位移，顶点的排列顺序保持不变。
void PolygonItem::Translate(double dx, double dy)
{
    for (auto& point : points)
    {
        point.x += dx;
        point.y += dy;
    }

}
void TextItem::Translate(double dx, double dy)
{
    position.x+= dx;
    position.y+=dy;

}
void RectItem::Translate(double dx, double dy)
{
    centre.x += dx;
    centre.y += dy;
}


bool LineItem::Validate(std::string* error) const
{
    bool mark = true;

    if (error != nullptr)
        error->clear();

    auto addError = [&](const std::string& message)
    {
        mark = false;
        if (error != nullptr)
            *error += message + "\n";
    };

    if (!IsValidLayer(layer)){
        addError("Invalid graphic layer.");
    }

    if (!std::isfinite(start.x) || !std::isfinite(start.y)){
        addError("Invalid start point.");
    }


    if (!std::isfinite(end.x) || !std::isfinite(end.y)){
         addError("Invalid end point.");
    }


    if (!std::isfinite(lineWidth) || lineWidth <= 0){
        addError("Line width must be positive.");
    }


    if (start.x == end.x && start.y == end.y){
        addError("Line length must be positive.");
    }


    return mark;
}

bool RectItem::Validate(std::string* error) const
{
    bool mark = true;

    if (error != nullptr)
        error->clear();

    auto addError = [&](const std::string& message)
    {
        mark = false;
        if (error != nullptr)
            *error += message + "\n";
    };

    if (!IsValidLayer(layer)){
        addError("Invalid graphic layer.");
    }

    if (!std::isfinite(centre.x) || !std::isfinite(centre.y)){
        addError("Invalid centre point.");
    }

    if (!std::isfinite(lineWidth)||lineWidth <= 0){
        addError("Line width must be positive.");
    }
    if (!std::isfinite(width)||width <= 0){
        addError("width must be positive.");
    }
    if (!std::isfinite(height)|| height<= 0){
        addError("height must be positive.");
    }
    if(!std::isfinite(rotation)||rotation<0||rotation>=360){

        addError("rotation should not be smaller than 0 or bigger than 360");
    }


    return mark;
}
bool ArcItem::Validate(std::string* error) const
{
    bool mark = true;

    if (error != nullptr)
        error->clear();

    auto addError = [&](const std::string& message)
    {
        mark = false;
        if (error != nullptr)
            *error += message + "\n";
    };

    if (!IsValidLayer(layer)){
        addError("Invalid graphic layer.");
    }

    if (!std::isfinite(centre.x) || !std::isfinite(centre.y)){
        addError("Invalid centre point.");
    }

    if (!std::isfinite(lineWidth)||lineWidth <= 0){
        addError("Line width must be positive.");
    }
    if (!std::isfinite(radiusX)||radiusX <= 0){
        addError("radiusX must be positive.");
    }
    if (!std::isfinite(radiusY)|| radiusY<= 0){
        addError("radiusY must be positive.");
    }
    if (!std::isfinite(rotation) ||rotation < 0 || rotation >= 360)
    {
        addError("Rotation must be in [0, 360).");
    }
    if(!std::isfinite(startAngle)||startAngle<0||startAngle>=360){

        addError("startAngle should not be smaller than 0 or bigger than 360");
    }
    if (!std::isfinite(sweepAngle) ||sweepAngle == 0 ||std::abs(sweepAngle) > 360)
    {
          addError("Invalid sweep angle.");
    }



    return mark;
}


bool PolygonItem::Validate(std::string* error) const
{
    bool mark = true;
    bool hasFormer = false;
    if (error != nullptr)
        error->clear();

    auto addError = [&](const std::string& message)
    {
        mark = false;
        if (error != nullptr)
            *error += message + "\n";
    };
    if (!IsValidLayer(layer)){
        addError("Invalid graphic layer.");
    }

    if(points.size()<3){
        addError("The number of points must not be smaller than 3.");
    }
    Point2D former{0,0};
    for (auto& point : points)
    {
        if(hasFormer!=false){
            if(former.x==point.x&&former.y==point.y){
                addError("The two nearby points should no be the same.");
            }
        }
        if (!std::isfinite(point.x) || !std::isfinite(point.y)){
            addError("Invalid point.");
        }
        former = point;
        hasFormer = true;
    }

    if (!std::isfinite(lineWidth)||lineWidth <= 0){
        addError("Line width must be positive.");
    }
    if(points.size() >= 2 &&points.front().x == points.back().x &&points.front().y == points.back().y){
        addError("The two nearby points should no be the same.");
    }

    return mark;
}
bool TextItem::Validate(std::string* error) const
{
    bool mark = true;

    if (error != nullptr)
        error->clear();

    auto addError = [&](const std::string& message)
    {
        mark = false;
        if (error != nullptr)
            *error += message + "\n";
    };

    if (!IsValidLayer(layer)){
        addError("Invalid graphic layer.");
    }

    if (!std::isfinite(position.x) || !std::isfinite(position.y)){
        addError("Invalid position point.");
    }

    if (!std::isfinite(strokeWidth)||strokeWidth <= 0){
        addError("stroke Width must be positive.");
    }
    if (!std::isfinite(height)||height<= 0){
        addError("height must be positive.");
    }
    if (!std::isfinite(width)|| width<= 0){
        addError("width must be positive.");
    }
    if (!std::isfinite(rotation) ||
        rotation < 0 || rotation >= 360)
    {
        addError("Rotation must be in [0, 360).");
    }
    const auto characters = TextCharacterCount(text);
    if(characters == 0){
        addError("text must not be empty");
    }
    if (text.find_first_of("\r\n") != std::string::npos){
        addError("text must be a single line");
    }
    if (!std::isfinite(width * characters)){
        addError("Total text width must be finite.");
    }



    return mark;
}


Bounds LineItem::GetBounds() const
{
    Bounds temp;

    if (!Validate()){
        return temp;
    }


    double half=lineWidth / 2.0;

    temp.minX=std::min(start.x, end.x)-half;
    temp.maxX=std::max(start.x, end.x)+half;
    temp.minY=std::min(start.y, end.y)-half;
    temp.maxY=std::max(start.y, end.y)+half;
    temp.valid=std::isfinite(temp.minX) && std::isfinite(temp.maxX) &&
        std::isfinite(temp.minY) && std::isfinite(temp.maxY);

    return temp;
}

Bounds RectItem::GetBounds() const
{
    Bounds temp;

    if (!Validate()){
        return temp;
    }
    double half=lineWidth / 2.0;

    constexpr double PI = 3.14159265358979323846;

    double rad=rotation*PI/180.0;

    double c=std::cos(rad);
    double s=std::sin(rad);
    double hw=width/2.0;
    double hh=height/2.0;
    double hx, hy;

    // 把局部半宽和半高投影到全局轴上，再向外加半线宽。
    hx=hw*std::abs(c)+hh*std::abs(s);
    hy=hw*std::abs(s)+hh*std::abs(c);

    temp.minX=centre.x-hx-half;
    temp.maxX=centre.x+hx+half;
    temp.minY=centre.y-hy-half;
    temp.maxY=centre.y+hy+half;
    temp.valid=std::isfinite(temp.minX) && std::isfinite(temp.maxX) &&
        std::isfinite(temp.minY) && std::isfinite(temp.maxY);

    return temp;
}


Bounds PolygonItem::GetBounds() const
{
    Bounds temp;

    if (!Validate()){
        return temp;
    }
    double half=lineWidth / 2.0;
    // 从首点初始化极值，避免全正或全负坐标时把原点误算进去。
    temp.minX = temp.maxX = points.front().x;
    temp.minY = temp.maxY = points.front().y;
    for (auto& point : points)
    {
        temp.minX=std::min(temp.minX, point.x);
        temp.maxX=std::max(temp.maxX,point.x);
        temp.minY=std::min(temp.minY,point.y);
        temp.maxY=std::max(temp.maxY,point.y);
    }
    temp.minX -= half;
    temp.maxX += half;
    temp.minY -= half;
    temp.maxY += half;
    temp.valid=std::isfinite(temp.minX) && std::isfinite(temp.maxX) &&
        std::isfinite(temp.minY) && std::isfinite(temp.maxY);

    return temp;
}

Bounds TextItem::GetBounds() const
{
    Bounds temp;

    if (!Validate()){
        return temp;
    }
    double half=strokeWidth / 2.0;

    constexpr double PI = 3.14159265358979323846;

    double rad=rotation*PI/180.0;

    double c=std::cos(rad);
    double s=std::sin(rad);
    // 用单行等宽矩形近似文本，旋转后再加上半笔画宽。
    double totalWidth =width*TextCharacterCount(text);
    double hw=totalWidth/2.0;
    double hh=height/2.0;
    double hx, hy;

    hx=hw*std::abs(c)+hh*std::abs(s);
    hy=hw*std::abs(s)+hh*std::abs(c);

    temp.minX=position.x-hx-half;
    temp.maxX=position.x+hx+half;
    temp.minY=position.y-hy-half;
    temp.maxY=position.y+hy+half;
    temp.valid=std::isfinite(temp.minX) && std::isfinite(temp.maxX) &&
        std::isfinite(temp.minY) && std::isfinite(temp.maxY);

    return temp;
}




bool LineItem::HitTest(double x, double y, double tolerance) const
{
    if (!Validate() ||
        tolerance < 0 ||
        !std::isfinite(tolerance) ||
        !std::isfinite(x) ||
        !std::isfinite(y))
    {
        return false;
    }

    // 计算AB和AP向量
    double AB_x=end.x-start.x;
    double AB_y=end.y-start.y;

    double AP_x=x-start.x;
    double AP_y=y-start.y;

    // 投影比例是 AP·AB / |AB|²。先缩放 AB，避免直接平方时上溢或下溢。
    double scale = std::max(std::abs(AB_x), std::abs(AB_y));
    if (scale <= 0 || !std::isfinite(scale))
        return false;

    double scaledX = AB_x / scale;
    double scaledY = AB_y / scale;
    double lengthSquared = scaledX * scaledX + scaledY * scaledY;
    // 分量为零时跳过乘法，避免很远的查询点产生 0 × inf。
    double projectionX = scaledX == 0 ? 0 : scaledX * (AP_x / lengthSquared);
    double projectionY = scaledY == 0 ? 0 : scaledY * (AP_y / lengthSquared);
    double t = (projectionX + projectionY) / scale;

    // 投影落在线段延长线上时，最近点取对应端点。
    t = std::clamp(t, 0.0, 1.0);

    // 计算最近点Q
    double Q_x=t == 1 ? end.x : start.x+t*AB_x;
    double Q_y=t == 1 ? end.y : start.y+t*AB_y;

    // 计算鼠标到最近点的距离
    double PQ_x=x-Q_x;
    double PQ_y=y-Q_y;

    double limit=lineWidth/2.0+tolerance;

    return std::hypot(PQ_x, PQ_y) <= limit;
}


bool RectItem::HitTest(double x, double y, double tolerance) const {
    if (!Validate() ||
        tolerance < 0 ||
        !std::isfinite(tolerance) ||
        !std::isfinite(x) ||
        !std::isfinite(y))
    {
        return false;
    }
    double dx = x - this->centre.x;
    double dy = y - this->centre.y;
    constexpr double PI = 3.14159265358979323846;

    double rad=rotation*PI/180.0;

    double c=std::cos(rad);
    double s=std::sin(rad);
    // 先减中心，再逆旋转，在局部坐标中按轴对齐的矩形计算。
    double localX = dx * c + dy * s;
    double localY = -dx * s + dy * c;

    double hw=width/2.0;
    double hh=height/2.0;



    // 外部点取越界分量的欧氏距离，内部点取离最近一边的距离。
    double qx=std::abs(localX)-hw;
    double qy=std::abs(localY)-hh;
    double distance;
    if(qx > 0 || qy > 0){
        distance = std::hypot(std::max(qx, 0.0),std::max(qy, 0.0));
    }
    else{
        distance = std::min(-qx, -qy);
    }


    return distance <= lineWidth / 2.0 + tolerance;


}



bool PolygonItem::HitTest(double x, double y, double tolerance) const
{
    bool hasFormer = false;
    Point2D former{0,0};
    if (!Validate() ||
        tolerance < 0 ||
        !std::isfinite(tolerance) ||
        !std::isfinite(x) ||
        !std::isfinite(y))
    {
        return false;
    }
    LineItem line;
    line.lineWidth = lineWidth;
    for (auto& point : points)
    {
        if(hasFormer){
           line.start=former;
           line.end=point;
           if(line.HitTest(x,y,tolerance)){
                return true;
           }
        }
        former = point;
        hasFormer = true;
    }

    // 顶点表中不重复保存首点，补测尾点到首点的那条边。
    line.start=points.front();
    line.end=points.back();
    if(line.HitTest(x,y,tolerance))
    {
        return true;
    }
    // 空心多边形只检测边缘
    if (!filled)
    {
        return false;
    }

    // 向右发射水平射线，每跨过一条边就翻转一次，奇数次表示在内部。
    bool inside = false;

    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const auto& a = points[i];
        const auto& b = points[(i + 1) % points.size()];

        // 只取半开区间，射线经过顶点时不会把一次穿越算成两次。
        if ((a.y > y) != (b.y > y))
        {
            double crossX = a.x +
                (y - a.y) * (b.x - a.x) / (b.y - a.y);

            if (crossX > x)
            {
                inside = !inside;
            }
        }
    }

    return inside;


}



bool TextItem::HitTest(double x, double y, double tolerance) const {
    if (!Validate() ||
        tolerance < 0 ||
        !std::isfinite(tolerance) ||
        !std::isfinite(x) ||
        !std::isfinite(y))
    {
        return false;
    }
    double dx = x - this->position.x;
    double dy = y - this->position.y;
    constexpr double PI = 3.14159265358979323846;
    double totalwidth=TextCharacterCount(text)*width;
    double rad=rotation*PI/180.0;

    double c=std::cos(rad);
    double s=std::sin(rad);
    // 逆旋转到文本局部坐标，矩形内部直接命中，外部再比较距离。
    double localX = dx * c + dy * s;
    double localY = -dx * s + dy * c;

    double hw=totalwidth/2.0;
    double hh=height/2.0;


    double qx=std::abs(localX)-hw;
    double qy=std::abs(localY)-hh;
    double distance;
    if(qx > 0 || qy > 0){
        distance = std::hypot(std::max(qx, 0.0),std::max(qy, 0.0));
    }
    else{
        return true;
    }


    return distance <= strokeWidth / 2.0 + tolerance;


}


Bounds ArcItem::GetBounds() const
{
    Bounds temp;

    if (!Validate()){
        return temp;
    }
    constexpr double PI = 3.14159265358979323846;
    double rad=rotation*PI/180.0;
    double c=std::cos(rad);
    double s=std::sin(rad);

    // 椭圆参数点为 (radiusX*cos(t), radiusY*sin(t))，再旋转并加中心。
    auto getPoint = [&](double angle) -> Point2D
    {
        double t=angle*PI/180.0;
        double u=radiusX*std::cos(t);
        double v=radiusY*std::sin(t);
        Point2D temp{centre.x+u*c-v*s,centre.y+u*s+v*c};
        return temp;
    };
    double start = startAngle;
    double end = startAngle + sweepAngle;
    // 对旋转后的 x(t)、y(t) 分别求导，令导数为零。
    // 每个轴有两个相隔 180° 的极值，加上起止点，共六个候选点。
    double tx = std::atan2(-radiusY * s, radiusX * c)
            * 180.0 / PI;
    double ty = std::atan2(radiusY * c, radiusX * s)
            * 180.0 / PI;
    // 把角差归入一圈内，跨越 0° 时也能沿扫角方向比较。
    auto normalize = [](double angle)
    {
        angle = std::fmod(angle, 360.0);

        if (angle < 0)
            angle += 360.0;

        return angle;
    };
    auto containsAngle = [&](double angle)
    {
        if (sweepAngle > 0)
        {
            return normalize(angle - startAngle)
                <= sweepAngle;
        }
        else
        {
            return normalize(startAngle - angle)
                <= -sweepAngle;
        }
    };
    double angles[4] = {
        tx,
        tx + 180.0,
        ty,
        ty + 180.0
    };
    std::vector<Point2D> points;
    points.push_back(getPoint(start));
    points.push_back(getPoint(end));
    for (int i=0;i<4;i++){
        if(containsAngle(angles[i])){
            points.push_back(getPoint(angles[i]));
        }
    }
    temp.minX = temp.maxX = points.front().x;
    temp.minY = temp.maxY = points.front().y;
    for (auto& point : points)
    {
        temp.minX=std::min(temp.minX, point.x);
        temp.maxX=std::max(temp.maxX,point.x);
        temp.minY=std::min(temp.minY,point.y);
        temp.maxY=std::max(temp.maxY,point.y);
    }
    double half=lineWidth / 2.0;
    temp.minX -= half;
    temp.maxX += half;
    temp.minY -= half;
    temp.maxY += half;
    temp.valid=std::isfinite(temp.minX) && std::isfinite(temp.maxX) &&
        std::isfinite(temp.minY) && std::isfinite(temp.maxY);

    return temp;
}


bool ArcItem::HitTest(double x, double y, double tolerance) const
{
    if (!Validate() ||
        tolerance < 0 ||
        !std::isfinite(tolerance) ||
        !std::isfinite(x) ||
        !std::isfinite(y))
    {
        return false;
    }

    constexpr double PI = 3.14159265358979323846;
    double rad=rotation*PI/180.0;
    double c=std::cos(rad);
    double s=std::sin(rad);

    // 点击点和折线都以圆弧中心为原点，避免大坐标吃掉很短的弦。
    x -= centre.x;
    y -= centre.y;
    auto getPoint = [&](double angle) -> Point2D
    {
        double t=angle*PI/180.0;
        double u=radiusX*std::cos(t);
        double v=radiusY*std::sin(t);
        Point2D temp{u*c-v*s,u*s+v*c};
        return temp;
    };
    constexpr double epsilon = 0.001; // 弧线离散的目标误差，单位 mm
    constexpr int maxSegments = 65536;

    double R = std::max(radiusX, radiusY);

    // 椭圆参数方程的二阶导数长度不超过 R，弦的插值误差至多 R*步长²/8。
    // 公式用弧度。步长还限制在 90° 以内，避免极小整圆退化成一条弦。
    double maxStep = std::min(PI/2.0, std::sqrt(8.0 * epsilon) / std::sqrt(R));

    double sweepRad = std::abs(sweepAngle) * PI / 180.0;

    // 转整数前限制段数，避免极大半径导致转换溢出或循环过长。
    int segments = static_cast<int>(std::clamp(
        std::ceil(sweepRad / maxStep), 1.0, static_cast<double>(maxSegments)));
    double stepRad = sweepRad / segments;
    // 短弧使用实际误差上界。触及段数上限时仍只放宽 0.001 mm，
    // 此时折线的实际误差可能更大，命中结果只作近似。
    double allowance = std::min(epsilon, (R * (stepRad / 8.0)) * stepRad);
    double hitTolerance = tolerance + allowance;
    if (!std::isfinite(hitTolerance))
        hitTolerance = tolerance;

    LineItem line;
    line.lineWidth = lineWidth;
    line.start = getPoint(startAngle);
    double step = sweepAngle / segments;
    for (int i = 1; i <= segments; ++i)
    {
        // 保留步长的正负号，最后一段直接取终点，避免累积误差。
        line.end = getPoint(startAngle + (i == segments ? sweepAngle : i * step));
        if (line.start.x == line.end.x && line.start.y == line.end.y)
        {
            // 极短弧的两个采样点可能舍入成同一点，按端点距离检测。
            if (std::hypot(x-line.start.x, y-line.start.y) <= lineWidth/2.0 + hitTolerance)
                return true;
        }
        else if (line.HitTest(x, y, hitTolerance))
        {
            return true;
        }
        line.start = line.end;
    }

    // 只检测相邻采样点，圆弧的首尾之间没有封口边。
    return false;
}
