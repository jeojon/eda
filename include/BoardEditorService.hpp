#pragma once

#include "PCBProject.hpp"
#include <cstddef>
#include <optional>

/*
 * 实验二：PCB编辑服务与算法接口
 *
 * 一、基本使用方式
 *
 * 创建编辑服务对象：
 *
 *     BoardEditorService editor;
 *
 * editor本身不保存PCB数据。
 * 每次调用函数时，需要传入当前正在编辑的Board。
 *
 * 例如，用户拖动元件时：
 *
 *     auto result = editor.MoveComponent(
 *         project.board, componentId, dx, dy
 *     );
 *
 * 如果操作成功，project.board中的数据已经被修改。
 * 绘图模块只需要重新读取Board并刷新画布。
 *
 * 如果操作失败，原Board保持不变，
 * 绘图模块可以通过result.error获取失败原因。
 *
 *
 * 二、从元件库导入并放置元件
 *
 * 第一步：将实验一的Footprint导入当前工程。
 *
 *     auto result = editor.ImportFootprint(
 *         board, footprint, libraryKey
 *     );
 *
 * 导入成功后，result.createdIds[0]为封装ID。
 *
 * 第二步：创建使用该封装的元件实例。
 *
 *     ComponentInstance component;
 *     component.footprintId = footprintId;
 *     component.reference = "R1";
 *     component.value = "10k";
 *     component.position = {20.0, 30.0};
 *     component.rotation = 0.0;
 *     component.side = Side::Front;
 *
 *     auto result = editor.AddComponent(board, component);
 *
 * 添加成功后，result.createdIds[0]为新元件的ID。
 *
 * 注意：只有确认result.success为true且存在新增ID后，
 * 才能读取createdIds中的元素。
 *
 * 同一个封装可以被多个元件实例重复使用，
 * 不需要每放置一个元件就重新导入封装。
 *
 *
 * 三、元件编辑操作
 *
 * 用户拖动元件：
 *     MoveComponent(board, componentId, dx, dy)
 *
 * 用户旋转元件：
 *     RotateComponent(board, componentId, angle)
 *
 * 用户将元件翻到另一面：
 *     FlipComponent(board, componentId)
 *
 * 用户删除元件：
 *     RemoveComponent(board, componentId)
 *
 * 用户通过属性窗口修改元件：
 *     UpdateComponent(board, componentId, replacement)
 *
 * 用户选中多个元件进行自动布局：
 *     AutoLayout(board, componentIds, options)
 *
 * MoveComponent接收相对位移，不是目标绝对坐标。
 * RotateComponent接收相对旋转角度。
 *
 * 对于已经存在相关铜走线的元件，当前版本限制其姿态修改，
 * 需要先删除相关走线等铜几何，避免移动元件后产生断线。
 *
 *
 * 四、绘图时使用的查询接口
 *
 * 根据元件ID获取元件：
 *     GetComponent(board, componentId)
 *
 * 根据封装ID获取封装：
 *     GetFootprint(board, footprintId)
 *
 * 典型的元件遍历方式：
 *
 *     for (const auto& component : board.components)
 *     {
 *         const auto* fp = editor.GetFootprint(
 *             board, component.footprintId
 *         );
 *
 *         if (fp == nullptr)
 *             continue;
 *
 *         // fp->footprint.items保存封装内部的图元。
 *         // component保存元件的位置、角度和板面。
 *         // 根据元件姿态绘制封装内部图元。
 *     }
 *
 * 获取指定焊盘在PCB中的真实位置、角度、尺寸和铜层：
 *
 *     PinRef pin{componentId, "1"};
 *     auto pad = editor.GetPadWorld(board, pin);
 *
 *     if (pad.has_value())
 *     {
 *         // pad->position     PCB全局坐标
 *         // pad->rotation     全局旋转角度
 *         // pad->width        焊盘宽度
 *         // pad->height       焊盘高度
 *         // pad->copperLayers 所属铜层
 *     }
 *
 * 普通封装图元可使用以下接口进行坐标变换：
 *
 *     LocalToBoard(board, componentId, localPoint)
 *         封装局部坐标转换为PCB全局坐标。
 *
 *     BoardToLocal(board, componentId, worldPoint)
 *         PCB全局坐标转换为封装局部坐标。
 *         可用于鼠标命中检测，复用实验一的HitTest。
 *
 *     MapComponentLayer(board, componentId, localLayer)
 *         获取元件翻面后的实际图层。
 *
 *     GetComponentBounds(board, componentId)
 *         获取元件在PCB中的外接矩形。
 *
 * 普通图元绘制时还应考虑整体旋转和镜像，
 * 不能只转换图元中心坐标。
 *
 * 这些查询函数不修改Board。
 * 返回的普通指针只供临时读取，数据修改后需要重新查询。
 * optional类型返回值使用前应检查是否存在有效值。
 *
 *
 * 五、建立电气连接
 *
 * 每个引脚通过元件ID和焊盘编号共同确定。
 *
 *     PinRef start{componentId1, "1"};
 *     PinRef end{componentId2, "2"};
 *
 * 建立两个引脚之间的逻辑连接：
 *
 *     editor.ConnectPins(board, start, end);
 *
 * 也可以一次创建包含多个引脚的网络：
 *
 *     editor.AddNet(board, "GND", {start, end});
 *
 * 注意：建立网络只是说明哪些引脚应该连接，
 * 此时并没有生成实际的铜走线。
 *
 * 查询引脚所属网络：
 *     GetPinNet(board, pin)
 *
 * 查询网络实际连通情况：
 *     GetNetConnectivity(board, netId)
 *
 * 绘图模块可以根据返回的connectedGroups，
 * 在尚未连通的引脚组之间绘制飞线。
 *
 *
 * 六、手动布线
 *
 * 绘图模块根据用户鼠标操作生成候选路径RouteDraft。
 *
 * RouteDraft需要包含：
 *     netId   路径所属网络
 *     start   起始引脚
 *     end     目标引脚
 *     tracks  候选走线段
 *     vias    候选过孔
 *
 * 所有候选走线和过孔的id应为0，
 * netId应与候选路径所属网络一致。
 * 路径坐标使用PCB全局坐标，而不是屏幕像素坐标。
 *
 * 用户尚未确认布线时，可以调用：
 *
 *     editor.ValidateRoute(board, route);
 *
 * 此函数只检查路径是否合法，不修改PCB数据。
 *
 * 用户确认布线时调用：
 *
 *     editor.CommitRoute(board, route);
 *
 * 编辑服务完成网络、板框、安全间距和连通性检查后，
 * 将合法的走线和过孔保存到board.tracks和board.vias中。
 *
 *
 * 七、自动布线
 *
 * 用户选择两个需要连接的引脚后，
 * 绘图模块只需要将两个PinRef传递给编辑服务。
 *
 *     auto result = editor.AutoRoute(board, start, end);
 *
 * 两个引脚必须属于同一个现有网络。
 *
 * 编辑服务负责：
 *     1. 获取焊盘真实坐标和所属铜层。
 *     2. 根据PCB现有数据建立障碍地图。
 *     3. 搜索合法布线路径。
 *     4. 生成走线及必要的过孔。
 *     5. 校验路径并修改Board。
 *
 * 绘图模块不需要参与上述算法。
 *
 * 判断自动布线结果：
 *
 *     if (result.edit.success)
 *     {
 *         // 重新读取Board并刷新画布。
 *     }
 *     else
 *     {
 *         // 显示result.edit.error。
 *     }
 *
 * 对整个多引脚网络进行自动布线：
 *
 *     editor.AutoRouteNet(board, netId);
 *
 * 如需调整栅格间距、换层代价等搜索参数，
 * 可以通过RouteOptions传入。
 *
 *
 * 八、其他编辑操作
 *
 * 删除走线：
 *     RemoveTrack(board, trackId)
 *
 * 删除过孔：
 *     RemoveVia(board, viaId)
 *
 * 添加覆铜区域：
 *     AddCopperPour(board, pour)
 *
 * 删除覆铜区域：
 *     RemoveCopperPour(board, pourId)
 *
 * 删除网络：
 *     RemoveNet(board, netId)
 *
 *
 * 九、返回值及刷新约定
 *
 * 普通编辑操作返回EditResult：
 *
 *     success     是否成功
 *     error       失败原因
 *     createdIds  新增对象ID
 *     updatedIds  修改对象ID
 *     removedIds  删除对象ID
 *
 * 自动布线返回RouteResult，额外包含：
 *
 *     edit           普通编辑结果
 *     totalLength    本次新增走线长度
 *     viaCount       本次新增过孔数量
 *     expandedNodes  算法扩展的搜索节点数量
 *
 * 第一版绘图模块可以在每次成功编辑后全量刷新画布，
 * 不需要根据ID列表实现增量渲染。
 *
 */

