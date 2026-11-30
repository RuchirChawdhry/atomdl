param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$Capture,
    [Parameter(Mandatory)][string]$OutputDirectory,
    [ValidateRange(1,27)][int]$FirstScenario = 1
)

$ErrorActionPreference = 'Stop'
$Executable = [IO.Path]::GetFullPath($Executable)
$Capture = [IO.Path]::GetFullPath($Capture)
$OutputDirectory = [IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Force -Path $OutputDirectory | Out-Null
$env:ATOMDL_WINAPP = (Get-Command winapp.exe -CommandType Application -ErrorAction Stop).Source

foreach ($scenario in $FirstScenario..27) {
    $prefix = '{0:00}-' -f $scenario
    Get-ChildItem -Path $OutputDirectory -Filter "$prefix*.png" | Remove-Item -Force
    try {
        $arguments = '"{0}" "{1}" {2}' -f $Executable, $OutputDirectory, $scenario
        $process = Start-Process -FilePath $Capture -ArgumentList $arguments -NoNewWindow -PassThru
        if (-not $process.WaitForExit(60000)) {
            & taskkill.exe /PID $process.Id /T /F
            Write-Warning "Screenshot $scenario timed out; continuing."
            continue
        }
        if ($process.ExitCode -ne 0) {
            Write-Warning "Screenshot $scenario failed (exit $($process.ExitCode)); continuing."
        }
    } catch {
        Write-Warning "Screenshot $scenario failed: $_"
    }
}

$images = @(Get-ChildItem -Path $OutputDirectory -Filter '*.png' -File)
Write-Host "Captured $($images.Count) PNG files."
if ($env:GITHUB_OUTPUT) {
    "count=$($images.Count)" >> $env:GITHUB_OUTPUT
}
if ($images.Count -eq 0) { throw "No screenshots captured." }
exit 0
