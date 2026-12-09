#include "BoardEditorService.hpp"
#include "Graphicitem.hpp"
#include <queue>
#include <cmath>
#include <algorithm>
#include <utility>
#include <limits>
#include <unordered_set>
#include <unordered_map>

// -----------------------------------------------------------------------------
// 共同检查与 ID 分配
// 编辑入口共用这里的失败结果、对象 ID 检查和引脚检查。先验证再分配 ID，失败时画布仍可用原来的编号读取对象。
// -----------------------------------------------------------------------------

namespace
{
EditResult EditError(const char* error);
const char* CheckPlacedCopper(const BoardEditorService& editor, const Board& board,
    const std::vector<ComponentInstance>& placements, const std::vector<ObjectId>& changedIds);
const char* CheckPinAssignment(const BoardEditorService& editor, const Board& board,
    const std::vector<PinRef>& pins, ObjectId netId);
bool CanAllocateId(const Board& board, std::size_t count = 1);
bool FitsComponent(const Board& board, const BoardFootprint& footprint,
                   const ComponentInstance& component);
}

namespace
{
EditResult EditError(const char* error)
{
    EditResult result;
    result.error = error;
    return result;
}

// 一次编辑可能要分配多个 ID。
// 先确认 nextId 足够递增，并检查现有对象的编号是否妨碍继续分配。
bool CanAllocateId(const Board& board, std::size_t count)
{
    // 最大编号必须再留一步给 nextId。若剩余编号放不下本次新增对象，提前拒绝。
    if(board.nextId == InvalidId || count > (std::numeric_limits<ObjectId>::max)() - board.nextId){
        return false;
    }
    // 六种对象共用一套 ID。遇到文件中已有的重复 ID 时拒绝继续分配。
    std::unordered_set<ObjectId> ids;
    const auto check = [&](const auto& objects){
        for(const auto& object : objects){
            if(object.id == InvalidId || object.id >= board.nextId || !ids.insert(object.id).second){
                return false;
            }
        }
        return true;
    };
    return check(board.footprints) && check(board.components) && check(board.nets)
        && check(board.tracks) && check(board.vias) && check(board.copperPours);
}

// 新建和修改共同检查位号、坐标、角度和板面。
// 修改时跳过当前元件，允许它保留自己的位号。
const char* CheckComponent(const Board& board, const ComponentInstance& draft, ObjectId componentId)
{
    if(draft.reference.empty()){
        return "元件位号不能为空";
    }
    for(std::size_t i = 0; i < board.components.size(); i++){
        if(board.components[i].id != componentId && board.components[i].reference == draft.reference){
            return "元件位号重复";
        }
    }
    if(!std::isfinite(draft.position.x) || !std::isfinite(draft.position.y)){
        return "元件坐标必须为有限数值";
    }
    if(!std::isfinite(draft.rotation)){
        return "元件角度必须为有限数值";
    }
    if(draft.side != Side::Front && draft.side != Side::Back){
        return "元件板面无效";
    }
    return nullptr;
}

// 把任意有限角度折回 [0, 360)，使同一个朝向能用统一的数值保存和比较。
double NormalizeRotation(double rotation)
{
    rotation = std::fmod(rotation, 360.0);
    if(rotation < 0.0){
        rotation += 360.0;
    }
    // 很小的负角度加 360 后可能舍入成 360。
    return rotation == 360.0 || rotation == 0.0 ? 0.0 : rotation;
}

// 按网络 ID 查已有的走线、过孔和覆铜。
// 只要还有这些对象引用网络，删除和挪动操作就要保留其连线关系。
bool HasCopper(const Board& board, ObjectId netId)
{
    const auto refersToNet = [netId](const auto& copper){ return copper.netId == netId; };
    return std::any_of(board.tracks.begin(), board.tracks.end(), refersToNet)
        || std::any_of(board.vias.begin(), board.vias.end(), refersToNet)
        || std::any_of(board.copperPours.begin(), board.copperPours.end(), refersToNet);
}

// 一个元件可以有多只引脚。
// 只要其中一只属于该网络，移走这个元件就可能影响该网络。
bool HasComponentPin(const Net& net, ObjectId componentId)
{
    return std::any_of(net.pins.begin(), net.pins.end(), [componentId](const PinRef& pin){
        return pin.componentId == componentId;
    });
}

// 建网前先查元件所引用的封装，再对照焊盘编号。
// 元件存在并不代表它一定有这个引脚。
bool PinExists(const BoardEditorService& editor, const Board& board, const PinRef& pin)
{
    const auto* component = editor.GetComponent(board, pin.componentId);
    if(component == nullptr || pin.padNumber.empty()){
        return false;
    }
    const auto* footprint = editor.GetFootprint(board, component->footprintId);
    if(footprint == nullptr){
        return false;
    }
    for(const auto& item : footprint->footprint.items){
        const auto* pad = dynamic_cast<const PadItem*>(item.get());
        if(pad != nullptr && pad->number == pin.padNumber){
            return true;
        }
    }
    return false;
}
}

// -----------------------------------------------------------------------------
// 对象查询与封装导入
// 通过 ID 找到板上对象，通过引脚查所属网络。封装导入时复制各图元，元件随后可以反复引用这份副本。
// -----------------------------------------------------------------------------

// 封装 ID 是导入时分配的，删除或重排容器后也不能用它当下标。
// 返回的指针由 Board 持有。
const BoardFootprint* BoardEditorService::GetFootprint(
    const Board& board,
    ObjectId footprintId
) const
{
    if(footprintId == InvalidId){
        return nullptr;
    }
    for(std::size_t i=0;i<board.footprints.size();i++){
        if(board.footprints[i].id==footprintId){
            return &board.footprints[i];
        }
    }
    return nullptr;
}
// 用元件 ID 查当前板上的实例。
// 画布应在编辑后按 ID 重新查找，避免持有已经失效的指针。
const ComponentInstance* BoardEditorService::GetComponent(
    const Board& board,
    ObjectId componentId
) const
{
    if(componentId == InvalidId){
        return nullptr;
    }
    for(std::size_t i=0;i<board.components.size();i++){
        if(board.components[i].id==componentId){
            return &board.components[i];
        }
    }
    return nullptr;
}

// 找到的是记录引脚归属的网络。
// 需要判断这些引脚现在是否接通时，再调用 GetNetConnectivity。
const Net* BoardEditorService::GetNet(
    const Board& board,
    ObjectId netId
) const
{
    if(netId == InvalidId){
        return nullptr;
    }
    for(std::size_t i=0;i<board.nets.size();i++){
        if(board.nets[i].id==netId){
            return &board.nets[i];
        }
    }
    return nullptr;
}
// 按元件 ID 和焊盘编号查所属网络。
// 查不到时返回 InvalidId，表示这个引脚还没有入网。
ObjectId BoardEditorService::GetPinNet(
    const Board& board,
    const PinRef& pin
) const
{
    if(pin.componentId == InvalidId){
        return InvalidId;
    }
    for(const auto& net : board.nets){
        if(std::find(net.pins.begin(), net.pins.end(), pin) != net.pins.end()){
            return net.id;
        }
    }
    return InvalidId;
}
// 先检查封装并复制图元，再把整份封装放进板里。
// 重复焊盘编号会让引脚无法定位，因此直接拒绝导入。
EditResult BoardEditorService::ImportFootprint(
    Board& board, const Footprint& footprint, const std::string& libraryKey) const
{
    if(footprint.name.empty() || footprint.items.empty()){
        return EditError("封装必须有名称和至少一个图元");
    }
    if(!std::isfinite(footprint.pos.x) || !std::isfinite(footprint.pos.y)){
        return EditError("封装原点必须为有限坐标");
    }
    EditResult result;
    BoardFootprint newFootprint;
    std::unordered_set<std::string> padNumbers;
    for(const auto& item : footprint.items){
        if(!item){
            return EditError("封装中存在空图元");
        }
        if(!item->Validate(&result.error)){
            return result.error.empty() ? EditError("封装图元参数无效") : result;
        }
        if(item->GetType() == ItemType::Pad){
            const auto* pad = dynamic_cast<const PadItem*>(item.get());
            if(pad == nullptr || !padNumbers.insert(pad->number).second){
                return EditError("封装焊盘类型无效或焊盘编号重复");
            }
        }
        // 工程持有自己的图元，库中的封装改动不会影响已导入的副本。
        auto clone = item->Clone();
        if(!clone){
            return EditError("无法复制封装图元");
        }
        newFootprint.footprint.items.push_back(std::move(clone));
    }
    if(!CanAllocateId(board)){
        return EditError("无可用对象ID");
    }
    newFootprint.libraryKey = libraryKey;
    newFootprint.footprint.name = footprint.name;
    newFootprint.footprint.category = footprint.category;
    newFootprint.footprint.description = footprint.description;
    newFootprint.footprint.pos = footprint.pos;
    newFootprint.id = board.nextId;
    result.createdIds.push_back(newFootprint.id);
    board.footprints.push_back(std::move(newFootprint));
    ++board.nextId;
    result.success = true;
    return result;
}

// -----------------------------------------------------------------------------
// 坐标、图层与元件范围
// 把封装中的点、焊盘和图层换算到板上。画布与布线共用这些结果，布局则用外接矩形做间距和板框检查。
// -----------------------------------------------------------------------------

