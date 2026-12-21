@echo off
rem Builds mod_settings.dll. Without argument the result (DLL, mod.toml, lang\) is in dist\mod_settings\; "build.bat deploy" puts it in the parent folder
rem (the mod's folder in <Dirt Town>\mods\ when this repository is cloned there as its "src" folder).
rem Needs Visual Studio's C++ tools (x86-64) and include\modloader.h from the Dirt Town Community Loader SDK (see README.md).
rem If Visual Studio is not in the default place, set VCVARS to the path of its vcvars64.bat first.
setlocal
if not defined VCVARS set "VCVARS=C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul || (echo vcvars64.bat not found: set VCVARS & exit /b 1)
cd /d "%~dp0"
if not exist include\modloader.h (echo include\modloader.h is missing: copy it from the loader SDK & exit /b 1)
set OUT=dist\mod_settings
if /i "%~1"=="deploy" set OUT=..
if not exist "%OUT%" mkdir "%OUT%"
if not exist build mkdir build
cl /nologo /O2 /MT /EHa /LD /W3 /D_CRT_SECURE_NO_WARNINGS /Iinclude mod_settings.c /Fobuild\ /Fe:%OUT%\mod_settings.dll /link /DLL user32.lib || exit /b 1
copy /y mod.toml "%OUT%\" >nul
if exist lang xcopy /y /q /i lang "%OUT%\lang\" >nul
del /q "%OUT%\*.lib" "%OUT%\*.exp" 2>nul
echo built %OUT%\mod_settings.dll
