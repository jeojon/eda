#include "MainFrame.hpp"

#include <wx/filedlg.h>
#include <wx/listbox.h>
#include <wx/scrolwin.h>
#include <wx/treectrl.h>

#include <filesystem>
#include <string>
#include <vector>

namespace // 一些基础的工具函数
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

// 属性面板里加一行：左边标签，右边只读值，返回值框指针方便以后刷新
wxTextCtrl* AddPropertyRow(wxWindow* parent, wxFlexGridSizer* grid, const wxString& label)
{
    grid->Add(new wxStaticText(parent, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    auto* value = new wxTextCtrl(parent, wxID_ANY, U8("--"), wxDefaultPosition,
                                 wxSize(70, -1), wxTE_READONLY);
    grid->Add(value, 1, wxEXPAND);
    return value;
}

// 属性面板里的小分组标题
void AddSection(wxWindow* parent, wxBoxSizer* sizer, const wxString& title)
{
    auto* label = MakeTitle(parent, title);
    sizer->Add(label, 0, wxTOP | wxBOTTOM, 4);
}

// 元件库树里的节点数据：叶子节点存封装文件的完整路径
class LibraryItemData : public wxTreeItemData
{
public:
    explicit LibraryItemData(const std::string& path)
        : path(path)
    {
    }

    std::string path;
};

// 把封装名变成合法文件名（去掉 Windows 不允许的字符）
wxString SafeFileName(const std::string& name)
{
    wxString result = wxString::FromUTF8(name.c_str());
    const char* forbidden = "\\/:*?\"<>|";
    for (const char* ch = forbidden; *ch != '\0'; ++ch)
    {
        result.Replace(wxString(*ch), "_");
    }
    if (result.empty())
    {
        result = "untitled";
    }
    return result;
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

    // 文件相关：菜单和按钮用同一批 ID，所以两种事件都要绑
    Bind(wxEVT_MENU, &MainFrame::OnNew, this, wxID_NEW);
    Bind(wxEVT_BUTTON, &MainFrame::OnNew, this, wxID_NEW);
    Bind(wxEVT_MENU, &MainFrame::OnOpen, this, wxID_OPEN);
    Bind(wxEVT_MENU, &MainFrame::OnSave, this, wxID_SAVE);
    Bind(wxEVT_BUTTON, &MainFrame::OnSave, this, wxID_SAVE);
    Bind(wxEVT_MENU, &MainFrame::OnSaveAs, this, wxID_SAVEAS);
    Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);

    // 元件库
    Bind(wxEVT_MENU, &MainFrame::OnReloadLibrary, this, wxID_REFRESH);
    Bind(wxEVT_BUTTON, &MainFrame::OnReloadLibrary, this, wxID_REFRESH);
    Bind(wxEVT_BUTTON, &MainFrame::OnDeleteFootprint, this, ID_DeleteFootprint);

    // 左右栏收起
    Bind(wxEVT_MENU, &MainFrame::OnToggleLibrary, this, ID_ToggleLibrary);
    Bind(wxEVT_MENU, &MainFrame::OnToggleProperty, this, ID_ToggleProperty);
    Bind(wxEVT_BUTTON, &MainFrame::OnToggleLibrary, this, ID_ToggleLibrary);
    Bind(wxEVT_BUTTON, &MainFrame::OnToggleProperty, this, ID_ToggleProperty);

    // 其它
    Bind(wxEVT_MENU, &MainFrame::OnAbout, this, wxID_ABOUT);
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::OnClose, this);

    RefreshProperties();
    RefreshLibrary();
    UpdateTitle();
    Centre();
}

