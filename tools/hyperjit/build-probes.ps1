# Run in a VS x64 developer PowerShell with m68k-amigaos-gcc on PATH.
param(
    [Parameter(Mandatory)][string]$Root,
    [Parameter(Mandatory)][string]$DruidFire
)
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path $Root).Path
$DruidFire = (Resolve-Path $DruidFire).Path
$inputHash = (Get-FileHash "$DruidFire/build/inputs/dhry-c").Hash
if ( $inputHash -ne '038a7e9169787125c3451a6c941f3aca5db2d2f3863871afcdce154ef17f4e3e' )
{
    throw 'Expected the Dhrystone 2.1 archive used by DruidFire 1.3.0'
}
$source = @("$DruidFire/src/dhrystone.c", "$DruidFire/build/dhry_2.c", "$PSScriptRoot/dhry-main.c")
$flags = @('-O2', '-mcpu=68060', '-mhard-float', '-mcrt=nix20', '-fno-lto', '-fno-inline',
    '-fno-ipa-cp', '-fno-ipa-sra', '-fno-tree-loop-optimize', '-fno-tree-dce', '-fno-builtin',
    '-Wno-implicit-function-declaration', '-Wno-implicit-int', '-Wno-int-conversion',
    '-std=gnu89', '-include', 'string.h', "-I$DruidFire/build")
New-Item -ItemType Directory -Force "$Root/host", "$Root/guest" | Out-Null
Push-Location "$Root/guest"
try
{
    & m68k-amigaos-gcc @flags -c @source
    if ( $LASTEXITCODE )
    {
        throw '68k compilation failed'
    }
    & m68k-amigaos-gcc @flags dhry-main.o dhrystone.o dhry_2.o -o Dhry
    if ( $LASTEXITCODE )
    {
        throw '68k link failed'
    }
    & m68k-amigaos-gcc -O2 -mcpu=68060 -mhard-float -mcrt=nix20 -fno-lto -Wall -Wextra -Werror "$PSScriptRoot/byte-loops.c" -o ByteLoops
    if ( $LASTEXITCODE )
    {
        throw '68k byte-loop build failed'
    }
    Set-Location "$Root/host"
    & cl /nologo /O2 /Ob0 /Oi- /DTIME /D_CRT_SECURE_NO_WARNINGS /FIstring.h "/I$DruidFire/build" @source /Fe:Dhry.exe
    if ( $LASTEXITCODE )
    {
        throw 'x64 benchmark build failed'
    }
    & cl /nologo /O2 "$PSScriptRoot/host.cpp" /Fe:features.exe
    if ( $LASTEXITCODE )
    {
        throw 'x64 feature probe build failed'
    }
    & .\features.exe | Set-Content features.csv -Encoding ASCII
    if ( $LASTEXITCODE )
    {
        throw 'Host CPU query failed'
    }
    Get-FileHash "$Root/guest/Dhry", "$Root/guest/ByteLoops", "$Root/host/Dhry.exe"
}
finally
{
    Pop-Location
}
