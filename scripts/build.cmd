@echo off
rem Build the HL2MP client/server DLLs with the levye changes. Run on choso.
rem Run from the repo clone, it first copies the sdk\ overlay into the SDK checkout.
setlocal
set SDK=%USERPROFILE%\levye\sdk
if exist "%~dp0..\sdk\src" (
	robocopy "%~dp0..\sdk" "%SDK%" /E /NJH /NJS /NDL /NP
	if errorlevel 8 exit /b 1
)
rem The server build turns VScript .nut files into headers with Python.
set PATH=%LOCALAPPDATA%\Programs\Python\Python313;%PATH%
cd /d %SDK%\src || exit /b 1
rem VPC skips projects whose scripts did not change, so run it every time.
devtools\bin\vpc.exe /hl2mp /define:SOURCESDK +game /mksln game.sln || exit /b 1
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe" game.sln /m /nologo /v:m /p:Configuration=Release /p:Platform=win64
