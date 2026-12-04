param([string]$Preset = 'full', [switch]$ConfigureOnly, [string]$CyUI = $env:CYUI_DIR)
. "$PSScriptRoot/DevEnvironment.ps1"
$buildDir = "build/$Preset"
$options = @('-G','Ninja',"-DCMAKE_CXX_COMPILER=$llvm/clang-cl.exe",'-DCMAKE_LINKER=lld-link','-DCMAKE_BUILD_TYPE=Release',"-DCMAKE_INSTALL_PREFIX=$PWD/build/install",'-DCYNODALGRAPH_BUILD_TESTS=ON','-DCYNODALGRAPH_BUILD_BENCHMARKS=ON')
if ($Preset -eq 'minimal') { $options += @('-DCYNODALGRAPH_ENABLE_GLSL=OFF','-DCYNODALGRAPH_ENABLE_HLSL=OFF','-DCYNODALGRAPH_ENABLE_UI=OFF','-DCYNODALGRAPH_ENABLE_STDLIB=OFF','-DCYNODALGRAPH_ENABLE_SPEC_LWC=OFF','-DCYNODALGRAPH_ENABLE_CONTEXTS=OFF') }
else {
    if (!$CyUI) { $neighbor = Join-Path (Split-Path $PWD -Parent) 'CyImgui_Interface'; if(Test-Path -LiteralPath "$neighbor/CMakeLists.txt") { $CyUI = $neighbor } }
    if ($CyUI) { $options += "-DCYUI_DIR=$CyUI" }
}
if (Test-Path -LiteralPath 'build/shader-tools/glslang/StandAlone/glslang.exe') { $options += "-DCYNODALGRAPH_GLSLANG=$PWD/build/shader-tools/glslang/StandAlone/glslang.exe" }
if (Test-Path -LiteralPath 'build/shader-tools/spirv-tools/tools/spirv-val.exe') { $options += "-DCYNODALGRAPH_SPIRV_VAL=$PWD/build/shader-tools/spirv-tools/tools/spirv-val.exe" }
if (Test-Path -LiteralPath 'build/shader-tools/slang/bin/slangc.exe') { $options += "-DCYNODALGRAPH_SLANGC=$PWD/build/shader-tools/slang/bin/slangc.exe" }
& $cmake -S . -B $buildDir @options
if ($LASTEXITCODE) { exit $LASTEXITCODE }
if (!$ConfigureOnly) { & $cmake --build $buildDir --parallel 8; if ($LASTEXITCODE) { exit $LASTEXITCODE }; & (Join-Path (Split-Path $cmake) 'ctest.exe') --test-dir $buildDir --output-on-failure; exit $LASTEXITCODE }
