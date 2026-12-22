// Record the visible Smart Array composition in a disposable WPF editor.
// Use capture_smart_array.ps1 in a test VM with the DIME Array profile installed.
using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;

[ComImport, Guid("71C6E74C-0F28-11D8-A82A-00065B84435C"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IProfiles
{
    void ActivateProfile(uint type, ushort language, ref Guid service, ref Guid profile, IntPtr layout, uint flags);
}

class SmartArrayVisual
{
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern IntPtr WindowFromPoint(System.Drawing.Point point);
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extra);
    [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);
    static readonly TextBox Editor = new TextBox { FontSize = 32, Padding = new Thickness(30, 40, 0, 0) };
    static readonly Window Host = new Window {
        Title = "DIME Array 30", Content = Editor, WindowStyle = WindowStyle.None,
        WindowState = WindowState.Maximized, Topmost = true
    };

    static void CheckFocus()
    {
        if (!Editor.IsKeyboardFocused || GetForegroundWindow() != new WindowInteropHelper(Host).Handle)
            throw new InvalidOperationException("The editor lost focus.");
    }

    static async Task Key(int key)
    {
        CheckFocus();
        keybd_event((byte)key, 0, 0, UIntPtr.Zero);
        keybd_event((byte)key, 0, 2, UIntPtr.Zero);
        await Task.Delay(140);
    }

    static async Task Capture(string name)
    {
        await Task.Delay(180);
        CheckFocus();
        var origin = Editor.PointToScreen(new System.Windows.Point(0, 0));
        var corner = Editor.PointToScreen(new System.Windows.Point(Editor.ActualWidth, Editor.ActualHeight));
        using (var image = new Bitmap((int)(corner.X - origin.X), (int)(corner.Y - origin.Y)))
        using (var graphics = Graphics.FromImage(image))
        {
            graphics.CopyFromScreen((int)origin.X, (int)origin.Y, 0, 0, image.Size);
            image.Save(name + ".png", ImageFormat.Png);
        }
        string line = String.Format("{0} [{1}] caret={2}", name, Editor.Text, Editor.CaretIndex);
        File.AppendAllText("observations.txt", line + Environment.NewLine, System.Text.Encoding.UTF8);
    }

    static async Task Sequence(string keys, string name)
    {
        foreach (char key in keys) await Key(key);
        await Capture(name);
    }

    static async Task Clear()
    {
        await Key(27);
        await Key(27);
        Editor.Clear();
    }

    static async Task Run()
    {
        Host.Activate();
        Editor.Focus();
        await Task.Delay(400);
        var handle = new WindowInteropHelper(Host).Handle;
        if (GetForegroundWindow() != handle) {
            var center = Editor.PointToScreen(new System.Windows.Point(Editor.ActualWidth / 2, Editor.ActualHeight / 2));
            var point = new System.Drawing.Point((int)center.X, (int)center.Y);
            if (WindowFromPoint(point) != handle || !SetCursorPos(point.X, point.Y))
                throw new InvalidOperationException("The test editor is obscured.");
            mouse_event(2, 0, 0, 0, UIntPtr.Zero);
            mouse_event(4, 0, 0, 0, UIntPtr.Zero);
            await Task.Delay(350);
        }
        CheckFocus();
        var profiles = (IProfiles)Activator.CreateInstance(Type.GetTypeFromCLSID(
            new Guid("33C53A50-F456-4884-B049-85FD643ECFED")));
        Guid service = new Guid("1DE68A87-FF3B-46A0-8F80-46730B2491B1");
        Guid array = new Guid("5DFC1743-638C-4F61-9E76-FCFA9707F450");
        profiles.ActivateProfile(1, 0x0404, ref service, ref array, IntPtr.Zero, 0x10000005);
        await Task.Delay(700);
        string expected = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "DIME.dll");
        bool found = false;
        foreach (ProcessModule module in Process.GetCurrentProcess().Modules)
        {
            if (!String.Equals(module.ModuleName, "DIME.dll", StringComparison.OrdinalIgnoreCase)) continue;
            Console.WriteLine("Module: " + module.FileName);
            if (!String.Equals(module.FileName, expected, StringComparison.OrdinalIgnoreCase))
                throw new InvalidOperationException("Unexpected DIME build.");
            found = true;
        }
        if (!found) throw new InvalidOperationException("DIME did not load.");
        await Sequence("A", "01-a");
        await Sequence("A", "02-aa");
        await Sequence("A", "03-aaa");
        await Key(8);
        await Capture("04-backspace");
        await Clear();
        foreach (var keys in new[] { "A2", "A0", "AA2", "AA7", "A2AA4", "A ", "AA " })
        {
            await Sequence(keys, "select-" + keys.Replace(" ", "-space"));
            await Clear();
        }
        await Sequence("W1", "symbols");
        await Clear();
        await Sequence("HG", "hg");
        await Sequence("0", "radicals");
        await Clear();
        await Sequence("A2W11AA7", "sentence");
        await Clear();
        await Sequence("A2AA2", "neighbors");
        await Key(37);
        await Sequence("AA7", "middle");
        await Clear();
        await Key('A');
        await Key('2');
        await Key(40);
        await Capture("correction");
        await Sequence("1", "corrected");
        await Clear();
        await Sequence("A2AA2AA7A0", "four-units");
        for (int i = 0; i < 3; ++i) await Key(37);
        await Key(40);
        await Capture("first-correction");
        await Key(27);
        await Capture("dismissed");
        await Clear();
        GC.KeepAlive(profiles);
    }

    [STAThread]
    static int Main()
    {
        var app = new Application();
        int result = 1;
        Host.ContentRendered += async delegate {
            try { await Run(); result = 0; }
            catch (Exception error) { Console.Error.WriteLine(error); }
            finally { Host.Close(); }
        };
        app.Run(Host);
        return result;
    }
}
