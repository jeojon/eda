#include"app.hpp"
#include"MainFrame.hpp"


wxIMPLEMENT_APP(MyApp); //进入主循环

// 定义的初始化函数, 用于创建主窗口
bool MyApp::OnInit()
{
    MainFrame *frame = new MainFrame();
    frame->Show(true);
    return true;
}