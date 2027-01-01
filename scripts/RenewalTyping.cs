// Type with real keys through DIME 注音 or the 二碼模式 of Dayi and record the time and the text of each key.
// scripts/Test-RenewalTyping.ps1 compiles and starts this program in a test VM.
// Use: RenewalTyping.exe <seconds> <output file> [<milliseconds between keys> [lock | renewal | none [<file with the keys for Dayi>]]]
//      RenewalTyping.exe clean <database>
// With renewal, the program stops when the database has the new model, also before the end of the time. Thus each sentence
// starts during the renewal. The file for Dayi has the keys of one sentence in each line. The command clean removes the
// learned words from a database.
// With lock, another connection locks the database for the last key before each Enter, and unlocks it before Enter.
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

    [DllImport("winsqlite3.dll", CharSet = CharSet.Unicode)] static extern int sqlite3_open16(string file, out IntPtr db);
    [DllImport("winsqlite3.dll", CharSet = CharSet.Ansi)] static extern int sqlite3_exec(IntPtr db, string sql, IntPtr call, IntPtr value, IntPtr error);

    [DllImport("winsqlite3.dll")] static extern int sqlite3_close(IntPtr db);

    static void Sql(IntPtr db, string text)
    {
        int code = sqlite3_exec(db, text, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
        if (code != 0) throw new InvalidOperationException(text + ": " + code);
    }

    // 今天天氣很好、我們預備去學校、中文輸入法、他明天要到台北開會、我們預備. A space is the first tone, and a new line is Enter.
    static string[] Sentences = {
        "rup wu0 wu0 fu4cp3cl3\n", "ji3ap6m41o4fm4vm,6vul4\n", "5j/ jp6gj bj4z83\n", "w8 au/6wu0 ul42l4w961o3d9 cjo4\n", "ji3ap6m41o4\n" };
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
        case '.': return 0xBE;
        case ';': return 0xBA;
        case '\n': return 13;
        default: return (byte)Char.ToUpperInvariant(key);
        }
    }

    // The last transaction of the renewal writes the number of the new model. A locked database is not ready.
    static bool Renewed(IntPtr db)
    {
        return sqlite3_exec(db, "SELECT CASE WHEN max(CAST(value AS INTEGER))>0 THEN 1 ELSE abs(-9223372036854775807-1) END FROM metadata WHERE key='ngram_data'", IntPtr.Zero, IntPtr.Zero, IntPtr.Zero) == 0;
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

    static async Task Run(double seconds, string output, int pause, string mode, bool dayi)
    {
        bool block = mode == "lock", renewal = mode == "renewal";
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
        Guid service = new Guid("1DE68A87-FF3B-46A0-8F80-46730B2491B1"), method = new Guid(dayi ? "36851834-92AD-4397-9F50-800384D5C24C" : "26892981-14E3-447B-AF2C-9067CD4A4A8A");
        var lines = new List<string>();
        double begin = Clock.Elapsed.TotalMilliseconds;
        // The start of DIME also starts the upgrade.
        profiles.ActivateProfile(1, 0x0404, ref service, ref method, IntPtr.Zero, 0x10000005);
        lines.Add(String.Format("activate\t{0:F1}", Clock.Elapsed.TotalMilliseconds - begin));
        await Task.Delay(300);
        IntPtr db = IntPtr.Zero;
        if (block || renewal)
        {
            string file = Path.Combine(Environment.GetEnvironmentVariable("APPDATA"), "DIME", "Database", "lime.db");
            if (sqlite3_open16(file, out db) != 0) throw new InvalidOperationException("The database did not open.");
            Sql(db, block ? "PRAGMA busy_timeout=2000" : "PRAGMA busy_timeout=0");
        }
        bool ready = false;
        while (!ready && Clock.Elapsed.TotalMilliseconds - begin < seconds * 1000)
            for (int sentence = 0; sentence < Sentences.Length; ++sentence)
            {
                if (renewal && Renewed(db)) { ready = true; break; }
                for (int i = 0; i < Sentences[sentence].Length; ++i)
                {
                    bool last = block && i == Sentences[sentence].Length - 2;
                    if (last) Sql(db, "BEGIN EXCLUSIVE");
                    double at = Clock.Elapsed.TotalMilliseconds - begin, time = await Key(Sentences[sentence][i]);
                    if (last) Sql(db, "COMMIT");
                    await Task.Delay(pause);
                    lines.Add(String.Format("{0:F1}\t{1:F2}\t{2}\t{3}\t{4}", at, time, sentence, i, Editor.Text.Replace("\r\n", "")));
                }
                Editor.Clear();
            }
        if (db != IntPtr.Zero) sqlite3_close(db);
        File.WriteAllLines(output, lines, new UTF8Encoding(false));
        GC.KeepAlive(profiles);
    }

    [STAThread]
    static int Main(string[] arguments)
    {
        if (arguments[0] == "clean")
        {
            IntPtr db;
            if (sqlite3_open16(arguments[1], out db) != 0) return 1;
            Sql(db, "UPDATE ngram SET userscore=0 WHERE userscore<>0; DELETE FROM ngram WHERE basescore IS NULL AND customorder IS NULL");
            sqlite3_close(db);
            return 0;
        }
        var app = new Application();
        int result = 1;
        ComponentDispatcher.ThreadFilterMessage += delegate(ref MSG message, ref bool handled) {
            if (message.message == 0x0101 && released != null) released.TrySetResult(Clock.Elapsed.TotalMilliseconds);
        };
        Host.ContentRendered += async delegate {
            try
            {
                if (arguments.Length > 4) Sentences = Array.ConvertAll(File.ReadAllLines(arguments[4]), line => line + "\n");
                await Run(Double.Parse(arguments[0]), arguments[1], arguments.Length > 2 ? Int32.Parse(arguments[2]) : 30, arguments.Length > 3 ? arguments[3] : "", arguments.Length > 4);
                result = 0;
            }
            catch (Exception error) { Console.Error.WriteLine(error); }
            finally { Host.Close(); }
        };
        app.Run(Host);
        return result;
    }
}
