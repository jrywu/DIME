// DIME 遊戲模式修改版 - 單檔安裝程式
//
// 用途：把「已加入《魔獸世界》等遊戲輸入支援（Game Mode）並完成 Authenticode 簽章」的
//       DIME 元件安裝到 C:\Program Files\DIME，供日常使用。
// 說明：本機沒有 WiX／NSIS，所以用 .NET 內建編譯器（csc）把安裝邏輯與載入檔（zip）
//       一起編成單一個 exe。安裝步驟對齊官方 WiX 安裝檔：
//       複製 amd64／x86 的 DIME.dll、DIMESettings.exe、字典 *.cin，
//       再用 regsvr32 註冊 COM（x86 要用 SysWOW64 的 32 位元 regsvr32）。
// 額外：把自簽憑證加入「本機電腦 → 信任的根憑證授權單位／受信任的發行者」，
//       讓《魔獸世界》的反篡改機制願意載入這個第三方輸入法 DLL
//       （實測：未簽章的 DIME.dll 完全不會被載入進 WoW）。

using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Runtime.InteropServices;

namespace DimeGameModeSetup
{
    internal static class Program
    {
        [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
        [return: MarshalAs(UnmanagedType.Bool)]
        private static extern bool MoveFileEx(string lpExistingFileName, string lpNewFileName, int dwFlags);

        private const int MOVEFILE_DELAY_UNTIL_REBOOT = 0x4;
        private const int MOVEFILE_REPLACE_EXISTING = 0x1;

        private static string _tempDir = "";

        private static int Main(string[] args)
        {
            Console.OutputEncoding = System.Text.Encoding.UTF8;

            Console.WriteLine("=================================================================");
            Console.WriteLine(" DIME 大易／注音 - 遊戲模式修改版 安裝程式");
            Console.WriteLine("=================================================================");
            Console.WriteLine();

            try
            {
                if (!IsAdministrator())
                {
                    Console.WriteLine("[錯誤] 需要系統管理員權限（要寫 C:\\Program Files 與註冊 COM）。");
                    Console.WriteLine("       請右鍵「以系統管理員身分執行」這個 exe。");
                    return 2;
                }

                string info = ReadEntryText("INSTALL-INFO.txt");
                if (!string.IsNullOrEmpty(info))
                {
                    Console.WriteLine("載入內容：");
                    Console.WriteLine(info);
                    Console.WriteLine();
                }

                ExtractPayload();

                string programFiles = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
                string installDir = Path.Combine(programFiles, "DIME");
                Console.WriteLine("安裝目標：" + installDir);
                Console.WriteLine();

                bool pending = false;

                // 1) DIME.dll（amd64 與 x86）
                pending |= InstallFile(@"amd64\DIME.dll", Path.Combine(installDir, "amd64", "DIME.dll"), true);
                pending |= InstallFile(@"x86\DIME.dll", Path.Combine(installDir, "x86", "DIME.dll"), true);

                // 2) 設定程式
                pending |= InstallFile("DIMESettings.exe", Path.Combine(installDir, "DIMESettings.exe"), false);

                // 3) 字典：只補沒有檔案，避免蓋掉使用者改過的字典
                InstallDictionaries(installDir);

                // 4) 自簽憑證加入機器層信任區（WoW 只願意載入已簽章的輸入法 DLL）
                InstallCertificate();

                // 5) 註冊 COM（與官方安裝檔相同做法）
                RegisterCom(installDir);
                ProfileEnabler.EnableForCurrentUser();

                Console.WriteLine();
                Console.WriteLine("-----------------------------------------------------------------");
                if (pending)
                {
                    Console.WriteLine("[注意] 有 DLL 正被執行中的程式占用，已排定「重開機後覆蓋」。");
                    Console.WriteLine("       請重開電腦，新版的 DIME 才會全面生效。");
                }
                else
                {
                    Console.WriteLine("[完成] 安裝結束。");
                    Console.WriteLine("       已執行中的程式仍使用記憶體裡的舊版 DLL；");
                    Console.WriteLine("       請重新啟動遊戲／程式（或登出再登入）才會載入新版。");
                }
                Console.WriteLine();
                Console.WriteLine("驗證遊戲內輸入：");
                Console.WriteLine("  1. 語言列切到 DIME 大易（或 DIME 注音）");
                Console.WriteLine("  2. 進入《魔獸世界》聊天框打注音／大易字根 → 應出現字根列");
                Console.WriteLine("  3. 空白鍵選字 → 候選窗與中文字都應該正常");
            }
            catch (Exception ex)
            {
                Console.WriteLine();
                Console.WriteLine("[異常] " + ex.Message);
                Console.WriteLine(ex.ToString());
                return 1;
            }
            finally
            {
                TryDeleteDir(_tempDir);
            }

            if (!ProfileEnabler.IsQuiet(args))
            {
                Console.WriteLine();
                Console.WriteLine("按 Enter 結束…");
                Console.ReadLine();
            }
            return 0;
        }

        // IsAdministrator：確認是否有系統管理員權限
        private static bool IsAdministrator()
        {
            try
            {
                using (System.Security.Principal.WindowsIdentity id =
                           System.Security.Principal.WindowsIdentity.GetCurrent())
                {
                    System.Security.Principal.WindowsPrincipal p =
                        new System.Security.Principal.WindowsPrincipal(id);
                    return p.IsInRole(System.Security.Principal.WindowsBuiltInRole.Administrator);
                }
            }
            catch
            {
                return false;
            }
        }

        // ExtractPayload：把嵌在 exe 裡的 zip 解到暫存目錄
        private static void ExtractPayload()
        {
            _tempDir = Path.Combine(Path.GetTempPath(), "DIME-GameMode-Setup-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(_tempDir);

            System.Reflection.Assembly asm = System.Reflection.Assembly.GetExecutingAssembly();
            using (Stream s = asm.GetManifestResourceStream("payload.zip"))
            {
                if (s == null)
                {
                    throw new InvalidOperationException("找不到內嵌的 payload.zip（編譯時沒有把載入檔包進來）。");
                }
                using (ZipArchive zip = new ZipArchive(s, ZipArchiveMode.Read))
                {
                    foreach (ZipArchiveEntry entry in zip.Entries)
                    {
                        if (string.IsNullOrEmpty(entry.Name))
                        {
                            continue; // 目錄項目
                        }
                        string target = Path.Combine(_tempDir, entry.FullName.Replace('/', '\\'));
                        Directory.CreateDirectory(Path.GetDirectoryName(target));
                        using (Stream es = entry.Open())
                        using (FileStream fs = new FileStream(target, FileMode.Create, FileAccess.Write))
                        {
                            es.CopyTo(fs);
                        }
                    }
                }
            }
        }

        private static string ReadEntryText(string name)
        {
            try
            {
                System.Reflection.Assembly asm = System.Reflection.Assembly.GetExecutingAssembly();
                using (Stream s = asm.GetManifestResourceStream("payload.zip"))
                {
                    if (s == null) return "";
                    using (ZipArchive zip = new ZipArchive(s, ZipArchiveMode.Read))
                    {
                        ZipArchiveEntry e = zip.GetEntry(name);
                        if (e == null) return "";
                        using (StreamReader sr = new StreamReader(e.Open(), System.Text.Encoding.UTF8))
                        {
                            return sr.ReadToEnd().Trim();
                        }
                    }
                }
            }
            catch
            {
                return "";
            }
        }

        // InstallFile：複製單一檔案；被占用時改排「重開機後覆蓋」
        private static bool InstallFile(string relativeSource, string target, bool backupOld)
        {
            string source = Path.Combine(_tempDir, relativeSource);
            if (!File.Exists(source))
            {
                Console.WriteLine("[跳過] 載入檔缺少：" + relativeSource);
                return false;
            }

            Directory.CreateDirectory(Path.GetDirectoryName(target));

            if (backupOld && File.Exists(target))
            {
                string bak = target + ".bak-" + DateTime.Now.ToString("yyyyMMdd-HHmmss");
                try
                {
                    File.Copy(target, bak, true);
                    Console.WriteLine("[備份] " + target + " -> " + Path.GetFileName(bak));
                }
                catch (Exception ex)
                {
                    Console.WriteLine("[警告] 備份失敗（繼續安裝）：" + ex.Message);
                }
            }

            try
            {
                File.Copy(source, target, true);
                Console.WriteLine("[安裝] " + relativeSource + " -> " + target);
                return false;
            }
            catch (IOException)
            {
                // DLL 正被執行中的程序（Explorer、各應用程式）映射著，無法直接覆蓋。
                string staged = target + ".new-" + DateTime.Now.ToString("yyyyMMdd-HHmmss");
                File.Copy(source, staged, true);

                // 先把舊檔排定移除，再把新檔排定改名過去（與官方安裝檔相同的處理方式）
                MoveFileEx(target, null, MOVEFILE_DELAY_UNTIL_REBOOT);
                bool ok = MoveFileEx(staged, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_DELAY_UNTIL_REBOOT);

                Console.WriteLine("[占用] " + relativeSource + " 正在使用中，已排定重開機後覆蓋" + (ok ? "" : "（排程失敗！）"));
                return true;
            }
        }

        // InstallDictionaries：只複製目標目錄裡沒有的 *.cin
        private static void InstallDictionaries(string installDir)
        {
            string dictDir = Path.Combine(_tempDir, "dictionaries");
            if (!Directory.Exists(dictDir))
            {
                return;
            }

            int added = 0;
            foreach (string f in Directory.GetFiles(dictDir, "*.cin"))
            {
                string target = Path.Combine(installDir, Path.GetFileName(f));
                if (!File.Exists(target))
                {
                    try
                    {
                        File.Copy(f, target, false);
                        added++;
                    }
                    catch (Exception ex)
                    {
                        Console.WriteLine("[警告] 字典複製失敗 " + Path.GetFileName(f) + "：" + ex.Message);
                    }
                }
            }
            Console.WriteLine("[字典] 新增 " + added + " 個（既有字典不覆蓋）");
        }

        // InstallCertificate：把自簽憑證加入機器層 Root 與 TrustedPublisher
        private static void InstallCertificate()
        {
            string cer = Path.Combine(_tempDir, "DIME-Debug.cer");
            if (!File.Exists(cer))
            {
                Console.WriteLine("[憑證] 載入檔缺少 DIME-Debug.cer，跳過");
                return;
            }

            RunSystemTool("certutil.exe", "-addstore -f Root \"" + cer + "\"", "憑證加入 信任的根");
            RunSystemTool("certutil.exe", "-addstore -f TrustedPublisher \"" + cer + "\"", "憑證加入 受信任的發行者");
        }

        // RegisterCom：與官方 WiX 安裝檔相同 - 64 位元用 System32、32 位元用 SysWOW64 的 regsvr32
        private static void RegisterCom(string installDir)
        {
            string amd64Dll = Path.Combine(installDir, "amd64", "DIME.dll");
            string x86Dll = Path.Combine(installDir, "x86", "DIME.dll");

            string sysRoot = Environment.GetFolderPath(Environment.SpecialFolder.Windows);
            string reg64 = Path.Combine(Path.Combine(sysRoot, "System32"), "regsvr32.exe");
            string reg32 = Path.Combine(Path.Combine(sysRoot, "SysWOW64"), "regsvr32.exe");

            if (File.Exists(amd64Dll) && File.Exists(reg64))
            {
                RunSystemTool(reg64, "/s \"" + amd64Dll + "\"", "註冊 amd64 DIME.dll");
            }
            if (File.Exists(x86Dll) && File.Exists(reg32))
            {
                RunSystemTool(reg32, "/s \"" + x86Dll + "\"", "註冊 x86 DIME.dll");
            }
        }

        private static void RunSystemTool(string fileName, string arguments, string label)
        {
            try
            {
                ProcessStartInfo psi = new ProcessStartInfo(fileName, arguments);
                psi.UseShellExecute = false;
                psi.CreateNoWindow = true;
                psi.RedirectStandardOutput = true;
                psi.RedirectStandardError = true;

                using (Process p = Process.Start(psi))
                {
                    string outText = p.StandardOutput.ReadToEnd();
                    string errText = p.StandardError.ReadToEnd();
                    p.WaitForExit();

                    bool ok = p.ExitCode == 0;
                    Console.WriteLine("[" + (ok ? " OK " : "警告") + "] " + label +
                                      "（回傳碼 " + p.ExitCode + "）");
                    if (!ok && !string.IsNullOrEmpty(errText.Trim()))
                    {
                        Console.WriteLine("       " + errText.Trim());
                    }
                }
            }
            catch (Exception ex)
            {
                Console.WriteLine("[警告] " + label + " 失敗：" + ex.Message);
            }
        }

        private static void TryDeleteDir(string dir)
        {
            try
            {
                if (!string.IsNullOrEmpty(dir) && Directory.Exists(dir))
                {
                    Directory.Delete(dir, true);
                }
            }
            catch
            {
                // 暫存檔清不掉不影響結果
            }
        }
    }
}