// 菜单栏
void MainFrame::BuildMenuBar()
{
    auto* fileMenu = new wxMenu;
    fileMenu->Append(wxID_NEW, U8("新建封装\tCtrl+N"));
    fileMenu->Append(wxID_OPEN, U8("打开封装...\tCtrl+O"));
    fileMenu->Append(wxID_SAVE, U8("保存封装\tCtrl+S"));
    fileMenu->Append(wxID_SAVEAS, U8("另存为...\tCtrl+Shift+S"));
    fileMenu->AppendSeparator();
    fileMenu->Append(wxID_EXIT, U8("退出"));

    auto* editMenu = new wxMenu;
    editMenu->Append(wxID_UNDO, U8("撤销\tCtrl+Z"));
    editMenu->Append(wxID_REDO, U8("重做\tCtrl+Y"));
    editMenu->AppendSeparator();
    editMenu->Append(wxID_DELETE, U8("删除选中图元\tDel"));
    editMenu->Append(wxID_REFRESH, U8("刷新元件库\tF5"));

    auto* viewMenu = new wxMenu;
    viewMenu->AppendCheckItem(ID_ToggleLibrary, U8("显示元件库"));
    viewMenu->AppendCheckItem(ID_ToggleProperty, U8("显示属性"));
    viewMenu->AppendSeparator();
    viewMenu->Append(ID_FitView, U8("适配画布\tF"));
    viewMenu->Append(wxID_ZOOM_IN, U8("放大\tCtrl++"));
    viewMenu->Append(wxID_ZOOM_OUT, U8("缩小\tCtrl+-"));
    viewMenu->Append(ID_ZoomReset, U8("实际大小\tCtrl+0"));
    viewMenu->AppendSeparator();
    viewMenu->AppendCheckItem(ID_ToggleGrid, U8("显示网格\tG"));
    viewMenu->Check(ID_ToggleLibrary, true);  // 初始：两栏都显示、网格打开
    viewMenu->Check(ID_ToggleProperty, true);
    viewMenu->Check(ID_ToggleGrid, true);

    auto* helpMenu = new wxMenu;
    helpMenu->Append(wxID_ABOUT, U8("关于"));

    auto* bar = new wxMenuBar;
    bar->Append(fileMenu, U8("文件"));
    bar->Append(editMenu, U8("编辑"));
    bar->Append(viewMenu, U8("视图"));
    bar->Append(helpMenu, U8("帮助"));
    SetMenuBar(bar);
}

// 中间的主体部分三栏, 左侧选择元件库, 中间是画布, 右侧是属性栏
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

    // 右栏：属性，宽度固定
    propertyPanel_ = BuildPropertyPanel(root);
    propertyPanel_->SetMinSize(wxSize(220, -1));
    propertyPanel_->SetMaxSize(wxSize(220, -1));

    row->Add(libraryPanel_, 0, wxEXPAND | wxALL, 5);
    row->Add(canvasPanel_, 1, wxEXPAND | wxTOP | wxBOTTOM, 5);
    row->Add(propertyPanel_, 0, wxEXPAND | wxALL, 5);
    root->SetSizer(row);

    auto* frameSizer = new wxBoxSizer(wxVERTICAL); // 把根面板设置好
    frameSizer->Add(root, 1, wxEXPAND);
    SetSizer(frameSizer);
}

// 左侧：元件库 + 封装
wxPanel* MainFrame::BuildLibraryPanel(wxWindow* parent)
{
    auto* panel = new wxPanel(parent, wxID_ANY);
    auto* sizer = new wxBoxSizer(wxVERTICAL);

    AddTitleRow(panel, sizer, U8("元件库"), ID_ToggleLibrary);

    // 元件库树：分类节点下挂封装文件
    libraryTree_ = new wxTreeCtrl(panel, wxID_ANY);
    libraryTree_->Bind(wxEVT_TREE_SEL_CHANGED, &MainFrame::OnLibrarySelected, this);
    sizer->Add(libraryTree_, 3, wxEXPAND | wxBOTTOM, 4);

    // 按钮 ID 和菜单项保持一致，一个处理函数同时响应菜单和按钮
    auto* libraryButtons = new wxGridSizer(2, 4, 4);
    libraryButtons->Add(new wxButton(panel, wxID_REFRESH, U8("刷新")), 1, wxEXPAND);
    libraryButtons->Add(new wxButton(panel, ID_DeleteFootprint, U8("删除")), 1, wxEXPAND);
    sizer->Add(libraryButtons, 0, wxEXPAND | wxBOTTOM, 10);

    // 封装列表：显示当前分类下的封装
    sizer->Add(MakeTitle(panel, U8("封装")), 0, wxBOTTOM, 4);
    footprintList_ = new wxListBox(panel, wxID_ANY);
    footprintList_->Bind(wxEVT_LISTBOX, &MainFrame::OnFootprintSelected, this);
    sizer->Add(footprintList_, 2, wxEXPAND | wxBOTTOM, 4);

    auto* footprintButtons = new wxGridSizer(2, 4, 4);
    footprintButtons->Add(new wxButton(panel, wxID_NEW, U8("新建")), 1, wxEXPAND);
    footprintButtons->Add(new wxButton(panel, wxID_SAVE, U8("保存")), 1, wxEXPAND);
    sizer->Add(footprintButtons, 0, wxEXPAND);

    panel->SetSizer(sizer);
    return panel;
}

