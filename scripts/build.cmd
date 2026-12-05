@echo off
rem Builds the client and server DLLs (Release x64) with the Levye changes.
rem
rem Needs Valve's source-sdk-2013 checked out at the commit in SDK_COMMIT, by default beside
rem this repo (..\sdk); set LEVYE_SDK to use another path. The sdk\ folder here is an overlay:
rem it is copied over that checkout first. Close the game before building, or the DLLs stay locked.
setlocal
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
if not defined LEVYE_SDK set "LEVYE_SDK=%ROOT%\..\sdk"
if not exist "%LEVYE_SDK%\src\devtools\bin\vpc.exe" (
	echo Source SDK 2013 not found at %LEVYE_SDK%. Clone https://github.com/ValveSoftware/source-sdk-2013
	echo there and check out the commit in SDK_COMMIT, or set LEVYE_SDK.
	exit /b 1
)

robocopy "%ROOT%\sdk" "%LEVYE_SDK%" /E /NJH /NJS /NDL /NP
if errorlevel 8 exit /b 1

rem The server build turns VScript .nut files into headers with Python 3.13+.
if exist "%LOCALAPPDATA%\Programs\Python\Python313\python.exe" set "PATH=%LOCALAPPDATA%\Programs\Python\Python313;%PATH%"

set "MSBUILD="
for /f "usebackq delims=" %%M in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\amd64\MSBuild.exe 2^>nul`) do set "MSBUILD=%%M"
if not defined MSBUILD (
	echo MSBuild not found: install Visual Studio 2022 or its Build Tools with the C++ workload.
	exit /b 1
)

cd /d "%LEVYE_SDK%\src" || exit /b 1
rem VPC skips projects whose scripts did not change, so new files only show up if it runs every time.
devtools\bin\vpc.exe /hl2mp /define:SOURCESDK +game /mksln game.sln || exit /b 1
"%MSBUILD%" game.sln /m /nologo /v:m /p:Configuration=Release /p:Platform=win64
