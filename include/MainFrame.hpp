#pragma once

/*
 * EDA 实验一 —— 封装编辑器主窗口
 *
 * 窗口结构：
 *   菜单栏：文件 / 编辑 / 视图 / 帮助
 *   三栏：左（元件库 + 封装列表） | 中（画布） | 右（属性）
 *   状态栏：状态提示 / 当前工具 / 光标坐标
 *
 * 本文件负责：窗口布局、文件菜单（新建/打开/保存/另存为）、元件库扫描刷新。
 * 画布和“选中图元回填属性”要等 FootprintCanvas 做好后再接。
 */

#include <wx/wx.h>

#include "FootprintFile.hpp"

#include <string>
#include <vector>

class wxListBox;
class wxTreeCtrl;
class wxTreeEvent;
class wxTextCtrl;

class MainFrame : public wxFrame
{
public:
    // 构造函数：创建菜单栏、三栏布局和状态栏，然后刷新元件库
    explicit MainFrame(const wxString& title = wxString());

    // ===================== 已实现的事件处理函数 =====================
    void OnNew(wxCommandEvent& event);                // 文件 -> 新建封装
    void OnOpen(wxCommandEvent& event);               // 文件 -> 打开封装
    void OnSave(wxCommandEvent& event);               // 文件 -> 保存封装 / 左栏“保存”
    void OnSaveAs(wxCommandEvent& event);             // 文件 -> 另存为
    void OnExit(wxCommandEvent& event);               // 文件 -> 退出
    void OnClose(wxCloseEvent& event);                // 关窗口时的未保存确认
    void OnReloadLibrary(wxCommandEvent& event);      // 编辑 -> 刷新元件库 / 左栏“刷新”
    void OnDeleteFootprint(wxCommandEvent& event);    // 左栏 -> 删除封装文件
    void OnLibrarySelected(wxTreeEvent& event);       // 左栏 -> 选中元件库节点
    void OnFootprintSelected(wxCommandEvent& event);  // 左栏 -> 选中封装列表项
    void OnToggleLibrary(wxCommandEvent& event);      // 收起 / 展开左栏
    void OnToggleProperty(wxCommandEvent& event);     // 收起 / 展开右栏
    void OnAbout(wxCommandEvent& event);              // 帮助 -> 关于

    // ===================== 还没实现的（等画布） =====================
    void OnUndo(wxCommandEvent& event);               // 编辑 -> 撤销
    void OnRedo(wxCommandEvent& event);               // 编辑 -> 重做
    void OnDeleteItem(wxCommandEvent& event);         // 编辑 -> 删除选中图元
    void OnApplyProperties(wxCommandEvent& event);    // 右栏 -> 应用属性
    void OnFitView(wxCommandEvent& event);            // 视图 -> 适配画布
    void OnZoomIn(wxCommandEvent& event);             // 视图 -> 放大
    void OnZoomOut(wxCommandEvent& event);            // 视图 -> 缩小
    void OnZoomReset(wxCommandEvent& event);          // 视图 -> 实际大小
    void OnToggleGrid(wxCommandEvent& event);         // 视图 -> 显示网格

private:
    // 命令 ID（自定义部分从 wxID_HIGHEST 之后开始，避免和 wx 内置 ID 冲突）
    enum
    {
        ID_ToggleLibrary = wxID_HIGHEST + 100,  // 显示/隐藏左栏
        ID_ToggleProperty,                      // 显示/隐藏右栏
        ID_FitView,                             // 适配画布
        ID_ZoomReset,                           // 实际大小
        ID_ToggleGrid,                          // 显示网格
        ID_ApplyProperties,                     // 应用属性（右栏按钮）
        ID_DeleteFootprint                      // 删除封装文件（左栏按钮）
    };

    // 属性面板里的只读显示框
    struct PropertyFields
    {
        wxTextCtrl* name = nullptr;           // 封装名称
        wxTextCtrl* category = nullptr;       // 封装分类
        wxTextCtrl* unit = nullptr;           // 单位
        wxTextCtrl* description = nullptr;    // 封装描述
        wxTextCtrl* itemType = nullptr;       // 图元类型
        wxTextCtrl* itemNumber = nullptr;     // 图元编号
        wxTextCtrl* itemX = nullptr;          // 图元 X
        wxTextCtrl* itemY = nullptr;          // 图元 Y
        wxTextCtrl* itemWidth = nullptr;      // 图元宽
        wxTextCtrl* itemHeight = nullptr;     // 图元高
        wxTextCtrl* itemRotation = nullptr;   // 图元旋转角
        wxTextCtrl* itemLayer = nullptr;      // 图元所在图层
        wxTextCtrl* itemLineWidth = nullptr;  // 图元线宽
    };

    // 界面搭建
    void BuildMenuBar();                            // 上：菜单栏
    void BuildLayout();                             // 中：左 / 中 / 右 三栏
    void BuildStatusBar();                          // 下：状态栏
    wxPanel* BuildLibraryPanel(wxWindow* parent);   // 左：元件库 + 封装
    wxPanel* BuildCanvasPanel(wxWindow* parent);    // 中：画布
    wxPanel* BuildPropertyPanel(wxWindow* parent);  // 右：属性

    // 文件 / 数据
    void NewFootprint();                                  // 新建空白封装
    bool OpenFootprint();                                 // 弹出对话框选文件并加载
    bool SaveFootprint();                                 // 保存到 currentPath_
    bool SaveFootprintAs();                               // 另存为
    bool LoadFootprintFromFile(const wxString& path);     // 读文件到 currentFootprint_
    bool ConfirmDiscardChanges();                         // 有未保存修改时询问
    void DeleteSelectedFootprint();                       // 删除封装列表里选中的文件

    // 界面刷新
    void RefreshLibrary();                                // 扫描目录，重建树和列表
    void FillFootprintList(const std::string& category);  // 按分类填封装列表
    void RefreshProperties();                             // 把 currentFootprint_ 填到右栏
    void UpdateTitle();                                   // 标题栏：文件名 + 星号
    void SetDirty(bool dirty);                            // 设置“有未保存修改”
    void SetStatusMessage(const wxString& text);          // 状态栏第一格

    void ShowLibrary(bool show);                          // 收起 / 展开左栏
    void ShowProperty(bool show);                         // 收起 / 展开右栏

    wxPanel* libraryPanel_ = nullptr;   // 左栏
    wxPanel* canvasPanel_ = nullptr;    // 画布
    wxPanel* propertyPanel_ = nullptr;  // 右栏

    wxTreeCtrl* libraryTree_ = nullptr;   // 左栏：元件库树
    wxListBox* footprintList_ = nullptr;  // 左栏：封装列表
    PropertyFields fields_;               // 右栏属性显示框

    // 当前正在编辑的封装
    Footprint currentFootprint_;
    wxString currentPath_;   // 当前文件路径，空表示还没保存过
    bool dirty_ = false;     // 有没有未保存的修改

    // 左栏数据
    std::vector<FootprintEntry> libraryEntries_;   // 扫描结果
    std::vector<std::string> footprintPaths_;      // 封装列表每项对应的文件路径
};