// 中间：画布
wxPanel* MainFrame::BuildCanvasPanel(wxWindow* parent)
{
    // 画布先只是一个空面板；等 FootprintCanvas 做好后把这里换成画布控件
    auto* panel = new wxPanel(parent, wxID_ANY);
    panel->SetBackgroundColour(wxColour(250, 250, 250));
    return panel;
}

// 右侧：属性
wxPanel* MainFrame::BuildPropertyPanel(wxWindow* parent)
{
    // 用可滚动面板，窗口变矮时可以滚动，不会把内容裁掉
    auto* panel = new wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition,
                                       wxDefaultSize, wxVSCROLL);
    panel->SetScrollRate(0, 10);
    auto* sizer = new wxBoxSizer(wxVERTICAL);

    AddTitleRow(panel, sizer, U8("属性"), ID_ToggleProperty);

    // ---------- 封装属性 ----------
    auto* metaGrid = new wxFlexGridSizer(2, 4, 4);
    metaGrid->AddGrowableCol(1);
    fields_.name = AddPropertyRow(panel, metaGrid, U8("名称"));
    fields_.category = AddPropertyRow(panel, metaGrid, U8("分类"));
    fields_.unit = AddPropertyRow(panel, metaGrid, U8("单位"));
    sizer->Add(metaGrid, 0, wxEXPAND | wxBOTTOM, 4);

    sizer->Add(new wxStaticText(panel, wxID_ANY, U8("描述")), 0, wxBOTTOM, 2);
    fields_.description = new wxTextCtrl(panel, wxID_ANY, U8("--"), wxDefaultPosition,
                                         wxSize(-1, 56), wxTE_MULTILINE | wxTE_READONLY);
    sizer->Add(fields_.description, 0, wxEXPAND | wxBOTTOM, 4);

    // ---------- 图元属性 ----------
    AddSection(panel, sizer, U8("图元属性"));

    auto* itemGrid = new wxFlexGridSizer(2, 4, 4);
    itemGrid->AddGrowableCol(1);
    fields_.itemType = AddPropertyRow(panel, itemGrid, U8("类型"));
    fields_.itemNumber = AddPropertyRow(panel, itemGrid, U8("编号"));
    fields_.itemX = AddPropertyRow(panel, itemGrid, "X / mm");
    fields_.itemY = AddPropertyRow(panel, itemGrid, "Y / mm");
    fields_.itemWidth = AddPropertyRow(panel, itemGrid, U8("宽 / mm"));
    fields_.itemHeight = AddPropertyRow(panel, itemGrid, U8("高 / mm"));
    fields_.itemRotation = AddPropertyRow(panel, itemGrid, U8("旋转 / deg"));
    fields_.itemLayer = AddPropertyRow(panel, itemGrid, U8("图层"));
    fields_.itemLineWidth = AddPropertyRow(panel, itemGrid, U8("线宽 / mm"));
    sizer->Add(itemGrid, 0, wxEXPAND | wxBOTTOM, 6);

    sizer->Add(new wxButton(panel, ID_ApplyProperties, U8("应用属性")), 0, wxEXPAND);

    panel->SetSizer(sizer);
    panel->FitInside();
    return panel;
}

