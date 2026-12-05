@echo off
rem Compiles maps\<name>.py (or .vmf) and puts the .bsp in the repo and in the SDK's mod folder.
rem   scripts\build_map.cmd [name]       default: levye_parkour
rem Switch the game to another map first: a loaded .bsp must not change under it.
setlocal
rem A full path without "..": vbsp cannot open its log through one.
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "MAP=%~1"
if "%MAP%"=="" set "MAP=levye_parkour"
if not defined LEVYE_SDK set "LEVYE_SDK=%ROOT%\..\sdk"

rem vbsp, vvis and vrad ship with Source SDK Base 2013 Multiplayer.
if not defined LEVYE_SDKBASE (
	for /f "tokens=2,*" %%A in ('reg query "HKCU\Software\Valve\Steam" /v SteamPath 2^>nul ^| find "SteamPath"') do set "LEVYE_SDKBASE=%%B\steamapps\common\Source SDK Base 2013 Multiplayer"
)
set "TOOLS=%LEVYE_SDKBASE%\bin\x64"
if not exist "%TOOLS%\vbsp.exe" (
	echo vbsp.exe not found in "%TOOLS%". Install Source SDK Base 2013 Multiplayer, or set LEVYE_SDKBASE to its folder.
	exit /b 1
)
rem The compilers get their own gameinfo (maps\tools): the mod's appid search paths stop them.
set "TOOLGAME=%ROOT%\maps\tools"

if exist "%ROOT%\maps\%MAP%.py" (
	call :python "%ROOT%\maps\%MAP%.py" || exit /b 1
)

"%TOOLS%\vbsp.exe" -game "%TOOLGAME%" "%ROOT%\maps\%MAP%" || exit /b 1
"%TOOLS%\vvis.exe" -game "%TOOLGAME%" "%ROOT%\maps\%MAP%" || exit /b 1
"%TOOLS%\vrad.exe" -both -game "%TOOLGAME%" "%ROOT%\maps\%MAP%" || exit /b 1

copy /y "%ROOT%\maps\%MAP%.bsp" "%ROOT%\sdk\game\mod_hl2mp\maps\%MAP%.bsp" >nul || exit /b 1
if exist "%LEVYE_SDK%\game\mod_hl2mp\maps" copy /y "%ROOT%\maps\%MAP%.bsp" "%LEVYE_SDK%\game\mod_hl2mp\maps\%MAP%.bsp" >nul
echo %MAP%.bsp ready
exit /b 0

:python
if exist "%LOCALAPPDATA%\Programs\Python\Python313\python.exe" (
	"%LOCALAPPDATA%\Programs\Python\Python313\python.exe" -I %1
) else (
	py -3 -I %1
)
exit /b %errorlevel%
