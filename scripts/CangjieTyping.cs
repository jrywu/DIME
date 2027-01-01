// Type with real keys through one input method of the installed DIME and compare the text with the expected text.
// scripts/Test-CangjieTyping.ps1 compiles and starts this program in a test VM.
// Use: CangjieTyping.exe <case file> <output file> [<seconds to wait after each case> [<input method> [<milliseconds between keys>]]]
// The input method is cangjie, generic, array, dayi, or phonetic. The defaults are cangjie and 40 milliseconds.
// A line of the case file has a name, the keys, and the expected text, with a tab between them. An empty text field means
// that the program only records the text. Names in braces are keys: {enter} {down} {up} {left} {right} {esc} {back} {shift} {home},
// {pagedown}, and {num0} to {num9} of the numeric keypad.
// An upper-case letter in braces with a plus sign is a key with Shift: {+A}.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Interop;

[ComImport, Guid("71C6E74C-0F28-11D8-A82A-00065B84435C"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IProfiles
{
    void ActivateProfile(uint type, ushort language, ref Guid service, ref Guid profile, IntPtr layout, uint flags);
}

class CangjieTyping
{
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extra);
    [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);
    [DllImport("user32.dll")] static extern short VkKeyScanEx(char key, IntPtr layout);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr LoadKeyboardLayout(string name, uint flags);

    [DllImport("winsqlite3.dll", CharSet = CharSet.Unicode)] static extern int sqlite3_open_v2([MarshalAs(UnmanagedType.LPStr)] string file, out IntPtr db, int flags, IntPtr vfs);
    [DllImport("winsqlite3.dll", CharSet = CharSet.Ansi)] static extern int sqlite3_exec(IntPtr db, string sql, IntPtr call, IntPtr value, IntPtr error);
    [DllImport("winsqlite3.dll")] static extern int sqlite3_close(IntPtr db);

    // Other processes keep the database open, so the test removes the learned data and not the file.
    static void Forget()
    {
        IntPtr db;
        string file = Path.Combine(Environment.GetEnvironmentVariable("APPDATA"), "DIME", "Database", "lime.db");
        if (!File.Exists(file) || sqlite3_open_v2(file, out db, 2, IntPtr.Zero) != 0) return;
        int code = sqlite3_exec(db, "PRAGMA busy_timeout=3000; UPDATE cj SET score=0 WHERE score<>0; DELETE FROM ngram WHERE basescore IS NULL; UPDATE ngram SET userscore=0,customorder=NULL WHERE userscore<>0 OR customorder IS NOT NULL", IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
        sqlite3_close(db);
        if (code != 0) throw new InvalidOperationException("The learned data stayed: " + code);
    }

    static readonly TextBox Editor = new TextBox { FontSize = 32, AcceptsReturn = false };
    static readonly Window Host = new Window { Title = "DIME typing", Content = Editor, Width = 900, Height = 300, Topmost = true };
    static readonly Stopwatch Clock = Stopwatch.StartNew();
    static readonly List<double> Times = new List<double>();
    static TaskCompletionSource<double> released;
    static IntPtr layout;
    static int pause = 40;
    static readonly Dictionary<string, string> Methods = new Dictionary<string, string> {
        {"cangjie", "6C2D1C12-2A5E-46D5-98EE-12C217A827C7"}, {"generic", "061BEEA7-FFF9-420C-B3F6-A9047AFD0877"},
        {"array", "5DFC1743-638C-4F61-9E76-FCFA9707F450"}, {"dayi", "36851834-92AD-4397-9F50-800384D5C24C"}, {"phonetic", "26892981-14E3-447B-AF2C-9067CD4A4A8A"} };

    // The message of the key release comes after the complete work for the key press.
    static async Task Key(byte key, bool shift)
    {
        if (!Editor.IsKeyboardFocused || GetForegroundWindow() != new WindowInteropHelper(Host).Handle)
            throw new InvalidOperationException("The editor lost focus.");
        if (shift) keybd_event(0x10, 0x2A, 0, UIntPtr.Zero);
        released = new TaskCompletionSource<double>();
        double start = Clock.Elapsed.TotalMilliseconds;
        keybd_event(key, 0, 0, UIntPtr.Zero);
        keybd_event(key, 0, 2, UIntPtr.Zero);
        if (await Task.WhenAny(released.Task, Task.Delay(10000)) != released.Task) throw new InvalidOperationException("The key did not arrive.");
        Times.Add(released.Task.Result - start);
        if (shift) keybd_event(0x10, 0x2A, 2, UIntPtr.Zero);
        await Task.Delay(pause);
    }

    static async Task Keys(string keys)
    {
        var names = new Dictionary<string, byte> { {"enter", 13}, {"down", 40}, {"up", 38}, {"left", 37}, {"right", 39}, {"esc", 27}, {"back", 8}, {"shift", 0xA0}, {"home", 36}, {"pagedown", 34} };
        for (int digit = 0; digit < 10; ++digit) names.Add("num" + digit, (byte)(0x60 + digit));
        for (int i = 0; i < keys.Length; ++i)
        {
            char key = keys[i];
            bool shift = false;
            if (key == '{')
            {
                int end = keys.IndexOf('}', i);
                string name = keys.Substring(i + 1, end - i - 1);
                i = end;
                if (names.ContainsKey(name)) { await Key(names[name], false); continue; }
                key = Char.ToLowerInvariant(name[1]);
                shift = true;
            }
            short code = VkKeyScanEx(key, layout);
            await Key((byte)code, shift || (code & 0x100) != 0);
        }
    }

    static async Task<int> Run(string cases, string output, double wait, string method)
    {
        Forget();
        layout = LoadKeyboardLayout("00000409", 0x80);
        Host.Activate();
        Editor.Focus();
        await Task.Delay(500);
        if (GetForegroundWindow() != new WindowInteropHelper(Host).Handle)
        {
            var center = Editor.PointToScreen(new Point(Editor.ActualWidth / 2, Editor.ActualHeight / 2));
            SetCursorPos((int)center.X, (int)center.Y);
            mouse_event(2, 0, 0, 0, UIntPtr.Zero);
            mouse_event(4, 0, 0, 0, UIntPtr.Zero);
            await Task.Delay(400);
        }
        var profiles = (IProfiles)Activator.CreateInstance(Type.GetTypeFromCLSID(new Guid("33C53A50-F456-4884-B049-85FD643ECFED")));
        Guid service = new Guid("1DE68A87-FF3B-46A0-8F80-46730B2491B1"), profile = new Guid(Methods[method]);
        profiles.ActivateProfile(1, 0x0404, ref service, ref profile, IntPtr.Zero, 0x10000005);
        await Task.Delay(1500);
        var lines = new List<string>();
        int failed = 0;
        foreach (string line in File.ReadAllLines(cases, Encoding.UTF8))
        {
            string[] field = line.Split('\t');
            Editor.Clear();
            await Keys(field[1]);
            await Task.Delay(100 + (int)(wait * 1000));
            string text = Editor.Text;
            bool good = field[2].Length == 0 || text == field[2];
            if (!good) ++failed;
            lines.Add((field[2].Length == 0 ? "INFO" : good ? "PASS" : "FAIL") + "\t" + field[0] + "\t" + field[1] + "\t" + text + (good ? "" : "\texpected " + field[2]));
            // An open list or a rest of the text must not reach the next case.
            await Keys("{esc}{esc}{esc}");
        }
        Times.Sort();
        lines.Add(String.Format(CultureInfo.InvariantCulture, "TIME\tkeys {0}\tmedian {1:F2} ms\tp95 {2:F2} ms\tlongest {3:F2} ms", Times.Count, Times[Times.Count / 2], Times[Times.Count * 95 / 100], Times[Times.Count - 1]));
        File.WriteAllLines(output, lines, new UTF8Encoding(false));
        GC.KeepAlive(profiles);
        return failed;
    }

    [STAThread]
    static int Main(string[] arguments)
    {
        var app = new Application();
        int result = 100;
        ComponentDispatcher.ThreadFilterMessage += delegate(ref MSG message, ref bool handled) {
            if ((message.message == 0x0101 || message.message == 0x0105) && released != null) released.TrySetResult(Clock.Elapsed.TotalMilliseconds);
        };
        Host.ContentRendered += async delegate {
            try
            {
                if (arguments.Length > 4) pause = Int32.Parse(arguments[4], CultureInfo.InvariantCulture);
                result = await Run(arguments[0], arguments[1], arguments.Length > 2 ? Double.Parse(arguments[2], CultureInfo.InvariantCulture) : 0, arguments.Length > 3 ? arguments[3] : "cangjie");
            }
            catch (Exception error) { File.WriteAllText(arguments[1], error.ToString()); }
            finally { Host.Close(); }
        };
        app.Run(Host);
        return result;
    }
}
