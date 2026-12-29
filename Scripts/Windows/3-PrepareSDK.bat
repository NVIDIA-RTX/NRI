@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"

set "SELF=%ROOT%"
set "SDK=%ROOT%\_NRI_SDK"

echo %SDK%: ROOT=%ROOT%, SELF=%SELF%

if exist "%SDK%" rd /q /s "%SDK%"

mkdir "%SDK%\Include\Extensions"
mkdir "%SDK%\Lib\Debug"
mkdir "%SDK%\Lib\Release"

copy "%SELF%\Include\*" "%SDK%\Include"
copy "%SELF%\Include\Extensions\*" "%SDK%\Include\Extensions"
copy "%SELF%\LICENSE.txt" "%SDK%"
copy "%SELF%\README.md" "%SDK%"
copy "%SELF%\nri.natvis" "%SDK%"

copy "%ROOT%\_Bin\Debug\NRI.dll" "%SDK%\Lib\Debug"
copy "%ROOT%\_Bin\Debug\NRI.lib" "%SDK%\Lib\Debug"
copy "%ROOT%\_Bin\Debug\NRI.pdb" "%SDK%\Lib\Debug"
copy "%ROOT%\_Bin\Release\NRI.dll" "%SDK%\Lib\Release"
copy "%ROOT%\_Bin\Release\NRI.lib" "%SDK%\Lib\Release"

for %%C in (Debug Release) do for %%F in (dstorage.dll dstoragecore.dll) do if exist "%ROOT%\_Bin\%%C\%%F" copy "%ROOT%\_Bin\%%C\%%F" "%SDK%\Lib\%%C"

exit /B %ERRORLEVEL%
