# Runs the firmware unit tests (pio test -e native) inside Docker, so the PC
# needs no C++ compiler. The first run builds the image (about 300 MB on
# Docker's disk) and downloads the test libraries into a Docker volume.
#   powershell -ExecutionPolicy Bypass -File tools\test_native.ps1
#   powershell -ExecutionPolicy Bypass -File tools\test_native.ps1 -Filter test_proto
param([switch]$Rebuild, [string]$Filter)

$repo = Split-Path -Parent $PSScriptRoot
$image = 'smart-garden-native-test'

docker image inspect $image *> $null
if ($Rebuild -or $LASTEXITCODE -ne 0) {
    docker build -t $image -f "$repo\firmware\test\native.Dockerfile" "$repo\firmware\test"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$testArgs = @('test', '-e', 'native')
if ($Filter) { $testArgs += @('-f', $Filter) }
docker run --rm -v "${repo}\firmware:/fw" -v smart-garden-pio:/root/.platformio $image @testArgs
exit $LASTEXITCODE
