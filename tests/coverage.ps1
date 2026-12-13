$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build/coverage'
$ninja = (Get-Command ninja -ErrorAction Ignore).Source
if (-not $ninja) {
    $vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
    $ninja = & $vswhere -products '*' -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe' |
        Select-Object -First 1
}
if (-not $ninja) { throw 'Ninja is required for coverage.' }

cmake -S $root -B $build -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release -DJOURNAL_COVERAGE=ON
if ($LASTEXITCODE) { exit $LASTEXITCODE }
cmake --build $build --target journal_tests
if ($LASTEXITCODE) { exit $LASTEXITCODE }

Get-ChildItem $build -File -Filter 'profile-*.profraw' | Remove-Item
cmake -E env "LLVM_PROFILE_FILE=$build/profile-%p.profraw" ctest --test-dir $build --output-on-failure
if ($LASTEXITCODE) { exit $LASTEXITCODE }

$profiles = (Get-ChildItem $build -File -Filter 'profile-*.profraw').FullName
llvm-profdata merge -sparse $profiles -o "$build/journal.profdata"
if ($LASTEXITCODE) { exit $LASTEXITCODE }

$sources = (Get-ChildItem "$root/src/*.h", "$root/src/*.cpp" -File).FullName
$profile = "-instr-profile=$build/journal.profdata"
llvm-cov report "$build/journal_tests.exe" $profile $sources | Tee-Object "$build/report.txt"
llvm-cov show "$build/journal_tests.exe" $profile '-format=html' "-output-dir=$build/html" $sources
if ($LASTEXITCODE) { exit $LASTEXITCODE }
$summary = llvm-cov export "$build/journal_tests.exe" $profile -summary-only $sources | ConvertFrom-Json
if ($LASTEXITCODE -or $summary.data[0].totals.lines.percent -ne 100) {
    throw 'Line coverage must be 100%. See build/coverage/report.txt.'
}
