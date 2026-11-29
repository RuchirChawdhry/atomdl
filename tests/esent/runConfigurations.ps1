param(
    [Parameter(Mandatory)][string]$Experiment,
    [Parameter(Mandatory)][string]$Executable
)
$ErrorActionPreference = 'Stop'
$Executable = [IO.Path]::GetFullPath($Executable)
$matrix = Get-Content "$PSScriptRoot/configurationCases.json" -Raw | ConvertFrom-Json
$cases = @($matrix.$Experiment)
if (!$cases.Count) { throw "Unknown experiment $Experiment" }
New-Item -ItemType Directory -Path experiment-results -Force | Out-Null
$summary = @()
foreach ($case in $cases) {
    for ($repeat = 1; $repeat -le $case.repeats; $repeat++) {
        $stem = "$Experiment-$($case.profile)-$($case.records)-$repeat"
        $out = Join-Path $PWD "experiment-results/$stem.log"
        $err = Join-Path $PWD "experiment-results/$stem.err"
        Write-Host "CASE $stem"
        $process = Start-Process -FilePath $Executable -ArgumentList @($case.profile, $case.records) -RedirectStandardOutput $out -RedirectStandardError $err -NoNewWindow -PassThru
        if (!$process.WaitForExit(600000)) {
            & taskkill.exe /PID $process.Id /T /F
            $status = 'timeout'
        } else {
            $status = switch ($process.ExitCode) { 0 {'passed'} 2 {'rejected-or-ineffective'} default {'failed'} }
        }
        Get-Content $out
        Get-Content $err
        Write-Host "CASE_RESULT $stem $status"
        $summary += [pscustomobject]@{case=$stem; status=$status}
    }
}
$summary | Export-Csv "experiment-results/$Experiment-summary.csv" -NoTypeInformation
$summary | Format-Table
# The matrix is exploratory. Preserve every result, but a failed baseline is a harness failure.
if ($summary | Where-Object { $_.case -match '-default-' -and $_.status -ne 'passed' }) { exit 1 }
