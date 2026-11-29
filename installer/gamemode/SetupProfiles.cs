// DIME 遊戲模式修改版 - 安裝程式輔助：啟用目前使用者的輸入法 profile
//
// 目的：讓安裝完（重新登入後）語言列就直接出現「DIME 大易」與「DIME 注音」，
//       不必再手動進 Windows 設定 → 語言及地區 → 鍵盤 → 新增。
//
// 登錄檔機制宜（實機查證結果）：
//   全域預設值在
//     HKLM\SOFTWARE\Microsoft\CTF\TIP\{1DE68A87-FF3B-46A0-8F80-46730B2491B1}\LanguageProfile\0x00000404\{profile GUID}\Enable
//   DIME 的四個 profile 在 HKLM 都是 Enable=1（大易、傳統注音、自建、行列）。
//   HKCU 的同路徑值是「覆寫」：把某 profile 設 Enable=0 就不出現在語言列。
//   （實機上 HKCU 只有自建=0、行列=0 兩筆，大易與注音沒有覆寫值，所以繼承 HKLM 的 1。）
//
// 因此這裡明確寫成這台機器偏好的狀態：大易 1、注音 1、自建 0、行列 0。
// 重點：這是「重複執行也安全」的寫法（冪等），已裝過的機器不會出現重複項目。

using System;
using Microsoft.Win32;

namespace DimeGameModeSetup
{
    internal static class ProfileEnabler
    {
        // DIME TIP 的 CLSID 與 zh-TW（0x00000404）的 profile 容器路徑
        private const string CLSID = "{1DE68A87-FF3B-46A0-8F80-46730B2491B1}";
        private const string HKLM_SUB =
            @"SOFTWARE\Microsoft\CTF\TIP\{1DE68A87-FF3B-46A0-8F80-46730B2491B1}\LanguageProfile\0x00000404";

        // { profile GUID, 顯示名稱, 要啟用的值 }
        private static readonly string[,] WANT = {
            { "36851834-92AD-4397-9F50-800384D5C24C", "DIME 大易",  "1" },
            { "26892981-14E3-447B-AF2C-9067CD4A4A8A", "DIME 注音",  "1" },
            { "061BEEA7-FFF9-420C-B3F6-A9047AFD0877", "DIME 自建",  "0" },
            { "5DFC1743-638C-4F61-9E76-FCFA9707F450", "DIME 行列",  "0" }
        };

        public static void EnableForCurrentUser()
        {
            // 先確認 HKLM 有 DIME 的 profile（代表 regsvr32 註冊已成功）
            using (RegistryKey hklm = Registry.LocalMachine.OpenSubKey(HKLM_SUB))
            {
                if (hklm == null)
                {
                    Console.WriteLine("[啟用] 找不到 HKLM 的 DIME profile（regsvr32 註冊可能沒成功），跳過");
                    return;
                }
            }

            int changed = 0;
            for (int i = 0; i < WANT.GetLength(0); i++)
            {
                string keyPath = HKLM_SUB + @"\{" + WANT[i, 0] + "}";
                int enable = int.Parse(WANT[i, 2]);

                try
                {
                    using (RegistryKey k = Registry.CurrentUser.CreateSubKey(keyPath))
                    {
                        if (k == null)
                        {
                            continue;
                        }

                        object old = k.GetValue("Enable");
                        k.SetValue("Enable", enable, RegistryValueKind.DWord);

                        string note = (old == null) ? "" : "（原本 " + old + "）";
                        Console.WriteLine("[啟用] " + WANT[i, 1] + " Enable=" + enable + note);
                        changed++;
                    }
                }
                catch (Exception ex)
                {
                    Console.WriteLine("[警告] 設定 " + WANT[i, 1] + " 失敗：" + ex.Message);
                }
            }

            if (changed > 0)
            {
                Console.WriteLine("[啟用] 已寫入目前使用者的 profile 清單（要重新登入或重開機，語言列才會更新）");
                Console.WriteLine("       注意：Windows 必須已安裝「中文(繁體，台灣)」語言，");
                Console.WriteLine("       否則任何中文輸入法都不會出現在清單裡（這一步 exe 做不到）");
                Console.WriteLine("       若安裝時是用另一個管理員帳號提領，這裡寫入的是那個帳號的 HKCU");
            }
        }

        // IsQuiet：安裝程式是否以無人值守模式執行（/silent、/quiet、-q）
        // 供「自我修復守護」（scripts\protect-dime-gamemode.ps1）由排程工作自動重跑時使用，
        // 否則結尾的 Console.ReadLine() 會讓排程工作卡住。
        public static bool IsQuiet(string[] args)
        {
            if (args == null)
            {
                return false;
            }

            foreach (string a in args)
            {
                if (string.Equals(a, "/silent", StringComparison.OrdinalIgnoreCase) ||
                    string.Equals(a, "/quiet", StringComparison.OrdinalIgnoreCase) ||
                    string.Equals(a, "-q", StringComparison.OrdinalIgnoreCase))
                {
                    return true;
                }
            }

            return false;
        }
    }
}
