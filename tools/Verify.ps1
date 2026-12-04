param([string]$CyUI = $env:CYUI_DIR, [string]$Converter = $env:CYSHADERCONVERTER_DIR)
$workspaceParent = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (!$CyUI) { $CyUI = Join-Path $workspaceParent 'CyImgui_Interface' }
if (!$Converter) { $Converter = Join-Path $workspaceParent 'CyShaderConverter' }
. "$PSScriptRoot/DevEnvironment.ps1"
function Invoke-Checked([scriptblock]$Work) { & $Work; if($LASTEXITCODE) { throw "Verification failed: $Work" } }
Invoke-Checked { & "$PSScriptRoot/Build.ps1" -Preset minimal }
Invoke-Checked { & "$PSScriptRoot/Build.ps1" -Preset full -CyUI $CyUI }
Invoke-Checked { & $cmake -S . -B build/core -G Ninja "-DCMAKE_CXX_COMPILER=$llvm/clang-cl.exe" -DCMAKE_BUILD_TYPE=Release -DCYNODALGRAPH_BUILD_GENERATOR=OFF -DCYNODALGRAPH_ENABLE_UI=OFF -DCYNODALGRAPH_ENABLE_STDLIB=OFF -DCYNODALGRAPH_ENABLE_CONTEXTS=OFF -DCYNODALGRAPH_BUILD_TESTS=ON }
Invoke-Checked { & $cmake --build build/core --parallel 8 }
Invoke-Checked { & (Join-Path (Split-Path $cmake) 'ctest.exe') --test-dir build/core --output-on-failure }
Invoke-Checked { & $cmake --install build/full }
Invoke-Checked { & $cmake -S tests/Consumer -B build/consumer-headless -G Ninja "-DCMAKE_CXX_COMPILER=$llvm/clang-cl.exe" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$PWD/build/install" }
Invoke-Checked { & $cmake --build build/consumer-headless --parallel 8 }
Invoke-Checked { & (Join-Path (Split-Path $cmake) 'ctest.exe') --test-dir build/consumer-headless --output-on-failure }
if(Test-Path -LiteralPath "$Converter/CMakeLists.txt") {
    Invoke-Checked { & $cmake -S . -B build/bridge -G Ninja "-DCMAKE_CXX_COMPILER=$llvm/clang-cl.exe" "-DCMAKE_C_COMPILER=$llvm/clang-cl.exe" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DCYNODALGRAPH_ENABLE_UI=OFF -DCYNODALGRAPH_ENABLE_CONVERTER_BRIDGE=ON "-DCYSHADERCONVERTER_DIR=$Converter" "-DCMAKE_PREFIX_PATH=$Converter/.deps/install" -DCYNODALGRAPH_BUILD_TESTS=ON -DCYSHADERCONVERTER_WARNINGS_AS_ERRORS=ON }
    Invoke-Checked { & $cmake --build build/bridge --parallel 8 }
    Invoke-Checked { & (Join-Path (Split-Path $cmake) 'ctest.exe') --test-dir build/bridge --output-on-failure }
}
