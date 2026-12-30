# 版權說明

## DIME 程式碼

BSD 3-Clause License

Copyright (c) 2022, Jeremy Wu
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

3. Neither the name of the copyright holder nor the names of its
   contributors may be used to endorse or promote products derived from
   this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## 碼表來源與授權

| 碼表 | 來源與授權 |
|------|------------|
| 行列30、行列40、簡碼、特別碼及行列詞庫（`Array-Phrase.cin`） | 行列碼表由老刀（gontera）整理及轉製，碼表與詞庫均取自 [gontera/array30](https://github.com/gontera/array30)。依[行列輸入法授權聲明](https://github.com/gontera/array30/wiki)，發明人廖明德先生免費授權各中文系統採用行列輸入法及其對照表，並無償授權第三方開發者將[行列詞庫](https://github.com/gontera/array30#readme)用於行列輸入法。 |
| 注音 | 注音碼表（`bpmf-ext.cin`）取自 [OpenVanilla](https://github.com/openvanilla/openvanilla/blob/4a5ccb74df46db6872353456acd6dae8de73651b/DataTables/bpmf-ext.cin#L1-L4)，原始碼表為公眾領域（Public Domain）。 |
| 大易主碼表及 Windows 聯想詞表 | DIME 安裝程式不附 Windows 的碼表。DIME 可從 Windows 內建的 Table Text Service（TTS）讀取大易主碼表，並在需要時讀取 Windows 聯想詞表。 |
| 注音標點符號 | 注音標點碼表取自 [McBopomofo 標點符號表](https://github.com/openvanilla/McBopomofo/blob/154a5537b6e2/Source/Data/BPMFPunctuations.txt)。DIME 將標點對應至大千鍵碼，並合併重複項目。適用下列 MIT 授權。 |
| 繁轉簡碼表（`TCSC.cin`） | 取自 [OpenCC 1.4.2](https://github.com/BYVoid/OpenCC/tree/025f371dc76b598d77384fbdab90c937471844d8)。DIME 將資料轉為 UTF-16LE CIN，每個繁體字只保留一個簡體字對應，省略詞組及原字不變的項目，並套用單字對應修正。適用 Apache License 2.0，全文見隨附的 `OpenCC-LICENSE.txt`。 |
| 共用聯想詞表（`Phrase.cin`） | DIME 從語言模型選取詞彙並依分數排序。適用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。文字來源與各項授權見隨附的 `Phrase-LICENSE.txt`。 |
| 常用字頻率表（`TCFreq.cin`） | DIME 將語言模型的字頻換算為整數分數。適用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)。文字來源與各項授權見隨附的 `Phrase-LICENSE.txt`。 |

## 注音標點符號授權

MIT License

Copyright (c) 2011-2026 Mengjuei Hsieh et al.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
