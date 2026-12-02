#include "FootprintCanvas.hpp"
#include "MainFrame.hpp"

#include <wx/listbox.h>
#include <wx/scrolwin.h>
#include <wx/treectrl.h>

namespace
{
// 源码里的中文按 UTF-8 解析，编译时必须加 /utf-8
wxString U8(const char* text)
{
    return wxString::FromUTF8(text);
}

// 创建一个加粗的标题
wxStaticText* MakeTitle(wxWindow* parent, const wxString& text)
{
    auto* label = new wxStaticText(parent, wxID_ANY, text);
    wxFont font = label->GetFont();
    font.SetWeight(wxFONTWEIGHT_BOLD);
    label->SetFont(font);
    return label;
}

// 面板顶部加一行“标题 + 收起按钮”
void AddTitleRow(wxWindow* parent, wxBoxSizer* sizer, const wxString& title, int collapseId)
{
    auto* row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(MakeTitle(parent, title), 0, wxALIGN_CENTER_VERTICAL);
    row->AddStretchSpacer();
    row->Add(new wxButton(parent, collapseId, U8("收起"), wxDefaultPosition, wxSize(46, 22)), 0);
    sizer->Add(row, 0, wxEXPAND | wxBOTTOM, 4);
}

// 属性面板里加一行：左边标签，右边只读属性值
void AddPropertyRow(wxWindow* parent, wxFlexGridSizer* grid, const wxString& label)
{
    grid->Add(new wxStaticText(parent, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    grid->Add(new wxTextCtrl(parent, wxID_ANY, U8("--"), wxDefaultPosition,
                             wxSize(70, -1), wxTE_READONLY), 1, wxEXPAND);
}

// 属性面板里的小分组标题
void AddSection(wxWindow* parent, wxBoxSizer* sizer, const wxString& title)
{
    auto* label = MakeTitle(parent, title);
    sizer->Add(label, 0, wxTOP | wxBOTTOM, 4);
}
} // namespace

MainFrame::MainFrame(const wxString& title)
    : wxFrame(nullptr, wxID_ANY,
              title.empty() ? U8("EDA 实验一 - 封装编辑器") : title,
              wxDefaultPosition, wxSize(1000, 680))
{
    SetMinSize(wxSize(820, 520));

    BuildMenuBar();    // 上：菜单栏
    BuildLayout();     // 中：左 / 中 / 右 三栏
    BuildStatusBar();  // 下：状态栏

    // 只绑定窗口相关的三个功能，其它菜单项暂时只是占位
    Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);
    Bind(wxEVT_MENU, &MainFrame::OnAbout, this, wxID_ABOUT);
    Bind(wxEVT_MENU, &MainFrame::OnToggleLibrary, this, ID_ToggleLibrary);
    Bind(wxEVT_MENU, &MainFrame::OnToggleProperty, this, ID_ToggleProperty);
    // 删除选中的图元
    Bind(wxEVT_MENU, [this](wxCommandEvent&) {
        if (auto* canvas = dynamic_cast<FootprintCanvas*>(canvasPanel_)) {
            canvas->DeleteSelectedItem();
        }
    }, wxID_DELETE);
    Bind(wxEVT_BUTTON, &MainFrame::OnToggleLibrary, this, ID_ToggleLibrary);
    Bind(wxEVT_BUTTON, &MainFrame::OnToggleProperty, this, ID_ToggleProperty);

    Centre();
}

// ================================ 菜单栏 ================================
void MainFrame::BuildMenuBar()
{
    auto* fileMenu = new wxMenu;
    fileMenu->Append(wxID_NEW, U8("新建封装\tCtrl+N"));
    fileMenu->Append(wxID_OPEN, U8("打开封装...\tCtrl+O"));
    fileMenu->Append(wxID_SAVE, U8("保存封装\tCtrl+S"));
    fileMenu->AppendSeparator();
    fileMenu->Append(wxID_EXIT, U8("退出"));

    auto* editMenu = new wxMenu;
    editMenu->Append(wxID_UNDO, U8("撤销\tCtrl+Z"));
    editMenu->Append(wxID_REDO, U8("重做\tCtrl+Y"));
    editMenu->Append(wxID_DELETE, U8("删除选中图元\tDel"));

    auto* viewMenu = new wxMenu;
    viewMenu->AppendCheckItem(ID_ToggleLibrary, U8("显示元件库"));
    viewMenu->AppendCheckItem(ID_ToggleProperty, U8("显示属性"));
    viewMenu->AppendSeparator();
    viewMenu->Append(wxID_ZOOM_IN, U8("放大\tCtrl++"));
    viewMenu->Append(wxID_ZOOM_OUT, U8("缩小\tCtrl+-"));
    viewMenu->Check(ID_ToggleLibrary, true);  // 初始两栏都显示
    viewMenu->Check(ID_ToggleProperty, true);

    auto* helpMenu = new wxMenu;
    helpMenu->Append(wxID_ABOUT, U8("关于"));

    auto* bar = new wxMenuBar;
    bar->Append(fileMenu, U8("文件"));
    bar->Append(editMenu, U8("编辑"));
    bar->Append(viewMenu, U8("视图"));
    bar->Append(helpMenu, U8("帮助"));
    SetMenuBar(bar);
}

// ================================ 三栏布局 ================================
void MainFrame::BuildLayout()
{
    // 三栏都放在根面板里，根面板占满窗口（菜单栏、状态栏由 wxFrame 管理）
    auto* root = new wxPanel(this, wxID_ANY);
    auto* row = new wxBoxSizer(wxHORIZONTAL);

    // 左栏：元件库 + 封装列表，宽度固定
    libraryPanel_ = BuildLibraryPanel(root);
    libraryPanel_->SetMinSize(wxSize(220, -1));
    libraryPanel_->SetMaxSize(wxSize(220, -1));

    // 中栏：画布，占满剩余宽度
    canvasPanel_ = BuildCanvasPanel(root);

    // 右栏：属性，宽度固定（比之前窄，保证内容不被裁掉）
    propertyPanel_ = BuildPropertyPanel(root);
    propertyPanel_->SetMinSize(wxSize(220, -1));
    propertyPanel_->SetMaxSize(wxSize(220, -1));

    row->Add(libraryPanel_, 0, wxEXPAND | wxALL, 5);
    row->Add(canvasPanel_, 1, wxEXPAND | wxTOP | wxBOTTOM, 5);
    row->Add(propertyPanel_, 0, wxEXPAND | wxALL, 5);
    root->SetSizer(row);

    auto* frameSizer = new wxBoxSizer(wxVERTICAL);
    frameSizer->Add(root, 1, wxEXPAND);
    SetSizer(frameSizer);
}

// ============================ 左侧：元件库 + 封装 ============================
wxPanel* MainFrame::BuildLibraryPanel(wxWindow* parent)
{
    auto* panel = new wxPanel(parent, wxID_ANY);
    auto* sizer = new wxBoxSizer(wxVERTICAL);

    AddTitleRow(panel, sizer, U8("元件库"), ID_ToggleLibrary);

    // 元件库树：暂时是空的，等元件库扫描做好后再往里面填
    libraryTree_ = new wxTreeCtrl(panel, wxID_ANY);
    sizer->Add(libraryTree_, 3, wxEXPAND | wxBOTTOM, 4);

    auto* libraryButtons = new wxGridSizer(2, 4, 4);
    libraryButtons->Add(new wxButton(panel, wxID_ANY, U8("刷新")), 1, wxEXPAND);
    libraryButtons->Add(new wxButton(panel, wxID_ANY, U8("删除")), 1, wxEXPAND);
    sizer->Add(libraryButtons, 0, wxEXPAND | wxBOTTOM, 10);

    // 封装列表：同样先留空
    sizer->Add(MakeTitle(panel, U8("封装")), 0, wxBOTTOM, 4);
    footprintList_ = new wxListBox(panel, wxID_ANY);
    sizer->Add(footprintList_, 2, wxEXPAND | wxBOTTOM, 4);

    auto* footprintButtons = new wxGridSizer(2, 4, 4);
    footprintButtons->Add(new wxButton(panel, wxID_ANY, U8("新建")), 1, wxEXPAND);
    footprintButtons->Add(new wxButton(panel, wxID_ANY, U8("保存")), 1, wxEXPAND);
    sizer->Add(footprintButtons, 0, wxEXPAND);

    panel->SetSizer(sizer);
    return panel;
}

// ============================== 中间：画布 ==============================
wxPanel* MainFrame::BuildCanvasPanel(wxWindow* parent)
{
    return new FootprintCanvas(parent);
}

// ============================== 右侧：属性 ==============================
wxPanel* MainFrame::BuildPropertyPanel(wxWindow* parent)
{
    // 用可滚动面板，窗口变矮时可以滚动，不会把下面的内容裁掉
    auto* panel = new wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition,
                                       wxDefaultSize, wxVSCROLL);
    panel->SetScrollRate(0, 10);
    auto* sizer = new wxBoxSizer(wxVERTICAL);

