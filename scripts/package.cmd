@echo off
rem Puts together dist\levye, the folder players drop into Steam\steamapps\sourcemods, and dist\levye.zip.
rem Run scripts\build.cmd (and scripts\build_map.cmd if a map changed) first.
setlocal
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
if not defined LEVYE_SDK set "LEVYE_SDK=%ROOT%\..\sdk"
set "MOD=%LEVYE_SDK%\game\mod_hl2mp"
set "OUT=%ROOT%\dist\levye"
if not exist "%MOD%\bin\x64\server.dll" (
	echo No built DLLs in %MOD%\bin\x64: run scripts\build.cmd first.
	exit /b 1
)
if exist "%ROOT%\dist" rmdir /s /q "%ROOT%\dist"

rem From the SDK's HL2MP mod template: menus, weapon and HUD scripts, shaders, skill config, dm_lockdown.
set "RC=/NJH /NJS /NFL /NDL /NP"
robocopy "%MOD%\resource" "%OUT%\resource" /E %RC% >nul & if errorlevel 8 exit /b 1
robocopy "%MOD%\scripts" "%OUT%\scripts" /E %RC% >nul & if errorlevel 8 exit /b 1
robocopy "%MOD%\shaders" "%OUT%\shaders" /E %RC% >nul & if errorlevel 8 exit /b 1
robocopy "%MOD%\cfg" "%OUT%\cfg" skill.cfg skill_manifest.cfg %RC% >nul & if errorlevel 8 exit /b 1
robocopy "%MOD%\maps" "%OUT%\maps" dm_lockdown.bsp %RC% >nul & if errorlevel 8 exit /b 1
robocopy "%MOD%\bin\x64" "%OUT%\bin\x64" client.dll server.dll %RC% >nul & if errorlevel 8 exit /b 1
copy /y "%MOD%\steam.inf" "%OUT%\" >nul || exit /b 1
rem The engine reads resource\<mod folder name>_english.txt.
move /y "%OUT%\resource\mod_hl2mp_english.txt" "%OUT%\resource\levye_english.txt" >nul || exit /b 1

rem Ours.
copy /y "%ROOT%\sdk\game\mod_hl2mp\gameinfo.txt" "%OUT%\" >nul || exit /b 1
copy /y "%ROOT%\sdk\game\mod_hl2mp\cfg\autoexec.cfg" "%OUT%\cfg\" >nul || exit /b 1
copy /y "%ROOT%\sdk\game\mod_hl2mp\maps\levye_parkour.bsp" "%OUT%\maps\" >nul || exit /b 1

powershell -NoProfile -Command "Compress-Archive -Path '%OUT%' -DestinationPath '%ROOT%\dist\levye.zip' -Force" || exit /b 1
echo dist\levye and dist\levye.zip ready
