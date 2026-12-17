@echo off
rem Builds build\TrueMorph.dll (32-bit, like WoW.exe) with MSVC.
setlocal
call "D:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
set ROOT=%~dp0
if not exist "%ROOT%build" mkdir "%ROOT%build"
pushd "%ROOT%build"
cl /nologo /O2 /MT /W3 /EHsc /std:c++17 /LD /I"%ROOT%external\minhook\include" ^
  "%ROOT%src\TrueMorph.cpp" "%ROOT%external\minhook\src\buffer.c" "%ROOT%external\minhook\src\hook.c" ^
  "%ROOT%external\minhook\src\trampoline.c" "%ROOT%external\minhook\src\hde\hde32.c" ^
  /Fe:TrueMorph.dll /link /NOLOGO user32.lib || (popd & exit /b 1)
popd
