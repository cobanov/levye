@echo off
rem Compiles a map from maps\<name>.py (or .vmf) on choso and puts the .bsp in the repo and the game.
rem   scripts\build_map.cmd [name]       default: levye_parkur
rem The game may stay open; changelevel to the map afterwards.
setlocal
rem A full path without "..": vbsp cannot open its log through one.
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "MAP=%~1"
if "%MAP%"=="" set "MAP=levye_parkur"
set "TOOLS=C:\Program Files (x86)\Steam\steamapps\common\Source SDK Base 2013 Multiplayer\bin\x64"
set "GAME=C:\Users\cobanov\levye\sdk\game\mod_hl2mp"
rem The compilers get their own gameinfo (maps\tools): the mod's appid search paths stop them.
set "TOOLGAME=%ROOT%\maps\tools"
rem The python on PATH is a broken uv trampoline here.
set "PY=%LOCALAPPDATA%\Programs\Python\Python313\python.exe"

if exist "%ROOT%\maps\%MAP%.py" (
	"%PY%" -I "%ROOT%\maps\%MAP%.py" || exit /b 1
)

"%TOOLS%\vbsp.exe" -game "%TOOLGAME%" "%ROOT%\maps\%MAP%" || exit /b 1
"%TOOLS%\vvis.exe" -game "%TOOLGAME%" "%ROOT%\maps\%MAP%" || exit /b 1
"%TOOLS%\vrad.exe" -both -game "%TOOLGAME%" "%ROOT%\maps\%MAP%" || exit /b 1

copy /y "%ROOT%\maps\%MAP%.bsp" "%ROOT%\sdk\game\mod_hl2mp\maps\%MAP%.bsp" >nul || exit /b 1
copy /y "%ROOT%\maps\%MAP%.bsp" "%GAME%\maps\%MAP%.bsp" >nul || exit /b 1
echo %MAP%.bsp ready
