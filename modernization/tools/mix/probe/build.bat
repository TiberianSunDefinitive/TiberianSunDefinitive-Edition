@echo off
if "%OUT%"=="" set OUT=%~dp0
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
set C=C:\Westwood\SUN-dev\OpenTS-src\code
cl /nologo /std:c++20 /EHsc /O1 /MT /DNOMINMAX /DWIN32 /D_WINDOWS /D_CRT_SECURE_NO_WARNINGS /DNO_BLOWFISH_DLL /I%C% /IC:\Westwood\SUN-dev\OpenTS-src\build-x64\generated /IC:\Westwood\SUN-dev\modernization\include probe_mix_load.cpp %C%\ccfile.cpp %C%\mixfile.cpp %C%\cdfile.cpp %C%\gamedirs.cpp %C%\profile.cpp %C%\bfiofile.cpp %C%\rawfile.cpp %C%\dbgprint.cpp %C%\ini.cpp %C%\b64pipe.cpp %C%\b64straw.cpp %C%\base64.cpp %C%\buff.cpp %C%\crc.cpp %C%\cstraw.cpp %C%\int.cpp %C%\mpmath.cpp %C%\pipe.cpp %C%\pk.cpp %C%\straw.cpp %C%\trim.cpp %C%\xpipe.cpp %C%\xstraw.cpp %C%\_pk.cpp %C%\ramfile.cpp %C%\blowfish.cpp %C%\blowpipe.cpp %C%\blwstraw.cpp %C%\pkstraw.cpp %C%\random.cpp %C%\rndstraw.cpp %C%\sha.cpp %C%\shapipe.cpp %C%\shastraw.cpp %C%\_syncrec.cpp /Fo%OUT%\ /Fe:%OUT%\probe.exe /link user32.lib advapi32.lib shell32.lib ole32.lib > %OUT%\build.log 2>&1
echo built %ERRORLEVEL%
