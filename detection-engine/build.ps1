$ErrorActionPreference = "Stop"
$mingwBin = "C:\msys64\ucrt64\bin"
if (Test-Path $mingwBin) {
  $env:Path = "$mingwBin;" + $env:Path
}
$gxx = $env:CXX
if (-not $gxx) {
  if (Get-Command g++ -ErrorAction SilentlyContinue) {
    $gxx = (Get-Command g++).Source
  } elseif (Test-Path "$mingwBin\g++.exe") {
    $gxx = "$mingwBin\g++.exe"
  } else {
    throw "g++ was not found. Install GCC 16 (C++17) or set the CXX environment variable."
  }
}

New-Item -ItemType Directory -Force -Path (Join-Path $PSScriptRoot "build") | Out-Null
$flags = @(
  "-std=c++17",
  "-O2",
  "-Wall",
  "-Wextra",
  "-Wpedantic",
  "-I", (Join-Path $PSScriptRoot "include"),
  "-static-libgcc",
  "-static-libstdc++"
)
$core = @(
  "src/json_mini.cpp",
  "src/tokenizer.cpp",
  "src/rabin_karp.cpp",
  "src/winnowing.cpp",
  "src/inverted_index.cpp",
  "src/similarity.cpp",
  "src/graph.cpp",
  "src/ranking.cpp",
  "src/engine.cpp",
  "src/cli.cpp"
)

Push-Location $PSScriptRoot
try {
  & $gxx @flags @core "src/main.cpp" "-o" "build/detector.exe"
  if ($LASTEXITCODE -ne 0) {
    Write-Error "Failed to compile build/detector.exe (exit code $LASTEXITCODE). If cc1plus.exe exited with 0xC0E90002, Windows Smart App Control or an integrity policy blocked the compiler binary; compile in WSL/Linux with 'make test' or allow MSYS2 GCC."
    exit $LASTEXITCODE
  }
  & $gxx @flags @core "tests/test_main.cpp" "-o" "build/detector_tests.exe"
  if ($LASTEXITCODE -ne 0) {
    Write-Error "Failed to compile build/detector_tests.exe (exit code $LASTEXITCODE)."
    exit $LASTEXITCODE
  }
  & ".\build\detector_tests.exe"
  exit $LASTEXITCODE
} finally {
  Pop-Location
}
