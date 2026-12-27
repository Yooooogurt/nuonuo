$ErrorActionPreference = "Stop"

New-Item -ItemType Directory -Force -Path build | Out-Null

Write-Host "[1/3] Compiling Windows icon resource..."
windres src\resource.rc -O coff -o build\resource.res
if ($LASTEXITCODE -ne 0) { throw "windres failed" }

Write-Host "[2/3] Running C++ unit tests..."
g++ -std=c++17 -O2 -Wall -Wextra -o build\test_pet_state.exe tests\test_pet_state.cpp
if ($LASTEXITCODE -ne 0) { throw "unit test compile failed" }
.\build\test_pet_state.exe
if ($LASTEXITCODE -ne 0) { throw "unit tests failed" }

Write-Host "[3/3] Building NuonuoPet.exe..."
# Close any running NuonuoPet instance cleanly so the linker can overwrite NuonuoPet.exe
$running = Get-Process -Name "NuonuoPet" -ErrorAction SilentlyContinue
if ($running) {
    Write-Host "Stopping existing NuonuoPet instance before relinking..."
    $running | Stop-Process -Force
    Start-Sleep -Milliseconds 300
}

g++ -std=c++17 -O2 -s -Wall -Wextra -mwindows -municode -static src\main.cpp build\resource.res -o NuonuoPet.exe -lgdiplus -ld2d1 -ldwrite -lgdi32 -luser32 -lshell32 -lole32 -lshlwapi -lwinmm
if ($LASTEXITCODE -ne 0) { throw "NuonuoPet.exe compile failed" }

$exe = Get-Item NuonuoPet.exe
Write-Host ("Done! Built {0} ({1:N0} KB)" -f $exe.Name, ($exe.Length / 1KB))
