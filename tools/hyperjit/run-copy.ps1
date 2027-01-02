# Use a fresh prefix and a private WinUAE/DH0 tree prepared as for Stage 1.
param(
    [Parameter(Mandatory)][string]$Root,
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9]+$')][string]$Prefix,
    [string]$Build = 'copy21',
    [string]$RepeatReference
)
$ErrorActionPreference = 'Stop'

# Run one isolated boot and stop the experiment on a missing or invalid result.
function Invoke-CopyBoot( [string]$Tag, [string]$Load, [string]$Mode, [string[]]$Options )
{
    $kind = 'off'
    if ( $Mode -eq 'reference' )
    {
        $kind = 'baseline'
    }
    & python -B "$PSScriptRoot/run.py" $Root $kind "$Prefix$Tag" --profile-dir $Build --core 8 --workload $Load --pair $Mode @Options
    if ( $LASTEXITCODE )
    {
        throw "Failed $Prefix$Tag"
    }
}

$series = @( 'aa', 'ab' )
$workloads = @( 'bytes', 'dhry' )
$reportOptions = @()
if ( $RepeatReference )
{
    $ref = @('--reference', $RepeatReference)
    $series = @('ab')
    $workloads = @( 'dhry', 'bytes' )
    $reportOptions += '--repeat-only'
}
else
{
    Invoke-CopyBoot 'Ref' bytes reference @('--interpreter')
    Invoke-CopyBoot 'EI' bytes reference @('--edges', '--interpreter')
    Invoke-CopyBoot 'EL' bytes reference @('--edges', '--reference', ($Prefix + 'EI'))
    Invoke-CopyBoot 'EV' bytes verify @('--edges', '--reference', ($Prefix + 'EI'))
    $ref = @('--reference', ($Prefix + 'Ref'))
    Invoke-CopyBoot 'V1' bytes verify $ref
    Invoke-CopyBoot 'V2' dhry verify @()
    Invoke-CopyBoot 'RB' bytes reference $ref
    Invoke-CopyBoot 'RD' dhry reference @()
}
foreach ( $mode in $series )
{
    foreach ( $load in $workloads )
    {
        $tag = $load.Substring( 0, 1 ).ToUpperInvariant( ) + $mode.ToUpperInvariant( )
        for ( $i = 1; $i -le 8; $i++ )
        {
            $extra = @()
            if ( $load -eq 'bytes' )
            {
                $extra += $ref
            }
            if ( $i % 2 -eq 0 )
            {
                $extra += '--reverse'
            }
            Invoke-CopyBoot "$tag$i" $load $mode $extra
        }
    }
}
& python -B "$PSScriptRoot/copy_results.py" $Root "$Root/$Prefix.csv" --prefix $Prefix @reportOptions
if ( $LASTEXITCODE )
{
    throw 'Invalid paired data'
}
