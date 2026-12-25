/* DIME IME for Windows 7/8/10/11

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
*/

#ifndef DEFINE_H
#define DEFINE_H

#pragma once
#include "resource.h"

#define TEXTSERVICE_MODEL        L"Apartment"
#define TEXTSERVICE_LANGID       MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL)
#define TEXTSERVICE_DAYI_ICON_INDEX		-IDI_DAYI
#define TEXTSERVICE_ARRAY_ICON_INDEX	-IDI_ARRAY
#define TEXTSERVICE_PHONETIC_ICON_INDEX -IDI_PHONETIC
#define TEXTSERVICE_GENERIC_ICON_INDEX	-IDI_GENERIC
#define TEXTSERVICE_CANGJIE_ICON_INDEX	-IDI_CANGJIE

#define IME_MODE_ON_ICON_INDEX      IDI_IME_MODE_ON
#define IME_MODE_OFF_ICON_INDEX     IDI_IME_MODE_OFF
#define IME_DOUBLE_ON_INDEX         IDI_DOUBLE_SINGLE_BYTE_ON
#define IME_DOUBLE_OFF_INDEX        IDI_DOUBLE_SINGLE_BYTE_OFF


#define DIME_FONT_DEFAULT L"Microsoft JhengHei"

//---------------------------------------------------------------------
// Shadow spread — pixels the shadow extends beyond the candidate/notify window in all directions.
// Used by ShadowWindow for bitmap size and by BaseWindow for positioning gap.
//---------------------------------------------------------------------
#define SHADOW_SPREAD 14

// defined Candidate Window
//---------------------------------------------------------------------
#define CANDWND_ROW_WIDTH				(30)
#define CANDWND_BORDER_COLOR			(RGB(0x00, 0x00, 0x00))
#define CANDWND_BORDER_WIDTH			(1)
#define CANDWND_PHRASE_COLOR			(RGB(0x00, 0x80, 0x00))
#define CANDWND_NUM_COLOR				(RGB(0xB4, 0xB4, 0xB4))
#define CANDWND_SELECTED_ITEM_COLOR		(RGB(0xFF, 0xFF, 0xFF))
#define CANDWND_SELECTED_BK_COLOR		(RGB(0x63, 0xB4, 0xFB)) //sky blue
#define CANDWND_ITEM_COLOR				(RGB(0x00, 0x00, 0x00))

//---------------------------------------------------------------------
// defined Notify Window
//---------------------------------------------------------------------
#define NOTIFYWND_BORDER_COLOR			(RGB(0x00, 0x00, 0x00))
#define NOTIFYWND_BORDER_WIDTH			(1)
#define NOTIFYWND_TEXT_COLOR			(RGB(0x00, 0x00, 0x00))
#define NOTIFYWND_TEXT_BK_COLOR			(RGB(0xFF, 0xFF, 0xFF))

//---------------------------------------------------------------------
// Custom table validation settings
//---------------------------------------------------------------------
#define CUSTOM_TABLE_VALIDATE_KEYSTROKE_THRESHOLD  3    // Validate every N keystrokes on same line
#define CUSTOM_TABLE_LARGE_DELETION_THRESHOLD      10   // Chars deleted to trigger full validation

// Custom table validation color codes (3-level error hierarchy, theme-aware)
// Level 1 FORMAT (whole line): magenta — visible but yields red to the harder-to-spot single char error
// Level 2 LENGTH (key span):   orange  — mid severity, spans multiple chars
// Level 3 CHAR   (single char): red    — highest contrast for the smallest indicator
// Light theme colors (dark/saturated — contrast on light background)
#define CUSTOM_TABLE_LIGHT_ERROR_FORMAT   RGB(180, 0, 180)    // Magenta
#define CUSTOM_TABLE_LIGHT_ERROR_LENGTH   RGB(200, 100, 0)    // Dark orange (unchanged)
#define CUSTOM_TABLE_LIGHT_ERROR_CHAR     RGB(210, 0, 0)      // Red — max contrast for single char
#define CUSTOM_TABLE_LIGHT_VALID          RGB(0, 0, 0)        // Black
// Dark theme colors (light/bright — contrast on dark background)
#define CUSTOM_TABLE_DARK_ERROR_FORMAT    RGB(220, 100, 220)  // Light magenta
#define CUSTOM_TABLE_DARK_ERROR_LENGTH    RGB(255, 180, 0)    // Bright orange (unchanged)
#define CUSTOM_TABLE_DARK_ERROR_CHAR      RGB(255, 100, 100)  // Light red — max contrast for single char
#define CUSTOM_TABLE_DARK_VALID           RGB(255, 255, 255)  // White

