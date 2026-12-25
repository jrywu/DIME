// Type at the corners and the edges of each monitor with real keys, and record the place of each DIME window (issue #162).
// Purpose: check that the candidate list and the notifications stay in the work area and do not cover the text line.
// Use, only in a disposable Windows VM with DIME installed:
//   ListPositionTyping.exe <output folder> <name of the run> [<file with the sets of keys>]
// Each line of the file has a name, a tab, the method (array or phonetic), a tab, and the keys with spaces between them.
// A key is a letter, a digit, or SPACE, DOWN, ENTER, SHIFT or ESC. A plus sign takes a picture.
// The program writes one PNG file for each picture, and <name of the run>.txt with one line for each DIME window.
// The exit code is the number of windows with a wrong place and of pictures without a DIME window, at most 250.
// Compile it with /target:winexe and scripts\ListPositionTyping.manifest. Put DIME.dll next to the program. The program follows the DPI of each monitor.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
using System.Runtime.Versioning;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;
using System.Windows.Threading;

// WPF follows the DPI of each monitor only for a program of .NET Framework 4.6.2 or later.
[assembly: TargetFramework(".NETFramework,Version=v4.8")]

[ComImport, Guid("71C6E74C-0F28-11D8-A82A-00065B84435C"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IProfiles
{
    void ActivateProfile(uint type, ushort language, ref Guid service, ref Guid profile, IntPtr layout, uint flags);
}

class ListPositionTyping
{
    [StructLayout(LayoutKind.Sequential)] struct Box { public int Left, Top, Right, Bottom; }
    delegate bool Visit(IntPtr window, IntPtr data);
    [DllImport("user32.dll")] static extern bool EnumWindows(Visit visit, IntPtr data);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr window, StringBuilder name, int size);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out Box box);
    [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr window);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr window, IntPtr after, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extra);
    [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);

    static string output, run;
    static int wrong;
    static readonly List<string> lines = new List<string>();
    TextBox editor;
    Window host;

    static byte Code(string key)
    {
        switch (key)
        {
        case "SPACE": return 32;
        case "DOWN": return 40;
        case "ENTER": return 13;
        case "SHIFT": return 16;
        case "ESC": return 27;
        case ",": return 0xBC;
        case ".": return 0xBE;
        case "/": return 0xBF;
        case ";": return 0xBA;
        default: return (byte)Char.ToUpperInvariant(key[0]);
        }
    }

    async Task Press(string key)
    {
        keybd_event(Code(key), 0, 0, UIntPtr.Zero);
        await Task.Delay(30);
        keybd_event(Code(key), 0, 2, UIntPtr.Zero);
        await Task.Delay(70);
    }

    void Record(string name, System.Windows.Forms.Screen screen)
    {
        var work = screen.WorkingArea;
        var caret = editor.GetRectFromCharacterIndex(editor.CaretIndex);
        int top = (int)editor.PointToScreen(caret.TopLeft).Y, bottom = (int)editor.PointToScreen(caret.BottomRight).Y;
        int first = (int)editor.PointToScreen(editor.GetRectFromCharacterIndex(0).TopLeft).X, last = (int)editor.PointToScreen(caret.TopLeft).X;
        lines.Add(String.Format("{0}\tline {1}-{2}\ttext {8}-{3}\twork {4},{5},{6},{7}", name, top, bottom,
            last, work.Left, work.Top, work.Right, work.Bottom, first));
        int found = 0;
        EnumWindows(delegate(IntPtr window, IntPtr data) {
            var type = new StringBuilder(100);
            GetClassName(window, type, 100);
            if (!IsWindowVisible(window) || (type.ToString() != "DIME.CandidateWindow" && type.ToString() != "DIME.NotifyWindow")) return true;
            ++found;
            Box box;
            GetWindowRect(window, out box);
            bool inside = box.Left >= work.Left && box.Top >= work.Top && box.Right <= work.Right && box.Bottom <= work.Bottom;
            bool covers = box.Top < bottom && box.Bottom > top;
            // A list that has no room above and below the line goes beside the text. Two pixels are for the rounding of the DPI.
            int high = box.Bottom - box.Top;
            bool beside = covers && high > top - work.Top && high > work.Bottom - bottom && (box.Left >= last - 2 || box.Right <= first + 2);
            if (beside) covers = false;
            if (!inside || covers) ++wrong;
            lines.Add(String.Format("\t{0}\t{1},{2},{3},{4}\t{5}", type, box.Left, box.Top, box.Right, box.Bottom,
                !inside ? "OUTSIDE" : covers ? "COVERS THE LINE" : beside ? "good, beside the text" : "good"));
            return true;
        }, IntPtr.Zero);
        if (found == 0) { ++wrong; lines.Add("\tNO DIME WINDOW"); }
        using (var picture = new Bitmap(screen.Bounds.Width, screen.Bounds.Height))
        {
            using (var graphics = Graphics.FromImage(picture)) graphics.CopyFromScreen(screen.Bounds.Location, System.Drawing.Point.Empty, picture.Size);
            picture.Save(Path.Combine(output, run + "-" + name + ".png"), ImageFormat.Png);
        }
    }

    async Task Type(string[] sets)
    {
        var profiles = (IProfiles)Activator.CreateInstance(System.Type.GetTypeFromCLSID(new Guid("33C53A50-F456-4884-B049-85FD643ECFED")));
        Guid service = new Guid("1DE68A87-FF3B-46A0-8F80-46730B2491B1");
        IntPtr handle = new WindowInteropHelper(host).Handle;
        // The horizontal and the vertical place in the work area: 0 is the left or the top edge, 2 is the right or the bottom edge.
        var places = new[] {
            new { Name = "bottom-left", X = 0, Y = 2 }, new { Name = "bottom-middle", X = 1, Y = 2 }, new { Name = "bottom-right", X = 2, Y = 2 },
            new { Name = "left", X = 0, Y = 1 }, new { Name = "right", X = 2, Y = 1 },
            new { Name = "top-left", X = 0, Y = 0 }, new { Name = "top-right", X = 2, Y = 0 } };
        var screens = System.Windows.Forms.Screen.AllScreens;
        for (int number = 0; number < screens.Length; ++number)
        {
            var work = screens[number].WorkingArea;
            // Go to the monitor first, because the size of the window depends on its DPI.
            SetWindowPos(handle, IntPtr.Zero, work.Left + work.Width / 2, work.Top + work.Height / 2, 0, 0, 0x15);
            await Task.Delay(500);
            int dpi = (int)GetDpiForWindow(handle), width = 420 * dpi / 96, height = 60 * dpi / 96;
            lines.Add(String.Format("#monitor {0}\t{1}\tDPI {2}", number + 1, screens[number].Bounds, dpi));
            foreach (string set in sets)
            {
                var part = set.Split('\t');
                Guid method = new Guid(part[1] == "phonetic" ? "26892981-14E3-447B-AF2C-9067CD4A4A8A" : "5DFC1743-638C-4F61-9E76-FCFA9707F450");
                foreach (var place in places)
                {
                    editor.Clear();
                    int left = work.Left + (work.Width - width) * place.X / 2, top = work.Top + (work.Height - height) * place.Y / 2;
                    SetWindowPos(handle, IntPtr.Zero, left, top, width, height, 0x14);
                    host.Activate();
                    editor.Focus();
                    await Task.Delay(200);
                    if (GetForegroundWindow() != handle)
                    {
                        SetCursorPos(left + width / 2, top + height / 2);
                        mouse_event(2, 0, 0, 0, UIntPtr.Zero);
                        mouse_event(4, 0, 0, 0, UIntPtr.Zero);
                        await Task.Delay(400);
                    }
                    if (GetForegroundWindow() != handle) throw new InvalidOperationException("The editor lost focus.");
                    profiles.ActivateProfile(1, 0x0404, ref service, ref method, IntPtr.Zero, 0x10000005);
                    await Task.Delay(300);
                    int picture = 0;
                    foreach (string key in part[2].Split(' '))
                    {
                        if (key != "+") { await Press(key); continue; }
                        await Task.Delay(300);
                        Record("monitor" + (number + 1) + "-" + part[0] + "-" + place.Name + "-" + ++picture, screens[number]);
                    }
                    await Press("ESC");
                    await Press("ESC");
                    await Press("ESC");
                }
            }
        }
        foreach (ProcessModule module in Process.GetCurrentProcess().Modules)
            if (module.ModuleName.StartsWith("DIME", StringComparison.OrdinalIgnoreCase)) lines.Add("#module\t" + module.FileName + "\t" + module.FileVersionInfo.FileVersion);
        GC.KeepAlive(profiles);
    }

    [STAThread]
    static int Main(string[] arguments)
    {
        output = Path.GetFullPath(arguments[0]);
        run = arguments[1];
        string[] sets = arguments.Length > 2 ? File.ReadAllLines(arguments[2]) : new[] { "symbols\tarray\tw 1 + DOWN +" };
        Directory.CreateDirectory(output);
        var test = new ListPositionTyping();
        // Three quarters of the box are free at the left, so that the caret is not at the edge of the screen.
        test.editor = new TextBox { FontSize = 20, Padding = new Thickness(200, 8, 0, 0) };
        test.host = new Window { Title = "DIME position", Content = test.editor, WindowStyle = WindowStyle.None, ResizeMode = ResizeMode.NoResize, Topmost = true };
        bool done = false;
        test.host.ContentRendered += async delegate {
            try { await test.Type(sets); done = true; }
            catch (Exception error) { lines.Add("#error\t" + error); }
            File.WriteAllLines(Path.Combine(output, run + ".txt"), lines, new UTF8Encoding(false));
            test.host.Close();
        };
        test.host.Closed += delegate { Dispatcher.CurrentDispatcher.InvokeShutdown(); };
        test.host.Show();
        Dispatcher.Run();
        return done ? Math.Min(wrong, 250) : 255;
    }
}
