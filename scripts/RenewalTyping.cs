// Type with real keys through DIME 注音 and record the time and the text of each key.
// scripts/Test-RenewalTyping.ps1 compiles and starts this program in a test VM.
// Use: RenewalTyping.exe <seconds> <output file> [<milliseconds between keys>]
// The output has one line for each key: time since the start, time for the key, sentence, key number, and text.
using System;
using System.Collections.Generic;
using System.Diagnostics;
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

class RenewalTyping
{
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern void mouse_event(uint flags, uint x, uint y, uint data, UIntPtr extra);
    [DllImport("user32.dll")] static extern void keybd_event(byte key, byte scan, uint flags, UIntPtr extra);

    // 今天天氣很好、我們預備去學校、中文輸入法、他明天要到台北開會. A space is the first tone, and a new line is Enter.
    static readonly string[] Sentences = {
        "rup wu0 wu0 fu4cp3cl3\n", "ji3ap6m41o4fm4vm,6vul4\n", "5j/ jp6gj bj4z83\n", "w8 au/6wu0 ul42l4w961o3d9 cjo4\n" };
    static readonly TextBox Editor = new TextBox { FontSize = 32 };
    static readonly Window Host = new Window { Title = "DIME typing", Content = Editor, Width = 900, Height = 300, Topmost = true };
    static readonly Stopwatch Clock = Stopwatch.StartNew();
    static TaskCompletionSource<double> released;

    static byte Code(char key)
    {
        switch (key)
        {
        case ',': return 0xBC;
        case '/': return 0xBF;
        case '\n': return 13;
        default: return (byte)Char.ToUpperInvariant(key);
        }
    }

    // The message of the key release comes after the complete work for the key press.
    static async Task<double> Key(char key)
    {
        if (!Editor.IsKeyboardFocused || GetForegroundWindow() != new WindowInteropHelper(Host).Handle)
            throw new InvalidOperationException("The editor lost focus.");
        released = new TaskCompletionSource<double>();
        double start = Clock.Elapsed.TotalMilliseconds;
        keybd_event(Code(key), 0, 0, UIntPtr.Zero);
        keybd_event(Code(key), 0, 2, UIntPtr.Zero);
        if (await Task.WhenAny(released.Task, Task.Delay(10000)) != released.Task)
            throw new InvalidOperationException("The key did not arrive.");
        return released.Task.Result - start;
    }

    static async Task Run(double seconds, string output, int pause)
    {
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
        Guid service = new Guid("1DE68A87-FF3B-46A0-8F80-46730B2491B1"), phonetic = new Guid("26892981-14E3-447B-AF2C-9067CD4A4A8A");
        var lines = new List<string>();
        double begin = Clock.Elapsed.TotalMilliseconds;
        // The start of DIME also starts the upgrade.
        profiles.ActivateProfile(1, 0x0404, ref service, ref phonetic, IntPtr.Zero, 0x10000005);
        lines.Add(String.Format("activate\t{0:F1}", Clock.Elapsed.TotalMilliseconds - begin));
        await Task.Delay(300);
        while (Clock.Elapsed.TotalMilliseconds - begin < seconds * 1000)
            for (int sentence = 0; sentence < Sentences.Length; ++sentence)
            {
                for (int i = 0; i < Sentences[sentence].Length; ++i)
                {
                    double at = Clock.Elapsed.TotalMilliseconds - begin, time = await Key(Sentences[sentence][i]);
                    await Task.Delay(pause);
                    lines.Add(String.Format("{0:F1}\t{1:F2}\t{2}\t{3}\t{4}", at, time, sentence, i, Editor.Text.Replace("\r\n", "")));
                }
                Editor.Clear();
            }
        File.WriteAllLines(output, lines, new UTF8Encoding(false));
        GC.KeepAlive(profiles);
    }

    [STAThread]
    static int Main(string[] arguments)
    {
        var app = new Application();
        int result = 1;
        ComponentDispatcher.ThreadFilterMessage += delegate(ref MSG message, ref bool handled) {
            if (message.message == 0x0101 && released != null) released.TrySetResult(Clock.Elapsed.TotalMilliseconds);
        };
        Host.ContentRendered += async delegate {
            try { await Run(Double.Parse(arguments[0]), arguments[1], arguments.Length > 2 ? Int32.Parse(arguments[2]) : 30); result = 0; }
            catch (Exception error) { Console.Error.WriteLine(error); }
            finally { Host.Close(); }
        };
        app.Run(Host);
        return result;
    }
}
