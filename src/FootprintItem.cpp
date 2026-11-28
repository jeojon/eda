#include "FootprintItem.hpp"
#include <cmath>
#include <algorithm>

// 平移只改变焊盘中心。
void PadItem::Translate(double dx, double dy)
{
    x += dx;
    y += dy;
}

// 按值复制几何参数和焊盘信息，字符串由副本独立持有。
std::unique_ptr<FootprintItem> PadItem::Clone()const{
    auto clone = std::make_unique<PadItem>();
    clone->kind = kind;
    clone->shape = shape;
    clone->side = side;
    clone->number = number;
    clone->name = name;
    clone->x = x;
    clone->y = y;
    clone->width = width;
    clone->height = height;
    clone->rotation = rotation;
    clone->drill = drill;
    clone->maskExpansion = maskExpansion;
    clone->clearance = clearance;

    return clone;
}

//判断焊盘的函数是否符合要求
bool PadItem::Validate(std::string* error)const{
    bool mark = true;//设立标记代表过程中有没有错误

    auto addError = [&](const std::string& message)    //一个lamba函数分装标记错误和输出错误消息
    {
        mark = false;

        if (error != nullptr)
        {
            *error += message + "\n";
        }
    };
    if (error != nullptr)
    {
        error->clear();
    }
    //宽度和高度是否为正
    if(!std::isfinite(width)||width<=0){

        addError("width should be positive");
    }
    if(!std::isfinite(height)||height<=0){

        addError("height should be positive");
    }

    //旋转角度是否在0到360度之间
    if(!std::isfinite(rotation)||rotation<0||rotation>=360){

        addError("rotation should not be smaller than 0 or bigger than 360");
    }

    if (side != Side::Front && side != Side::Back){
        addError("Invalid pad side.");
    }

    //根据焊盘种类判断钻孔直径是否合规
    if(kind==PadKind::Smd){   //smd种类钻孔直径必须为0
        if(drill!=0){
            addError("drill should be 0 when PadKind is Smd");
        }
    }
    else if(kind==PadKind::ThroughHole){    //ThroughHole种类钻孔为正并且比高宽小
        if(!std::isfinite(drill) ||drill <= 0 ||drill >= width ||drill >= height){
            addError("Drill must be positive and smaller than both pad dimensions when PadKind is ThroughHole");
        }
    }
    else{
        addError("PadKind should be either Smd or ThroughHole");
    }

    //开窗大小和安全距离是否为正
    if(!std::isfinite(maskExpansion)||maskExpansion<0){

        addError("maskExpansion should be positive");
    }
    if(!std::isfinite(clearance)||clearance<0){

        addError("clearance should be positive");
    }

    //焊盘的编号是否为正
    if(number.empty()){

        addError("number should not be empty");
    }
    if (shape==PadShape::Circle)
    {
        if (std::abs(width - height) > 1e-6)
        {
            addError("Circular pad must have equal width and height.");
        }
    }
    else if (shape != PadShape::Rect &&
            shape != PadShape::RoundedRect)
            {
                addError("Invalid pad shape.");
            }
    // 坐标必须有限，同时排除 NaN 和无穷大。
    if(!std::isfinite(x)){
        addError("x must be finite");
    }
    if(!std::isfinite(y)){
        addError("y must be finite");
    }
    return mark;
}

//计算焊盘的外接矩形，使用该函数前最好使用Validate()保证焊盘的数据合规。
Bounds PadItem::GetBounds()const{
    Bounds temp;

    if (!std::isfinite(x) ||
    !std::isfinite(y) ||
    !std::isfinite(width) ||
    !std::isfinite(height) ||
    !std::isfinite(rotation) ||
    width <= 0 ||
    height <= 0 ||
    (shape != PadShape::Circle && shape != PadShape::Rect &&
     shape != PadShape::RoundedRect))
    {
        return temp;
    }

    constexpr double PI = 3.14159265358979323846;

    double rad=std::fmod(rotation, 360.0)*PI/180.0;

    double c=std::cos(rad);
    double s=std::sin(rad);
    double hw=width/2.0;
    double hh=height/2.0;
    double hx, hy;
    if (shape == PadShape::Circle)//圆形焊盘不考虑旋转
    {
        hx=hw;
        hy=hw;
    }
    else
    {
        // 圆角矩形是内缩矩形向外扩一个圆角半径。先投影内缩矩形，再加半径。
        double r = shape == PadShape::RoundedRect ? std::min(width,height)*0.25 : 0.0;
        hx=(hw-r)*std::abs(c)+(hh-r)*std::abs(s)+r;
        hy=(hw-r)*std::abs(s)+(hh-r)*std::abs(c)+r;
    }

        temp.minX = x - hx;
        temp.maxX = x + hx;
        temp.minY = y - hy;
        temp.maxY = y + hy;
        temp.valid = std::isfinite(temp.minX) && std::isfinite(temp.maxX) &&
            std::isfinite(temp.minY) && std::isfinite(temp.maxY);


    return temp;
}
bool PadItem::HitTest(double x, double y, double tolerance) const {
    if(tolerance<0||!std::isfinite(tolerance)||!std::isfinite(x) ||
    !std::isfinite(y) || !std::isfinite(this->x) || !std::isfinite(this->y) ||
    !std::isfinite(rotation) || !std::isfinite(width) || !std::isfinite(height) ||
    width <= 0 || height <= 0){
        return false;
    }
    double dx = x - this->x;
    double dy = y - this->y;
    // 圆形绕中心旋转后不变，边界也算命中。
    if(shape==PadShape::Circle){
        return std::hypot(dx, dy) <= width / 2.0 + tolerance;
    }

    constexpr double PI = 3.14159265358979323846;

    double rad=std::fmod(rotation, 360.0)*PI/180.0;

    double c=std::cos(rad);
    double s=std::sin(rad);
    // 先减去中心坐标，再转 -rotation，把点击位置换回焊盘的局部坐标。
    double localX = dx * c + dy * s;
    double localY = -dx * s + dy * c;
    if(shape==PadShape::Rect){
        double hw=width/2.0;
        double hh=height/2.0;

        double r=0;

        double px=std::abs(localX);
        double py=std::abs(localY);

        // 只取越过矩形的分量，角落处也按欧氏距离计算。
        double qx=std::max(px-(hw-r),0.0);
        double qy=std::max(py-(hh-r),0.0);

        double limit = r +tolerance;

        return std::hypot(qx, qy) <= limit;
    }
    else if (shape == PadShape::RoundedRect)
    {
        double hw=width/2.0;
        double hh=height/2.0;

        double r=std::min(width,height)*0.25;

        double px=std::abs(localX);
        double py=std::abs(localY);

        // 到内缩矩形的距离不超过圆角半径时，点就在焊盘内。
        double qx=std::max(px-(hw-r),0.0);
        double qy=std::max(py-(hh-r),0.0);

        double limit = r +tolerance;

        return std::hypot(qx, qy) <= limit;
    }
    return false;
}
