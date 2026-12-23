@echo off
setlocal
pushd "%~dp0.." || exit /b 1
set "localTools=%CD%\.tools\cmake-3.31.6-windows-x86_64\bin"
if exist "%localTools%\cmake.exe" set "PATH=%localTools%;%PATH%"
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON || goto :failed
cmake --build build --config Release --parallel || goto :failed
ctest --test-dir build -C Release --output-on-failure || goto :failed
cmake --install build --config Release --prefix .\out || goto :failed
echo "%CD%\out\MonoSpace.exe"
popd
exit /b 0

:failed
popd
exit /b 1