namespace
{
bool Finite(Point2D p)
{
    return std::isfinite(p.x) && std::isfinite(p.y);
}

// 只绕坐标原点旋转，角度用度。
// 先用相对坐标调用，再由上层加回元件或焊盘中心。
Point2D Rotate(Point2D p, double degrees)
{
    const double radians = NormalizeRotation(degrees) * std::acos(-1.0) / 180.0;
    const double c = std::cos(radians);
    const double s = std::sin(radians);
    return {p.x * c - p.y * s, p.x * s + p.y * c};
}

// 坐标换算既用于编辑器生成的数据，也用于从文件加载的数据，因此入口仍要检查角度、坐标和板面。
bool ValidPose(const ComponentInstance& component)
{
    return Finite(component.position) && std::isfinite(component.rotation)
        && (component.side == Side::Front || component.side == Side::Back);
}

// 把封装图元里的一个点换算到板上。
// 元件位置就是局部原点在板上的位置，计算溢出时返回空值。
std::optional<Point2D> ToBoard(const ComponentInstance& component, Point2D local)
{
    if(!ValidPose(component) || !Finite(local)){
        return std::nullopt;
    }
    // 背面先沿封装的 Y 轴镜像，再按元件角度旋转和平移。
    if(component.side == Side::Back){
        local.x = -local.x;
    }
    const Point2D turned = Rotate(local, component.rotation);
    const Point2D world{turned.x + component.position.x, turned.y + component.position.y};
    return Finite(world) ? std::optional<Point2D>{world} : std::nullopt;
}

// 候选姿态还没写入板，预览和正式查询都用同一套坐标与图层换算。
std::optional<Layer> LayerOnBoard(Side side, Layer localLayer)
{
    const bool back = side == Side::Back;
    switch(localLayer){
    case Layer::F_Cu:        return back ? Layer::B_Cu : localLayer;
    case Layer::B_Cu:        return back ? Layer::F_Cu : localLayer;
    case Layer::F_Mask:      return back ? Layer::B_Mask : localLayer;
    case Layer::B_Mask:      return back ? Layer::F_Mask : localLayer;
    case Layer::F_Silkscreen:return back ? Layer::B_Silkscreen : localLayer;
    case Layer::B_Silkscreen:return back ? Layer::F_Silkscreen : localLayer;
    case Layer::F_Paste:     return back ? Layer::B_Paste : localLayer;
    case Layer::B_Paste:     return back ? Layer::F_Paste : localLayer;
    default:                 return std::nullopt;
    }
}

std::optional<PadWorld> PadOnBoard(const ComponentInstance& component, const PadItem& pad, ObjectId netId)
{
    if(!pad.Validate()){
        return std::nullopt;
    }
    const auto position = ToBoard(component, {pad.x, pad.y});
    if(!position){
        return std::nullopt;
    }
    PadWorld world;
    world.position = *position;
    world.pin = {component.id, pad.number};
    world.netId = netId;

    world.name = pad.name;
    world.kind = pad.kind;
    world.shape = pad.shape;

    // 镜像后的焊盘 X 轴朝向 180° - 原角度，再加上元件旋转角。
    const double padAngle = component.side == Side::Back ? 180.0 - pad.rotation : pad.rotation;
    world.rotation = NormalizeRotation(NormalizeRotation(component.rotation) + padAngle);
    world.width = pad.width;
    world.height = pad.height;
    world.drill = pad.drill;
    world.maskExpansion = pad.maskExpansion;
    world.clearance = pad.clearance;

    if(pad.kind == PadKind::ThroughHole){
        world.copperLayers = {Layer::F_Cu, Layer::B_Cu};
    }else{
        const Layer localLayer = pad.side == Side::Front ? Layer::F_Cu : Layer::B_Cu;
        const auto layer = LayerOnBoard(component.side, localLayer);
        if(!layer){
            return std::nullopt;
        }
        world.copperLayers.push_back(*layer);
    }

    return world;
}
}

// 供画布画封装图元或计算板上位置。
// 调用方传入封装内部坐标，屏幕缩放和像素换算由画布处理。
std::optional<Point2D> BoardEditorService::LocalToBoard(
    const Board& board, ObjectId componentId, Point2D local) const
{
    const auto* component = GetComponent(board, componentId);
    return component ? ToBoard(*component, local) : std::nullopt;
}

// 用于把板上的位置还原为封装坐标，例如点选元件后用封装原来的图元做命中判断。
std::optional<Point2D> BoardEditorService::BoardToLocal(
    const Board& board, ObjectId componentId, Point2D world) const
{
    const auto* component = GetComponent(board, componentId);
    if(component == nullptr || !ValidPose(*component) || !Finite(world)){
        return std::nullopt;
    }
    // 按放置时的相反顺序撤掉平移、旋转和背面镜像，得到封装内部坐标。
    Point2D local = Rotate({world.x - component->position.x, world.y - component->position.y},
                           -component->rotation);
    if(component->side == Side::Back){
        local.x = -local.x;
    }
    return Finite(local) ? std::optional<Point2D>{local} : std::nullopt;
}

// 封装记录的是它自己的正反层。
// 元件翻面后，铜、阻焊、丝印和锡膏都要成对交换。
std::optional<Layer> BoardEditorService::MapComponentLayer(
    const Board& board, ObjectId componentId, Layer localLayer) const
{
    const auto* component = GetComponent(board, componentId);
    if(component == nullptr || (component->side != Side::Front && component->side != Side::Back)){
        return std::nullopt;
    }
    return LayerOnBoard(component->side, localLayer);
}

// 布线和绘图都从这里取得同一份焊盘板上数据。
// 焊盘尺寸来自封装，位置、角度和铜层随元件放置变化。
std::optional<PadWorld> BoardEditorService::GetPadWorld(
    const Board& board,
    const PinRef& pin
) const
{
    const auto* component = GetComponent(board, pin.componentId);
    if(component == nullptr){
        return std::nullopt;
    }
    const auto* footprint = GetFootprint(board, component->footprintId);

    if(footprint == nullptr){
        return std::nullopt;
    }
    const PadItem* pad = nullptr;

    for(const auto& item : footprint->footprint.items){
        const auto* current = dynamic_cast<const PadItem*>(item.get());
        if(current != nullptr && current->number == pin.padNumber){
            pad = current;
            break;
        }
    }
    return pad ? PadOnBoard(*component, *pad, GetPinNet(board, pin)) : std::nullopt;
}
namespace
{
// 取实验一已经实现的图元外接矩形。
// 遇到未知图元时返回无效结果，由布局入口决定如何报错。
Bounds ItemBounds(const FootprintItem& item)
{
    if(const auto* pad = dynamic_cast<const PadItem*>(&item)){ return pad->GetBounds(); }
    if(const auto* line = dynamic_cast<const LineItem*>(&item)){ return line->GetBounds(); }
    if(const auto* rect = dynamic_cast<const RectItem*>(&item)){ return rect->GetBounds(); }
    if(const auto* arc = dynamic_cast<const ArcItem*>(&item)){ return arc->GetBounds(); }
    if(const auto* polygon = dynamic_cast<const PolygonItem*>(&item)){ return polygon->GetBounds(); }
    if(const auto* text = dynamic_cast<const TextItem*>(&item)){ return text->GetBounds(); }
    return {};
}

void Include(Bounds& bounds, Point2D point)
{
    if(!bounds.valid){
        bounds = {point.x, point.y, point.x, point.y, true};
        return;
    }
    bounds.minX = (std::min)(bounds.minX, point.x);
    bounds.minY = (std::min)(bounds.minY, point.y);
    bounds.maxX = (std::max)(bounds.maxX, point.x);
    bounds.maxY = (std::max)(bounds.maxY, point.y);
}

// 图元局部外接矩形的四个角也要变换。旋转后这个范围可能比实际图元更大。
Bounds BoardBounds(const ComponentInstance& component, const Bounds& bounds)
{
    if(!bounds.valid){
        return {};
    }
    Bounds result;
    for(double x : {bounds.minX, bounds.maxX}){
        for(double y : {bounds.minY, bounds.maxY}){
            auto point = ToBoard(component, {x, y});
            if(!point){
                return {};
            }
            Include(result, *point);
        }
    }
    return result;
}

// 依次把封装图元的范围换算到板上，再合成一个能罩住整个元件的矩形。
// 缺少有效图元时无法用于布局。
Bounds ComponentBounds(const BoardFootprint& footprint, const ComponentInstance& component)
{
    Bounds result;
    // 合并每个图元的板上范围，不能只包住元件原点或焊盘中心。
    for(const auto& item : footprint.footprint.items){
        if(!item){
            return {};
        }
        const Bounds bounds = BoardBounds(component, ItemBounds(*item));
        if(!bounds.valid){
            return {};
        }
        Include(result, {bounds.minX, bounds.minY});
        Include(result, {bounds.maxX, bounds.maxY});
    }
    return result;
}

// 把矩形四边分别与留出 edge 后的板框比较。
// 走线和过孔传入的范围已经包括半线宽或外径。
bool FitsBoard(const Board& board, const Bounds& bounds, double edge)
{
    return bounds.valid && std::isfinite(board.width) && std::isfinite(board.height)
        && board.width > 0.0 && board.height > 0.0 && std::isfinite(edge) && edge >= 0.0
        && bounds.minX >= edge && bounds.minY >= edge
        && bounds.maxX <= board.width - edge && bounds.maxY <= board.height - edge;
}

bool FitsComponent(const Board& board, const BoardFootprint& footprint,
                   const ComponentInstance& component)
{
    return FitsBoard(board, ComponentBounds(footprint, component), 0.0);
}

// 比较两个外接矩形之间能否留出 gap。
// 布局用它留元件间距，铜几何用它快速跳过明显离得远的对象。
bool BoundsConflict(
    const Bounds& a,
    const Bounds& b,
    double gap
)
{
    return !(a.maxX + gap <= b.minX ||
             b.maxX + gap <= a.minX ||
             a.maxY + gap <= b.minY ||
             b.maxY + gap <= a.minY);
}
}

// 调用方应检查返回值的 valid 字段。
// 元件、封装或图元数据缺失时，没有可用于绘制或避让的范围。
Bounds BoardEditorService::GetComponentBounds(const Board& board, ObjectId componentId) const
{
    const auto* component = GetComponent(board, componentId);
    if(component == nullptr){
        return {};
    }
    const auto* footprint = GetFootprint(board, component->footprintId);
    return footprint ? ComponentBounds(*footprint, *component) : Bounds{};
}

// -----------------------------------------------------------------------------
// 元件放置与属性编辑
// 在这里新增、移动、旋转、翻面和删除元件。姿态变化都交给同一处检查，以免把已有铜留在焊盘原来的位置。
// -----------------------------------------------------------------------------

// 草稿只填放置参数和已有的封装 ID。
// 板框检查通过后才分配元件 ID，画布可用返回的 ID 选中新元件。
EditResult BoardEditorService::AddComponent(Board& board, const ComponentInstance& draft) const
{
    const auto* footprint = GetFootprint(board, draft.footprintId);
    if(draft.id != InvalidId || footprint == nullptr){
        return EditError("新元件的 ID 必须为 0，并且封装必须存在");
    }
    if(const char* error = CheckComponent(board, draft, InvalidId)){
        return EditError(error);
    }
    ComponentInstance component = draft;
    component.rotation = NormalizeRotation(component.rotation);
    if(!FitsComponent(board, *footprint, component)){
        return EditError("元件超出板框或封装包围盒无效");
    }
    if(!CanAllocateId(board)){
        return EditError("无可用对象ID");
    }
    component.id = board.nextId;
    auto placements = board.components;
    placements.push_back(component);
    if(const char* error = CheckPlacedCopper(*this, board, placements, {component.id})){
        return EditError(error);
    }
    EditResult result;
    result.createdIds.push_back(component.id);
    board.components.push_back(std::move(component));
    ++board.nextId;
    result.success = true;
    return result;
}

