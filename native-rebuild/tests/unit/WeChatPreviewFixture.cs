// Isolated accessibility fixture; no connection to WeChat or user data.
using System;
using System.Windows;
using System.Windows.Automation;
using System.Windows.Controls;
using System.Windows.Interop;
public class WeChatPreviewFixture : Window {
    ListBoxItem item;
    [STAThread] public static void Main() {
        new Application().Run(new WeChatPreviewFixture());
    }
    WeChatPreviewFixture() {
        Title = "Lume WeChat Preview Fixture";
        Width = 400; Height = 240; Left = -20000; Top = -20000; ShowInTaskbar = false; ShowActivated = false;
        var list = new ListBox();
        AutomationProperties.SetAutomationId(list, "session_list");
        item = new ListBoxItem { Content = "Test Chat baseline 16:30" };
        AutomationProperties.SetAutomationId(item, "session_item_Test Chat");
        AutomationProperties.SetName(item, "Test Chat baseline 16:30");
        list.Items.Add(item);
        var panel = new StackPanel(); panel.Children.Add(list);
        var history = new ListBox();
        AutomationProperties.SetAutomationId(history, "chat_message_list");
        history.Items.Add("MUST NOT BE READ: unrelated chat history");
        panel.Children.Add(history); Content = panel;
        SourceInitialized += delegate {
            HwndSource.FromHwnd(new WindowInteropHelper(this).Handle).AddHook(Hook);
        };
    }
    IntPtr Hook(IntPtr hwnd, int message, IntPtr w, IntPtr l, ref bool handled) {
        if (message == 0x8001) {
            string value = w.ToInt64() == 2 ? "Test Chat second incoming message 16:32" : "Test Chat incoming screenshot [图片] 16:31";
            AutomationProperties.SetName(item, value); item.Content = value; handled = true;
        }
        if (message == 0x8002) { Close(); handled = true; }
        return IntPtr.Zero;
    }
}