//本结构体记录编辑操作结果，实验二的一次操作可能同时影响很多对象。例如自动布线可能创建五条走线和两个过孔。因此我们将返回结果集中到一个结构体中。
// 编辑结果不持有 Board 内部对象的指针；调用者按 ID 重新读取数据。
// success=false 时 error 非空、三个 ID 列表为空，Board（含 nextId）保持不变。
struct EditResult
{
    bool success = false;
    std::string error;
    std::vector<ObjectId> createdIds;
    std::vector<ObjectId> updatedIds;
    std::vector<ObjectId> removedIds;
};

//本结构体描述焊盘的全局信息
// 焊盘经过元件姿态变换后的全局信息。按值返回，不依赖原封装指针寿命。
// THT 的 copperLayers 同时含 F_Cu、B_Cu；SMD 只有一个铜层。
struct PadWorld
{
    PinRef pin;          //这个焊盘属于哪个元件
    ObjectId netId = InvalidId;          //这个焊盘属于哪个电气网络
    std::string name;
    Point2D position;
    PadKind kind = PadKind::Smd;
    PadShape shape = PadShape::RoundedRect;
    double width = 0.0;
    double height = 0.0;
    double rotation = 0.0;
    double drill = 0.0;
    double maskExpansion = 0.0;
    double clearance = 0.0;
    std::vector<Layer> copperLayers;       //这个焊盘在哪些铜层上导电
};