// 属性面板可以一次提交位号、值和姿态。
// 保留现有封装引用，并在所有检查通过后才替换元件。
EditResult BoardEditorService::UpdateComponent(
    Board& board,
    ObjectId componentId,
    const ComponentInstance& replacement
) const
{
    auto component = std::find_if(board.components.begin(), board.components.end(),
        [componentId](const ComponentInstance& item){ return item.id == componentId; });
    if(componentId == InvalidId || component == board.components.end()){
        return EditError("元件不存在");
    }
    if(const char* error = CheckComponent(board, replacement, componentId)){
        return EditError(error);
    }

    if(replacement.id != InvalidId && replacement.id != componentId){
        return EditError("修改元件时不能更换 ID");
    }
    if(replacement.footprintId != InvalidId && replacement.footprintId != component->footprintId){
        return EditError("修改元件时不能更换封装");
    }
    // 改位号和值可以保留现有布线。移动、旋转或翻面会改变焊盘与铜的接触位置。
    ComponentInstance updated = replacement;
    updated.id = component->id;
    updated.footprintId = component->footprintId;
    updated.rotation = NormalizeRotation(updated.rotation);
    if(updated.position.x != component->position.x || updated.position.y != component->position.y
       || updated.rotation != NormalizeRotation(component->rotation) || updated.side != component->side){
        const auto* footprint = GetFootprint(board, updated.footprintId);
        if(footprint == nullptr || !FitsComponent(board, *footprint, updated)){
            return EditError("元件超出板框或封装包围盒无效");
        }
        for(const auto& net : board.nets){
            if(HasComponentPin(net, componentId) && HasCopper(board, net.id)){
                return EditError("元件所属网络存在铜几何，不能改变元件姿态");
            }
        }
        auto placements = board.components;
        placements[static_cast<std::size_t>(component - board.components.begin())] = updated;
        if(const char* error = CheckPlacedCopper(*this, board, placements, {componentId})){
            return EditError(error);
        }
    }

    EditResult result;
    result.updatedIds.push_back(componentId);
    *component = std::move(updated);
    result.success = true;
    return result;
}

// 拖动量是相对当前位置的偏移，单位 mm。
// 把偏移加到副本上，交给 UpdateComponent 检查板框和已布线限制。
EditResult BoardEditorService::MoveComponent(Board& board, ObjectId componentId, double dx, double dy) const
{
    const auto* component = GetComponent(board, componentId);
    if(component == nullptr){
        return EditError("元件不存在");
    }
    ComponentInstance replacement = *component;
    replacement.position.x += dx;
    replacement.position.y += dy;
    return UpdateComponent(board, componentId, replacement);
}

// 把逆时针旋转量加到当前角度。
// 旋转可能让封装边缘越过板框，所以和移动使用同一套姿态检查。
EditResult BoardEditorService::RotateComponent(Board& board, ObjectId componentId, double angle) const
{
    const auto* component = GetComponent(board, componentId);
    if(component == nullptr){
        return EditError("元件不存在");
    }
    if(!std::isfinite(angle)){
        return EditError("元件角度必须为有限数值");
    }
    ComponentInstance replacement = *component;
    // 先约去整圈，避免很大的相对角度吞掉原角度。
    replacement.rotation += std::fmod(angle, 360.0);
    return UpdateComponent(board, componentId, replacement);
}

// 只切换元件所在板面，保留板上的放置点。
// 焊盘位置和铜层在查询时按新板面计算。
EditResult BoardEditorService::FlipComponent(Board& board, ObjectId componentId) const
{
    const auto* component = GetComponent(board, componentId);
    if(component == nullptr){
        return EditError("元件不存在");
    }
    ComponentInstance replacement = *component;
    if(replacement.side == Side::Front){
        replacement.side = Side::Back;
    }else if(replacement.side == Side::Back){
        replacement.side = Side::Front;
    }
    return UpdateComponent(board, componentId, replacement);
}

// 删元件时也要清理网络里的引脚引用。
// 只清掉此次删除后变空的网络，仍有其他引脚的网络继续保留。
EditResult BoardEditorService::RemoveComponent(Board& board, ObjectId componentId) const
{
    auto component = std::find_if(board.components.begin(), board.components.end(),
        [componentId](const ComponentInstance& item){ return item.id == componentId; });
    if(componentId == InvalidId || component == board.components.end()){
        return EditError("元件不存在");
    }

    EditResult result;
    result.removedIds.push_back(componentId);
    // 先检查所有关联网络，再删除引脚。发现已有铜时，前面检查过的网络也保持原样。
    for(const auto& net : board.nets){
        if(!HasComponentPin(net, componentId)){
            continue;
        }
        if(HasCopper(board, net.id)){
            return EditError("元件所属网络存在铜几何，不能删除元件");
        }
        if(std::all_of(net.pins.begin(), net.pins.end(), [componentId](const PinRef& pin){
            return pin.componentId == componentId;
        })){
            result.removedIds.push_back(net.id);
        }else{
            result.updatedIds.push_back(net.id);
        }
    }

    // 只删除本次移除引脚后变空的网络。
    for(auto& net : board.nets){
        auto removedPins = std::remove_if(net.pins.begin(), net.pins.end(), [componentId](const PinRef& pin){
            return pin.componentId == componentId;
        });
        net.pins.erase(removedPins, net.pins.end());
    }
    auto emptyNets = std::remove_if(board.nets.begin(), board.nets.end(), [&result](const Net& net){
        const auto firstRemovedNet = result.removedIds.begin() + 1;
        return net.pins.empty()
            && std::find(firstRemovedNet, result.removedIds.end(), net.id) != result.removedIds.end();
    });
    board.nets.erase(emptyNets, board.nets.end());
    board.components.erase(component);
    result.success = true;
    return result;
}

// -----------------------------------------------------------------------------
// 自动布局
// 按选中顺序计算各行摆放位置。用临时元件副本检查边界、间距和已有布线，整批通过后才替换原位置。
// -----------------------------------------------------------------------------

// 从给定起点依选中顺序排成数行。
// 每个新位置都要检查板框和未选中的元件，全部能放下才更新 Board。
EditResult BoardEditorService::AutoLayout(
    Board& board,
    const std::vector<ObjectId>& componentIds,
    const LayoutOptions& options
) const
{
    double x = options.startPosition.x;
    double y = options.startPosition.y;

    double rowHeight = 0.0;
    std::size_t column = 0;

    // 在副本里试摆。后面的元件越界或撞到固定元件时，前面摆好的元件也留在原位。
    std::vector<ComponentInstance> candidates = board.components;
    EditResult result;
    if(options.columns == 0 || !Finite(options.startPosition)
        || !std::isfinite(options.horizontalSpacing) || !std::isfinite(options.verticalSpacing)
        || !std::isfinite(board.rules.componentSpacing) || board.rules.componentSpacing < 0.0){
        return EditError("布局起点、间距或列数无效");
    }
    if(options.horizontalSpacing < board.rules.componentSpacing
        || options.verticalSpacing < board.rules.componentSpacing){
        return EditError("布局间距过小");
    }
    std::unordered_set<ObjectId> boardIds;
    for(const auto& component : board.components){
        if(component.id == InvalidId || !boardIds.insert(component.id).second){
            return EditError("板上存在无效或重复的元件 ID");
        }
    }
    std::unordered_set<ObjectId> selectedIds(
        componentIds.begin(),
        componentIds.end()
    );
    if(selectedIds.size() != componentIds.size()){
        return EditError("存在重复的元件ID");
    }
    // 保存临时位置。每行按宽度向右放置，下一行从本行最高的元件上方开始。
    for(ObjectId id : componentIds){
        if(column == options.columns){
            x = options.startPosition.x;
            y += rowHeight + options.verticalSpacing;
            rowHeight = 0.0;
            column = 0;
        }
        const Bounds bounds = GetComponentBounds(board, id);
        if(!bounds.valid){
            return EditError("无法获取元件包围盒");
        }
        const double dx = x - bounds.minX;
        const double dy = y - bounds.minY;

        Bounds newBounds = bounds;
        newBounds.minX += dx;
        newBounds.maxX += dx;
        newBounds.minY += dy;
        newBounds.maxY += dy;
        if(!Finite({newBounds.minX, newBounds.minY}) || !Finite({newBounds.maxX, newBounds.maxY})){
            return EditError("布局坐标计算异常");
        }

        if(!FitsBoard(board, newBounds, board.rules.boardEdgeClearance)){
            return EditError("自动布局导致元件越界");
        }
        // 已选中的元件按行列间距摆放；未选中的不动，逐个检查它们原来的范围。
        for(const auto& other : board.components){
            if(selectedIds.count(other.id) != 0){
                continue;
            }
            const Bounds otherBounds = GetComponentBounds(board, other.id);
            if(!otherBounds.valid){
                return EditError("无法获取其他元件包围盒");
            }
            if(BoundsConflict(newBounds, otherBounds, board.rules.componentSpacing)){
                return EditError("自动布局与其他元件发生碰撞");
            }
        }
        if(dx != 0.0 || dy != 0.0){
            for(const auto& net : board.nets){
                if(HasComponentPin(net, id) && HasCopper(board, net.id)){
                    return EditError("已布线元件不能参与移动");
                }
            }
            auto candidate = std::find_if(candidates.begin(), candidates.end(),
                [id](const ComponentInstance& component){ return component.id == id; });
            candidate->position.x += dx;
            candidate->position.y += dy;
            if(!Finite(candidate->position)){
                return EditError("布局坐标计算异常");
            }
            result.updatedIds.push_back(id);
        }
        x += bounds.maxX - bounds.minX + options.horizontalSpacing;
        rowHeight = (std::max)(rowHeight, bounds.maxY - bounds.minY);
        ++column;
    }
    // 所有临时位置都算好后再检查铜，已选元件的旧位置不参与检查。
    if(const char* error = CheckPlacedCopper(*this, board, candidates, result.updatedIds)){
        return EditError(error);
    }
    board.components = std::move(candidates);

    result.success = true;
    return result;

}

// -----------------------------------------------------------------------------
// 网络与引脚归属
// 创建、合并引脚归属或删除网络记录。这些操作只处理哪些引脚应该接在一起，实际导通情况由后面的铜连通检查提供。
// -----------------------------------------------------------------------------

// 录入待连接的引脚清单。
// 先检查名称、引脚存在性、重复项和已有归属，再一次写入网络。
EditResult BoardEditorService::AddNet(
    Board& board,
    const std::string& name,
    const std::vector<PinRef>& pins
) const
{
    if(name.empty()){
        return EditError("网络名称不能为空");
    }
    for(const auto& net : board.nets){
        if(net.name == name){
            return EditError("网络名称重复");
        }
    }
    if(pins.empty()){
        return EditError("网络至少需要一个引脚");
    }
    for(auto pin = pins.begin(); pin != pins.end(); ++pin){
        if(!PinExists(*this, board, *pin)){
            return EditError("引脚不存在");
        }
        if(std::find(pins.begin(), pin, *pin) != pin){
            return EditError("网络中存在重复引脚");
        }
        if(GetPinNet(board, *pin) != InvalidId){
            return EditError("引脚已归属其他网络");
        }
    }
    if(!CanAllocateId(board)){
        return EditError("无可用对象ID");
    }

    if(const char* error = CheckPinAssignment(*this, board, pins, board.nextId)){
        return EditError(error);
    }
    Net net{board.nextId, name, pins};
    EditResult result;
    result.createdIds.push_back(net.id);
    board.nets.push_back(std::move(net));
    board.nextId++;
    result.success = true;
    return result;
}

