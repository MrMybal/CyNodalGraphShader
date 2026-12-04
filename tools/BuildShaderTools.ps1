param([string]$Sources = $env:CYSHADERCONVERTER_DEPS)
if (!$Sources) { $Sources = Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) 'CyShaderConverter/.deps' }
if (!(Test-Path -LiteralPath "$Sources/glslang/CMakeLists.txt")) { throw 'Set -Sources to local glslang, SPIRV-Tools and SPIRV-Headers source trees' }
. "$PSScriptRoot/DevEnvironment.ps1"
$common = @('-G','Ninja',"-DCMAKE_CXX_COMPILER=$llvm/clang-cl.exe", "-DCMAKE_C_COMPILER=$llvm/clang-cl.exe",'-DCMAKE_BUILD_TYPE=Release')
& $cmake -S "$Sources/glslang" -B build/shader-tools/glslang @common -DENABLE_OPT=OFF -DBUILD_TESTING=OFF -DENABLE_GLSLANG_BINARIES=ON -DENABLE_SPVREMAPPER=OFF
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build build/shader-tools/glslang --target glslang-standalone --parallel 8
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake -S "$Sources/SPIRV-Tools" -B build/shader-tools/spirv-tools @common "-DSPIRV-Headers_SOURCE_DIR=$Sources/SPIRV-Headers" -DSPIRV_SKIP_TESTS=ON -DSPIRV_SKIP_EXECUTABLES=OFF -DSPIRV_BUILD_FUZZER=OFF
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& $cmake --build build/shader-tools/spirv-tools --target spirv-val --parallel 8
exit $LASTEXITCODE