// 状态栏
void MainFrame::BuildStatusBar()
{
    CreateStatusBar(3);  // 状态提示 | 当前工具 | 光标坐标
    const int widths[] = {-1, 160, 200};
    SetStatusWidths(3, widths);
    SetStatusText(U8("就绪"), 0);
    SetStatusText(U8("工具：选择"), 1);
    SetStatusText(U8("光标：-- , -- mm"), 2);
}

// ============================ 文件 / 数据操作 ============================

// 新建：清空当前封装，状态变成“未保存”
void MainFrame::NewFootprint()
{
    currentFootprint_ = Footprint{};
    currentFootprint_.name = "Untitled";
    currentFootprint_.category = "未分类";
    currentPath_.clear();
    SetDirty(true);
    UpdateTitle();
    RefreshProperties();
    SetStatusMessage(U8("已新建空白封装"));
}

// 打开：弹出文件对话框，选中后加载
bool MainFrame::OpenFootprint()
{
    const wxString defaultDir = wxString::FromUTF8(DefaultFootprintDirectory().c_str());
    wxFileDialog dialog(this, U8("打开封装"), defaultDir, wxEmptyString,
                        U8("EDA 封装文件 (*.fp)|*.fp|所有文件 (*.*)|*.*"),
                        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() != wxID_OK)
    {
        return false;
    }
    return LoadFootprintFromFile(dialog.GetPath());
}

// 保存：没有路径就先“另存为”
bool MainFrame::SaveFootprint()
{
    if (currentPath_.empty())
    {
        return SaveFootprintAs();
    }

    std::string error;
    if (!SaveFootprintFile(currentPath_.utf8_string(), currentFootprint_, &error))
    {
        wxMessageBox(U8("保存失败：\n") + wxString::FromUTF8(error.c_str()),
                     U8("保存封装"), wxOK | wxICON_ERROR, this);
        return false;
    }

    SetDirty(false);
    RefreshLibrary();
    SetStatusMessage(U8("已保存：") + currentPath_);
    return true;
}

// 另存为：选路径，自动补 .fp 后缀
bool MainFrame::SaveFootprintAs()
{
    const wxString defaultDir = wxString::FromUTF8(DefaultFootprintDirectory().c_str());
    wxString suggested = SafeFileName(currentFootprint_.name);
    suggested += ".fp";

    wxFileDialog dialog(this, U8("保存封装"), defaultDir, suggested,
                        U8("EDA 封装文件 (*.fp)|*.fp|所有文件 (*.*)|*.*"),
                        wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dialog.ShowModal() != wxID_OK)
    {
        return false;
    }

    wxString path = dialog.GetPath();
    if (!path.Lower().EndsWith(".fp"))
    {
        path += ".fp";
    }

    std::string error;
    if (!SaveFootprintFile(path.utf8_string(), currentFootprint_, &error))
    {
        wxMessageBox(U8("保存失败：\n") + wxString::FromUTF8(error.c_str()),
                     U8("保存封装"), wxOK | wxICON_ERROR, this);
        return false;
    }

    currentPath_ = path;
    SetDirty(false);
    RefreshLibrary();
    SetStatusMessage(U8("已保存：") + path);
    return true;
}

// 从文件加载到 currentFootprint_
bool MainFrame::LoadFootprintFromFile(const wxString& path)
{
    Footprint loaded;
    std::string error;
    if (!LoadFootprintFile(path.utf8_string(), loaded, &error))
    {
        wxMessageBox(U8("打开封装失败：\n") + wxString::FromUTF8(error.c_str()),
                     U8("打开封装"), wxOK | wxICON_ERROR, this);
        return false;
    }

    currentFootprint_ = std::move(loaded);
    currentPath_ = path;
    SetDirty(false);
    UpdateTitle();
    RefreshProperties();
    SetStatusMessage(U8("已打开：") + path);
    return true;
}

