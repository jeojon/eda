
#pragma once

#include "FootprintItem.hpp"
#include "GeometryTypes.hpp"
#include <cstdint>
#include <string>
#include <vector>


/*
 * 实验二：PCB工程数据模型
 *
 * 一、工程的创建与管理
 *
 * 整个软件中的PCB设计数据统一保存在PCBProject对象中。
 * 一个PCBProject包含一块Board，Board保存该PCB的所有设计数据。
 *
 * 建议由主窗口或工程管理模块创建并持有工程对象：
 *
 *     PCBProject project;
 *     project.name = "PCB1";
 *     project.board.width = 100.0;
 *     project.board.height = 80.0;
 *
 * A、B、C三个模块应当使用同一个工程对象。
 * 不要分别创建PCBProject，否则各模块的数据无法同步。
 * 可以通过引用将project.board传递给绘图模块和编辑服务。
 *
 *
 * 二、PCB中的数据存储位置
 *
 * 以下数据均位于project.board中：
 *
 *     footprints   工程内保存的封装原型
 *     components   PCB上实际放置的元件
 *     nets         引脚之间的逻辑电气连接关系
 *     tracks       实际的铜走线
 *     vias         实际的过孔
 *     copperPours  覆铜区域
 *     layerGroups  图层分组信息
 *     rules        布线及安全间距规则
 *     width        PCB宽度
 *     height       PCB高度
 *     nextId       下一个可分配的对象ID
 *
 *
 * 三、绘图模块如何读取数据（B）
 *
 * 绘图时直接遍历Board中的容器即可。
 * 不需要另外建立一套PCB数据结构。
 *
 * 1. 根据width和height绘制PCB板框。
 *
 * 2. 遍历components绘制元件。
 *    每个元件通过footprintId关联footprints中的封装原型。
 *    封装原型保存实验一中的焊盘、直线、矩形、圆弧等图元。
 *    元件实例保存其位置、旋转角度和所在板面。
 *    绘制时需要根据元件姿态对封装图元进行坐标和图层变换。
 *
 * 3. 遍历tracks绘制铜走线。
 *
 * 4. 遍历vias绘制过孔。
 *
 * 5. 遍历copperPours绘制覆铜区域。
 *
 * 6. 根据nets和编辑服务返回的网络连通情况绘制未连接飞线。
 *
 * 走线、过孔和覆铜已经使用PCB全局坐标，
 * 不需要进行封装局部坐标转换，只需要转换为屏幕坐标。
 *
 * 画布缩放、图层可见性、鼠标位置、选中对象和操作预览等，
 * 由绘图模块自行管理，不保存在Board中。
 *
 *
 * 四、文件管理模块如何保存数据（C）
 *
 * PCBProject是工程文件保存和加载的顶层对象。
 * 保存时需要保存工程信息及Board中的全部持久化数据，
 * 包括工程内部的封装原型、对象ID、引用关系和nextId。
 *
 * 工程内部保存封装副本，不依赖原元件库文件继续存在。
 * 加载时建议先构造临时工程，检查数据完整性后再替换当前工程。
 *
 *
 * 五、数据修改约定
 *
 * 正常编辑操作由BoardEditorService负责。
 * 绘图模块不要直接增删或修改Board中的核心数据。
 *
 * 编辑服务直接修改传入的Board对象。
 * 操作成功后，绘图模块重新读取同一个Board进行渲染。
 * 不需要复制或传递整个PCB。
 *
 *
 * 六、统一约定
 *
 * 长度单位：mm
 * 坐标方向：X向右，Y向上
 * 角度单位：度，逆时针为正
 *
 * 封装内部图元使用封装局部坐标。
 * 元件位置、走线、过孔和覆铜使用PCB全局坐标。
 *
 * 对象ID在同一Board中唯一，0表示无效ID。
 * ID不是vector下标，删除对象后其他对象的ID不会发生变化。
 *
 * Board不支持普通拷贝，但支持移动。
 */
// 保存在这块板里的对象共用一套 ID。0 表示无效或尚未分配。
// 删除对象后不复用旧 ID，避免画布或已保存的引用指向另一个对象。
using ObjectId = std::uint64_t;
inline constexpr ObjectId InvalidId = 0;

// 固定双面板层组。显示颜色、可见性、当前激活铜层不属于核心数据。
struct LayerGroup
{
    Side side = Side::Front;
    std::string name;
    std::vector<Layer> layers;
};

// 工程内的封装副本，导入时逐个复制原图元。
// 需要使用另一版封装时，重新导入一个副本。
struct BoardFootprint
{
    ObjectId id = InvalidId;
    std::string libraryKey; // 记录封装来源，加载时使用工程里的副本
    Footprint footprint;
};

