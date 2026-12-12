# PowerShell 7. Only launches the synthetic benchmark, never ClipboardHistory.exe.
param(
    [ValidateSet('full','smoke')][string]$Mode = 'full',
    [ValidateRange(1,900)][int]$TimeoutSeconds = 900
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $repo 'build/release/isolated_benchmark.exe'
if (!(Test-Path -LiteralPath $exe)) { throw '请先执行 cmake --preset qt-release 与 cmake --build build/release -j 5' }
$resultDir = Join-Path $repo ('build/performance/' + [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss-fffffff'))
New-Item -ItemType Directory -Path $resultDir -Force | Out-Null
$info = [System.Diagnostics.ProcessStartInfo]::new()
$info.FileName = $exe
$info.WorkingDirectory = Split-Path -Parent $exe
$info.ArgumentList.Add("--$Mode")
$info.UseShellExecute = $false
$info.CreateNoWindow = $true
$info.RedirectStandardOutput = $true
$info.RedirectStandardError = $true
$info.StandardOutputEncoding = [System.Text.UTF8Encoding]::new($false)
$info.StandardErrorEncoding = [System.Text.UTF8Encoding]::new($false)
$info.Environment['QT_QPA_PLATFORM'] = 'offscreen'
$info.Environment['PATH'] = 'C:/Qt/bin;C:/Qt/Tools/mingw1310_64/bin;' + $env:PATH
$process = [System.Diagnostics.Process]::new()
$process.StartInfo = $info
$timedOut = $false
try {
    if (!$process.Start()) { throw '无法启动基准' }
    $stdout = $process.StandardOutput.ReadToEndAsync()
    $stderr = $process.StandardError.ReadToEndAsync()
    if (!$process.WaitForExit($TimeoutSeconds * 1000)) {
        $timedOut = $true
        $process.Kill($true)
        $process.WaitForExit()
    }
    [System.IO.File]::WriteAllText((Join-Path $resultDir 'results.json'), $stdout.GetAwaiter().GetResult(), [System.Text.UTF8Encoding]::new($false))
    [System.IO.File]::WriteAllText((Join-Path $resultDir 'stderr.log'), $stderr.GetAwaiter().GetResult(), [System.Text.UTF8Encoding]::new($false))
    if ($timedOut) { throw "超过 $TimeoutSeconds 秒，已停止本次基准进程。临时夹具可能留在 build/release/benchmark-scratch。结果：$resultDir" }
    if ($process.ExitCode -ne 0) { throw "基准失败，退出码 $($process.ExitCode)，详见 $resultDir/stderr.log" }
    & (Join-Path $PSScriptRoot 'check_benchmark.ps1') -Path (Join-Path $resultDir 'results.json')
    Write-Output "结果：$resultDir"
} finally {
    $process.Dispose()
}