// 有未保存修改时问用户：保存 / 不保存 / 取消
bool MainFrame::ConfirmDiscardChanges()
{
    if (!dirty_)
    {
        return true;
    }

    const int answer = wxMessageBox(U8("当前封装有未保存的修改，是否先保存？"),
                                    U8("未保存的修改"),
                                    wxYES_NO | wxCANCEL | wxICON_QUESTION, this);
    if (answer == wxCANCEL)
    {
        return false;
    }
    if (answer == wxYES)
    {
        return SaveFootprint();
    }
    return true;  // 不保存，继续
}

// 删除封装列表里选中的文件
void MainFrame::DeleteSelectedFootprint()
{
    const int selection = footprintList_->GetSelection();
    if (selection == wxNOT_FOUND || selection >= static_cast<int>(footprintPaths_.size()))
    {
        return;
    }

    const std::string path = footprintPaths_[selection];
    const wxString display = wxString::FromUTF8(path.c_str());
    if (wxMessageBox(U8("确定删除封装文件？\n") + display, U8("删除封装"),
                     wxYES_NO | wxNO_DEFAULT | wxICON_WARNING, this) != wxYES)
    {
        return;
    }

    std::error_code code;
    std::filesystem::remove(std::filesystem::u8path(path), code);
    if (code)
    {
        wxMessageBox(U8("删除失败：\n") + wxString::FromUTF8(code.message().c_str()),
                     U8("删除封装"), wxOK | wxICON_ERROR, this);
        return;
    }

    // 删掉的是当前打开的文件，就清空路径
    if (display == currentPath_)
    {
        currentPath_.clear();
        SetDirty(true);
    }
    RefreshLibrary();
    SetStatusMessage(U8("已删除：") + display);
}

// ============================ 界面刷新 ============================

// 扫描元件库目录，重建左栏的树和列表
void MainFrame::RefreshLibrary()
{
    std::string error;
    libraryEntries_ = ScanFootprintDirectory(DefaultFootprintDirectory(), &error);

    libraryTree_->DeleteAllItems();
    const wxTreeItemId root = libraryTree_->AddRoot(U8("元件库"));

    wxString lastCategory;
    wxTreeItemId categoryItem;
    for (const FootprintEntry& entry : libraryEntries_)
    {
        const wxString category = wxString::FromUTF8(entry.category.c_str());
        if (!categoryItem.IsOk() || category != lastCategory)
        {
            lastCategory = category;
            categoryItem = libraryTree_->AppendItem(root, category);
        }
        const wxTreeItemId leaf =
            libraryTree_->AppendItem(categoryItem, wxString::FromUTF8(entry.name.c_str()));
        libraryTree_->SetItemData(leaf, new LibraryItemData(entry.path));
    }
    libraryTree_->ExpandAll();

    FillFootprintList(std::string());  // 默认显示全部封装

    if (error.empty())
    {
        SetStatusMessage(U8("元件库：") + wxString::Format("%lu", static_cast<unsigned long>(libraryEntries_.size())) + U8(" 个封装"));
    }
    else
    {
        SetStatusMessage(wxString::FromUTF8(error.c_str()));
    }
}

// 按分类填封装列表（category 为空表示全部）
void MainFrame::FillFootprintList(const std::string& category)
{
    footprintList_->Clear();
    footprintPaths_.clear();

    for (const FootprintEntry& entry : libraryEntries_)
    {
        if (!category.empty() && entry.category != category)
        {
            continue;
        }
        footprintList_->Append(wxString::FromUTF8(entry.name.c_str()));
        footprintPaths_.push_back(entry.path);
    }
}

// 把当前封装的属性填到右栏（图元属性等画布能给出“选中第几个”后再填）
void MainFrame::RefreshProperties()
{
    fields_.name->ChangeValue(wxString::FromUTF8(currentFootprint_.name.c_str()));
    fields_.category->ChangeValue(wxString::FromUTF8(currentFootprint_.category.c_str()));
    fields_.unit->ChangeValue("mm");
    fields_.description->ChangeValue(wxString::FromUTF8(currentFootprint_.description.c_str()));

    fields_.itemType->ChangeValue("--");
    fields_.itemNumber->ChangeValue("--");
    fields_.itemX->ChangeValue("--");
    fields_.itemY->ChangeValue("--");
    fields_.itemWidth->ChangeValue("--");
    fields_.itemHeight->ChangeValue("--");
    fields_.itemRotation->ChangeValue("--");
    fields_.itemLayer->ChangeValue("--");
    fields_.itemLineWidth->ChangeValue("--");
}