    AddTitleRow(panel, sizer, U8("属性"), ID_ToggleProperty);

    // ---------- 封装属性 ----------
    auto* metaGrid = new wxFlexGridSizer(2, 4, 4);
    metaGrid->AddGrowableCol(1);
    AddPropertyRow(panel, metaGrid, U8("名称"));
    AddPropertyRow(panel, metaGrid, U8("分类"));
    AddPropertyRow(panel, metaGrid, U8("单位"));
    sizer->Add(metaGrid, 0, wxEXPAND | wxBOTTOM, 4);

    sizer->Add(new wxStaticText(panel, wxID_ANY, U8("描述")), 0, wxBOTTOM, 2);
    sizer->Add(new wxTextCtrl(panel, wxID_ANY, U8("--"), wxDefaultPosition,
                              wxSize(-1, 56), wxTE_MULTILINE | wxTE_READONLY),
               0, wxEXPAND | wxBOTTOM, 4);

    // ---------- 图元属性 ----------
    AddSection(panel, sizer, U8("图元属性"));

    auto* itemGrid = new wxFlexGridSizer(2, 4, 4);
    itemGrid->AddGrowableCol(1);
    const wxString itemLabels[] = {
        U8("类型"), U8("编号"), "X / mm", "Y / mm",
        U8("宽 / mm"), U8("高 / mm"), U8("旋转 / deg"), U8("图层"), U8("线宽 / mm")};
    for (const wxString& label : itemLabels)
    {
        AddPropertyRow(panel, itemGrid, label);
    }
    sizer->Add(itemGrid, 0, wxEXPAND | wxBOTTOM, 6);