// Dark theme dialog colors
#define DARK_DIALOG_BG          RGB(32, 32, 32)     // Dialog/page background
#define DARK_CONTROL_BG         RGB(45, 45, 48)     // Control input backgrounds
#define DARK_TEXT               RGB(220, 220, 220)  // Primary text color
#define DARK_DISABLED_TEXT      RGB(128, 128, 128)  // Disabled/grayed text

//---------------------------------------------------------------------
// IME Color Mode (candidate/notify window theming)
//---------------------------------------------------------------------
enum class IME_COLOR_MODE : int
{
    IME_COLOR_MODE_SYSTEM = 0,  // Follow Windows light/dark theme
    IME_COLOR_MODE_LIGHT  = 1,  // Always light (built-in presets)
    IME_COLOR_MODE_DARK   = 2,  // Always dark (built-in presets)
    IME_COLOR_MODE_CUSTOM = 3,  // Use user-configured 6-color set
};

// Candidate window — dark preset colors
#define CANDWND_DARK_ITEM_COLOR          RGB(220, 220, 220)  // Normal text
#define CANDWND_DARK_PHRASE_COLOR        RGB(144, 238, 144)  // Phrase/green tint
#define CANDWND_DARK_NUM_COLOR           RGB(128, 128, 128)  // Sequence number
#define CANDWND_DARK_ITEM_BG_COLOR       RGB(30,  30,  30)   // Window background
#define CANDWND_DARK_SELECTED_COLOR      RGB(255, 255, 255)  // Selected text
#define CANDWND_DARK_OLD_SELECTED_COLOR  RGB(30,  30,  30)   // Selected text up to 2.0 beta; the settings files of these versions contain it
#define CANDWND_DARK_SELECTED_BG_COLOR   RGB(0,   120, 215)  // Selected highlight (Win10 blue)
#define CANDWND_DARK_BORDER_COLOR        RGB(80,  80,  80)   // Window border

// Notify window — dark preset colors
#define NOTIFYWND_DARK_TEXT_COLOR        RGB(220, 220, 220)
#define NOTIFYWND_DARK_TEXT_BK_COLOR     RGB(30,  30,  30)
#define NOTIFYWND_DARK_BORDER_COLOR      RGB(80,  80,  80)

//---------------------------------------------------------------------
// defined modifier
//---------------------------------------------------------------------
#define _TF_MOD_ON_KEYUP_SHIFT_ONLY    (0x00010000 | TF_MOD_ON_KEYUP)
#define _TF_MOD_ON_KEYUP_CONTROL_ONLY  (0x00020000 | TF_MOD_ON_KEYUP)
#define _TF_MOD_ON_KEYUP_ALT_ONLY      (0x00040000 | TF_MOD_ON_KEYUP)


//---------------------------------------------------------------------
// string length of CLSID
//---------------------------------------------------------------------
#define CLSID_STRLEN    (38)  // strlen("{xxxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxx}")


//---------------------------------------------------------------------
// candidate width
//---------------------------------------------------------------------
#define DEFAULT_CAND_ITEM_LENGTH 3
#define MAX_CAND_ITEM_LENGTH 13//6+6+1
#define TRAILING_SPACE 0

// Maximum codes (radicals) per character lookup
#define MAX_CODES 20

//---------------------------------------------------------------------
// Maximum radical size and candidate selkey size
//---------------------------------------------------------------------
#define MAX_RADICAL 96 // ascii table 0x20 (0d32) ~ 0x80 (0d128)
#define MAX_CAND_SELKEY  16 
// -------------------------------------------------------------------- -
// IM SLOTS
//---------------------------------------------------------------------
#define IM_SLOTS 6

//---------------------------------------------------------------------
// CANDIDATES KEY AND VALUE LENGTH
//---------------------------------------------------------------------

#define MAX_COMMIT_LENGTH 1024
#define MAX_KEY_LENGTH 64
#define MAX_VALUE_LENGTH 960
#define MAX_TABLE_LINE_LENGTH 1024

#define CHN_ENG_NOTIFY_DELAY 1500
#endif