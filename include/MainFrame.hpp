#pragma once

/*
 * EDA 实验一 —— 封装编辑器主窗口
 *
 * 窗口结构：
 *   菜单栏：文件 / 编辑 / 视图 / 帮助
 *   三栏：左（元件库 + 封装列表） | 中（画布） | 右（属性）
 *   状态栏：状态提示 / 当前工具 / 光标坐标
 *
 * 左、右两栏可以“收起”（栏头上的按钮或“视图”菜单），
 * 收起后画布占满整个窗口。
 *
 * 说明：目前只搭窗口框架——元件库、封装列表、属性都还没有接真实数据，
 *       大部分菜单项和按钮也还没绑定具体功能。
 */

#include <wx/wx.h>

class wxListBox;
class wxTreeCtrl;

class MainFrame : public wxFrame
{
public:
    // 构造函数：创建菜单栏、三栏布局和状态栏
    explicit MainFrame(const wxString& title = wxString());

private:
    // 命令 ID（“收起”按钮和“视图”菜单项共用）
    enum
    {
        ID_ToggleLibrary = wxID_HIGHEST + 100,  // 显示/隐藏左栏
        ID_ToggleProperty                       // 显示/隐藏右栏
    };

    void BuildMenuBar();                            // 上：菜单栏
    void BuildLayout();                             // 中：左 / 中 / 右 三栏
    void BuildStatusBar();                          // 下：状态栏

    wxPanel* BuildLibraryPanel(wxWindow* parent);   // 左：元件库 + 封装
    wxPanel* BuildCanvasPanel(wxWindow* parent);    // 中：画布
    wxPanel* BuildPropertyPanel(wxWindow* parent);  // 右：属性

    void ShowLibrary(bool show);                    // 收起 / 展开左栏
    void ShowProperty(bool show);                   // 收起 / 展开右栏

    void OnToggleLibrary(wxCommandEvent& event);
    void OnToggleProperty(wxCommandEvent& event);
    void OnExit(wxCommandEvent& event);
    void OnAbout(wxCommandEvent& event);

    wxPanel* libraryPanel_ = nullptr;   // 左栏
    wxPanel* canvasPanel_ = nullptr;    // 画布
    wxPanel* propertyPanel_ = nullptr;  // 右栏

    wxTreeCtrl* libraryTree_ = nullptr;   // 左栏：元件库树（暂时为空）
    wxListBox* footprintList_ = nullptr;  // 左栏：封装列表（暂时为空）
};
