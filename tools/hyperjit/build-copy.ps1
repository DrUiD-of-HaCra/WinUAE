# Run after build-probes.ps1, with the same m68k-amigaos-gcc on PATH.
param( [Parameter(Mandatory)][string]$Root )
$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath $Root).Path
$out = Join-Path $Root 'guest21'
New-Item -ItemType Directory -Force $out | Out-Null
$flags = @('-O2', '-mcpu=68060', '-mhard-float', '-mcrt=nix20', '-fno-lto', '-DHYPERJIT_PAIRS')

& m68k-amigaos-gcc @flags -fno-inline -fno-ipa-cp -fno-ipa-sra -fno-tree-loop-optimize -fno-tree-dce -fno-builtin -std=gnu89 -include string.h "$PSScriptRoot/dhry-main.c" "$Root/guest/dhrystone.o" "$Root/guest/dhry_2.o" -o "$out/Dhry"
if ( $LASTEXITCODE )
{
    throw 'Dhrystone link failed'
}
foreach ( $file in ( 'ByteLoops', 'ByteEdges' ) )
{
    $options = @( '-Wall', '-Wextra', '-Werror' )
    if ( $file -eq 'ByteEdges' )
    {
        $options += '-DHYPERJIT_EDGES'
    }
    & m68k-amigaos-gcc @flags @options "$PSScriptRoot/byte-loops.c" -o "$out/$file"
    if ( $LASTEXITCODE )
    {
        throw "$file build failed"
    }
}
Get-FileHash "$out/Dhry", "$out/ByteLoops", "$out/ByteEdges"