//  本结构体记录自动布局参数
// 自动布局：按选中 ID 的顺序排布，依据实际包围盒计算行列间距。
struct LayoutOptions
{
    Point2D startPosition{5.0, 5.0};  //从哪个位置开始布局
    double horizontalSpacing = 2.0;     //相邻元件的水平间距
    double verticalSpacing = 2.0;     //相邻行之间的垂直间距
    std::size_t columns = 4;       //每行最多放置多少个元件
};



// 自动布线搜索选项。
// preferredLayer 仅用于路径选择偏好，不能覆盖实际焊盘层归属。
struct RouteOptions
{
    double gridStep = 0.25;       //将整个 PCB 转换为搜索栅格时，每个栅格之间的距离。
    bool allowVias = true;
    Layer preferredLayer = Layer::F_Cu;
    double viaPenalty = 5.0;
    std::size_t maxExpandedNodes = 500000; // 限制搜索开销，耗尽时正常报告失败
};

// 本结构体表示候选布线路径
// 两端须归属于同一个现有网络 netId；所有候选 Track/Via 的 id 为 0，
// netId 等于 route.netId。CommitRoute 统一分配 ID，整体校验后才入库。
struct RouteDraft
{
    ObjectId netId = InvalidId;
    PinRef start;
    PinRef end;
    std::vector<Track> tracks;
    std::vector<Via> vias;
};
//自动布线结果
struct RouteResult
{
    EditResult edit;
    double totalLength = 0.0; // 本次新增走线长度，mm，不包含过孔垂直长度
    std::size_t viaCount = 0;
    std::size_t expandedNodes = 0;
};

// 连通组按实际铜几何计算；同网但尚未被铜连接的引脚分属不同组。
struct NetConnectivity
{
    ObjectId netId = InvalidId;
    std::vector<std::vector<PinRef>> connectedGroups;
    bool IsConnected() const { return connectedGroups.size() == 1; }
};

// 无状态业务服务。所有正常校验失败的编辑操作不改变 Board（含 nextId）。
// 查询指针仅临时使用；编辑后必须重新查询。坐标 mm，角度为度。
class BoardEditorService
{
public:
    //拷贝实验一封装并分配新 ID
    EditResult ImportFootprint(Board& board, const Footprint& footprint,
                               const std::string& libraryKey = "") const;

    //创建一个元件实例新实例 draft.id=0，封装存在，reference 非空唯一。
    EditResult AddComponent(Board& board, const ComponentInstance& draft) const;
    // 修改元件属性，保留原 ID 和 footprintId，允许修改位号、值、位置、角度和板面。
    // 相关网络已有铜几何时，不允许改变姿态；需要先拆除相关走线等。
    EditResult UpdateComponent(Board& board, ObjectId componentId,
                               const ComponentInstance& replacement) const;