// 用于把两个引脚归到一起。
// 根据它们当前的归属决定新建网络、追加引脚，或在已有归属冲突时拒绝操作。
EditResult BoardEditorService::ConnectPins(Board& board, const PinRef& first, const PinRef& second) const
{
    if(first == second){
        return EditError("不能将引脚连接到自身");
    }
    if(!PinExists(*this, board, first) || !PinExists(*this, board, second)){
        return EditError("引脚不存在");
    }

    const ObjectId firstNet = GetPinNet(board, first);
    const ObjectId secondNet = GetPinNet(board, second);
    // 两端都未入网时生成新名字；只有一端已入网时保留已有网络的名称和 ID。
    if(firstNet == InvalidId && secondNet == InvalidId){
        // 从待分配 ID 开始选取名称，避开用户已使用的同名网络。
        ObjectId suffix = board.nextId;
        std::string name = "Net_" + std::to_string(suffix);
        while(std::any_of(board.nets.begin(), board.nets.end(), [&name](const Net& net){
            return net.name == name;
        })){
            if(suffix == (std::numeric_limits<ObjectId>::max)()){
                return EditError("无法生成唯一的网络名称");
            }
            name = "Net_" + std::to_string(++suffix);
        }
        return AddNet(board, name, {first, second});
    }
    if(firstNet != InvalidId && secondNet != InvalidId){
        if(firstNet != secondNet){
            return EditError("两个引脚已归属不同网络");
        }
        EditResult result;
        result.success = true;
        return result;
    }

    const ObjectId netId = firstNet != InvalidId ? firstNet : secondNet;
    const PinRef& pin = firstNet == InvalidId ? first : second;
    for(auto& net : board.nets){
        if(net.id == netId){
            if(const char* error = CheckPinAssignment(*this, board, {pin}, netId)){
                return EditError(error);
            }
            EditResult result;
            result.updatedIds.push_back(netId);
            net.pins.push_back(pin);
            result.success = true;
            return result;
        }
    }
    return EditError("网络不存在");
}

// 网络 ID 仍被铜对象引用时拒绝删除，避免留下一段查不到归属的走线或一块查不到归属的覆铜。
EditResult BoardEditorService::RemoveNet(Board& board, ObjectId netId) const
{
    auto net = std::find_if(board.nets.begin(), board.nets.end(),
        [netId](const Net& item){ return item.id == netId; });
    if(netId == InvalidId || net == board.nets.end()){
        return EditError("网络不存在");
    }
    if(HasCopper(board, netId)){
        return EditError("网络存在铜几何引用，不能删除");
    }

    EditResult result;
    result.removedIds.push_back(netId);
    board.nets.erase(net);
    result.success = true;
    return result;
}

// -----------------------------------------------------------------------------
// 铜形状、接触与安全间距
// 把焊盘、走线、过孔和覆铜换成统一的板上形状。电气接触看是否有共同铜层并碰到铜，避让检查还要考虑铜宽、钻孔和间距。
// -----------------------------------------------------------------------------

