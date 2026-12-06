@echo off
rem Builds RLRFix (with tests) and creates release\RLRFix-v<version>.zip, ready to extract into the game folder.
rem Needs dist\winmm.dll = Ultimate ASI Loader v10.0.4 x64 (its dinput8.dll, renamed). Uses only Windows tools
rem (certutil for the hash check, tar for the zip).
setlocal
set ROOT=%~dp0
set UAL_SHA256=aefcb1f8f74bf998c3f0ccf1576174da31bdb07ee37fb332aca184842bb97ffb

for /f "tokens=4 delims=() " %%v in ('findstr /b /c:"project(RLRFix VERSION" "%ROOT%CMakeLists.txt"') do set VERSION=%%v
if not defined VERSION (echo cannot read the version from CMakeLists.txt & exit /b 1)

call "%ROOT%build.cmd" || exit /b 1

if not exist "%ROOT%dist\winmm.dll" (
  echo dist\winmm.dll not found: download Ultimate ASI Loader v10.0.4 x64 and save its dinput8.dll as dist\winmm.dll
  exit /b 1
)
set HASH=
for /f "skip=1 tokens=* delims=" %%h in ('certutil -hashfile "%ROOT%dist\winmm.dll" SHA256') do if not defined HASH set HASH=%%h
set HASH=%HASH: =%
if /i not "%HASH%"=="%UAL_SHA256%" (
  echo dist\winmm.dll is not Ultimate ASI Loader v10.0.4 x64 ^(SHA-256 %HASH%^)
  exit /b 1
)

set STAGE=%ROOT%release\stage
if exist "%STAGE%" rmdir /s /q "%STAGE%"
mkdir "%STAGE%\scripts" || exit /b 1
copy /y "%ROOT%dist\winmm.dll" "%STAGE%\" >nul || exit /b 1
copy /y "%ROOT%build\RLRFix.asi" "%STAGE%\scripts\" >nul || exit /b 1
copy /y "%ROOT%dist\RLRFix.ini" "%STAGE%\scripts\" >nul || exit /b 1
copy /y "%ROOT%dist\README.txt" "%STAGE%\RLRFix-README.txt" >nul || exit /b 1
copy /y "%ROOT%LICENSE" "%STAGE%\scripts\RLRFix-LICENSE.txt" >nul || exit /b 1
copy /y "%ROOT%THIRD_PARTY_NOTICES.md" "%STAGE%\scripts\RLRFix-THIRD_PARTY_NOTICES.md" >nul || exit /b 1

set ZIP=%ROOT%release\RLRFix-v%VERSION%.zip
if exist "%ZIP%" del /q "%ZIP%"
rem Windows' own bsdtar (a GNU tar earlier in PATH, e.g. from Git, cannot write zip files)
"%SystemRoot%\System32\tar.exe" -a -c -f "%ZIP%" -C "%STAGE%" winmm.dll scripts RLRFix-README.txt || exit /b 1
rmdir /s /q "%STAGE%"
echo Created %ZIP%
certutil -hashfile "%ZIP%" SHA256
endlocal
