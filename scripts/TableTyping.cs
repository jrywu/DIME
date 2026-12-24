// Type codes with real keys through the installed DIME 行列 and 注音, and write the text of each code.
// scripts/test_table_upgrade_vm.ps1 compiles and starts this program in a test VM.
// Use: TableTyping.exe <file with the inputs> <output file> [<folder for the signals> [open]]
// Each line of the inputs has the name of the method (array or phonetic), a tab, and the keys. A tilde is Enter.
// The output starts with the file of the DLL, the time until the first key is complete, and the memory of the process.
// It also has the times of the other keys for each method.
// With a folder for signals, the program writes the file ready after the first run and keeps the DLL loaded. After the
// file go exists, it starts DIME again in a new thread of the same process and types all inputs again.
// With the word open after the folder, the program keeps its window and DIME open until the file go exists, and then ends.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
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

class TableTyping
{
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extra);
    [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);

    static readonly Stopwatch Clock = Stopwatch.StartNew();
    TextBox editor;
    Window host;
    TaskCompletionSource<double> released;
    readonly Dictionary<string, List<double>> times = new Dictionary<string, List<double>>();

    static byte Code(char key)
    {
        switch (key)
        {
        case ',': return 0xBC;
        case '/': return 0xBF;
        case '.': return 0xBE;
        case ';': return 0xBA;
        case '-': return 0xBD;
        case '~': return 13;
        case '\x1b': return 27;
        default: return (byte)Char.ToUpperInvariant(key);
        }
    }

    // The message of the key release comes after the complete work for the key press.
    async Task Key(char key)
    {
        if (!editor.IsKeyboardFocused || GetForegroundWindow() != new WindowInteropHelper(host).Handle)
            throw new InvalidOperationException("The editor lost focus.");
        released = new TaskCompletionSource<double>();
        keybd_event(Code(key), 0, 0, UIntPtr.Zero);
        keybd_event(Code(key), 0, 2, UIntPtr.Zero);
        if (await Task.WhenAny(released.Task, Task.Delay(10000)) != released.Task)
            throw new InvalidOperationException("The key did not arrive.");
    }

    async Task Type(string[] inputs, List<string> lines)
    {
        host.Activate();
        editor.Focus();
        await Task.Delay(500);
        if (GetForegroundWindow() != new WindowInteropHelper(host).Handle)
        {
            var center = editor.PointToScreen(new Point(editor.ActualWidth / 2, editor.ActualHeight / 2));
            SetCursorPos((int)center.X, (int)center.Y);
            mouse_event(2, 0, 0, 0, UIntPtr.Zero);
            mouse_event(4, 0, 0, 0, UIntPtr.Zero);
            await Task.Delay(400);
        }
        var profiles = (IProfiles)Activator.CreateInstance(System.Type.GetTypeFromCLSID(new Guid("33C53A50-F456-4884-B049-85FD643ECFED")));
        Guid service = new Guid("1DE68A87-FF3B-46A0-8F80-46730B2491B1");
        string active = "";
        var process = Process.GetCurrentProcess();
        foreach (string input in inputs)
        {
            var part = input.Split('\t');
            bool first = part[0] != active;
            process.Refresh();
            long memory = process.PrivateMemorySize64;
            double start = Clock.Elapsed.TotalMilliseconds;
            if (first)
            {
                Guid method = new Guid(part[0] == "phonetic" ? "26892981-14E3-447B-AF2C-9067CD4A4A8A" : "5DFC1743-638C-4F61-9E76-FCFA9707F450");
                profiles.ActivateProfile(1, 0x0404, ref service, ref method, IntPtr.Zero, 0x10000005);
                active = part[0];
            }
            await Key(part[1][0]);
            if (first)
            {
                double time = Clock.Elapsed.TotalMilliseconds - start;
                process.Refresh();
                lines.Add(String.Format("#first\t{0}\t{1:F1} ms\t{2:F1} MB", active, time, (process.PrivateMemorySize64 - memory) / 1048576.0));
            }
            if (!times.ContainsKey(active)) times[active] = new List<double>();
            for (int i = 1; i < part[1].Length; ++i)
            {
                double before = Clock.Elapsed.TotalMilliseconds;
                await Key(part[1][i]);
                times[active].Add(Clock.Elapsed.TotalMilliseconds - before);
            }
            await Task.Delay(15);
            lines.Add(input + "\t" + editor.Text.Replace("\r\n", ""));
            await Key('\x1b');
            await Key('\x1b');
            editor.Clear();
        }
        foreach (var pair in times)
        {
            pair.Value.Sort();
            Func<double, double> at = delegate(double share) { return pair.Value[(int)((pair.Value.Count - 1) * share)]; };
            lines.Add(String.Format("#keys\t{0}\t{1} keys\tmedian {2:F1} ms\t95% {3:F1} ms\tlongest {4:F1} ms", pair.Key, pair.Value.Count, at(0.5), at(0.95), at(1)));
        }
        process.Refresh();
        lines.Add(String.Format("#memory\t{0:F1} MB", process.PrivateMemorySize64 / 1048576.0));
        foreach (ProcessModule module in process.Modules)
            if (module.ModuleName.StartsWith("DIME", StringComparison.OrdinalIgnoreCase) || module.FileName.IndexOf("\\DIME", StringComparison.OrdinalIgnoreCase) >= 0)
                lines.Add("#module\t" + module.FileName + "\t" + module.FileVersionInfo.FileVersion);
        GC.KeepAlive(profiles);
    }

    static bool Run(string[] inputs, string output, string open = null)
    {
        bool done = false;
        var thread = new Thread(delegate() {
            var run = new TableTyping();
            run.editor = new TextBox { FontSize = 32 };
            run.host = new Window { Title = "DIME tables", Content = run.editor, Width = 900, Height = 300, Topmost = true };
            var lines = new List<string>();
            ComponentDispatcher.ThreadFilterMessage += delegate(ref MSG message, ref bool handled) {
                if (message.message == 0x0101 && run.released != null) run.released.TrySetResult(0);
            };
            run.host.ContentRendered += async delegate {
                try { await run.Type(inputs, lines); done = true; }
                catch (Exception error) { lines.Add("#error\t" + error.Message); Console.Error.WriteLine(error); }
                File.WriteAllLines(output, lines, new UTF8Encoding(false));
                if (open != null)
                {
                    File.WriteAllText(Path.Combine(open, "ready"), "open");
                    for (int i = 0; i < 6000 && !File.Exists(Path.Combine(open, "go")); ++i) await Task.Delay(100);
                }
                run.host.Close();
            };
            run.host.Closed += delegate { Dispatcher.CurrentDispatcher.InvokeShutdown(); };
            run.host.Show();
            Dispatcher.Run();
        });
        thread.SetApartmentState(ApartmentState.STA);
        thread.Start();
        thread.Join();
        return done;
    }

    static int Main(string[] arguments)
    {
        string[] inputs = File.ReadAllLines(arguments[0]);
        if (arguments.Length < 3) return Run(inputs, arguments[1]) ? 0 : 1;
        if (arguments.Length > 3) return Run(inputs, arguments[1], arguments[2]) ? 0 : 1;
        IntPtr held = IntPtr.Zero;
        bool done = Run(inputs, arguments[1]);
        // Windows can unload the DLL with its last thread. A reference of the process keeps the old code loaded.
        string path = "";
        foreach (string line in File.ReadAllLines(arguments[1]))
            if (line.StartsWith("#module\t") && line.IndexOf("DIME.dll", StringComparison.OrdinalIgnoreCase) >= 0) path = line.Split('\t')[1];
        if (path != "") held = LoadLibrary(path);
        File.WriteAllText(Path.Combine(arguments[2], "ready"), held == IntPtr.Zero ? "not loaded" : path);
        for (int i = 0; i < 6000 && !File.Exists(Path.Combine(arguments[2], "go")); ++i) Thread.Sleep(100);
        return Run(inputs, arguments[1] + ".again") && done ? 0 : 1;
    }

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr LoadLibrary(string file);
}