namespace
{
constexpr double GeometryTolerance = 1e-9;

bool IsCopper(Layer layer)
{
    return layer == Layer::F_Cu || layer == Layer::B_Cu;
}

// 用两个二进制位分别表示正铜和反铜。
// 按位与为零表示没有共同铜层，带孔铜对象可同时占两位。
unsigned CopperMask(Layer layer)
{
    return layer == Layer::F_Cu ? 1u : layer == Layer::B_Cu ? 2u : 0u;
}

bool NonNegative(double value)
{
    // 给距离计算保留足够的范围，异常大的文件坐标不会导致中间结果溢出。
    return value >= 0.0 && value <= 1e100;
}

bool ValidPoint(Point2D p)
{
    return NonNegative(std::abs(p.x)) && NonNegative(std::abs(p.y));
}

double Distance(Point2D a, Point2D b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

// 用叉积的正负判断点在有向线段哪一侧。
// 两条线段各自跨过对方的延长线时，它们在中间交叉。
double Cross(Point2D a, Point2D b, Point2D p)
{
    return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

double PointSegmentDistance(Point2D p, Point2D a, Point2D b)
{
    const double dx = b.x - a.x;
    const double dy = b.y - a.y;
    const double length = std::hypot(dx, dy);
    if(length == 0.0){
        return Distance(p, a);
    }
    // 把点投影到直线上，再把投影限制在线段两端之间。
    const double t = std::clamp((p.x - a.x) * (dx / length) + (p.y - a.y) * (dy / length),
                                0.0, length);
    return Distance(p, {a.x + t * (dx / length), a.y + t * (dy / length)});
}

bool Opposite(double a, double b)
{
    return (a < 0.0 && b > 0.0) || (a > 0.0 && b < 0.0);
}

// 交叉的线段距离是零。
// 其余情况比较四个端点到对方线段的距离，也能覆盖平行和共线的线段。
double SegmentDistance(Point2D a, Point2D b, Point2D c, Point2D d)
{
    if(Opposite(Cross(a, b, c), Cross(a, b, d)) && Opposite(Cross(c, d, a), Cross(c, d, b))){
        return 0.0;
    }
    // 端点在线段上时，这里也会得到 0，包括 T 形接触和共线重叠。
    return (std::min)({PointSegmentDistance(a, c, d), PointSegmentDistance(b, c, d),
                       PointSegmentDistance(c, a, b), PointSegmentDistance(d, a, b)});
}

bool InsidePolygon(Point2D p, const std::vector<Point2D>& vertices)
{
    // 从该点水平向右数边界交点。每跨过一条边就在区域内外切换一次。
    bool inside = false;
    for(std::size_t i = 0, j = vertices.size() - 1; i < vertices.size(); j = i++){
        const auto& a = vertices[j];
        const auto& b = vertices[i];
        if((a.y > p.y) != (b.y > p.y)
            && p.x < a.x + ((p.y - a.y) / (b.y - a.y)) * (b.x - a.x)){
            inside = !inside;
        }
    }
    return inside;
}

// 把铜的外轮廓写成点、线段或实心多边形，再向外加上半径。
// 圆是点加半径，走线是线段加半线宽，圆角矩形是内缩矩形加圆角半径。
struct CopperShape
{
    std::vector<Point2D> core; // 一个点、线段的两个端点，或多边形按边界排列的顶点
    double radius;    // 从 core 向外扩的距离，走线是半线宽
    double hole;      // 钻孔半径，实心形状为 0
    unsigned layers;  // 正面与背面的铜层标记，可同时占两层
    ObjectId netId;
    double clearance;
    Bounds bounds;
    ObjectId componentId = InvalidId; // 走线、过孔和覆铜没有所属元件
    std::string padNumber;            // 普通封装铜图元没有焊盘编号
};

// 统一预先算好铜外接矩形。
// 之后每次布线检查都可先比较矩形，再决定是否计算精确的距离。
CopperShape MakeShape(std::vector<Point2D> core, double radius, double hole,
                      unsigned layers, ObjectId netId, double clearance = 0.0)
{
    Bounds bounds;
    for(Point2D point : core){
        Include(bounds, point);
    }
    bounds.minX -= radius;
    bounds.minY -= radius;
    bounds.maxX += radius;
    bounds.maxY += radius;
    return {std::move(core), radius, hole, layers, netId, clearance, bounds, InvalidId, {}};
}

std::vector<Point2D> Rectangle(Point2D center, double halfWidth, double halfHeight, double angle)
{
    std::vector<Point2D> corners{{-halfWidth, -halfHeight}, {halfWidth, -halfHeight},
                                 {halfWidth, halfHeight}, {-halfWidth, halfHeight}};
    for(auto& corner : corners){
        corner = Rotate(corner, angle);
        corner.x += center.x;
        corner.y += center.y;
    }
    return corners;
}

CopperShape Shape(const Track& track)
{
    return MakeShape({track.start, track.end}, track.width / 2, 0.0, CopperMask(track.layer), track.netId);
}

CopperShape Shape(const Via& via)
{
    return MakeShape({via.position}, via.diameter / 2, via.drill / 2, 3, via.netId);
}

CopperShape Shape(const CopperPour& pour)
{
    return MakeShape(pour.boundary, 0.0, 0.0, CopperMask(pour.layer), pour.netId, pour.clearance);
}

CopperShape Shape(const PadWorld& pad)
{
    unsigned layers = 0;
    for(Layer layer : pad.copperLayers){
        layers |= CopperMask(layer);
    }
    const double hole = pad.kind == PadKind::ThroughHole ? pad.drill / 2 : 0.0;
    if(pad.shape == PadShape::Circle){
        return MakeShape({pad.position}, pad.width / 2, hole, layers, pad.netId, pad.clearance);
    }
    const double corner = pad.shape == PadShape::RoundedRect ? (std::min)(pad.width, pad.height) / 4 : 0.0;
    return MakeShape(Rectangle(pad.position, pad.width / 2 - corner, pad.height / 2 - corner, pad.rotation),
                           corner, hole, layers, pad.netId, pad.clearance);
}

// 比较扩边之前的点、中心线或多边形。
// 调用者根据两边各自的半径，把这个结果用于接触或间距检查。
double CoreDistance(const std::vector<Point2D>& a, const std::vector<Point2D>& b)
{
    // 一块铜可能完全位于覆铜内部，此时边界虽然没相交，两者的距离仍是 0。
    if((a.size() > 2 && InsidePolygon(b.front(), a)) || (b.size() > 2 && InsidePolygon(a.front(), b))){
        return 0.0;
    }
    // 点当成两端重合的线段，线段只检查一条边，多边形则要检查首尾闭合的每条边。
    const auto edgeCount = [](std::size_t size){ return size < 3 ? std::size_t{1} : size; };
    double minimum = (std::numeric_limits<double>::infinity)();
    for(std::size_t i = 0; i < edgeCount(a.size()); ++i){
        for(std::size_t j = 0; j < edgeCount(b.size()); ++j){
            minimum = (std::min)(minimum, SegmentDistance(a[i], a[(i + 1) % a.size()],
                                                          b[j], b[(j + 1) % b.size()]));
            if(minimum <= GeometryTolerance){
                return minimum;
            }
        }
    }
    return minimum;
}

Point2D HoleCenter(const CopperShape& shape)
{
    // 带钻孔的形状只有圆和中心对称的矩形焊盘。
    if(shape.core.size() == 1){
        return shape.core.front();
    }
    return {(shape.core[0].x + shape.core[2].x) / 2, (shape.core[0].y + shape.core[2].y) / 2};
}

// 判断整个对象是否落在另一个对象的钻孔内部。
// 伸到孔边的铜仍可能接到孔周围的铜环。
bool InsideHole(const CopperShape& shape, const CopperShape& drilled)
{
    if(drilled.hole <= 0.0){
        return false;
    }
    const Point2D center = HoleCenter(drilled);
    // 离孔中心最远的点可以从各顶点和向外扩的半径求出。
    return std::all_of(shape.core.begin(), shape.core.end(), [&](Point2D p){
        return Distance(p, center) + shape.radius < drilled.hole - GeometryTolerance;
    });
}

// 给连通性查询使用。
// 先检查是否在同一铜层，再比较铜外轮廓与钻孔，边缘相接也算接通。
bool CopperTouches(const CopperShape& a, const CopperShape& b)
{
    // 没有共同铜层时，板上的投影即使重叠也不会接通。外接矩形只用于提前排除。
    if((a.layers & b.layers) == 0 || !BoundsConflict(a.bounds, b.bounds, GeometryTolerance)
        || CoreDistance(a.core, b.core) > a.radius + b.radius + GeometryTolerance){
        return false;
    }
    // 钻孔完整地位于外轮廓内。若对方伸出孔外，接触处至少到达孔边的铜。
    // 两个带孔的外轮廓都是凸形，外边界相交或一方在另一方内部，仍可用同一检查。
    return !InsideHole(a, b) && !InsideHole(b, a);
}

// 检查铜层、端点和线宽。
// 只有一点的走线无法表示有效线段，制作圆形铜对象时应使用对应类型。
bool ValidTrack(const Track& track)
{
    return IsCopper(track.layer) && ValidPoint(track.start) && ValidPoint(track.end)
        && NonNegative(track.width) && track.width > 0.0
        && Distance(track.start, track.end) > GeometryTolerance;
}

// 孔径必须为正且比外径小。
// 钻孔和外边缘之间要留出铜，才能让正反层通过这个过孔连通。
bool ValidVia(const Via& via)
{
    return ValidPoint(via.position) && NonNegative(via.diameter) && via.drill > 0.0
        && via.drill < via.diameter;
}

bool ValidPad(const PadWorld& pad)
{
    return ValidPoint(pad.position) && NonNegative(pad.width) && NonNegative(pad.height)
        && NonNegative(pad.clearance)
        && (pad.shape != PadShape::Circle || pad.drill < pad.width)
        && !pad.copperLayers.empty();
}

// 覆铜顶点按边界顺序给出，最后一条边自动回到第一点。
// 面积为零或边界自相交时无法确定有效铜区。
bool ValidPour(const CopperPour& pour)
{
    const auto& v = pour.boundary;
    if(!IsCopper(pour.layer) || !NonNegative(pour.clearance) || v.size() < 3
        || !std::all_of(v.begin(), v.end(), ValidPoint)){
        return false;
    }
    // 排除零长度、沿原边折返和相交的边。相邻边共用一个端点是正常的。
    double twiceArea = 0.0;
    for(std::size_t i = 0; i < v.size(); ++i){
        const std::size_t next = (i + 1) % v.size();
        const std::size_t after = (i + 2) % v.size();
        if(Distance(v[i], v[next]) <= GeometryTolerance
            || PointSegmentDistance(v[i], v[next], v[after]) <= GeometryTolerance
            || PointSegmentDistance(v[after], v[i], v[next]) <= GeometryTolerance){
            return false;
        }
        twiceArea += Cross(v[0], v[i], v[next]);
        for(std::size_t j = i + 2; j < v.size(); ++j){
            if((j + 1) % v.size() != i
                && SegmentDistance(v[i], v[next], v[j], v[(j + 1) % v.size()]) <= GeometryTolerance){
                return false;
            }
        }
    }
    return std::abs(twiceArea) > GeometryTolerance * GeometryTolerance;
}

bool ValidBoardRules(const Board& board)
{
    return NonNegative(board.width) && NonNegative(board.height)
        && board.width > 0.0 && board.height > 0.0
        && NonNegative(board.rules.clearance) && NonNegative(board.rules.boardEdgeClearance);
}

// 把板上可挡住新走线的铜整理成同一种形状。
// 无网络铜和普通封装铜图元也要加入，避免布线穿过它们。
bool CollectCopper(const BoardEditorService& editor, const Board& board, std::vector<CopperShape>& copper,
                   const std::vector<ComponentInstance>* placements = nullptr)
{
    for(const auto& component : placements ? *placements : board.components){
        const auto* footprint = editor.GetFootprint(board, component.footprintId);
        if(footprint == nullptr || !ValidPose(component)){
            return false;
        }
        for(const auto& item : footprint->footprint.items){
            if(!item){
                return false;
            }
            if(const auto* pad = dynamic_cast<const PadItem*>(item.get())){
                const auto world = PadOnBoard(component, *pad, editor.GetPinNet(board, {component.id, pad->number}));
                if(!world || !ValidPad(*world)){
                    return false;
                }
                copper.push_back(Shape(*world));
                copper.back().componentId = component.id;
                copper.back().padNumber = pad->number;
                continue;
            }
            const auto* graphic = dynamic_cast<const GraphicItem*>(item.get());
            if(graphic == nullptr || !IsCopper(graphic->layer)){
                continue;
            }
            const auto layer = LayerOnBoard(component.side, graphic->layer);
            if(!layer || !graphic->Validate()){
                return false;
            }
            const unsigned layers = CopperMask(*layer);
            if(const auto* line = dynamic_cast<const LineItem*>(graphic)){
                const auto a = ToBoard(component, line->start);
                const auto b = ToBoard(component, line->end);
                if(!a || !b || !ValidPoint(*a) || !ValidPoint(*b) || !NonNegative(line->lineWidth)){
                    return false;
                }
                copper.push_back(MakeShape({*a, *b}, line->lineWidth / 2, 0.0, layers, InvalidId));
                copper.back().componentId = component.id;
                continue;
            }
            // 曲线、空心图元和文字用外接矩形避让，避免漏掉实际铜边。
            const Bounds bounds = BoardBounds(component, ItemBounds(*item));
            if(!bounds.valid || !ValidPoint({bounds.minX, bounds.minY})
                || !ValidPoint({bounds.maxX, bounds.maxY})){
                return false;
            }
            copper.push_back(MakeShape({{bounds.minX, bounds.minY}, {bounds.maxX, bounds.minY},
                                         {bounds.maxX, bounds.maxY}, {bounds.minX, bounds.maxY}},
                                        0.0, 0.0, layers, InvalidId));
            copper.back().componentId = component.id;
        }
    }
    for(const auto& track : board.tracks){
        if(!ValidTrack(track)){ return false; }
        copper.push_back(Shape(track));
    }
    for(const auto& via : board.vias){
        if(!ValidVia(via)){ return false; }
        copper.push_back(Shape(via));
    }
    for(const auto& pour : board.copperPours){
        if(!ValidPour(pour)){ return false; }
        copper.push_back(Shape(pour));
    }
    return true;
}

// 给新铜的间距检查使用。
// 异网按设计规则避让，同网允许铜接触，但仍需检查落入孔内和重复钻孔。
bool CopperConflict(const CopperShape& candidate, const CopperShape& existing, double clearance)
{
    if((candidate.layers & existing.layers) == 0){
        return false;
    }
    if(candidate.netId == InvalidId || candidate.netId != existing.netId){
        // 间距从外轮廓量，异网不能借钻孔穿到对方的铜环里。
        const double gap = (std::max)({clearance, candidate.clearance, existing.clearance});
        return BoundsConflict(candidate.bounds, existing.bounds, gap + GeometryTolerance)
            && CoreDistance(candidate.core, existing.core) - candidate.radius - existing.radius
                < (std::max)(gap - GeometryTolerance, GeometryTolerance);
    }
    if(InsideHole(candidate, existing) || InsideHole(existing, candidate)){
        return true;
    }
    if(candidate.hole > 0.0 && existing.hole > 0.0){
        // 同一网络也不能在已有的钻孔或孔边铜环上再钻一个孔。
        return CoreDistance({HoleCenter(candidate)}, existing.core)
                   <= candidate.hole + existing.radius + GeometryTolerance
            || CoreDistance({HoleCenter(existing)}, candidate.core)
                   <= existing.hole + candidate.radius + GeometryTolerance;
    }
    return false;
}

// 使用整板的新姿态，只对本次移动或新增的铜检查与其他对象的关系。
const char* CheckPlacedCopper(const BoardEditorService& editor, const Board& board,
    const std::vector<ComponentInstance>& placements, const std::vector<ObjectId>& changedIds)
{
    if(changedIds.empty()){
        return nullptr;
    }
    std::vector<CopperShape> copper;
    if(!NonNegative(board.rules.clearance) || !CollectCopper(editor, board, copper, &placements)){
        return "无法检查元件铜间距：设计规则或铜几何无效";
    }
    const std::unordered_set<ObjectId> changed(changedIds.begin(), changedIds.end());
    for(const auto& candidate : copper){
        if(changed.count(candidate.componentId) == 0){
            continue;
        }
        for(const auto& other : copper){
            if(candidate.componentId == other.componentId){
                continue; // 封装内部的铜随元件整体移动，相对位置不变。
            }
            // 允许未入网的焊盘暂时靠在一起，建网时再检查明确的网络归属。
            if(!candidate.padNumber.empty() && !other.padNumber.empty()
                && candidate.netId == InvalidId && other.netId == InvalidId){
                continue;
            }
            if(CopperConflict(candidate, other, board.rules.clearance)){
                return "元件铜几何与已有铜冲突或安全间距不足";
            }
        }
    }
    return nullptr;
}

// 先在临时列表里给所有待加入的焊盘设置同一个网络，再比较外部铜。
const char* CheckPinAssignment(const BoardEditorService& editor, const Board& board,
    const std::vector<PinRef>& pins, ObjectId netId)
{
    std::vector<CopperShape> copper;
    if(!NonNegative(board.rules.clearance) || !CollectCopper(editor, board, copper)){
        return "无法检查引脚入网：设计规则或铜几何无效";
    }
    std::vector<std::size_t> assigned;
    for(std::size_t i = 0; i < copper.size(); ++i){
        auto& shape = copper[i];
        if(!shape.padNumber.empty()
            && std::find(pins.begin(), pins.end(), PinRef{shape.componentId, shape.padNumber}) != pins.end()){
            shape.netId = netId;
            assigned.push_back(i);
        }
    }
    for(const auto index : assigned){
        for(const auto& other : copper){
            // 接触的未入网焊盘要一起加入，避免一个悬空焊盘先后搭到两个网络上。
            if(other.netId == netId){
                continue;
            }
            if(CopperConflict(copper[index], other, board.rules.clearance)){
                return "引脚入网会与其他铜短接或违反安全间距";
            }
        }
    }
    return nullptr;
}

// 先检查铜外缘离板边的距离，再逐个比较已有铜。
// 在任一处发生冲突时，该搜索步或候选对象就不能使用。
bool LegalShape(const Board& board, const CopperShape& shape, const std::vector<CopperShape>& copper)
{
    if(!FitsBoard(board, shape.bounds, board.rules.boardEdgeClearance)){
        return false;
    }
    for(const auto& existing : copper){
        if(CopperConflict(shape, existing, board.rules.clearance)){
            return false;
        }
    }
    return true;
}

// -----------------------------------------------------------------------------
// 电气连通分组
// 先收集同一网络的铜，再用并查集合并已经接触的对象。结果按引脚分组，供画飞线、校验候选路径和整网布线使用。
// -----------------------------------------------------------------------------

std::size_t FindRoot(std::vector<std::size_t>& parent, std::size_t x)
{
    // 查找所在组，并把经过的节点连到更靠近组根的位置。
    while(parent[x] != x){
        parent[x] = parent[parent[x]];
        x = parent[x];
    }
    return x;
}

// 把两个已接触对象的组根接在一起。
// 已经属于同一组时无须再次合并。
void UnionSets(std::vector<std::size_t>& parent, std::size_t a, std::size_t b)
{
    const std::size_t rootA = FindRoot(parent, a);
    const std::size_t rootB = FindRoot(parent, b);
    if(rootA != rootB){
        parent[rootB] = rootA;
    }
}

// 收集一个网络的焊盘、走线、过孔和覆铜。
// 传入 route 时，把候选铜放进同一张临时列表一起检查。
std::optional<NetConnectivity> ComputeConnectivity(const BoardEditorService& editor,
    const Board& board, const Net& net, const RouteDraft* route = nullptr)
{
    // 每个铜对象用 shapes 里的下标参加并查集。先放焊盘，最后可按引脚顺序取回分组。
    std::vector<CopperShape> shapes;
    for(const auto& pin : net.pins){
        const auto pad = editor.GetPadWorld(board, pin);
        if(!pad || !ValidPad(*pad) || pad->netId != net.id){
            return std::nullopt;
        }
        shapes.push_back(Shape(*pad));
    }
    // 记住哪些下标是本次新增的铜，最后可检查有没有脱离起点连通组的候选对象。
    std::vector<std::size_t> draftIndices;
    const auto addObjects = [&](const auto& objects, bool fromDraft){
        for(const auto& object : objects){
            if(object.netId == net.id){
                if(fromDraft){
                    draftIndices.push_back(shapes.size());
                }
                shapes.push_back(Shape(object));
            }
        }
    };
    for(const auto& track : board.tracks){
        if(track.netId == net.id && !ValidTrack(track)){ return std::nullopt; }
    }
    for(const auto& via : board.vias){
        if(via.netId == net.id && !ValidVia(via)){ return std::nullopt; }
    }
    for(const auto& pour : board.copperPours){
        if(pour.netId == net.id && !ValidPour(pour)){ return std::nullopt; }
    }
    addObjects(board.tracks, false);
    if(route){ addObjects(route->tracks, true); }
    addObjects(board.vias, false);
    if(route){ addObjects(route->vias, true); }
    addObjects(board.copperPours, false);

    // 文件中可能有完全落在孔内的焊盘或短走线，它们不能借其他铜连通。
    std::vector<bool> inDrill(shapes.size(), false);
    for(const auto& drilled : shapes){
        if(drilled.hole <= 0.0){
            continue;
        }
        for(std::size_t i = 0; i < shapes.size(); ++i){
            if((shapes[i].layers & drilled.layers) != 0 && InsideHole(shapes[i], drilled)){
                inDrill[i] = true;
            }
        }
    }
    // 每个对象起初自成一组。两块铜接触时合并它们的组，间接相连的对象也会归到一起。
    std::vector<std::size_t> parent(shapes.size());
    for(std::size_t i = 0; i < parent.size(); ++i){
        parent[i] = i;
        if(inDrill[i]){
            continue;
        }
        for(std::size_t j = 0; j < i; ++j){
            if(!inDrill[j] && CopperTouches(shapes[i], shapes[j])){
                UnionSets(parent, i, j);
            }
        }
    }
    if(route){
        // 候选走线和过孔也必须接到起点所在的组，避免保存悬空的一段铜。
        const auto start = std::find(net.pins.begin(), net.pins.end(), route->start);
        if(start == net.pins.end()){
            return std::nullopt;
        }
        const auto root = FindRoot(parent, static_cast<std::size_t>(start - net.pins.begin()));
        for(auto index : draftIndices){
            if(FindRoot(parent, index) != root){
                return std::nullopt;
            }
        }
    }

    // 画布只需要知道哪些引脚已经接通。用各组的根编号把焊盘装进对应列表。
    NetConnectivity result;
    result.netId = net.id;
    std::unordered_map<std::size_t, std::size_t> groupIndex;
    for(std::size_t i = 0; i < net.pins.size(); ++i){
        const std::size_t root = FindRoot(parent, i);
        const auto group = groupIndex.emplace(root, result.connectedGroups.size());
        if(group.second){
            result.connectedGroups.emplace_back();
        }
        result.connectedGroups[group.first->second].push_back(net.pins[i]);
    }
    return result;
}

// 连通组里的引脚可以隔着多段铜相连。
// 只要找到包含 start 的组，就在这个组里查找 end。
bool PinsConnected(const NetConnectivity& connectivity, const PinRef& start, const PinRef& end)
{
    for(const auto& group : connectivity.connectedGroups){
        if(std::find(group.begin(), group.end(), start) != group.end()){
            return std::find(group.begin(), group.end(), end) != group.end();
        }
    }
    return false;
}
}

std::optional<NetConnectivity> BoardEditorService::GetNetConnectivity(const Board& board, ObjectId netId) const
{
    const auto* net = GetNet(board, netId);
    return net ? ComputeConnectivity(*this, board, *net) : std::nullopt;
}

// -----------------------------------------------------------------------------
// 铜对象编辑与候选路径提交
// 在这里增删覆铜、删除走线和过孔，以及校验和提交路径。候选铜先与板上铜及路径内其他对象比较，通过后才正式分配 ID。
// -----------------------------------------------------------------------------

// 按对象 ID 删除单段走线。
// 之后查询连通性时会重新检查剩余的铜，原来接通的两个引脚可能分开。
EditResult BoardEditorService::RemoveTrack(Board& board, ObjectId trackId) const
{
    auto track = std::find_if(board.tracks.begin(), board.tracks.end(),
        [trackId](const Track& item){ return item.id == trackId; });
    if(trackId == InvalidId || track == board.tracks.end()){
        return EditError("走线不存在");
    }

    EditResult result;
    result.removedIds.push_back(trackId);
    board.tracks.erase(track);
    result.success = true;
    return result;
}

// 按对象 ID 删除过孔。
// 一处过孔被拆除后，两面的铜是否仍连通取决于板上有没有其他连接。
EditResult BoardEditorService::RemoveVia(Board& board, ObjectId viaId) const
{
    auto via = std::find_if(board.vias.begin(), board.vias.end(),
        [viaId](const Via& item){ return item.id == viaId; });
    if(viaId == InvalidId || via == board.vias.end()){
        return EditError("过孔不存在");
    }

    EditResult result;
    result.removedIds.push_back(viaId);
    board.vias.erase(via);
    result.success = true;
    return result;
}

// 删除指定覆铜后，原先经由该铜区连接的引脚可能分开。
// 画布可重新查询连通组刷新飞线。
EditResult BoardEditorService::RemoveCopperPour(Board& board, ObjectId pourId) const
{
    const auto pour = std::find_if(board.copperPours.begin(), board.copperPours.end(),
        [pourId](const CopperPour& item){ return item.id == pourId; });
    if(pourId == InvalidId || pour == board.copperPours.end()){
        return EditError("覆铜区域不存在");
    }
    EditResult result;
    result.removedIds.push_back(pourId);
    board.copperPours.erase(pour);
    result.success = true;
    return result;
}

// 先校验多边形和网络，再按实体铜区检查板框与间距。
// 没有自动挖空处理，碰到障碍就返回失败。
EditResult BoardEditorService::AddCopperPour(Board& board, const CopperPour& draft) const
{
    if(draft.id != InvalidId || (draft.netId != InvalidId && !GetNet(board, draft.netId))){
        return EditError("覆铜 ID 或网络无效");
    }
    if(!ValidBoardRules(board) || !ValidPour(draft)){
        return EditError("板框、设计规则或覆铜多边形无效");
    }
    std::vector<CopperShape> copper;
    if(!CollectCopper(*this, board, copper) || !LegalShape(board, Shape(draft), copper)){
        return EditError("覆铜超出板框或与已有铜间距不足");
    }
    if(!CanAllocateId(board)){
        return EditError("无可用对象ID");
    }
    CopperPour pour = draft;
    pour.id = board.nextId;
    EditResult result;
    result.createdIds.push_back(pour.id);
    board.copperPours.push_back(std::move(pour));
    ++board.nextId;
    result.success = true;
    return result;
}

// 手动预览和自动布线共用这个入口。
// 逐段检查尺寸、图层和间距，最后确认新增对象能把两端实际接通。
EditResult BoardEditorService::ValidateRoute(const Board& board, const RouteDraft& route) const
{
    const auto* net = GetNet(board, route.netId);
    if(net == nullptr || route.start == route.end || GetPinNet(board, route.start) != net->id
        || GetPinNet(board, route.end) != net->id){
        return EditError("起点和终点必须是同一网络中的不同引脚");
    }
    if(!ValidBoardRules(board)){
        return EditError("板框或布线规则无效");
    }
    std::vector<CopperShape> copper;
    if(!CollectCopper(*this, board, copper)){
        return EditError("已有铜几何无效");
    }
    // 每检查完一段就把它加入临时列表，让后面的走线和过孔也能检查它。
    for(const auto& track : route.tracks){
        if(track.id != InvalidId || track.netId != net->id || !ValidTrack(track)
            || !LegalShape(board, Shape(track), copper)){
            return EditError("候选走线参数无效、超出板框或铜间距不足");
        }
        copper.push_back(Shape(track));
    }
    for(const auto& via : route.vias){
        if(via.id != InvalidId || via.netId != net->id || !ValidVia(via)
            || !LegalShape(board, Shape(via), copper)){
            return EditError("候选过孔参数无效、超出板框、钻孔重叠或铜间距不足");
        }
        copper.push_back(Shape(via));
    }
    // 间距合格的候选路径也可能中间断开。把它和已有铜一起计算，确认两端真的接通。
    const auto connectivity = ComputeConnectivity(*this, board, *net, &route);
    if(!connectivity || !PinsConnected(*connectivity, route.start, route.end)){
        return EditError("候选铜几何无法把两个引脚连成一组");
    }
    EditResult result;
    result.success = true;
    return result;
}

// 用户确认路线后调用。
// 重新检查整条候选路径，通过后给每段走线和过孔分配 ID，并保存到板上。
EditResult BoardEditorService::CommitRoute(Board& board, const RouteDraft& route) const
{
    auto result = ValidateRoute(board, route);
    if(!result.success || (route.tracks.empty() && route.vias.empty())){
        return result;
    }
    if(route.tracks.size() > board.tracks.max_size() - board.tracks.size()
        || route.vias.size() > board.vias.max_size() - board.vias.size()
        || route.tracks.size() > result.createdIds.max_size()
        || route.vias.size() > result.createdIds.max_size() - route.tracks.size()){
        return EditError("候选路径包含的对象过多");
    }
    const std::size_t count = route.tracks.size() + route.vias.size();
    if(!CanAllocateId(board, count)){
        return EditError("没有足够的对象 ID 保存路径");
    }

    // 先准备好空间，接下来只追加不含动态数据的走线和过孔，最后更新 nextId。
    result.createdIds.reserve(count);
    board.tracks.reserve(board.tracks.size() + route.tracks.size());
    board.vias.reserve(board.vias.size() + route.vias.size());
    ObjectId id = board.nextId;
    for(auto track : route.tracks){
        track.id = id++;
        result.createdIds.push_back(track.id);
        board.tracks.push_back(track);
    }
    for(auto via : route.vias){
        via.id = id++;
        result.createdIds.push_back(via.id);
        board.vias.push_back(via);
    }
    // 走线和过孔都写入后才记下下一可用编号，失败的校验不会消耗 ID。
    board.nextId = id;
    return result;
}

// -----------------------------------------------------------------------------
// 双层 A* 与整网布线
// 先把焊盘接到可用栅格，再搜索同层走线和跨层过孔。搜索只生成候选路径；布通整个网络的操作负责依次提交并在失败时撤回。
// -----------------------------------------------------------------------------

namespace
{
// x、y 是栅格编号。乘以 gridStep 后才得到板上的 mm 坐标。
struct GridNode
{
    int x;
    int y;
    int layer; // 0 为正铜层，1 为反铜层。同一坐标在两层上是两个搜索节点。
};

struct SearchNode
{
    GridNode position;
    double g; // 从真实起点到这个节点已知的代价
    double f; // g 加上估计的剩余代价，队列按这个值决定先看哪里
};

// 记录从焊盘实际铜面接入栅格的方案。回溯时还需要这个点来画首段或末段线。
struct PadAccess
{
    GridNode node;
    Point2D anchor; // 焊盘中心或铜环上的板坐标
    double cost;   // 接入线段计入正反面偏好后的代价
};

// priority_queue 默认把最大值放前面，这里反过来，让最小预计代价先出队。
struct SearchNodeCompare
{
    bool operator()(const SearchNode& a, const SearchNode& b) const
    {
        return a.f > b.f;
    }
};

std::size_t GetGridIndex(const GridNode& node, int gridWidth, int gridHeight)
{
    // 每层先按行排，再把两层接在同一个数组中，便于按编号找出搜索记录。
    return (static_cast<std::size_t>(node.layer) * gridHeight + node.y) * gridWidth + node.x;
}

// 把数组编号还原成 X、Y 和层号。
// 搜索结果存的是编号，生成板上走线时才需要取回坐标。
GridNode GetGridNode(std::size_t index, int gridWidth, int gridHeight)
{
    const int x = static_cast<int>(index % gridWidth);
    index /= gridWidth;
    return {x, static_cast<int>(index % gridHeight), static_cast<int>(index / gridHeight)};
}

double Heuristic(const GridNode& node, const GridNode& target, double gridStep)
{
    // 曼哈顿距离估计还要在 X、Y 方向走多少，不计障碍和换层。
    return (std::abs(node.x - target.x) + std::abs(node.y - target.y)) * gridStep;
}

// 合并前要同时满足同层、首尾相接、共线且朝同一方向。
// 这样合并后仍覆盖原来的铜。
bool SameDirection(const Track& a, const Track& b)
{
    const double ax = a.end.x - a.start.x;
    const double ay = a.end.y - a.start.y;
    const double bx = b.end.x - b.start.x;
    const double by = b.end.y - b.start.y;
    return a.layer == b.layer && a.end.x == b.start.x && a.end.y == b.start.y
        && ax * by == ay * bx && ax * bx + ay * by > 0.0;
}

// 把回溯得到的一段线加入候选路径。
// 真实焊盘接入点和栅格点重合时，跳过这一段零长度的线。
void AppendTrack(RouteDraft& draft, const Track& track, bool mayMerge)
{
    if(Distance(track.start, track.end) <= GeometryTolerance){
        return;
    }
    if(mayMerge && !draft.tracks.empty() && SameDirection(draft.tracks.back(), track)){
        draft.tracks.back().end = track.end;
        return;
    }
    draft.tracks.push_back(track);
}

bool ValidRouteOptions(const RouteOptions& options)
{
    return NonNegative(options.gridStep) && options.gridStep > GeometryTolerance
        && NonNegative(options.viaPenalty) && IsCopper(options.preferredLayer)
        && options.maxExpandedNodes > 0;
}
}

// 先把两端焊盘接到可用栅格，随后搜索双层路径，最后生成并校验候选铜。
// 此处只返回草稿和统计。
bool BoardEditorService::FindRoute(const Board& board, const PinRef& start, const PinRef& end,
    const RouteOptions& options, RouteDraft& route, std::size_t& expandedNodes, std::string* error) const
{
    route = {};
    expandedNodes = 0;
    if(error){ error->clear(); }
    const auto fail = [error](const char* message){
        if(error){ *error = message; }
        return false;
    };

    const auto startPad = GetPadWorld(board, start);
    const auto endPad = GetPadWorld(board, end);
    if(!startPad || !endPad || !ValidPad(*startPad) || !ValidPad(*endPad)){
        return fail("起始或目标焊盘无效");
    }
    const auto* net = GetNet(board, startPad->netId);
    if(start == end || net == nullptr || endPad->netId != net->id){
        return fail("两个焊盘必须是同一网络中的不同引脚");
    }
    if(!ValidBoardRules(board) || !ValidRouteOptions(options)){
        return fail("板框、设计规则或布线参数无效");
    }
    RouteDraft draft{net->id, start, end, {}, {}};
    const auto connectivity = GetNetConnectivity(board, net->id);
    if(!connectivity){
        return fail("无法读取网络连通情况");
    }
    if(PinsConnected(*connectivity, start, end)){
        route = std::move(draft);
        return true;
    }

    const double step = options.gridStep;
    constexpr std::size_t MaxGridNodes = 2'000'000;
    const double columns = std::floor(board.width / step) + 1;
    const double rows = std::floor(board.height / step) + 1;
    // 在转换成整数和分配数组前检查双层栅格的总大小。
    if(columns * rows * 2.0 > MaxGridNodes || columns < 1.0 || rows < 1.0){
        return fail("栅格过大，请增大栅格间距");
    }
    const int gridWidth = static_cast<int>(columns);
    const int gridHeight = static_cast<int>(rows);
    const std::size_t total = static_cast<std::size_t>(gridWidth) * gridHeight * 2;
    const double width = board.rules.defaultTrackWidth;
    const double diameter = board.rules.defaultViaDiameter;
    const double drill = board.rules.defaultViaDrill;
    if(!NonNegative(width) || width <= 0.0
        || (options.allowVias && !ValidVia({InvalidId, net->id, {}, diameter, drill}))){
        return fail("默认线宽或过孔尺寸无效");
    }
    if(!FitsBoard(board, Shape(*startPad).bounds, 0.0) || !FitsBoard(board, Shape(*endPad).bounds, 0.0)){
        return fail("起始或目标焊盘超出板框");
    }
    std::vector<CopperShape> copper;
    if(!CollectCopper(*this, board, copper)){
        return fail("已有铜几何无效");
    }

    const auto point = [step](const GridNode& node){ return Point2D{node.x * step, node.y * step}; };
    const auto layerOf = [](int layer){ return layer == 0 ? Layer::F_Cu : Layer::B_Cu; };
    const auto indexOf = [gridWidth, gridHeight](const GridNode& node){
        return GetGridIndex(node, gridWidth, gridHeight);
    };
    const auto inGrid = [gridWidth, gridHeight](const GridNode& node){
        return node.x >= 0 && node.x < gridWidth && node.y >= 0 && node.y < gridHeight;
    };
    const int preferred = options.preferredLayer == Layer::F_Cu ? 0 : 1;
    const auto segment = [&](Point2D a, Point2D b, int layer){
        return Track{InvalidId, net->id, a, b, width, layerOf(layer)};
    };
    // 另一层的走线代价略高，用来偏向指定铜层；焊盘所在层和避障条件照常检查。
    const auto weight = [preferred](double length, int layer){
        return layer == preferred ? length : length * 1.001;
    };
    const auto accessNodes = [&](const PadWorld& pad){
        std::vector<PadAccess> nodes;
        std::vector<Point2D> anchors{pad.position};
        const auto padShape = Shape(pad);
        if(pad.kind == PadKind::ThroughHole){
            // 大孔的中心附近没有铜，另外从孔边外侧的铜环接入栅格。
            const double radius = (pad.drill + (std::min)(pad.width, pad.height)) / 4;
            for(int direction = 0; direction < 8; ++direction){
                const auto offset = Rotate({radius, 0.0}, direction * 45.0);
                anchors.push_back({pad.position.x + offset.x, pad.position.y + offset.y});
            }
        }
        // 每个接入点尝试周围四个栅格角，并检查接入段的整段线宽。
        for(int layer : {preferred, 1 - preferred}){
            if(std::find(pad.copperLayers.begin(), pad.copperLayers.end(), layerOf(layer)) == pad.copperLayers.end()){
                continue;
            }
            for(const auto anchor : anchors){
                const int x = static_cast<int>(std::floor(anchor.x / step));
                const int y = static_cast<int>(std::floor(anchor.y / step));
                for(int dx : {0, 1}){
                    for(int dy : {0, 1}){
                        const GridNode node{x + dx, y + dy, layer};
                        if(!inGrid(node)){
                            continue;
                        }
                        const auto entry = Shape(segment(anchor, point(node), layer));
                        if(!CopperTouches(entry, padShape) || !LegalShape(board, entry, copper)){
                            continue;
                        }
                        const double cost = weight(Distance(anchor, point(node)), layer);
                        // 几个焊盘接入点可能落到同一栅格。保留代价最小的接法，回溯时再取它的真实坐标。
                        auto existing = std::find_if(nodes.begin(), nodes.end(), [&](const PadAccess& access){
                            return indexOf(access.node) == indexOf(node);
                        });
                        if(existing == nodes.end()){
                            nodes.push_back({node, anchor, cost});
                        }else if(cost < existing->cost){
                            *existing = {node, anchor, cost};
                        }
                    }
                }
            }
        }
        return nodes;
    };
    // 起点和终点都可能有多个接入口，先把各自能合法使用的入口找出来。
    const auto starts = accessNodes(*startPad);
    const auto targets = accessNodes(*endPad);
    if(starts.empty() || targets.empty()){
        return fail("没有能合法接入的起始或目标栅格");
    }
    // 目标焊盘可能有几个接入口。对每个口估算剩余代价，再取最小值。
    // 估计时不把未知的障碍绕行或换层费用预先加上，给剩余代价留一个下界。
    const auto estimate = [&](const GridNode& node){
        double cost = (std::numeric_limits<double>::infinity)();
        for(const auto& target : targets){
            cost = (std::min)(cost, Heuristic(node, target.node, step) + target.cost);
        }
        return cost;
    };

    // 每次优先取预计总代价最小的节点。同一节点的旧记录出队时直接跳过。
    std::priority_queue<SearchNode, std::vector<SearchNode>, SearchNodeCompare> open;
    // gScore 保存从真实起点到该栅格的最小已知代价，包括接入段和换层代价。
    std::vector<double> gScore(total, (std::numeric_limits<double>::infinity)());
    // parent 记录上一步的栅格编号，total 表示该节点没有上一步。
    std::vector<std::size_t> parent(total, total);
    // closed 标记已扩展的节点。回溯时用 newVia 区分新打孔和借用已有通孔。
    std::vector<bool> closed(total, false);
    std::vector<bool> newVia(total, false);
    for(const auto& access : starts){
        gScore[indexOf(access.node)] = access.cost;
        open.push({access.node, access.cost, access.cost + estimate(access.node)});
    }

    // 内部的换层点如果正好是同网过孔或通孔焊盘，可直接利用这处已有的上下层连接。
    const auto existingBridge = [&](Point2D p){
        for(const auto& shape : copper){
            if(shape.netId == net->id && shape.layers == 3 && shape.hole > 0.0
                && Distance(HoleCenter(shape), p) <= GeometryTolerance){
                return true;
            }
        }
        return false;
    };

    // 到达某个终点栅格后仍要算上最后的接入段，其他入口的总代价可能更低。
    std::size_t bestGoal = total;
    Point2D goalAnchor;
    double bestCost = (std::numeric_limits<double>::infinity)();
    while(!open.empty()){
        const SearchNode current = open.top();
        open.pop();
        const auto currentIndex = indexOf(current.position);
        // 一个节点找到更便宜的走法后会再次入队。旧记录在这里丢掉，避免重复扩展。
        if(closed[currentIndex] || current.g > gScore[currentIndex]){
            continue;
        }
        // 队首的估计代价已不低于找到的最好结果，继续搜索也不会降低总代价。
        if(current.f >= bestCost){
            break;
        }
        if(expandedNodes >= options.maxExpandedNodes){
            return fail("已达到自动布线搜索节点上限");
        }
        ++expandedNodes;
        closed[currentIndex] = true;
        const Point2D here = point(current.position);
        for(const auto& target : targets){
            if(indexOf(target.node) == currentIndex){
                const double cost = current.g + target.cost;
                if(cost < bestCost){
                    bestCost = cost;
                    bestGoal = currentIndex;
                    goalAnchor = target.anchor;
                }
            }
        }
        if(current.f >= bestCost){
            continue;
        }

        // 经当前点过去更省时，更新相邻点的代价，并记下它从哪里走来。
        const auto visit = [&](const GridNode& next, double cost, bool addVia){
            const auto index = indexOf(next);
            const double nextCost = current.g + cost;
            if(!closed[index] && nextCost < gScore[index]){
                gScore[index] = nextCost;
                parent[index] = currentIndex;
                newVia[index] = addVia;
                open.push({next, nextCost, nextCost + estimate(next)});
            }
        };
        // 只向上下左右走。检查的是两个栅格之间整段带线宽的铜。
        constexpr int directions[][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for(const auto& direction : directions){
            const GridNode next{current.position.x + direction[0], current.position.y + direction[1],
                                current.position.layer};
            if(inGrid(next) && !closed[indexOf(next)]
                && LegalShape(board, Shape(segment(here, point(next), next.layer)), copper)){
                visit(next, weight(step, next.layer), false);
            }
        }
        // 换层只改变层号。已有同网通孔可以原地换层，新增过孔要同时检查两面。
        const GridNode other{current.position.x, current.position.y, 1 - current.position.layer};
        if(!closed[indexOf(other)]){
            const bool reuse = existingBridge(here);
            if(reuse || (options.allowVias
                && LegalShape(board, Shape(Via{InvalidId, net->id, here, diameter, drill}), copper))){
                visit(other, reuse ? 0.0 : options.viaPenalty, !reuse);
            }
        }
    }
    if(bestGoal == total){
        return fail("未找到合法布线路径");
    }

    // 沿 parent 从终点倒着找回起点，再反转成从起点到终点的顺序。
    std::vector<std::size_t> path;
    for(std::size_t index = bestGoal; index != total; index = parent[index]){
        path.push_back(index);
    }
    std::reverse(path.begin(), path.end());
    GridNode previous = GetGridNode(path.front(), gridWidth, gridHeight);
    const auto startAccess = std::find_if(starts.begin(), starts.end(), [&](const PadAccess& access){
        return indexOf(access.node) == path.front();
    });
    if(startAccess == starts.end()){
        return fail("无法恢复起始焊盘的接入段");
    }
    AppendTrack(draft, segment(startAccess->anchor, point(previous), previous.layer), false);
    // 同层且同方向的连续短线可合为一段。换层时留住过孔两侧各自的线段。
    bool mayMerge = true;
    for(std::size_t i = 1; i < path.size(); ++i){
        const GridNode next = GetGridNode(path[i], gridWidth, gridHeight);
        if(next.layer != previous.layer){
            if(newVia[path[i]]){
                draft.vias.push_back({InvalidId, net->id, point(next), diameter, drill});
            }
            mayMerge = false;
        }else{
            AppendTrack(draft, segment(point(previous), point(next), next.layer), mayMerge);
            mayMerge = true;
        }
        previous = next;
    }
    AppendTrack(draft, segment(point(previous), goalAnchor, previous.layer), mayMerge);

    // 找到终点栅格还不够。把真实接入段和新过孔也算进去，再检查两个引脚是否导通。
    const auto validation = ValidateRoute(board, draft);
    if(!validation.success){
        if(error){ *error = validation.error; }
        return false;
    }
    route = std::move(draft);
    return true;
}

// 布通两个指定引脚。
// 搜索返回空草稿表示两端已经连上，直接报成功而无需分配新 ID。
RouteResult BoardEditorService::AutoRoute(Board& board, const PinRef& start, const PinRef& end,
                                         const RouteOptions& options) const
{
    RouteResult result;
    RouteDraft route;
    std::string error;
    if(!FindRoute(board, start, end, options, route, result.expandedNodes, &error)){
        result.edit.error = std::move(error);
        return result;
    }
    if(route.tracks.empty() && route.vias.empty()){
        result.edit.success = true;
        return result;
    }
    result.edit = CommitRoute(board, route);
    if(result.edit.success){
        for(const auto& track : route.tracks){
            result.totalLength += Distance(track.start, track.end);
        }
        result.viaCount = route.vias.size();
    }
    return result;
}

// 布通整个指定网络。
// 一次只尝试接通两个组，后续搜索复用已加的铜，任何一组最终接不上就撤回本次新增。
RouteResult BoardEditorService::AutoRouteNet(Board& board, ObjectId netId, const RouteOptions& options) const
{
    RouteResult result;
    if(!ValidRouteOptions(options)){
        result.edit = EditError("布线参数无效");
        return result;
    }
    auto connectivity = GetNetConnectivity(board, netId);
    if(!connectivity || connectivity->connectedGroups.empty()){
        result.edit = EditError("网络无效或没有引脚");
        return result;
    }

    // 每次连接一组后，下一次搜索可以复用新加的铜。
    // 整网失败时，只截去本次追加的走线和过孔，并恢复原来的 nextId。
    struct RouteRollback
    {
        Board& board;
        std::size_t trackCount;
        std::size_t viaCount;
        ObjectId nextId;
        bool keep = false;
        // 无论从哪一个失败分支返回，离开函数时都用开始前的长度找回旧内容。
        ~RouteRollback()
        {
            if(!keep){
                board.tracks.resize(trackCount);
                board.vias.resize(viaCount);
                board.nextId = nextId;
            }
        }
    } rollback{board, board.tracks.size(), board.vias.size(), board.nextId};

    // 从第一组挑一个引脚，逐组尝试连接。每成功一次就重新分组，确认确实合并了组。
    while(!connectivity->IsConnected()){
        const auto& first = connectivity->connectedGroups.front().front();
        RouteResult attempt;
        for(std::size_t i = 1; i < connectivity->connectedGroups.size(); ++i){
            attempt = AutoRoute(board, first, connectivity->connectedGroups[i].front(), options);
            const auto remaining = (std::numeric_limits<std::size_t>::max)() - result.expandedNodes;
            result.expandedNodes += (std::min)(attempt.expandedNodes, remaining);
            if(attempt.edit.success){
                break;
            }
        }
        // 一次成功提交至少应让组数减少一个。组数没变时也要退出，避免一直重复布同一组。
        auto updated = attempt.edit.success ? GetNetConnectivity(board, netId) : std::nullopt;
        if(!updated || updated->connectedGroups.size() >= connectivity->connectedGroups.size()){
            result.edit = attempt.edit.success ? EditError("本次布线未能连接新的引脚组")
                                               : std::move(attempt.edit);
            result.totalLength = 0.0;
            result.viaCount = 0;
            return result;
        }
        result.totalLength += attempt.totalLength;
        result.viaCount += attempt.viaCount;
        result.edit.createdIds.insert(result.edit.createdIds.end(), attempt.edit.createdIds.begin(),
                                      attempt.edit.createdIds.end());
        connectivity = std::move(updated);
    }
    rollback.keep = true;
    result.edit.success = true;
    return result;
}