// 元件实例仅记录位号、封装引用及放置姿态，不重复保存封装图元。
// position 是封装局部 (0,0) 在板上的位置，单位 mm。
struct ComponentInstance
{
    ObjectId id = InvalidId;
    ObjectId footprintId = InvalidId; // 指向 Board::footprints 中已导入的封装
    std::string reference;  // 非空且全板唯一，例如 R1
    std::string value;      // 可为空，例如 10k
    Point2D position;
    double rotation = 0.0;  // 逆时针为正，保存时归一化到 [0,360)
    Side side = Side::Front;
};

// 引脚由稳定的元件 ID 和实验一焊盘编号共同确定。
struct PinRef
{
    ObjectId componentId = InvalidId;
    std::string padNumber;
};

inline bool operator==(const PinRef& a, const PinRef& b)
{
    return a.componentId == b.componentId && a.padNumber == b.padNumber;
}
inline bool operator!=(const PinRef& a, const PinRef& b)
{
    return !(a == b);
}

// 网络记录哪些引脚应该接通。一个引脚最多属于一个网络。
// 网络名称全板唯一且非空，pins 至少一个、无重复；未布线的网络合法。
struct Net
{
    ObjectId id = InvalidId;
    std::string name;
    std::vector<PinRef> pins; // 期望接通的引脚，实际连接情况由编辑服务计算
};

// 一个 Track 是一段具有线宽的直线铜走线；只允许 F_Cu 或 B_Cu。
// 走线端点、过孔中心及覆铜顶点都是 PCB 全局坐标。
struct Track
{
    ObjectId id = InvalidId;
    ObjectId netId = InvalidId;
    Point2D start;
    Point2D end;
    double width = 0.25;
    Layer layer = Layer::F_Cu;
};

// 双层板过孔连接 F_Cu 和 B_Cu。diameter 是铜环外径，drill 是中间钻孔的直径。
// 铜只在孔边和孔壁上，画图或判断接通时需要考虑中心的孔。
struct Via
{
    ObjectId id = InvalidId;
    ObjectId netId = InvalidId;
    Point2D position;
    double diameter = 0.6;
    double drill = 0.3;
};

// 固定实心铜区：简单闭合多边形、顶点按边界顺序、首点不重复。
// 不支持动态重填充或内部挖孔；不同网络必须避让。
// netId 为 0 时表示无网络铜区，只作为障碍物，不参与网络连通。
struct CopperPour
{
    ObjectId id = InvalidId;
    ObjectId netId = InvalidId;
    std::vector<Point2D> boundary; // 板上顶点，编辑服务会自动检查末点到首点的边
    Layer layer = Layer::F_Cu;
    double clearance = 0.2;
};

// 异网铜的最小间距取板级 clearance、相关焊盘和覆铜各自要求的最大值。
// 下列长度均以 mm 为单位。
struct DesignRules
{
    double clearance = 0.2;
    double defaultTrackWidth = 0.25;
    double defaultViaDiameter = 0.6;
    double defaultViaDrill = 0.3;
    double boardEdgeClearance = 0.25; // 铜外缘离板边的距离，也用于自动布局
    double componentSpacing = 1.0;   // 自动布局时元件包围盒之间的最小间距
};

// PCB 模型：保存的持久化设计数据。
// A 的编辑服务修改数据，B 只读；C 加载时构造临时 Board，校验后再替换。
class Board
{
public:
    // 矩形板框，左下角为 (0,0)，右上角为 (width,height)，单位 mm。
    double width = 100.0;
    double height = 80.0;

    std::vector<BoardFootprint> footprints;
    std::vector<ComponentInstance> components;
    std::vector<Net> nets; // 引脚的分组记录，走线、过孔和覆铜用 netId 引用它
    std::vector<Track> tracks;
    std::vector<Via> vias;
    std::vector<CopperPour> copperPours;
    DesignRules rules; // 随工程保存，布局和布线时读取这里的参数
    // 将铜、阻焊、丝印和锡膏层按板面分组。
    std::vector<LayerGroup> layerGroups =
    {
        {
            Side::Front,
            "Front",
            {
                Layer::F_Cu,
                Layer::F_Mask,
                Layer::F_Silkscreen,
                Layer::F_Paste
            }
        },
        {
            Side::Back,
            "Back",
            {
                Layer::B_Cu,
                Layer::B_Mask,
                Layer::B_Silkscreen,
                Layer::B_Paste
            }
        }
    };

    // 下一个可用 ID，须非零且大于所有已分配的持久化对象 ID。
    // 保存、加载时保留此值，不能仅按容器长度重新生成。
    ObjectId nextId = 1; // 继续分配对象编号的位置，删对象时也照原值往后分配

    // Footprint 持有 unique_ptr，Board 禁止浅拷贝，可移动。
    Board() = default;
    Board(const Board&) = delete;
    Board& operator=(const Board&) = delete;
    Board(Board&&) = default;
    Board& operator=(Board&&) = default;
};

// 单工程、单 PCB。文件路径、未保存标记等运行时状态由 C 的工程管理模块维护。
class PCBProject
{
public:
    std::string name;
    std::string description;
    std::uint32_t formatVersion = 1;
    Board board;
};