    //修改元件位置相对平移
    EditResult MoveComponent(Board& board, ObjectId componentId, double dx, double dy) const;
    //修改元件角度相对逆时针旋转
    EditResult RotateComponent(Board& board, ObjectId componentId, double angle) const;
    //切换元件正反面，翻面
    EditResult FlipComponent(Board& board, ObjectId componentId) const;


    // 删除元件及允许删除的关联数据
    EditResult RemoveComponent(Board& board, ObjectId componentId) const;
    // 自动排列多个元件
    EditResult AutoLayout(Board& board, const std::vector<ObjectId>& componentIds,
                          const LayoutOptions& options = {}) const;

    // 创建逻辑网络；引脚存在、互不重复且未入网，名称唯一。
    EditResult AddNet(Board& board, const std::string& name,
                      const std::vector<PinRef>& pins) const;
    //建立两个引脚之间的逻辑连接，两端无网则创建网络，一端已入网则加入；同网无变化成功，异网拒绝。
    EditResult ConnectPins(Board& board, const PinRef& first, const PinRef& second) const;
    //删除没有铜几何引用的网络，当有 Track、Via 或 CopperPour 引用时拒绝删除。
    EditResult RemoveNet(Board& board, ObjectId netId) const;


    // 校验成功不返回新 ID；整条候选路径通过后才分配 ID 并保存。

    //检查候选布线路径是否合法
    EditResult ValidateRoute(const Board& board, const RouteDraft& route) const;
    //校验并保存候选布线路径
    EditResult CommitRoute(Board& board, const RouteDraft& route) const;
    //删除走线
    EditResult RemoveTrack(Board& board, ObjectId trackId) const;
    //删除过孔
    EditResult RemoveVia(Board& board, ObjectId viaId) const;

    //添加固定实心覆铜区域
    EditResult AddCopperPour(Board& board, const CopperPour& pour) const;
    //	删除覆铜区域
    EditResult RemoveCopperPour(Board& board, ObjectId pourId) const;

    // 自动布线：先搜索候选，再复用 CommitRoute；失败不保留半条走线。
    RouteResult AutoRoute(Board& board, const PinRef& start, const PinRef& end,
                          const RouteOptions& options = {}) const;
    // 多引脚网络布线，全部连通才提交本次新增铜几何。
    RouteResult AutoRouteNet(Board& board, ObjectId netId,
                             const RouteOptions& options = {}) const;

    // 算法和画布共用的只读查询。
    //根据 ID 查找封装
    const BoardFootprint* GetFootprint(const Board& board, ObjectId footprintId) const;
    //根据 ID 查找元件
    const ComponentInstance* GetComponent(const Board& board, ObjectId componentId) const;
    //根据 ID 查找网络
    const Net* GetNet(const Board& board, ObjectId netId) const;
    //查询引脚所属网络
    ObjectId GetPinNet(const Board& board, const PinRef& pin) const;

    // Front: R(theta)*p+t；Back: R(theta)*(-p.x,p.y)+t；暂不叠加 Footprint.pos。
    //局部坐标转全局坐标
    std::optional<Point2D> LocalToBoard(const Board& board, ObjectId componentId, Point2D local) const;
    //全局坐标转局部坐标
    std::optional<Point2D> BoardToLocal(const Board& board, ObjectId componentId, Point2D world) const;

    // 背面交换 F/B 图层；无效参数返回 nullopt。
    //计算翻面后的图层
    std::optional<Layer> MapComponentLayer(const Board& board, ObjectId componentId, Layer localLayer) const;
    //计算焊盘全局几何
    std::optional<PadWorld> GetPadWorld(const Board& board, const PinRef& pin) const;
    //计算元件全局包围盒
    Bounds GetComponentBounds(const Board& board, ObjectId componentId) const;

    //	计算网络实际连通组
    std::optional<NetConnectivity> GetNetConnectivity(const Board& board, ObjectId netId) const;

private:
    // 只读计算候选路径，不修改 Board。内部搜索状态在 CPP 实现时再定义。
    bool FindRoute(const Board& board, const PinRef& start, const PinRef& end,
                   const RouteOptions& options, RouteDraft& route,
                   std::size_t& expandedNodes, std::string* error = nullptr) const;
};