    sizer->Add(new wxButton(panel, wxID_ANY, U8("应用属性")), 0, wxEXPAND);

    panel->SetSizer(sizer);
    panel->FitInside();
    return panel;
}

// ================================ 状态栏 ================================
void MainFrame::BuildStatusBar()
{
    CreateStatusBar(3);  // 状态提示 | 当前工具 | 光标坐标
    const int widths[] = {-1, 160, 200};
    SetStatusWidths(3, widths);
    SetStatusText(U8("就绪"), 0);
    SetStatusText(U8("工具：选择"), 1);
    SetStatusText(U8("光标：-- , -- mm"), 2);
}

// =========================== 左右栏的收起 / 展开 ===========================
void MainFrame::ShowLibrary(bool show)
{
    libraryPanel_->Show(show);
    Layout();

    // 同步“视图 -> 显示元件库”前的勾选状态
    if (auto* bar = GetMenuBar())
    {
        if (auto* item = bar->FindItem(ID_ToggleLibrary))
        {
            item->Check(show);
        }
    }
}

void MainFrame::ShowProperty(bool show)
{
    propertyPanel_->Show(show);
    Layout();

    if (auto* bar = GetMenuBar())
    {
        if (auto* item = bar->FindItem(ID_ToggleProperty))
        {
            item->Check(show);
        }
    }
}

void MainFrame::OnToggleLibrary(wxCommandEvent&)
{
    ShowLibrary(!libraryPanel_->IsShown());
}

void MainFrame::OnToggleProperty(wxCommandEvent&)
{
    ShowProperty(!propertyPanel_->IsShown());
}

// ============================== 简单事件处理 ==============================
void MainFrame::OnExit(wxCommandEvent&)
{
    Close();
}

void MainFrame::OnAbout(wxCommandEvent&)
{
    wxMessageBox(U8("EDA 实验一 —— 封装编辑器（窗口框架）"),
                 U8("关于"), wxOK | wxICON_INFORMATION, this);
}
