@echo off
rem Uso: compilar.bat <codigo-do-OBS> <Qt6> <pasta-do-OBS> <saida>
setlocal
set "SRC=%~dp0"
set "OBS=%~1"
set "QT=%~2"
set "APP=%~3\bin\64bit"
if not exist "%~4" mkdir "%~4"
cd /d "%~4" || exit /b 1
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist gen mkdir gen
type nul > gen\obsconfig.h
for %%L in (obs obs-frontend-api) do (
  > %%L.def echo EXPORTS
  for /f "tokens=4" %%F in ('dumpbin /nologo /exports "%APP%\%%L.dll" ^| findstr /r /c:"^ *[0-9][0-9]* *[0-9A-F][0-9A-F]* [0-9A-F]"') do >> %%L.def echo %%F
  lib /nologo /machine:x64 /def:%%L.def /name:%%L.dll /out:%%L.lib >nul || exit /b 1
)
cl /nologo /LD /MD /O2 /W3 /EHsc /std:c++20 /utf-8 /permissive- /Zc:__cplusplus /DNDEBUG /DQT_NO_DEBUG /I gen /I "%OBS%\libobs" /I "%OBS%\frontend\api" /I "%OBS%\deps\w32-pthreads" /I "%QT%\include" /I "%QT%\include\QtCore" /I "%QT%\include\QtGui" /I "%QT%\include\QtWidgets" "%SRC%plugin.cpp" /Fe:alerta-de-audio.dll /link obs.lib obs-frontend-api.lib "%QT%\lib\Qt6Core.lib" "%QT%\lib\Qt6Gui.lib" "%QT%\lib\Qt6Widgets.lib" user32.lib || exit /b 1
rc /nologo /I . /fo instalador.res "%SRC%instalador.rc" || exit /b 1
cl /nologo /MT /O2 /W3 /EHsc /std:c++20 /utf-8 "%SRC%instalador.cpp" instalador.res /Fe:Instalar-Alerta-de-Audio.exe /link /SUBSYSTEM:WINDOWS user32.lib shell32.lib ole32.lib advapi32.lib version.lib || exit /b 1
