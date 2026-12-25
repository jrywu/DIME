// Type near the corners of the work area with real keys, and record the place of each DIME window (issue #162).
// Purpose: check that the candidate list and the notifications stay in the work area and do not cover the text line.
// Use, only in a disposable Windows VM with DIME installed:
//   ListPositionTyping.exe <output folder> <name of the run> [<file with the sets of keys>]
// Each line of the file has a name, a tab, the method (array or phonetic), a tab, and the keys with spaces between them.
// A key is a letter, a digit, or SPACE, DOWN, ENTER, SHIFT or ESC. A plus sign takes a picture.
// The program writes one PNG file for each picture, and <name of the run>.txt with one line for each DIME window.
// The exit code is the number of windows with a wrong place, at most 250.
// Put DIME.dll next to the program and use scripts\SmartArrayVisual.manifest, or use the installed DIME.dll.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;
using System.Windows.Threading;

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
    [DllImport("user32.dll")] static extern bool SystemParametersInfo(uint action, uint size, out Box box, uint flags);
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
        await Task.Delay(150);
    }

    void Record(string name, Box work)
    {
        var caret = editor.GetRectFromCharacterIndex(editor.CaretIndex);
        int top = (int)editor.PointToScreen(caret.TopLeft).Y, bottom = (int)editor.PointToScreen(caret.BottomRight).Y;
        lines.Add(String.Format("{0}\tline {1}-{2}\tcaret {3}\twork {4},{5},{6},{7}", name, top, bottom,
            (int)editor.PointToScreen(caret.TopLeft).X, work.Left, work.Top, work.Right, work.Bottom));
        EnumWindows(delegate(IntPtr window, IntPtr data) {
            var type = new StringBuilder(100);
            GetClassName(window, type, 100);
            if (!IsWindowVisible(window) || (type.ToString() != "DIME.CandidateWindow" && type.ToString() != "DIME.NotifyWindow")) return true;
            Box box;
            GetWindowRect(window, out box);
            bool inside = box.Left >= work.Left && box.Top >= work.Top && box.Right <= work.Right && box.Bottom <= work.Bottom;
            bool covers = box.Top < bottom && box.Bottom > top;
            if (!inside || covers) ++wrong;
            lines.Add(String.Format("\t{0}\t{1},{2},{3},{4}\t{5}", type, box.Left, box.Top, box.Right, box.Bottom,
                !inside ? "OUTSIDE" : covers ? "COVERS THE LINE" : "good"));
            return true;
        }, IntPtr.Zero);
        int width = (int)System.Windows.Forms.Screen.PrimaryScreen.Bounds.Width, height = System.Windows.Forms.Screen.PrimaryScreen.Bounds.Height;
        using (var picture = new Bitmap(width, height))
        {
            using (var graphics = Graphics.FromImage(picture)) graphics.CopyFromScreen(0, 0, 0, 0, picture.Size);
            picture.Save(Path.Combine(output, run + "-" + name + ".png"), ImageFormat.Png);
        }
    }

    async Task Type(string[] sets)
    {
        var profiles = (IProfiles)Activator.CreateInstance(System.Type.GetTypeFromCLSID(new Guid("33C53A50-F456-4884-B049-85FD643ECFED")));
        Guid service = new Guid("1DE68A87-FF3B-46A0-8F80-46730B2491B1");
        IntPtr handle = new WindowInteropHelper(host).Handle;
        Box work;
        SystemParametersInfo(0x30, 0, out work, 0);
        const int width = 420, height = 60;
        var places = new[] {
            new { Name = "bottom-left", X = work.Left, Y = work.Bottom - height }, new { Name = "bottom-middle", X = (work.Left + work.Right - width) / 2, Y = work.Bottom - height },
            new { Name = "bottom-right", X = work.Right - width, Y = work.Bottom - height }, new { Name = "top-left", X = work.Left, Y = work.Top },
            new { Name = "top-right", X = work.Right - width, Y = work.Top }, new { Name = "middle", X = (work.Left + work.Right - width) / 2, Y = (work.Top + work.Bottom) / 2 } };
        foreach (string set in sets)
        {
            var part = set.Split('\t');
            Guid method = new Guid(part[1] == "phonetic" ? "26892981-14E3-447B-AF2C-9067CD4A4A8A" : "5DFC1743-638C-4F61-9E76-FCFA9707F450");
            foreach (var place in places)
            {
                editor.Clear();
                SetWindowPos(handle, IntPtr.Zero, place.X, place.Y, width, height, 0x14);
                host.Activate();
                editor.Focus();
                await Task.Delay(300);
                if (GetForegroundWindow() != handle)
                {
                    SetCursorPos(place.X + width / 2, place.Y + height / 2);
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
                    await Task.Delay(500);
                    Record(part[0] + "-" + place.Name + "-" + ++picture, work);
                }
                await Press("ESC");
                await Press("ESC");
                await Press("ESC");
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
