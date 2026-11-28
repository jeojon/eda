
#include "FootprintEditorService.hpp"
#include <cmath>
#include <utility>


bool FootprintEditorService::HasPadNumber(
    const Footprint& footprint,
    const std::string& number,
    std::size_t ignoreIndex
) const
{
    for (std::size_t i = 0; i < footprint.items.size(); ++i)
    {
        // 修改时跳过原图元，允许替换图元沿用它的编号。
        if(i==ignoreIndex){
            continue;
        }
        const auto& item = footprint.items[i];

        // 通过多态转换只检查焊盘，普通图元和空槽都会得到 nullptr。
        const PadItem* pad =dynamic_cast<const PadItem*>(item.get());
        if (pad != nullptr && pad->number == number)
        {
            return true;
        }
    }

    return false;
}

// 从 1 开始找最小未使用的编号，SMD 和 THT 共用编号，删除后可复用。
std::string FootprintEditorService::GeneratePadNumber(
    const Footprint& footprint
) const
{
    for(std::size_t i=1;;++i){
        std::string number=std::to_string(i);
        if(!HasPadNumber(footprint,number)){
            return number;
        }
    }
}

// 统一检查新图元是否合法及焊盘编号是否冲突，再转移所有权。
bool FootprintEditorService::AddItem(
    Footprint& footprint,
    std::unique_ptr<FootprintItem> item,
    std::string* error
) const
{
    if (error != nullptr)
    {
        error->clear();// 清除上一次操作的错误
    }
    //判断item是否为空
    if(item==nullptr){
        if(error!=nullptr){
            *error="item is nullptr";
        }
        return false;
    }
    // 只有焊盘需要自动分配或检查编号。
    auto pad=dynamic_cast<PadItem*>(item.get());
    if(pad!=nullptr){
        if(pad->number.empty()){
            pad->number=GeneratePadNumber(footprint);
        }
        else if(HasPadNumber(footprint,pad->number)){
            if(error!=nullptr){
                *error="Pad number already exists";
            }
            return false;
        }
    }
    // 校验失败时由当前函数释放新图元，封装内容保持原样。
    if(!item->Validate(error)){
        return false;
    }
    footprint.items.push_back(std::move(item)); // 校验通过后，容器接管图元。
    return true;
}


// 按指定位置和面创建表贴焊盘，由 AddItem 统一编号和校验。
bool FootprintEditorService::AddSmdPad(
    Footprint& footprint,
    double x, double y,
    Side side,
    std::string* error
) const
{
    auto pad=std::make_unique<PadItem>();
    pad->x=x;
    pad->y=y;
    pad->side=side;
    pad->kind=PadKind::Smd;


    return AddItem(footprint,std::move(pad),error);

}
// 创建带默认外径和钻孔直径的通孔引脚。
bool FootprintEditorService::AddThroughHolePin(
    Footprint& footprint,
    double x, double y,
    std::string* error
) const
{
    auto pad=std::make_unique<PadItem>();
    pad->x=x;
    pad->y=y;
    pad->kind=PadKind::ThroughHole;
    pad->shape=PadShape::Circle;
    pad->height=1.6;
    pad->width=1.6;
    pad->drill=0.8;
    return AddItem(footprint,std::move(pad),error);
}
bool FootprintEditorService::AddLine(
            Footprint& footprint, Point2D start, Point2D end,
            Layer layer ,
            std::string* error
    ) const {
    auto Line=std::make_unique<LineItem>();
    Line->start.x=start.x;
    Line->start.y=start.y;
    Line->end.x=end.x;
    Line->end.y=end.y;
    Line->layer=layer;
    return AddItem(footprint,std::move(Line),error);


    }
bool FootprintEditorService::AddRect(
        Footprint& footprint, Point2D start, Point2D end,
        Layer layer ,
        std::string* error 
    ) const {
    auto Rect=std::make_unique<RectItem>();
    // 用半差求中点，避免同号大坐标直接相加时溢出。
    Rect->centre.x=start.x+(end.x-start.x)/2;
    Rect->centre.y=start.y+(end.y-start.y)/2;
    Rect->width=std::abs(start.x-end.x);
    Rect->height=std::abs(start.y-end.y);
    Rect->layer = layer;
    return AddItem(footprint,std::move(Rect),error);



    }