// 标题栏：程序名 + 封装名 + 未保存星号
void MainFrame::UpdateTitle()
{
    wxString title = U8("EDA 实验一 - 封装编辑器");
    if (!currentFootprint_.name.empty())
    {
        title += " | " + wxString::FromUTF8(currentFootprint_.name.c_str());
    }
    if (dirty_)
    {
        title += " *";
    }
    SetTitle(title);
}

void MainFrame::SetDirty(bool dirty)
{
    if (dirty_ == dirty)
    {
        return;
    }
    dirty_ = dirty;
    UpdateTitle();
}

void MainFrame::SetStatusMessage(const wxString& text)
{
    SetStatusText(text, 0);
}

// ============================ 左右栏收起 / 展开 ============================

void MainFrame::ShowLibrary(bool show)
{
    libraryPanel_->Show(show);
    Layout();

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

// ============================ 事件处理函数 ============================

void MainFrame::OnNew(wxCommandEvent&)
{
    if (ConfirmDiscardChanges())
    {
        NewFootprint();
    }
}

void MainFrame::OnOpen(wxCommandEvent&)
{
    if (ConfirmDiscardChanges())
    {
        OpenFootprint();
    }
}

void MainFrame::OnSave(wxCommandEvent&)
{
    SaveFootprint();
}

void MainFrame::OnSaveAs(wxCommandEvent&)
{
    SaveFootprintAs();
}

void MainFrame::OnExit(wxCommandEvent&)
{
    Close();  // 会触发 OnClose，那里做未保存确认
}

void MainFrame::OnClose(wxCloseEvent& event)
{
    if (ConfirmDiscardChanges())
    {
        event.Skip();  // 允许关闭
    }
    else
    {
        event.Veto();  // 取消关闭
    }
}

void MainFrame::OnReloadLibrary(wxCommandEvent&)
{
    RefreshLibrary();
}

void MainFrame::OnDeleteFootprint(wxCommandEvent&)
{
    DeleteSelectedFootprint();
}

void MainFrame::OnLibrarySelected(wxTreeEvent&)
{
    const wxTreeItemId item = libraryTree_->GetSelection();
    if (!item.IsOk())
    {
        return;
    }

    // 叶子节点：带路径，直接加载这个封装
    if (auto* data = dynamic_cast<LibraryItemData*>(libraryTree_->GetItemData(item)))
    {
        if (!ConfirmDiscardChanges())
        {
            return;
        }
        LoadFootprintFromFile(wxString::FromUTF8(data->path.c_str()));
        return;
    }

    // 分类节点：按分类过滤下面的封装列表
    if (item == libraryTree_->GetRootItem())
    {
        FillFootprintList(std::string());
    }
    else
    {
        FillFootprintList(libraryTree_->GetItemText(item).utf8_string());
    }
}

void MainFrame::OnFootprintSelected(wxCommandEvent&)
{
    const int selection = footprintList_->GetSelection();
    if (selection == wxNOT_FOUND || selection >= static_cast<int>(footprintPaths_.size()))
    {
        return;
    }
    if (!ConfirmDiscardChanges())
    {
        return;
    }
    LoadFootprintFromFile(wxString::FromUTF8(footprintPaths_[selection].c_str()));
}

void MainFrame::OnAbout(wxCommandEvent&)
{
    wxMessageBox(U8("EDA 实验一 —— 封装编辑器\n\n"
                    "支持：新建 / 打开 / 保存 / 另存为 / 元件库扫描"),
                 U8("关于"), wxOK | wxICON_INFORMATION, this);
}
