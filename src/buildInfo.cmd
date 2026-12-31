@echo off
chcp 950 >nul

rem The commit count is the third part of the version. A source export has no Git data, so DIME_COMMIT_COUNT
rem gives the count there. deploy-wix-installer.ps1 -CommitCount sets it. Without a count, the build stops.
set _CommitCount=%DIME_COMMIT_COUNT%
if not defined _CommitCount if not exist "%~dp0..\.git" (
    echo error: There is no Git data. Set DIME_COMMIT_COUNT to the commit count of the source.
    exit /b 1
)
if not defined _CommitCount (
    git rev-list HEAD --count > commitcount.txt
    FOR /f "tokens=1" %%a in ('findstr /R "^[0-9][0-9]*" commitcount.txt') do set _CommitCount=%%a
    del commitcount.txt
)
echo(%_CommitCount%| findstr /R /X "[1-9][0-9]*" >nul || (
    echo error: The commit count is missing or is not a number.
    exit /b 1
)

rem Get the date. A test can set DIME_BUILD_DATE, for example 2027-01-01. The culture must not change the calendar.
set _BuildDate1=
for /f "tokens=1-5" %%a in ('powershell -NoProfile -Command "$ErrorActionPreference = 'Stop'; $c = [Globalization.CultureInfo]::InvariantCulture; $d = Get-Date; if ($env:DIME_BUILD_DATE) { $d = [datetime]::ParseExact($env:DIME_BUILD_DATE, 'yyyy-MM-dd', $c) }; $d.ToString('yyyy yy MM dd ', $c) + $d.ToString('yy', $c) + $d.DayOfYear.ToString('000')"') do (
    set BUILD_YEAR_4=%%a
    set BUILD_YEAR_2=%%b
    set BUILD_MONTH=%%c
    set BUILD_DAY=%%d
    set _BuildDate1=%%e
)

rem The last part of the version is the year and the day of the year, for example 27001 for 2027-01-01.
rem Each part of a Windows file version has a maximum of 65535. This format is good until the end of 2065.
if not defined _BuildDate1 (
    echo error: The build date is not valid.
    exit /b 1
)
if %_BuildDate1% GTR 65535 (
    echo error: The date part %_BuildDate1% of the version is more than 65535.
    exit /b 1
)

rem Construct build date strings
set _BuildDate4=%BUILD_YEAR_4%%BUILD_MONTH%%BUILD_DAY%
set _BuildSubVersion=%_BuildDate1%
set _BuildVersion=2.0.%_CommitCount%.%_BuildDate1%
set _BuildVersionStrShort=2.0.%_CommitCount%

rem Generate BuildInfo.h
echo #define BUILD_VER_MAJOR 2 >BuildInfo.h
echo #define BUILD_VER_MINOR 0 >>BuildInfo.h
echo #define BUILD_COMMIT_COUNT %_CommitCount% >>BuildInfo.h
echo #define BUILD_YEAR_4 %BUILD_YEAR_4% >>BuildInfo.h
echo #define BUILD_YEAR_2 %BUILD_YEAR_2% >>BuildInfo.h
echo #define BUILD_MONTH %BUILD_MONTH% >>BuildInfo.h
echo #define BUILD_DAY %BUILD_DAY% >>BuildInfo.h
echo #define BUILD_DATE_1 %_BuildDate1% >>BuildInfo.h
echo #define BUILD_DATE_4 %_BuildDate4% >>BuildInfo.h
echo #define BUILD_VERSION %_BuildVersion% >>BuildInfo.h
echo #define BUILD_SUBVERSION %_BuildSubVersion% >>BuildInfo.h
echo #define BUILD_VERSION_STR "%_BuildVersion%" >>BuildInfo.h
echo #define BUILD_SUBVERSION_STR "%_BuildSubVersion%" >>BuildInfo.h
echo #define BUILD_VERSION_STR_SHORT "%_BuildVersionStrShort%" >>BuildInfo.h

echo BuildInfo.h generated successfully.