bool FootprintEditorService::AddArc(
        Footprint& footprint, Point2D centre,
        double radiusX, double radiusY,
        double startAngle , double sweepAngle ,
        double rotation , Layer layer ,
        std::string* error 
    ) const {
    auto Arc=std::make_unique<ArcItem>();
    Arc->centre.x=centre.x;
    Arc->centre.y=centre.y;
    Arc->radiusX=radiusX;
    Arc->radiusY=radiusY;
    Arc->startAngle=startAngle;
    Arc->sweepAngle=sweepAngle;
    Arc->rotation=rotation;
    Arc->layer=layer;

    return AddItem(footprint,std::move(Arc),error);


    }

bool FootprintEditorService::AddPolygon(
        Footprint& footprint, const std::vector<Point2D>& points,
        bool filled , Layer layer ,
        std::string* error 
    ) const {
    auto Polygon=std::make_unique<PolygonItem>();
    Polygon->points=points;
    Polygon->filled=filled;

    Polygon->layer=layer;

    return AddItem(footprint,std::move(Polygon),error);



    }

bool FootprintEditorService::AddText(
        Footprint& footprint, Point2D position, const std::string& text,
        Layer layer ,
        std::string* error 
    ) const {
        
    auto Text=std::make_unique<TextItem>();
    Text->position.x=position.x;
    Text->position.y=position.y;
    Text->text=text;   
    Text->layer=layer;

    return AddItem(footprint,std::move(Text),error);



    }
std::size_t FootprintEditorService::GetItemCount(
    const Footprint& footprint
) const
{
    return footprint.items.size();

}
const FootprintItem* FootprintEditorService::GetItem(
    const Footprint& footprint,
    std::size_t index
) const
{
    if(index>=footprint.items.size()){
        return nullptr;
    }
    return footprint.items[index].get();
}
bool FootprintEditorService::RemoveItem(
    Footprint& footprint,
    std::size_t index,
    std::string* error
) const
{
    if(error!=nullptr){
        error->clear();
    }
     if(index>=footprint.items.size()){
        if (error != nullptr){
            *error += "index should not be out of range.\n";
        }
        return false;
    }

    footprint.items.erase(footprint.items.begin()+index);
    return true;
}

// 确认替换对象合法后才改动容器，失败时原图元仍由容器持有。
bool FootprintEditorService::UpdateItem(
    Footprint& footprint,
    std::size_t index,
    std::unique_ptr<FootprintItem> item,
    std::string* error
) const
{
    if(error != nullptr){
    error->clear();
    }
    auto addError = [&](const std::string& message)
    {
    
        if (error != nullptr){
            *error += message + "\n";
        }
           
            return false;
    };
    // 先检查下标和空指针，再读取目标图元的类型。
    if(index>=footprint.items.size()){
        return addError("index should not be out of range");
    }
    if(item==nullptr){
       return addError("item should not be NULL");
    }
    if(footprint.items[index]==nullptr){
      return  addError("target item should not be NULL");
    }
    if(item->GetType()!=footprint.items[index]->GetType()){
       return addError("target item and item should be the same type");
    }

    if(!item->Validate(error)){
        return false;
    }
    // 检查其他焊盘的编号，保留自己原来的编号是合法的。
    auto pad = dynamic_cast<const PadItem*>(item.get());
    if(pad != nullptr &&
    HasPadNumber(footprint, pad->number, index))
    {
        return addError("Pad number already exists");
    }
    footprint.items[index] = std::move(item); // 容器接管新图元并释放旧图元。
    return true;
}
bool FootprintEditorService::MoveItem(
    Footprint& footprint,
    std::size_t index,
    double dx, double dy,
    std::string* error
) const
{
    if(error != nullptr){
    error->clear();
    }
    auto addError = [&](const std::string& message)
    {
   
        if (error != nullptr){
            *error += message + "\n";
        }
            
        return false;
    };
    if(index>=footprint.items.size()){
       return addError("index should not be out of range");
    }
    if(footprint.items[index]==nullptr){
       return addError("target item should not be NULL");
    }
    if(!std::isfinite(dx)||!std::isfinite(dy)){
       return addError("dx and dy must be finite");
    }

    // 先移动副本。若平移后校验失败，UpdateItem 会保留原图元。
    auto itemp = footprint.items[index]->Clone();
    if(itemp==nullptr){
       return addError("cloned item should not be NULL");
    }
    itemp->Translate(dx, dy);
    return UpdateItem(
        footprint, index, std::move(itemp), error
    );

}
