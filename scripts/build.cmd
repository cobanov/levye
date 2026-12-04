@echo off
rem Build the HL2MP client/server DLLs with the levye changes. Run on choso.
setlocal
cd /d %USERPROFILE%\levye\sdk\src || exit /b 1
if not exist game.sln devtools\bin\vpc.exe /hl2mp /define:SOURCESDK +game /mksln game.sln || exit /b 1
"C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\MSBuild\Current\Bin\amd64\MSBuild.exe" game.sln /m /nologo /v:m /p:Configuration=Release /p:Platform=x64
